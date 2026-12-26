#pragma once
#include "window.hpp"

void App::guideInit(){
    button(Guide,L"使用引导",590,31,132);
    button(GuideDone,L"进入设备概览",783,546,184,42);
    button(GuideUsb,L"检测连接",778,145,161,38);
    button(GuidePhone,L"检测通话",778,282,161,38);
    button(GuideTools,L"手动配置",778,331,161,32);
    button(GuideTest,L"测试麦克风和扬声器",753,438,186,38);
}
void App::guideControls(){
    bool here=tab==Overview&&guide;
    visible(Guide,tab==Overview&&!guide);
    for(int id:{GuideDone,GuideUsb,GuidePhone,GuideTest})visible(id,here);
    if(here){visible(Export,false);visible(Refresh,false);}
    auto state=pc.state();
    bool driver=state==pcsetup::State::NeedsDriver;
    set(Guide,driver?L"配置这台电脑":L"使用引导");
    set(GuideUsb,configuring()?L"配置中…":driver?L"配置这台电脑":L"重新检测");
    bool ok=!quitting&&!testing&&!configuring()&&currentCall.status<0&&!bridge;
    enabled(GuideUsb,ok&&(!busy||quietRefresh)&&!route.running());
    visible(GuideTools,here&&useBridge()&&pc.voice()&&route.missingPackages()&&!route.running());
    enabled(GuideTools,ok&&!route.scheduledStart);
    set(GuidePhone,route.preparing()?(route.download.cancelled()?L"正在取消…":L"取消下载"):
        route.running()||route.scheduledStart||route.enableOnceReady?L"处理中…":!useBridge()?L"打开电话":
        !pc.voice()||!ports.usb()?L"重新检测":route.missingPackages()?(route.setupError()?L"重新启用通话":L"一键启用通话"):
        !selAudio()?L"选择音频设备":route.canEnable()?L"开启自动连接":
        route.available()?L"打开电话":L"重新检测");
    enabled(GuidePhone,route.preparing()?!route.download.cancelled():
        ok&&!route.running()&&!route.scheduledStart&&!route.enableOnceReady&&(!useBridge()||pc.voice()));
    enabled(GuideTest,ok&&!route.preparing()&&!route.enableOnceReady);
    enabled(GuideDone,!configuring());
}
void App::guidePage(Canvas c){
    using S=pcsetup::State;
    auto status=pc.state();
    bool connected=status==S::Ready&&!s.time.empty(),ready=connected&&pc.voice()&&audioReady();
    auto step=[&](int i,int y,int h,const W& title,bool done,const W& tag){
        c.card(215,y,752,h);
        c.fill(240,y+22,33,33,done?accent:RGB(225,244,241),17);
        c.text(to_wstring(i),240,y+21,33,34,15,done?white:accent,650,DT_CENTER);
        c.text(title,291,y+20,175,35,17,ink,650);
        c.fill(474,y+24,112,27,done?RGB(221,246,237):bg,13);
        c.text(tag,474,y+23,112,28,12,done?accent:muted,500,DT_CENTER);
    };
    W headline,detail;
    switch(status){
    case S::Ready:
        headline=connected?L"已连接 QDC507，可以查看信号、SIM 卡和短信。":L"Windows 管理口已就绪，正在等待模块响应。";
        detail=connected?L"更改频段、制式或小区前，请先切换到备用网络。":L"若一直没有响应，请退出占用管理口的其他程序。";
        break;
    case S::NeedsDriver:
        headline=L"需要为管理口安装 Windows 自带的 WinUSB 驱动。";
        detail=L"需管理员确认，USB 可能短暂重连。建议先切到备用网络。";break;
    case S::Multiple:
        headline=L"检测到多台模块，请只保留一台再试。";detail=L"为避免误操作，暂不配置驱动。";break;
    case S::InUse:
        headline=L"管理口已绑定其他驱动或设备异常。";detail=L"请在设备管理器中检查 MI_04。本程序不会覆盖现有驱动。";break;
    case S::Unsupported:
        headline=L"未匹配已验证的 RNDIS 接口布局。";detail=L"请检查一代模块和网卡状态。不会自动修改 USB 模式。";break;
    default:
        headline=L"请用支持数据传输的 USB 线连接一台一代模块。";detail=L"插入后自动识别。如果未识别，请检查接口和数据线。";break;
    }
    step(1,103,126,L"连接模块",connected,connected?L"已连接":status==S::NeedsDriver?L"待配置":L"等待连接");
    c.text(headline,292,158,463,25,14,ink);
    c.text(setupInfo.empty()?detail:setupInfo,292,187,645,24,12,muted);

    step(2,243,143,L"启用通话",ready,ready?L"语音已就绪":route.preparing()?L"正在准备":L"可选");
    W line=route.detail(),tip=L"仅在需要打电话时配置，不影响短信和网络管理。";
    if(status!=S::Ready)line=L"连接模块后可检查 USB 声卡和 ADB 授权。";
    else if(!useBridge()){
        line=hostAudio?L"已选择直接连接模块声卡，不会自动启动语音桥。":L"已选择外部应用接管音频。";
        tip=L"可在「电话 → 高级设置」切回推荐的语音桥方式。";
    }
    else if(!pc.debug6){line=L"未检测到模块的 ADB 接口。";tip=L"自动语音桥需要已启用并授权的接口，本程序不会更改 USB 组合。";}
    else if(!pc.adbDriver){line=L"语音接口缺少驱动。";tip=L"请在 Windows 更新中检查可选驱动，然后重新检测。";}
    else if(!ports.usb())line=L"未识别模块的 USB 声卡，请检查连接。";
    else if(route.preparing()){
        line=route.download.text();
        tip=L"完成后检查模块授权并开启自动连接。启动语音可能短暂断网。";
    }else if(route.running()||route.scheduledStart||route.enableOnceReady){
        line=route.enableOnceReady?L"通话组件已就绪，正在核对模块连接和授权。":route.detail();
    }else if(route.missingPackages()){
        line=route.setupError()?route.detail():L"启用时优先用本机文件，缺件才从 GitHub 下载（约 13 MiB）。";
        tip=L"需模块 ADB 授权。启用后会自动连接语音，可能短暂断网。";
    }else if(!selAudio()){
        line=L"请在设备测试中选择可用的麦克风和扬声器。";
    }else if(route.canEnable()){
        line=L"开启后，应用会为每次通话准备好语音通道。";
        tip=L"连接使用模块临时音频驱动，启动或重建可能短暂断网。";
    }else if(ready){
        line=L"接通后自动使用电脑麦克风和扬声器。";
        tip=L"在「电话」中切换设备。只有接通或主动测试时才会使用麦克风。";
    }
    c.text(line,292,301,472,26,14,ink);
    c.text(tip,292,334,473,25,12,muted);
    step(3,400,124,L"检查声音",false,L"可选");
    c.text(L"播放测试音，或录制 5 秒再回放。",292,454,436,25,14,ink);
    c.text(L"测试不拨号，录音仅保留在内存里，退出测试页即清除。",292,482,633,24,12,muted);
    c.text(L"只用网络或短信？完成第一步就可以进入设备概览。",217,549,550,35,13,muted);
}
void App::adoptLayout(pcsetup::Layout next){
    if(next.matches(pc))return;
    pc=std::move(next);
    if(testOpen)leaveTest();
    route.cancelSetup();
    KillTimer(window,6);route.scheduledStart=false;route.state=-1;route.checked=0;warmUntil=0;
    route.retries=0;route.probeDue=true;
    ++deviceEpoch;SetEvent(kick.h);refreshDevice=pc.state()==pcsetup::State::Ready;
    ++callId;resetAttachment();releaseSound(false);micMuted=false;wantAudio=false;
    queuedCallAction=0;currentCall={};audioDeadline=0;deferredButton=0;inboxQueued=false;
    pausePlan();forgetNotices();lastAudio.clear();pcmStatus.clear();lastSms=L"尚未收到新短信";
    s={};rates={};history.clear();positions.clear();
    sms.clear();display.clear();batch=false;marked.clear();loaded=false;newCount=0;capacity.clear();
    if(initialized){
        command(Clear,0);syncRecord({opt::pendingRestore()});
        editable.clear();items[Cid].clear();select(Cid,-1);set(Apn,L"");
        select(Mode,-1);updateAir(s,true);note=L"设备发生变化，正在重新检测";
        controls();
    }
    resumeProbe();
}
void App::checkComputer(){
    if(!route.live||quitting||configuring())return;
    auto old=pc.state();adoptLayout(pcsetup::inspect());
    auto state=pc.state();
    if(state==pcsetup::State::NeedsDriver&&old!=state&&tab==Overview)guide=true;
    if(state==pcsetup::State::Ready)setupInfo.clear();
    if(initialized){
        guideControls();redraw();
        if(tab==Overview&&state==pcsetup::State::Ready)refreshDevice=true;
        drain();
    }
}
void App::prepared(){
    if(configuring()&&WaitForSingleObject(setupTask.h,0)==WAIT_TIMEOUT)return;
    KillTimer(window,7);
    if(!configuring())return;
    DWORD code=pcsetup::Failed;
    GetExitCodeProcess(setupTask.h,&code);
    CloseHandle(setupTask.h);setupTask.h=nullptr;
    switch(code){
    case pcsetup::Installed:setupInfo=L"已安装，正在检查连接。";break;
    case pcsetup::Restart:setupInfo=L"Windows 建议重新启动电脑，程序不会自动重启。";break;
    case pcsetup::Changed:setupInfo=L"设备状态已改变，请重新检测。";break;
    case pcsetup::NoModel:setupInfo=L"找不到 Windows 自带的 WinUSB 型号，未改动驱动。";break;
    case pcsetup::Existing:setupInfo=L"发现已有接口注册，未覆盖。";break;
    case pcsetup::Access:setupInfo=L"无法访问设备设置，请检查管理员权限。";break;
    default:setupInfo=L"驱动未能完成配置，请检查设备管理器。";break;
    }
    SetEvent(kick.h);SetTimer(window,8,1100,nullptr);scheduleRoute(1800);
    guideControls();redraw();
}
void App::rememberGuide(){
    if(!route.live)return;
    DWORD seen=1;
    if(RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"GuideSeen",REG_DWORD,&seen,sizeof seen)!=ERROR_SUCCESS)
        note=L"未能保存引导偏好，下次启动将重新显示";
}
void App::guideAction(int id){
    if(tab!=Overview||quitting||configuring())return;
    if(id==Guide){
        guide=true;setupInfo.clear();checkComputer();page(Overview);scheduleRoute(150);return;
    }
    if(!guide)return;
    if(id==GuideDone){
        rememberGuide();guide=false;page(Overview);
        return;
    }
    if(id==GuidePhone&&route.preparing()){prepareVoice();return;}
    if(modal||testing||currentCall.status>=0||bridge)return;
    if(id==GuideTest){page(Voice);testCommand(DeviceTests,0);return;}
    if(id==GuideTools&&route.missingPackages()&&!route.running()&&pc.voice()){
        int choice=popup(GuideTools,{L"选择本机 adb.exe…",L"导入本地 APK…",L"打开 Android 官方下载页"});
        if(currentCall.status>=0||testing||route.running()||!pc.voice()||quitting)return;
        if(choice==0)runRoute(RouteOp::Tools);
        if(choice==1)runRoute(RouteOp::Import);
        if(choice==2)ShellExecuteW(window,L"open",L"https://developer.android.com/tools/releases/platform-tools",nullptr,nullptr,SW_SHOWNORMAL);
        drain();
        return;
    }
    if(route.running())return;
    if(id==GuidePhone){
        if(!useBridge()){page(Voice);return;}
        if(!pc.voice()||route.scheduledStart||route.enableOnceReady)return;
        if(!ports.usb()){findDevices();scheduleRoute(100);guideControls();redraw();}
        else if(route.missingPackages())prepareVoice();
        else if(!selAudio()){page(Voice);testCommand(DeviceTests,0);}
        else if(route.canEnable())setVoiceAuto(true);
        else if(route.available())page(Voice);
        else{route.retries=0;route.inspectOnce=true;scheduleRoute(100);}
        return;
    }
    if(id!=GuideUsb||!route.live)return;
    setupInfo.clear();
    if(pc.state()!=pcsetup::State::NeedsDriver){checkComputer();scheduleRoute(150);return;}
    const auto requested=pc;
    modal=true;
    int answer=MessageBoxW(window,L"只给这台电脑上缺少驱动的管理口 MI_04 安装 Windows 自带的 WinUSB。不会改网卡、固件或模块设置。USB 可能短暂重连，请先准备备用网络。继续吗？",
                            L"配置这台电脑",MB_OKCANCEL|MB_ICONINFORMATION);
    modal=false;
    if(answer==IDOK&&!testing&&!quitting&&currentCall.status<0&&!route.running()&&!configuring()){
        if(!requested.matches(pcsetup::inspect())||requested.ticket().empty()){
            setupInfo=L"设备状态已改变，已取消配置。请重新检测。";checkComputer();return;
        }
        W path=exePath(),params=L"--prepare-device "+requested.ticket();
        SHELLEXECUTEINFOW run{sizeof run};
        run.hwnd=window;run.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
        run.lpVerb=L"runas";run.lpFile=path.c_str();run.lpParameters=params.c_str();run.nShow=SW_HIDE;
        if(ShellExecuteExW(&run)&&run.hProcess){
            setupTask.h=run.hProcess;
            if(SetTimer(window,7,500,nullptr))setupInfo=L"正在配置管理口，请保持模块连接。";
            else{
                CloseHandle(setupTask.h);setupTask.h=nullptr;
                setupInfo=L"已提交配置，请等待 Windows 完成后点击重新检测。";
            }
        }else setupInfo=GetLastError()==ERROR_CANCELLED?L"已取消配置，驱动保持不变。":L"无法启动配置程序，请检查管理员权限。";
    }
    guideControls();redraw();drain();
}
