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
    button(Route,L"电脑麦克风  ⇄  模块 USB 音频",618,179,322,38);
    button(Mic,L"麦克风",618,268,322,36);
    button(Speaker,L"扬声器",618,349,322,36);
    button(Mute,L"静音",618,407,150,36);
    button(AttachAudio,L"接入音频",783,407,157,36);
    button(AudioCheck,L"重新检测",619,529,126);
    button(RouteHelp,L"模块语音桥",755,529,185);
    items[Route]={L"USB 直连 · 电脑麦克风和扬声器",L"AT 请求 · 失败后 USB 直连",L"仅模块声卡 · 外部应用接管"};
    select(Route,0);
    ports.find();
    items[Mic]=ports.micNames;items[Speaker]=ports.playNames;
    select(Mic,0);select(Speaker,0);
}
void App::voiceControls(){
    testControls();
    bool idle=currentCall.status<0,active=currentCall.status==0;
    bool usable=(!busy||quietRefresh)&&!quitting;
    enabled(Dial,usable&&idle&&s.ready);
    enabled(Answer,usable&&currentCall.status==4);
    enabled(Hang,usable&&!idle);
    enabled(Mute,bridge!=nullptr);
    enabled(AttachAudio,usable&&active&&hostAudio&&!route.attaching);
    enabled(RouteHelp,!quitting&&!testing);
    set(RouteHelp,L"语音桥 · "+route.label());
    set(AttachAudio,route.attaching?L"正在接入…":bridge?L"断开音频":hostAudio?L"接入音频":L"外部接管");
    enabled(Route,!bridge&&!route.attaching);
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
    c.text(currentCall.number.empty()?s.sim:personLabel(currentCall.number),342,119,213,30,14,accent,500,DT_RIGHT);
    c.fill(239,165,262,46,white,9,faint);
    c.text(L"通话中可发送 DTMF",239,544,151,27,12,muted);
    c.text(L"通话音频",618,119,188,32,17,ink,600);
    c.text(ports.usb()?L"USB 双向端点":L"未找到模块声卡",792,119,148,32,13,ports.usb()?accent:muted,500,DT_RIGHT);
    c.text(hostAudio?route.detail():L"外部应用负责音频，电脑端不采集",619,151,322,22,12,route.available()?accent:muted);
    c.text(L"电脑输入",620,234,302,24,13,muted);
    c.text(L"电脑输出",620,316,302,24,13,muted);
    c.text(soundInfo,619,460,324,30,13,accent);
    c.text(soundDetail,619,489,326,26,12,muted);
}
void App::beginSound(){
    if(!hostAudio){soundInfo=L"外部应用接管，电脑端未采集";redraw();return;}
    if(initialized)findDevices();
    auto in=sel(Mic),out=sel(Speaker);
    try{
        ensure(in>=0&&out>=0,L"请选择麦克风和扬声器");
        AudioPorts actual;actual.find();
        ensure(actual.source==ports.source&&actual.sink==ports.sink&&actual.micNames==ports.micNames&&actual.playNames==ports.playNames,L"设备发生变化，请重新检测");
        auto b=make_unique<VoiceBridge>();
        b->gain=route.level;b->mute=micMuted;
        b->begin(actual,actual.mic.at(in),actual.play.at(out),window,wmAudioError,++audioGeneration);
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
    W mode=bridge->path==1?L"原生 8 kHz":L"共享 8 kHz";
    soundDetail=rx.digitalSilence()?L"模块下行接近静音，可断开音频再接入":
        mode+L"  ·  收 "+to_wstring(rx.frames.load())+L" 帧  ·  播 "+to_wstring(rx.completed.load())+L" 帧";
    auto r=rc(615,457,330,60);InvalidateRect(window,&r,FALSE);
}
void App::callState(Call c){
    bool replaced=c.status>=0&&currentCall.status>=0&&!sameParty(currentCall,c);
    bool ring=c.ringing()&&(!currentCall.ringing()||replaced);
    bool connect=c.status==0&&(currentCall.status!=0||replaced);
    if(c.status>=0&&(audioDeadline||wantAudio)&&!sameParty(expectedAudio,c)){
        audioDeadline=0;wantAudio=false;warmUntil=0;
    }
    if(c.status!=0||replaced){
        if(currentCall.status==0||replaced){++callId;warmUntil=0;releaseSound(true);}
        resetAttachment();micMuted=false;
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
    if(connect){++callId;route.retried=false;}
    if(ended)warmUntil=0;
    if(ended&&route.probeDue){route.retries=0;scheduleRoute(1200);}
    if(testOpen&&currentCall.status>=0)leaveTest();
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
    if(id==CallNum||id==Mic||id==Speaker)return;
    if(busy&&quietRefresh&&(id==Answer||id==Hang||id==AttachAudio)){
        queuedCallAction=id;queuedParty=currentCall;
        note=L"正在完成后台读取，随后处理通话操作";redraw();return;
    }
    if(busy&&id!=Mute&&id!=AudioCheck&&id!=Route){note=L"正在访问模块，请稍后重试";redraw();return;}
    Job j;
    switch(id){
        case Dial:{
            W number=get(CallNum);
            dialCommand(number);
            modal=true;
            int answer=MessageBoxW(window,(L"呼叫 "+number+L"？可能产生话费。\n"+(route.automatic&&hostAudio?L"接通后自动重建临时语音桥，可能短暂断网。":L"接通后启用所选音频路径。")).c_str(),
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
        case Hang:++callId;warmUntil=0;resetAttachment();releaseSound(true);micMuted=false;audioDeadline=0;wantAudio=false;j.targetCall=currentCall;j.kind=Task::DropCall;break;
        case Mute:if(bridge){micMuted=!micMuted;bridge->mute=micMuted;}voiceControls();return;
        case Route:
            if(bridge||route.attaching)return;
            hostAudio=sel(Route)!=2;probeAT=sel(Route)==1;
            if(hostAudio&&currentCall.status<0)scheduleRoute(200);
            else{KillTimer(window,6);route.scheduledStart=false;}
            soundInfo=!hostAudio?L"外部应用接管，电脑端未采集":currentCall.status==0?L"点击「接入音频」使用所选设备":L"通话接通后才打开音频设备";
            voiceControls();redraw();return;
        case AudioCheck:
            findDevices();route.retries=0;scheduleRoute(100);voiceControls();redraw();return;
        case AttachAudio:
            if(busy||currentCall.status!=0||!hostAudio||route.attaching)return;
            if(bridge){++callId;releaseSound(true);micMuted=false;soundInfo=L"已断开电脑音频，可更换设备后重新接入";voiceControls();redraw();return;}
            j.callId=callId;j.targetCall=currentCall;j.kind=Task::UseAudio;j.value=probeAT?"AT":"USB";break;
        default:return;
    }
    if(j.kind==Task::DialCall||j.kind==Task::AnswerCall)warmSound();
    start(std::move(j));
}
