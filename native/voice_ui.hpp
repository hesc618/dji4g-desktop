#pragma once
#include "window.hpp"
inline const W padKeys=L"123456789*0#";
void App::voiceButtons(){
    control(CallNum,L"EDIT",L"",248,174,244,32,ES_AUTOHSCROLL);
    SendMessageW(ctl[CallNum],EM_SETCUEBANNER,0,(LPARAM)L"输入电话号码");
    SendMessageW(ctl[CallNum],WM_SETFONT,(WPARAM)font(19,550),TRUE);
    button(Pad+12,L"⌫",509,168,45,40);
    for(int i=0;i<12;i++)button(Pad+i,W(1,padKeys[i]).c_str(),239+(i%3)*109,234+i/3*59,97,48);
    button(Dial,L"拨号",239,487,97,43);
    button(Answer,L"接听",348,487,97,43);
    button(Hang,L"挂断",457,487,97,43);
    button(Mic,L"麦克风",618,222,322,41);
    button(Speaker,L"扬声器",618,310,322,41);
    button(Mute,L"静音",618,392,154,38);
    button(AttachAudio,L"接入音频",786,392,154,38);
    button(RouteHelp,L"高级设置",788,530,152,38);
    button(AudioCheck,L"刷新设备",618,530,154,38);
    button(VoiceGuide,L"使用引导",618,530,154,38);
    button(Route,L"通话方式",618,184,322,36);
    button(UsbTransport,L"自动",724,230,216,36);
    items[UsbTransport]={L"自动 · 优先独占",L"WASAPI 独占",L"WASAPI 共享",L"WinMM 兼容"};
    select(UsbTransport,UsbAuto);
    button(VoiceGain,L"原始音量",724,276,216,36);
    items[VoiceGain]={L"原始音量",L"放大 2 倍",L"放大 4 倍"};
    select(VoiceGain,route.level==4?2:route.level==2?1:0);
    button(VoiceAuto,L"自动连接",724,322,216,36);
    button(VoiceInspect,L"音频诊断",618,421,154);
    button(VoiceReset,L"重建连接",786,421,154);
    button(VoiceImport,L"导入本地 APK",618,469,154);
    button(VoiceStop,L"停止并关闭自动",786,469,154);
    items[Route]={L"语音桥 + USB 声卡（推荐）",L"AT 临时路由 · 接通后请求",L"外部应用接管音频",L"仅 USB 声卡 · 不启停语音桥"};
    select(Route,0);
    if(route.live){
        auto saved=[](LPCWSTR key)->W{
            wchar_t value[1024]{};DWORD n=sizeof value;
            return RegGetValueW(HKEY_CURRENT_USER,prefs,key,RRF_RT_REG_SZ,nullptr,value,&n)==ERROR_SUCCESS?W(value):W{};
        };
        selectedMic=saved(L"MicEndpoint");selectedSpeaker=saved(L"SpeakerEndpoint");
    }
    AudioPorts found;found.find();applyDevices(std::move(found));
}
void App::voiceControls(){
    testControls();
    bool idle=currentCall.status<0,active=currentCall.status==0;
    bool usable=(!busy||quietRefresh)&&!quitting;
    enabled(Dial,usable&&idle&&s.ready&&!route.preparing()&&!route.enableOnceReady);
    enabled(Answer,usable&&currentCall.status==4);
    enabled(Hang,usable&&!idle);
    enabled(Mute,bridge!=nullptr);
    enabled(AttachAudio,usable&&active&&hostAudio&&!route.attaching);
    const bool phone=tab==Voice&&!testOpen,basic=phone&&!voiceAdvanced;
    bool setup=pc.voice()&&ports.usb()&&route.missingPackages();
    bool needsHelp=basic&&idle&&useBridge()&&(route.preparing()||(!route.running()&&!route.scheduledStart&&
        !route.enableOnceReady&&(route.missingPackages()||route.state==11||route.state==10||route.state==17)));
    visible(RouteHelp,phone);visible(AudioCheck,phone&&!needsHelp);
    visible(VoiceGuide,needsHelp);
    set(VoiceGuide,route.preparing()?(route.download.cancelled()?L"正在取消…":L"取消下载"):
        setup?(route.setupError()?L"重新启用通话":L"一键启用通话"):L"使用引导");
    enabled(VoiceGuide,!testing&&!quitting&&!route.download.cancelled());
    for(int id:{Mic,Speaker})visible(id,basic&&hostAudio);
    for(int id:{Mute,AttachAudio})visible(id,basic&&active&&hostAudio);
    for(int id:{Route,UsbTransport,VoiceGain,VoiceAuto,VoiceInspect,VoiceReset,VoiceImport,VoiceStop})
        visible(id,phone&&voiceAdvanced);
    enabled(RouteHelp,!quitting);
    set(RouteHelp,voiceAdvanced?L"返回通话设备":L"高级设置");
    set(VoiceAuto,!useBridge()?L"本模式不启用":route.automatic?L"已开启":L"已关闭");
    enabled(UsbTransport,hostAudio&&!testing&&!bridge&&!route.attaching&&!route.running()&&
                         (!busy||quietRefresh)&&(idle||active));
    enabled(VoiceGain,hostAudio&&!testing);
    enabled(VoiceAuto,useBridge()&&!testing&&!route.running()&&idle);
    enabled(VoiceInspect,!testing);
    bool change=useBridge()&&usable&&idle&&!route.running()&&!testing&&!bridge;
    enabled(VoiceReset,change&&hostAudio);
    enabled(VoiceImport,change);
    enabled(VoiceStop,change&&route.state!=20);
    set(AudioCheck,voiceAdvanced?L"重新检测":L"刷新设备");
    set(AttachAudio,route.attaching?L"正在接入…":bridge?L"断开音频":hostAudio?L"接入音频":L"外部接管");
    enabled(Route,usable&&!bridge&&!route.attaching&&!route.running()&&!route.enableOnceReady&&(idle||active));
    enabled(Mic,!bridge&&!route.attaching&&hostAudio&&!ports.mic.empty());
    enabled(Speaker,!bridge&&!route.attaching&&hostAudio&&!ports.play.empty());
    enabled(AudioCheck,!bridge&&!route.attaching&&!route.running());
    set(Mute,micMuted?L"取消静音":L"静音");
    set(Hang,currentCall.ringing()?L"拒接":L"挂断");

}
void App::voicePage(Canvas c){
    if(testOpen){testPage(c);return;}
    c.card(215,103,364,492);
    c.card(594,103,373,492);
    c.text(currentCall.label(),239,118,129,32,17,currentCall.status>=0?accent:ink,600);
    c.text(currentCall.number.empty()?L"SIM  ·  "+s.sim:personLabel(currentCall.number),342,119,213,30,14,accent,500,DT_RIGHT);
    c.fill(239,165,262,46,white,9,faint);
    c.text(L"通话中可发送 DTMF",239,544,151,27,12,muted);
    bool endpoints=selAudio();
    bool ready=audioReady();
    W state=!hostAudio?L"外部接管":!ports.usb()?L"未连接":!endpoints?L"缺少设备":
        usbOnly?L"仅声卡":probeAT?L"AT 路由":route.label();
    c.text(voiceAdvanced?L"高级设置":L"通话设备",618,119,188,32,17,ink,600);
    c.fill(839,122,101,28,ready?RGB(221,246,237):bg,14);
    c.fill(850,133,7,7,ready?accent:muted,4);
    c.text(state,860,121,76,29,12,ready?accent:muted,550,DT_CENTER);
    W hint=!hostAudio?L"声音由外部应用处理":!ports.usb()?L"请连接带 USB 声卡的模块":!endpoints?L"请连接麦克风和扬声器，再刷新设备":
        !useBridge()?(route.available()?L"已有语音通道，切换不会停止它":L"本模式不启动语音桥，实际声音需通话验证"):route.detail();
    if(voiceAdvanced){
        c.text(L"通话方式",619,153,117,26,13,muted);
        c.text(L"方式与传输仅本次运行有效",717,153,223,26,12,muted,400,DT_RIGHT);
        c.text(L"USB 传输",619,231,102,34,14,ink);
        c.text(L"对方音量",619,277,102,34,14,ink);
        c.text(L"自动连接",619,323,102,34,14,ink);
        c.fill(618,374,322,1,faint);
        c.text(L"语音桥维护",619,381,110,32,14,ink,600);
        c.text(useBridge()?L"重建可能短暂断网":L"当前方式不控制语音桥",727,381,213,32,12,muted,400,DT_RIGHT);
        return;
    }
    c.text(hint,619,155,322,23,12,muted);
    if(hostAudio){
        c.text(L"麦克风",619,191,314,24,13,muted);
        c.text(L"扬声器",619,279,314,24,13,muted);
    }else{
        c.fill(618,207,322,131,bg,12);
        c.text(L"已选择外部应用接管",628,232,302,33,16,ink,600,DT_CENTER);
        c.text(L"在高级设置中切回电脑麦克风和扬声器",626,273,306,28,12,muted,400,DT_CENTER);
    }
    if(currentCall.status==0&&hostAudio){
        c.text(soundInfo,619,460,324,30,13,accent);
        c.text(soundDetail,619,489,326,26,12,muted);
    }else if(usbOnly||probeAT){
        c.fill(618,386,322,114,bg,12);
        c.text(usbOnly?L"仅使用现有 USB 声卡":L"接通后请求 QPCMV",634,398,292,30,14,ink,600);
        c.text(usbOnly?L"电脑麦克风 → 模块 → 电话对端":L"被拒绝时尝试现有 USB 声卡。",634,431,293,24,12,muted);
        c.text(usbOnly?L"电话对端 → 模块 → 电脑扬声器":L"仅关闭本次成功开启的临时路由。",634,458,293,24,12,muted);
    }else if(useBridge()&&pc.voice()&&ports.usb()&&(route.preparing()||route.missingPackages())){
        c.fill(618,386,322,114,bg,12);
        c.text(route.preparing()?L"正在准备通话":L"按需启用电脑音频",634,398,292,30,14,ink,600);
        c.text(L"启用时从 GitHub 补齐缺件，约 13 MiB。",634,431,293,24,12,muted);
        c.text(L"需 ADB 授权，自动连接语音可能短暂断网。",634,458,293,24,12,muted);
    }else{
        c.fill(618,386,322,114,bg,12);
        c.text(!hostAudio?L"本应用不采集声音":!lastAudio.empty()?L"最近一次通话":ready?L"音频准备完成":L"通话准备",634,398,292,30,14,ink,600);
        c.text(!hostAudio?L"本应用只负责拨号和接听。":!lastAudio.empty()?soundInfo:
               ready?L"接通前不会打开麦克风。":L"需要帮助时，请打开设备概览里的使用引导。",634,431,293,24,12,muted);
        c.text(!lastAudio.empty()&&hostAudio?soundDetail:L"用「设备测试」检查录音和播放效果。",634,458,293,24,12,muted);
    }
}
void App::beginSound(){
    if(!hostAudio){soundInfo=L"外部应用接管，电脑端未采集";redraw();return;}
    if(initialized)findDevices();
    auto in=sel(Mic),out=sel(Speaker);
    try{
        ensure(in>=0&&out>=0,L"请选择麦克风和扬声器");
        AudioPorts actual;actual.find();
        ensure(actual.same(ports),L"设备发生变化，请重新检测");
        auto b=make_unique<VoiceBridge>();
        b->gain=route.level;b->mute=micMuted;
        b->begin(actual,actual.mic.at(in),actual.play.at(out),window,wmAudioError,++audioGeneration,sel(UsbTransport));
        bridge=std::move(b);upFrames=downFrames=0;
        soundInfo=L"正在打开音频设备…";soundDetail=L"等候模块送入首帧";
    }catch(const W& e){soundInfo=e;}
    catch(...){soundInfo=L"无法连接通话音频";}
}
void App::voiceMeter(){
    if(!bridge||tab!=Voice||!bridge->path)return;
    auto reading=[](AudioPipe& pipe,unsigned& last){
        auto count=pipe.frames.load(),p=pipe.peak.exchange(0);
        bool stale=count==last;last=count;
        return stale?W(L"未收帧"):voiceLevel(p);
    };
    soundInfo=L"上行  "+reading(bridge->up,upFrames)+L"     下行  "+reading(bridge->down,downFrames);
    auto& rx=bridge->down;
    W mode=usbModeName(bridge->path);
    soundDetail=rx.digitalSilence()?L"模块下行接近静音，可断开音频再接入":
        mode+L"  ·  收 "+to_wstring(rx.frames.load())+L"  ·  "+(bridge->sharedHost?L"送播 ":L"播 ")+to_wstring(rx.completed.load());
    auto r=rc(615,457,330,60);InvalidateRect(window,&r,FALSE);
}
void App::callState(Call c){
    if(c.status>=0&&(route.preparing()||route.enableOnceReady)){
        route.cancelSetup();
        if(!route.automatic&&!route.running())route.state=27;
    }
    bool replaced=c.status>=0&&currentCall.status>=0&&!sameParty(currentCall,c);
    bool ring=c.ringing()&&(!currentCall.ringing()||replaced);
    bool connect=c.status==0&&(currentCall.status!=0||replaced);
    if(c.status>=0&&(audioDeadline||wantAudio)&&!sameParty(expectedAudio,c)){
        audioDeadline=0;wantAudio=false;warmUntil=0;
    }
    if(c.status!=0||replaced){
        if(currentCall.status==0||replaced){++callId;warmUntil=0;releaseSound(true);}
        resetAttachment();if(c.status<0||replaced)micMuted=false;
        wantAudio=false;
        if(ring||(c.status<0&&(currentCall.status>=0||!busy)))audioDeadline=0;
        if(c.status>=0||lastAudio.empty()){
            soundInfo=L"通话接通后才打开音频设备";
            soundDetail=L"接通后显示上下行电平和播放进度";
        }
    }
    if(c.status>=0&&!replaced&&c.number.empty())c.number=currentCall.number;
    if(c.status>=0&&(currentCall.status<0||replaced)){wasIncoming=c.inbound||c.ringing();answered=false;}
    if(c.status==0)answered=true;
    if(c.status<0&&currentCall.status>=0&&bookOK&&!currentCall.number.empty()){
        auto date=timestamp(true);
        auto next=book;
        next.remember(date.substr(4,2)+L"-"+date.substr(6,2)+L" "+timestamp().substr(0,5)+
            (wasIncoming?(answered?L"  已接":L"  未接"):(answered?L"  已拨":L"  呼出")),currentCall.number);
        try{saveBook(std::move(next));}catch(const W& e){note=e;}
    }
    bool ended=c.status<0&&currentCall.status>=0;
    currentCall=std::move(c);
    if(connect){++callId;route.retried=false;pcmStatus.clear();}
    if(ended)warmUntil=0;
    if(ended&&route.probeDue){route.retries=0;scheduleRoute(1200);}
    if(testOpen&&currentCall.status>=0)leaveTest();
    if(ring||connect)voiceAdvanced=false;
    if(ring){
        NOTIFYICONDATAW data=tray;
        data.uFlags=NIF_INFO;data.dwInfoFlags=NIIF_INFO;
        wcscpy_s(data.szInfoTitle,L"DJI 4G · 来电");
        wcsncpy_s(data.szInfo,currentCall.number.empty()?L"点击打开电话":personLabel(currentCall.number).c_str(),_TRUNCATE);
        voiceToast=true;Shell_NotifyIconW(NIM_MODIFY,&data);
    }
    if(initialized){
        controls();redraw();
        if(connect&&audioDeadline>GetTickCount64()){
            audioDeadline=0;
            if(!hostAudio){soundInfo=L"外部应用接管，电脑端未采集";return;}
            if(busy||modal)wantAudio=true;
            else voiceAction(AttachAudio,0);
        }
    }
}
void App::voiceAction(int id,int){
    if(id>=Pad&&id<=Pad+12){
        W phone=get(CallNum);
        if(id==Pad+12){if(!phone.empty())phone.pop_back();}
        else if(currentCall.status==0){
            Job j;j.kind=Task::Tone;j.value=string(1,char(padKeys.at(id-Pad)));start(std::move(j));return;
        }else phone+=padKeys.at(id-Pad);
        set(CallNum,phone);return;
    }
    if(id==CallNum)return;
    if(id==UsbTransport){
        if(hostAudio&&!bridge&&!route.attaching)note=L"USB 传输  ·  "+usbModeName(sel(UsbTransport))+L"    下次接入音频时使用";
        redraw();return;
    }
    if(id==Mic||id==Speaker){rememberDevice(id);redraw();return;}
    if(busy&&quietRefresh&&(id==Answer||id==Hang||id==AttachAudio)){
        queuedCallAction=id;queuedParty=currentCall;
        note=L"正在完成后台读取，随后处理通话操作";redraw();return;
    }
    if(busy&&id!=Mute&&id!=AudioCheck&&id!=Route){note=L"正在访问模块，请稍后重试";redraw();return;}
    Job j;
    switch(id){
        case Dial:{
            if(route.preparing()||route.enableOnceReady)return;
            W number=get(CallNum);
            dialCommand(number);
            modal=true;
            W info=route.automatic&&useBridge()?L"接通后自动重建临时语音桥，可能短暂断网。":
                probeAT?L"接通后请求临时 USB 音频路由，模块可能拒绝。":
                usbOnly?L"仅使用现有声卡，模块未提供语音路由时可能无声。":L"接通后启用所选音频路径。";
            int answer=MessageBoxW(window,(L"呼叫 "+number+L"？可能产生话费。\n"+info).c_str(),
                L"拨打电话",MB_OKCANCEL|MB_ICONINFORMATION);
            modal=false;if(answer!=IDOK||busy)return;
            if(currentCall.status>=0)return;
            expectedAudio={2,number,false};
            j.kind=Task::DialCall;j.value=string(number.begin(),number.end());audioDeadline=GetTickCount64()+90000;break;
        }
        case Answer:
            if(currentCall.status!=4)return;
            expectedAudio=j.targetCall=currentCall;
            audioDeadline=GetTickCount64()+90000;j.kind=Task::AnswerCall;break;
        case Hang:++callId;warmUntil=0;resetAttachment();releaseSound(true);audioDeadline=0;wantAudio=false;j.targetCall=currentCall;j.kind=Task::DropCall;break;
        case Mute:if(bridge){micMuted=!micMuted;bridge->mute=micMuted;}voiceControls();return;
        case Route:
            if(bridge||route.attaching||route.running()||route.enableOnceReady)return;
            hostAudio=sel(Route)!=2;probeAT=sel(Route)==1;usbOnly=sel(Route)==3;
            warmUntil=0;
            if(useBridge()&&currentCall.status<0)scheduleRoute(200);
            else{KillTimer(window,6);route.scheduledStart=false;route.probeDue=false;route.inspectOnce=false;}
            soundInfo=!hostAudio?L"外部应用接管，电脑端未采集":currentCall.status==0?L"点击「接入音频」使用所选设备":L"通话接通后才打开音频设备";
            note=!useBridge()&&route.available()?L"已运行的语音通道不会被关闭，本次切换只改变电脑端行为":soundInfo;
            voiceControls();redraw();return;
        case AudioCheck:
            findDevices();route.retries=0;route.inspectOnce=useBridge();scheduleRoute(100);voiceControls();redraw();return;
        case AttachAudio:
            if(busy||currentCall.status!=0||!hostAudio||route.attaching)return;
            if(bridge){++callId;releaseSound(true);soundInfo=L"已断开电脑音频，可更换设备后重新接入";voiceControls();redraw();return;}
            j.callId=callId;j.targetCall=currentCall;j.kind=Task::UseAudio;j.value=probeAT?"AT":"USB";break;
        default:return;
    }
    if(j.kind==Task::DialCall||j.kind==Task::AnswerCall)warmSound();
    start(std::move(j));
}
