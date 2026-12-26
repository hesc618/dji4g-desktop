#pragma once
#include "window.hpp"
inline W voiceReport(const VoiceBridge& b);

void App::prepareVoice(){
    if(route.preparing()){
        route.cancelSetup();voiceControls();guideControls();redraw();return;
    }
    if(!route.live||route.running()||route.scheduledStart||modal||testing||quitting||configuring()||
       currentCall.status>=0||soundBusy()||bridge||!useBridge()||!pc.voice()||!ports.usb()||!route.missingPackages())return;
    // Only a direct click reaches Prepare. Probes, call actions, hotplug and
    // automatic starts never fetch missing files or grant a new opt-in.
    route.retries=0;route.probeDue=false;
    route.enableOnceReady=runRoute(RouteOp::Prepare);
    if(route.enableOnceReady)note=L"正在准备通话，完成后自动检查模块授权";
    redraw();
}
void App::finishVoiceSetup(int status,const pcsetup::Layout& current){
    // Consume the user's request once, even if approval cannot be applied.
    if(!route.enableOnceReady)return;
    route.enableOnceReady=false;
    if(!current.matches(pc)||!current.voice()||!ports.usb()){
        route.state=11;note=L"连接已改变，请在使用引导中重新检查";
        SetTimer(window,8,100,nullptr);
        return;
    }
    if(status==11){note=L"组件已就绪，请检查此电脑的模块 ADB 授权";return;}
    if((status==10||status==0)&&currentCall.status<0&&useBridge()&&!testing&&!soundBusy()&&
       !quitting&&!configuring()&&!route.automatic){
        try{setVoiceAuto(true,false);}catch(const W& error){note=error;}
    }
}

