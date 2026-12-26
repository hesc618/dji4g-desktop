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
    button(RingEnabled,L"已开启",724,181,216,38);
    button(VoiceGain,L"原始音量",724,234,216,38);
    items[VoiceGain]={L"原始音量",L"放大 2 倍",L"放大 4 倍"};
    select(VoiceGain,route.level==4?2:route.level==2?1:0);
    button(VoiceAuto,L"自动连接",724,287,216,38);
    button(VoiceInspect,L"音频诊断",618,397,154,38);
    button(VoiceReset,L"重建连接",786,397,154,38);
    button(VoiceStop,L"停止语音桥并关闭自动连接",618,449,322,38);
    findDevices();
}
void App::voiceControls(){
    testControls();
    bool idle=currentCall.status<0,active=currentCall.status==0;
    bool usable=(!busy||quietRefresh)&&!quitting&&!callActing&&!queuedCallAction;
    enabled(Dial,usable&&idle&&s.ready&&!route.preparing()&&!route.enableOnceReady);
    enabled(Answer,usable&&currentCall.status==4&&!ringAcknowledged);
    enabled(Hang,usable&&!idle);
    enabled(Mute,bridge!=nullptr);
    enabled(AttachAudio,usable&&active&&!route.attaching);
    const bool phone=tab==Voice&&!testOpen,basic=phone&&!voiceAdvanced;
    bool setup=pc.voice()&&ports.usb()&&route.missingPackages();
    bool needsHelp=basic&&idle&&(route.preparing()||(!route.running()&&!route.scheduledStart&&
        !route.enableOnceReady&&(route.missingPackages()||route.state==11||route.state==10||route.state==17)));
    visible(RouteHelp,phone);visible(AudioCheck,phone&&!needsHelp);
    visible(VoiceGuide,needsHelp);
    set(VoiceGuide,route.preparing()?(route.download.cancelled()?L"正在取消…":L"取消下载"):
        setup?(route.setupError()?L"重新启用通话":L"一键启用通话"):L"使用引导");
    enabled(VoiceGuide,!testing&&!quitting&&!route.download.cancelled());
    for(int id:{Mic,Speaker})visible(id,basic);
    for(int id:{Mute,AttachAudio})visible(id,basic&&active);
    for(int id:{RingEnabled,VoiceGain,VoiceAuto,VoiceInspect,VoiceReset,VoiceStop})
        visible(id,phone&&voiceAdvanced);
    enabled(RouteHelp,!quitting);
    set(RouteHelp,voiceAdvanced?L"返回通话设备":L"高级设置");
    set(RingEnabled,ringEnabled?L"已开启":L"已关闭");
    set(VoiceAuto,route.automatic?L"已开启":L"已关闭");
    enabled(RingEnabled,!testing&&!quitting);
    enabled(VoiceGain,!testing);
    enabled(VoiceAuto,!testing&&!route.running()&&idle);
    enabled(VoiceInspect,!testing);
    bool change=usable&&idle&&!route.running()&&!testing&&!bridge;
    enabled(VoiceReset,change&&!route.missingPackages());
    enabled(VoiceStop,change&&route.state==0);
    set(AudioCheck,voiceAdvanced?L"重新检测":L"刷新设备");
    set(AttachAudio,route.attaching?L"正在接入…":bridge?L"断开音频":L"接入音频");
    enabled(Mic,!bridge&&!route.attaching&&!ports.mic.empty());
    enabled(Speaker,!bridge&&!route.attaching&&!ports.play.empty());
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
    W state=!ports.usb()?L"未连接":!endpoints?L"缺少设备":route.label();
    c.text(voiceAdvanced?L"高级设置":L"通话设备",618,119,188,32,17,ink,600);
    c.fill(839,122,101,28,ready?RGB(221,246,237):bg,14);
    c.fill(850,133,7,7,ready?accent:muted,4);
    c.text(state,860,121,76,29,12,ready?accent:muted,550,DT_CENTER);
    if(voiceAdvanced){
        c.text(L"来电铃声",619,182,102,36,14,ink);
        c.text(L"对方音量",619,235,102,36,14,ink);
        c.text(L"自动连接",619,288,102,36,14,ink);
        c.fill(618,349,322,1,faint);
        c.text(L"语音桥维护",619,357,110,32,14,ink,600);
        c.text(L"重建可能短暂断网",727,357,213,32,12,muted,400,DT_RIGHT);
        return;
    }
    W hint=!ports.usb()?L"请连接带 USB 声卡的模块":!endpoints?L"请连接麦克风和扬声器，再刷新设备":route.detail();
    c.text(hint,619,155,322,23,12,muted);
    c.text(L"麦克风",619,191,314,24,13,muted);
    c.text(L"扬声器",619,279,314,24,13,muted);
    if(currentCall.status==0){
        c.text(soundInfo,619,460,324,30,13,accent);
        c.text(soundDetail,619,489,326,26,12,muted);
    }else if(pc.voice()&&ports.usb()&&(route.preparing()||route.missingPackages())){
        c.fill(618,386,322,114,bg,12);
        c.text(route.preparing()?L"正在准备通话":L"按需启用电脑音频",634,398,292,30,14,ink,600);
        c.text(L"启用时从 GitHub 补齐缺件，约 13 MiB。",634,431,293,24,12,muted);
        c.text(L"需 ADB 授权，自动连接语音可能短暂断网。",634,458,293,24,12,muted);
    }else{
        c.fill(618,386,322,114,bg,12);
        c.text(!lastAudio.empty()?L"最近一次通话":ready?L"音频准备完成":L"通话准备",634,398,292,30,14,ink,600);
        c.text(!lastAudio.empty()?soundInfo:
               ready?L"接通前不会打开麦克风。":L"需要帮助时，请打开设备概览里的使用引导。",634,431,293,24,12,muted);
        c.text(!lastAudio.empty()?soundDetail:L"用「设备测试」检查录音和播放效果。",634,458,293,24,12,muted);
    }
}
void App::beginSound(){
    if(initialized)findDevices();
    auto in=sel(Mic),out=sel(Speaker);
    try{
        ensure(in>=0&&out>=0,L"请选择麦克风和扬声器");
        AudioPorts actual;actual.find();
        ensure(actual.same(ports),L"设备发生变化，请重新检测");
        auto b=make_unique<VoiceBridge>();
        b->gain=route.level;b->mute=micMuted;
        b->begin(actual,actual.mic.at(in),actual.play.at(out),window,wmAudioError,++audioGeneration);
        bridge=std::move(b);upFrames=downFrames=0;
        soundInfo=L"正在打开音频设备…";soundDetail=L"等候模块送入首帧";
    }catch(const W& e){soundInfo=e;}
    catch(...){soundInfo=L"无法连接通话音频";}
}
void App::voiceMeter(){
    if(!bridge||tab!=Voice||!bridge->path||voiceAdvanced)return;
    auto reading=[](AudioPipe& pipe,unsigned& last){
        auto count=pipe.frames.load(),p=pipe.peak.exchange(0);
        bool stale=count==last;last=count;
        return stale?W(L"未收帧"):voiceLevel(p);
    };
    soundInfo=L"上行  "+reading(bridge->up,upFrames)+L"     下行  "+reading(bridge->down,downFrames);
    auto& rx=bridge->down;
    W mode=usbModeName(bridge->path);
    soundDetail=rx.digitalSilence()?L"模块下行接近静音，可断开音频再接入":
        mode+L"  ·  收 "+to_wstring(rx.frames.load())+L"  ·  播 "+to_wstring(rx.completed.load());
    auto r=rc(615,457,330,60);InvalidateRect(window,&r,FALSE);
}
void App::callState(Call c){
    if(c.status>=0&&(route.preparing()||route.enableOnceReady)){
        route.cancelSetup();
        if(!route.automatic&&!route.running())route.state=27;
    }
    // CLCC may go straight from connected to another incoming call,
    // without ever reporting idle. A withheld number must not inherit a name.
    bool replaced=c.status>=0&&currentCall.status>=0&&
        (!sameParty(currentCall,c)||(c.status==4&&!currentCall.ringing()));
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
    bool ended=c.status<0&&currentCall.status>=0;
    if((ended||replaced)&&bookOK&&!currentCall.number.empty()){
        auto date=timestamp(true);
        auto next=book;
        next.remember(date.substr(4,2)+L"-"+date.substr(6,2)+L" "+timestamp().substr(0,5)+
            (wasIncoming?(answered?L"  已接":L"  未接"):(answered?L"  已拨":L"  呼出")),currentCall.number);
        try{saveBook(std::move(next));}catch(const W& e){note=e;}
    }
    if(ended||replaced){
        expectedAudio={};warmingCall={};audioDeadline=0;warmUntil=0;wantAudio=false;
    }
    if(c.status>=0&&(currentCall.status<0||replaced)){wasIncoming=c.inbound||c.ringing();answered=false;}
    if(c.status==0)answered=true;
    if(ended||replaced||(queuedCallAction&&queuedCallAction!=Hang&&queuedParty.status!=c.status)){
        queuedCallAction=0;queuedParty={};
    }
    currentCall=std::move(c);
    if(connect){++callId;route.retried=false;}
    if(ended&&route.probeDue){route.retries=0;scheduleRoute(1200);}
    if(testOpen&&currentCall.status>=0)leaveTest();
    if(ring||connect)voiceAdvanced=false;
    syncPanel(replaced);
    if(ring&&listening&&!callPanel){
        NOTIFYICONDATAW data=tray;
        data.uFlags=NIF_INFO;data.dwInfoFlags=NIIF_INFO;
        wcscpy_s(data.szInfoTitle,L"DJI 4G · 来电");
        wcscpy_s(data.szInfo,L"点击打开电话");
        voiceToast=true;Shell_NotifyIconW(NIM_MODIFY,&data);
    }
    if(initialized){
        controls();redraw();
        if(connect&&audioDeadline>GetTickCount64()){
            audioDeadline=0;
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
            Job j;j.kind=Task::Tone;j.targetCall=currentCall;
            j.value=string(1,char(padKeys.at(id-Pad)));start(std::move(j));return;
        }else phone+=padKeys.at(id-Pad);
        set(CallNum,phone);return;
    }
    if(id==CallNum)return;
    if(id==Mic||id==Speaker){rememberDevice(id);redraw();return;}
    if((id==Answer||id==Hang)&&(callActing||queuedCallAction))return;
    if(busy&&quietRefresh&&(id==Answer||id==Hang||id==AttachAudio)){
        queuedCallAction=id;queuedParty=currentCall;
        ringer.stop();panelButtons();
        note=L"正在完成后台读取，随后处理通话操作";redraw();return;
    }
    if(busy&&id!=Mute&&id!=AudioCheck){note=L"正在访问模块，请稍后重试";redraw();return;}
    Job j;
    switch(id){
        case Dial:{
            if(route.preparing()||route.enableOnceReady)return;
            W number=get(CallNum);
            dialCommand(number);
            modal=true;
            W info=route.automatic?L"自动连接语音桥可能短暂断网。":
                route.available()?L"接通后将使用所选麦克风和扬声器。":L"语音桥尚未就绪，通话可能无声。";
            int answer=MessageBoxW(window,(L"呼叫 "+number+L"？可能产生话费。\n"+info).c_str(),
                L"拨打电话",MB_OKCANCEL|MB_ICONINFORMATION);
            modal=false;if(answer!=IDOK||busy)return;
            if(currentCall.status>=0)return;
            expectedAudio={2,number,false};
            j.kind=Task::DialCall;j.value=string(number.begin(),number.end());audioDeadline=GetTickCount64()+90000;break;
        }
        case Answer:
            if(currentCall.status!=4||ringAcknowledged)return;
            expectedAudio=j.targetCall=currentCall;
            audioDeadline=GetTickCount64()+90000;j.kind=Task::AnswerCall;break;
        case Hang:if(currentCall.status<0)return;++callId;warmUntil=0;resetAttachment();releaseSound(true);audioDeadline=0;wantAudio=false;j.targetCall=currentCall;j.kind=Task::DropCall;break;
        case Mute:if(bridge){micMuted=!micMuted;bridge->mute=micMuted;}voiceControls();return;
        case AudioCheck:
            findDevices();route.retries=0;route.inspectOnce=true;scheduleRoute(100);voiceControls();redraw();return;
        case AttachAudio:
            if(busy||currentCall.status!=0||route.attaching)return;
            if(bridge){++callId;releaseSound(true);soundInfo=L"已断开电脑音频，可更换设备后重新接入";voiceControls();redraw();return;}
            j.callId=callId;j.targetCall=currentCall;j.kind=Task::UseAudio;break;
        default:return;
    }
    if(modal||quitting)return;
    if(id==Answer||id==Hang){
        callActing=true;ringAcknowledged=currentCall.status==4;
        ringer.stop();panelButtons();
    }
    if(j.kind==Task::DialCall||j.kind==Task::AnswerCall)warmSound();
    start(std::move(j),!initialized);
}
