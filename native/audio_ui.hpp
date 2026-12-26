#pragma once
#include "window.hpp"

void App::testButtons(){
    button(DeviceTests,L"设备测试",590,31,132);
    button(TestIn,L"输入设备",239,164,318);
    button(TestOut,L"输出设备",620,164,320);
    button(MeterStart,L"检测电平",239,292,149);
    button(ClipStart,L"录制 5 秒",402,292,155);
    button(TestBeep,L"播放测试音",620,292,150);
    button(AudioSettings,L"系统声音设置",785,292,155);
    button(ClearClip,L"清除录音",705,531,109,37);
    button(PlayClip,L"回放录音",824,531,116,37);
    button(TestStop,L"停止",600,531,95,37);
    button(RescanAudio,L"重新检测",806,379,134,33);
}
void App::rememberDevice(int id){
    int index=sel(id);
    const auto& ids=id==Mic?ports.micIds:ports.playIds;
    if(index<0||index>=int(ids.size()))return;
    W& token=id==Mic?selectedMic:selectedSpeaker;
    token=ids[index];
    if(route.live&&!token.empty())
        RegSetKeyValueW(HKEY_CURRENT_USER,prefs,id==Mic?L"MicEndpoint":L"SpeakerEndpoint",
            REG_SZ,token.c_str(),DWORD((token.size()+1)*sizeof(wchar_t)));
}
void App::applyDevices(AudioPorts next){
    ports=std::move(next);
    items[Mic]=ports.micNames;items[Speaker]=ports.playNames;
    auto choose=[&](int id,W& token,const vector<W>& ids){
        if(token.empty()&&!ids.empty())token=ids.front();
        auto it=find(ids.begin(),ids.end(),token);
        select(id,it==ids.end()?-1:int(it-ids.begin()));
    };
    choose(Mic,selectedMic,ports.micIds);choose(Speaker,selectedSpeaker,ports.playIds);
}
void App::findDevices(){
    AudioPorts found;found.find();applyDevices(std::move(found));
    items[TestIn]=ports.micNames;items[TestOut]=ports.playNames;
    if(ports.source>=0)items[TestIn].push_back(L"模块输入 · AC Interface");
    if(ports.sink>=0)items[TestOut].push_back(L"模块输出 · AC Interface");
    select(TestIn,sel(Mic));select(TestOut,sel(Speaker));
}
void App::testControls(){
    bool page=tab==Voice&&testOpen,active=sound.active();
    bool idle=currentCall.status<0&&!bridge&&!testing&&!active;
    visible(DeviceTests,tab==Voice);visible(FromDial,tab==Voice&&!testOpen);
    set(DeviceTests,testOpen?L"返回拨号":L"设备测试");
    enabled(DeviceTests,testOpen||idle);
    for(int id=TestIn;id<=RescanAudio;++id)visible(id,page);
    enabled(TestStop,active);
    enabled(RescanAudio,idle);enabled(AudioSettings,!active);
    enabled(ClearClip,idle&&!sound.clip.empty());
    for(int id:{TestIn,MeterStart,ClipStart})enabled(id,idle&&sel(TestIn)>=0);
    for(int id:{TestOut,TestBeep,PlayClip})enabled(id,idle&&sel(TestOut)>=0&&(id!=PlayClip||!sound.clip.empty()));
}
void App::leaveTest(){
    KillTimer(window,4);sound.reset();testOpen=false;
    resumeProbe();
    if(initialized){
        for(auto [i,h]:ctl)if(i>=CallNum&&i<Optimize)visible(i,tab==Voice);
        voiceControls();redraw();
    }
}
void App::testCommand(int id,int code){
    if(tab!=Voice)return;
    if(id==DeviceTests){
        if(testOpen){leaveTest();return;}
        if(currentCall.status>=0||bridge||testing)return;
        testOpen=true;voiceAdvanced=false;findDevices();
        for(auto [i,h]:ctl)if(i>=CallNum&&i<Optimize)visible(i,false);
        sound.status=L"选择输入和输出设备，开始测试";
    }else if(testOpen){
        try{
            if(id==TestStop){sound.end();sound.status=L"已停止";}
            else if(id==ClearClip){sound.reset();sound.status=L"录音已清除";}
            else if(id==RescanAudio){findDevices();sound.status=L"已重新枚举设备";}
            else if(id==AudioSettings)ShellExecuteW(window,L"open",L"ms-settings:sound",nullptr,nullptr,SW_SHOW);
            else if((id==TestIn||id==TestOut)&&code==CBN_SELCHANGE){
                if(id==TestIn){sound.peak=0;if(sel(id)<int(ports.mic.size())){select(Mic,sel(id));rememberDevice(Mic);}}
                if(id==TestOut&&sel(id)<int(ports.play.size())){select(Speaker,sel(id));rememberDevice(Speaker);}
                sound.status=L"已切换设备";
            }else if(!sound.active()){
                ensure(currentCall.status<0&&!bridge&&!testing,L"通话或网络轮测中无法测试");
                AudioPorts actual;actual.find();
                ensure(actual.same(ports),
                    L"音频设备已变化，请点击重新检测");
                if(id==MeterStart||id==ClipStart){
                    int n=sel(TestIn);
                    ensure(n>=0,L"请选择麦克风");
                    int device=n<int(actual.mic.size())?actual.mic[n]:actual.source;
                    ensure(device>=0,L"找不到输入设备");
                    sound.capture(window,device,id==ClipStart);
                }else if(id==TestBeep||id==PlayClip){
                    int n=sel(TestOut);
                    ensure(n>=0,L"请选择扬声器");
                    int device=n<int(actual.play.size())?actual.play[n]:actual.sink;
                    ensure(device>=0,L"找不到输出设备");
                    sound.play(window,device,id==TestBeep);
                }
            }
            if(sound.active())ensure(SetTimer(window,4,50,nullptr)!=0,L"无法启动测试计时器");
        }catch(const W& e){sound.end();sound.status=e;}
        catch(...){sound.end();sound.status=L"音频测试未能启动";}
    }
    if(!sound.active()){KillTimer(window,4);resumeProbe();}
    voiceControls();redraw();
}
void App::testEvent(UINT msg,WPARAM w,LPARAM l){
    if(!testOpen||!sound.active())return;
    try{
        if(msg==MM_WIM_DATA)sound.inputReady((HWAVEIN)w,(WAVEHDR*)l);
        if(msg==MM_WOM_DONE)sound.outputDone((HWAVEOUT)w,(WAVEHDR*)l);
        if(msg==WM_TIMER)sound.tick();
    }catch(const W& e){sound.end();sound.status=e;}
    catch(...){sound.end();sound.status=L"音频设备异常";}
    if(!sound.active()){KillTimer(window,4);resumeProbe();testControls();redraw();}
    else if(msg==WM_TIMER){
        auto meter=rc(236,207,708,77),clip=rc(235,374,709,148),status=rc(236,525,353,50);
        for(auto* r:{&meter,&clip,&status})InvalidateRect(window,r,FALSE);
    }
}
void App::testPage(Canvas c){
    using namespace opt;
    bool record=sound.phase==SoundTest::Recording,replay=sound.phase==SoundTest::Replay;
    c.card(215,103,365,248);c.card(595,103,372,248);c.card(215,365,752,230);
    c.text(L"麦克风",239,117,142,33,17,ink,600);
    c.text(L"输入",465,118,92,30,13,muted,500,DT_RIGHT);
    c.text(L"扬声器",620,117,148,33,17,ink,600);
    c.text(L"输出",821,118,119,30,13,muted,500,DT_RIGHT);
    c.text(L"输入电平",239,209,114,29,13,muted);
    c.text(to_wstring(SoundTest::percent(sound.level))+L"%     峰值  "+SoundTest::db(sound.peak),334,209,223,29,13,accent,550,DT_RIGHT);
    double scale=sound.level?clamp((60+20*log10(sound.level/32768.0))/60.,0.,1.):0;
    for(int i=0;i<32;i++)c.fill(239+i*10,244,8,18,i>=int(32*scale)?faint:i>=30?RGB(199,70,55):i>=26?RGB(219,151,49):accent,3);
    bool usbOut=sel(TestOut)>=int(ports.play.size());
    c.text(usbOut?L"模块输出是 USB 音频通道":L"确认能听见一秒测试音",620,214,322,29,14,ink,550);
    c.text(usbOut?L"模块没有已确认的外放扬声器。":L"请先调低系统音量，尤其是佩戴耳机时。",620,245,322,26,12,muted);
    c.text(L"试录与回放",239,379,142,33,17,ink,600);
    c.text(L"8 kHz  ·  单声道  ·  与通话相同",376,381,317,28,13,muted);
    c.fill(239,425,701,86,RGB(241,247,248),10);
    double length=sound.clip.size()/8000.;
    double elapsed=replay?min(length,(GetTickCount64()-sound.started)/1000.):length;
    if(sound.clip.empty()&&!record){
        c.text(L"录音仅保留在内存中，退出测试或隐藏窗口即清除",254,447,670,40,14,muted,400,DT_CENTER);
    }else{
        for(int i=0;i<int(sound.envelope.size());i++){
            int amp=int(31*sqrt(sound.envelope[i]/32768.));
            c.fill(248+i*680/125,467-amp,3,2+2*amp,i*0.04<elapsed?accent:RGB(181,207,216),2);
        }
    }
    c.text(sound.status,239,522,348,26,14,ink,550);
    W details=sound.clip.empty()?L"检测电平只显示音量，不会保留录音":fmt(elapsed)+L" 秒    ·    录音峰值 "+SoundTest::db(sound.clipPeak);
    if(sound.input()&&sel(TestIn)>=int(ports.mic.size()))details=L"模块输入无语音路由时可能静音";
    c.text(details,239,551,348,24,12,muted);
}