void App::scheduleRoute(UINT delay){
    if(!useBridge()||!route.live||quitting||route.scheduledStart)return;
    if(!route.mayProbe()){route.probeDue=false;return;}
    if(route.running()||currentCall.status>=0||testing||soundBusy()){
        route.probeDue=true;return;
    }
    route.probeDue=false;
    if(!SetTimer(window,6,delay,nullptr)){
        route.enableOnceReady=false;route.inspectOnce=false;route.state=22;
        if(initialized){guideControls();voiceControls();redraw();}
    }
}
bool App::runRoute(RouteOp op){
    if(!useBridge()||!route.live||route.running()||quitting||configuring())return false;
    if(op==RouteOp::Probe&&!route.mayProbe())return false;
    KillTimer(window,6);route.scheduledStart=false;
    if(op!=RouteOp::Import&&op!=RouteOp::Tools){
        // An earlier probe or a delayed start never authorizes a different
        // module. Do not resolve AT and ADB against different USB parents.
        auto current=pcsetup::inspect();
        if(!current.voice()||!current.matches(pc)){
            route.enableOnceReady=false;route.inspectOnce=false;route.state=11;warmUntil=0;
            if(!current.matches(pc))SetTimer(window,8,100,nullptr);
            if(initialized){voiceControls();guideControls();redraw();}
            return false;
        }
    }
    routeEpoch=deviceEpoch.load();
    if(op==RouteOp::Probe)route.inspectOnce=false;
    W path=exePath();path.resize(path.find_last_of(L"\\")+1);
    if(!route.launch(window,wmRouteResult,op,path+L"VoiceRoute.ps1")){
        route.enableOnceReady=false;route.state=22;
        if(initialized){voiceControls();guideControls();redraw();}
        return false;
    }
    if(initialized){voiceControls();guideControls();redraw();}
    return true;
}
void App::routeTimer(){
    KillTimer(window,6);
    if(quitting||!useBridge()||!route.live||!route.mayProbe()){route.scheduledStart=false;return;}
    bool start=route.scheduledStart&&route.needStart();
    route.scheduledStart=false;
    if(currentCall.status>=0||bridge||route.running()||soundBusy()||testing){
        route.probeDue=true;return;
    }
    if(start&&(busy||modal)){
        route.scheduledStart=true;SetTimer(window,6,900,nullptr);return;
    }
    if(!start){
        AudioPorts now;now.find();
        if(!now.usb()||pc.state()!=pcsetup::State::Ready||!pc.adbDriver){
            route.enableOnceReady=false;route.inspectOnce=false;route.state=11;
            if(initialized){if(!testOpen)findDevices();voiceControls();guideControls();redraw();}
            return;
        }
    }
    route.probeDue=false;
    runRoute(start?RouteOp::Start:RouteOp::Probe);
}
void App::routeDone(RouteOp op,int result){
    if(!route.live||quitting)return;
    route.checked=GetTickCount64();
    if(result!=18)route.state=result;
    if((op==RouteOp::Tools||op==RouteOp::Import)&&result==16)route.inspectOnce=true;
    if(initialized&&!bridge&&!testOpen&&!soundBusy())findDevices();
    if(op==RouteOp::Prepare){
        if(result!=16||currentCall.status>=0||!useBridge()||testing)route.enableOnceReady=false;
        if(result!=16)route.probeDue=false;
        note=result==16?L"通话组件已校验":route.detail();
    }
    if(op==RouteOp::Probe&&route.enableOnceReady)finishVoiceSetup(result,pcsetup::inspect());
    if(route.attaching&&currentCall.status==0&&useBridge()&&sameParty(preparingCall,currentCall)){
        // A late idle probe or import finishing during a call cannot authorize a mic.
        if(op!=RouteOp::Renew&&op!=RouteOp::Start&&route.automatic&&
           runRoute(RouteOp::Renew))return;
        route.recheck=true;
        soundInfo=route.available()?L"通道已就绪，正在确认通话":L"语音桥未确认，尝试现有 USB 音频";
    }else if(currentCall.status<0&&!bridge&&useBridge()){
        if(op==RouteOp::Probe&&route.needStart()){
            route.scheduledStart=true;
            NOTIFYICONDATAW data=tray;data.uFlags=NIF_INFO;data.dwInfoFlags=NIIF_INFO;
            wcscpy_s(data.szInfoTitle,L"DJI 4G · 自动启动语音桥");
            wcscpy_s(data.szInfo,L"即将加载临时音频驱动，可能短暂断网。可在电话页关闭自动启动。");
            voiceToast=true;Shell_NotifyIconW(NIM_MODIFY,&data);
            if(!SetTimer(window,6,6000,nullptr)){route.scheduledStart=false;route.state=22;}
        }else if(result==16){
            scheduleRoute(150);
        }else if((result==11||result==15||result==14)&&route.retries<2&&op!=RouteOp::Stop){
            ++route.retries;scheduleRoute(route.retries*2500);
        }else if(route.probeDue&&op!=RouteOp::Stop){
            scheduleRoute(1400);
        }else if(route.available())route.retries=0;
    }
    if(initialized){
        if(tab==Voice&&!testOpen&&currentCall.status<0&&result!=18)note=route.detail();
        voiceControls();guideControls();redraw();drain();
    }
}
void App::setVoiceAuto(bool on,bool check){
    DWORD value=on;
    ensure(RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"AutoBridge",REG_DWORD,&value,sizeof value)==ERROR_SUCCESS,
           L"无法保存语音桥偏好");
    route.automatic=on;
    if(!on){KillTimer(window,6);route.scheduledStart=false;route.cancelSetup();route.probeDue=false;}
    else{route.retries=0;if(check)scheduleRoute(100);}
    note=on?L"已开启自动检测和通话重建":L"已关闭自动启动，现有语音通道不变";
    voiceControls();guideControls();redraw();
}
void App::routeAction(int id){
    if(tab!=Voice||testOpen||quitting||soundBusy())return;
    if(id==RouteHelp){
        voiceAdvanced=!voiceAdvanced;
        voiceControls();redraw();return;
    }
    if(!voiceAdvanced||testing||(!useBridge()&&id!=VoiceInspect&&id!=VoiceGain))return;
    if(id==VoiceInspect){
        W info=get(Route)+L"\n"+(useBridge()?route.detail():L"不启停模块语音桥，已运行的会话可能仍在传音")+
            L"\n\n上行  电脑麦克风 → 模块播放端点 → 对端\n下行  对端 → 模块录音端点 → 电脑扬声器\n"+
            L"USB 传输  "+get(UsbTransport)+L"   ·   8 kHz / 16 位 / 单声道\n"+soundInfo+L"\n"+soundDetail;
        if(ports.usb()&&!ports.usbInName.empty()){
            info+=L"\n\nWindows 录音设备  "+ports.usbInName+L"\nWindows 播放设备  "+ports.usbOutName+
                L"\n要让其他程序同时接收对方声音，请选 WASAPI 共享。";
        }
        if(currentCall.status==0&&!pcmStatus.empty())info+=L"\n"+pcmStatus;
        if(bridge)info+=L"\n\n当前音频连接\n"+voiceReport(*bridge);
        else if(!lastAudio.empty())info+=L"\n\n"+lastAudio;
        info+=L"\n\n帧数反映数据传输。声卡收发正常时，模块语音路由未建立也可能静音。";
        modal=true;MessageBoxW(window,info.c_str(),L"通话音频诊断",MB_OK|MB_ICONINFORMATION);modal=false;drain();
    }else if(id==VoiceGain){
        int g=sel(VoiceGain);
        if(g<0||g>2)return;
        DWORD v=1u<<g;
        ensure(RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"VoiceGain",REG_DWORD,&v,sizeof v)==ERROR_SUCCESS,L"无法保存下行增益");
        route.level=v;if(bridge)bridge->gain=v;
        note=L"已设置通话下行增益，系统音量不变";redraw();
    }else if(id==VoiceAuto){
        if(!route.automatic&&route.missingPackages()){
            page(Overview);guideAction(Guide);
        }else setVoiceAuto(!route.automatic);
    }else if(currentCall.status<0&&!route.running()&&(!busy||quietRefresh)){
        if(id==VoiceReset){
            modal=true;
            int use=MessageBoxW(window,L"将启用或重建本工具的临时音频通道，可能短暂断网。继续吗？",
                L"模块语音桥",MB_OKCANCEL|MB_ICONINFORMATION);
            modal=false;
            if(use==IDOK&&currentCall.status<0&&!testing)runRoute(RouteOp::Renew);
        }
        if(id==VoiceImport)runRoute(RouteOp::Import);
        if(id==VoiceStop){
            setVoiceAuto(false);
            runRoute(RouteOp::Stop);
        }
    }
}

bool App::acceptAudioJob(const Job& j)const{
    return j.callId==callId&&currentCall.status==0&&sameParty(j.targetCall,currentCall)&&hostAudio;
}
void App::resetAttachment(){
    route.attaching=false;route.recheck=false;preparingCall={};
}
void App::warmSound(){
    // Preparing the modem in parallel with ATD/ATA does not open the host
    // mic or render devices. Never schedule a delayed dial or answer here.
    warmUntil=0;
    if(!route.live||!route.automatic||!useBridge()||route.running())return;
    if(runRoute(RouteOp::Renew)){
        warmingCall=expectedAudio;
        warmUntil=GetTickCount64()+90000;
    }
}
void App::connectSound(bool prepared){
    if(bridge||!hostAudio||currentCall.status!=0)return;
    if(!useBridge()){resetAttachment();warmUntil=0;beginSound();return;}
    bool warm=warmUntil>GetTickCount64()&&sameParty(warmingCall,currentCall)&&!route.running()&&route.available();
    warmUntil=0;
    if(!prepared&&!warm&&route.live&&route.automatic&&!route.picking()){
        route.attaching=true;preparingCall=currentCall;
        soundInfo=L"正在为本次通话重建语音桥…";
        soundDetail=L"核实通话后才打开电脑麦克风";
        if(route.running()||runRoute(RouteOp::Renew))return;
    }
    resetAttachment();
    beginSound();
}
inline W voiceLevel(unsigned n){
    if(n<=AudioPipe::floorPeak)return L"近静音";
    return opt::fmt(20*log10(double(n)/32768),0)+L" dB";
}
inline W voiceReport(const VoiceBridge& b){
    auto line=[](const AudioPipe& p,bool sent){
        return to_wstring(p.frames.load())+L" 帧，有信号 "+to_wstring(p.signal.load())+L" 帧，峰值 "+
            voiceLevel(p.maximum.load())+(sent?L"\n已提交 ":L"\n播放完成 ")+to_wstring(p.completed.load())+
            L" 帧，队列满丢弃 "+to_wstring(p.dropped.load())+L" 帧";
    };
    if(!b.path)return L"音频尚未启动";
    return L"模块  "+usbModeName(b.path)+L"    电脑  "+(b.sharedHost?L"WASAPI 共享":L"WinMM")+
        L"\n上行  "+line(b.up,b.path!=UsbWinMM)+L"\n下行  "+line(b.down,b.sharedHost)+
        (b.path==UsbWinMM?W{}:L"\n设备报告下行不连续 "+to_wstring(b.rxGaps.load())+
            L" 次，上行补静音 "+to_wstring(b.txUnderruns.load())+L" 次");
}
void App::releaseSound(bool remember){
    if(!bridge)return;
    if(remember){
        lastAudio=L"最近一次音频连接\n"+voiceReport(*bridge);
        if(!pcmStatus.empty())lastAudio+=L"\n"+pcmStatus;
        auto& d=bridge->down;
        soundInfo=L"上次  ·  上行 "+voiceLevel(bridge->up.maximum)+L"    下行 "+voiceLevel(d.maximum);
        soundDetail=!d.frames?L"模块没有送来下行帧":!d.signal?L"模块下行接近静音 · 检查语音路由":
            !d.completed?L"扬声器尚未完成播放":W(bridge->sharedHost?L"下行有信号 · 已送播 ":L"下行有信号 · 扬声器完成 ")+to_wstring(d.completed.load())+L" 帧";
    }
    bridge.reset();
}
void App::retrySound(int reason){
    if(!bridge)return;
    if(reason==3&&!bridge->down.digitalSilence())return;
    bool retry=route.live&&route.automatic&&!route.retried&&currentCall.status==0&&useBridge()&&
               route.state!=20&&(reason==2||reason==3||reason==6);
    if(retry){
        route.retried=true;
        releaseSound(true);
        preparingCall=currentCall;route.attaching=true;route.recheck=false;
        soundInfo=L"下行持续静音或停帧，正在重建一次";
        soundDetail=L"保持原麦克风静音状态 · 不重复拨号";
        if(route.picking()||(!route.running()&&!runRoute(RouteOp::Renew))){
            route.recheck=true;drain();
        }
    }else if(reason==3){
        soundDetail=L"模块下行接近静音，可断开音频再接入";
    }else{
        releaseSound(true);resetAttachment();
        soundInfo=reason==1?L"上行停止，请检查麦克风并重新接入":reason==2?L"下行停止，请检查模块语音桥并重新接入":
            reason==4?L"扬声器无响应，请选择其他输出设备":reason==5?L"无法打开采集设备，请检查麦克风权限":
            reason==6?L"上行播放停止，请检查模块声卡":reason==7?L"设备已变化，请重新检测":
            reason==8?L"此传输方式不可用，请切换自动模式":L"音频通路已中断，请检查声卡";
    }
    if(initialized){voiceControls();redraw();}
}
