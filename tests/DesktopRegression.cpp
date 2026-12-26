// Drive actual Win32 controls on an isolated window with synthetic state. No USB worker.
#include "../native/device.hpp"
#include "../native/usb_audio.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include <iostream>
#include <functional>
#include <set>
#include <cstdio>
namespace qa {
int errors=0,checks=0,menus=0,dialogs=0,shellCalls=0,referenceClicks=0,trayCalls=0;
int choose=0,answer=IDCANCEL;
vector<W> menu;
int checked=-1;
W dir;
bool runNativeMenu=false;
int nativeMenus=0,exportChoice=0;
W exportPath,notification;
void ok(bool pass,const char* msg){
    ++checks;
    if(!pass){++errors;printf("FAIL %s\n",msg);fflush(stdout);}
}
W folder(){return dir;}
HRESULT testFolder(HWND,int id,HANDLE,DWORD,LPWSTR path){
    if(id!=CSIDL_STARTUP||dir.size()+1>MAX_PATH)return E_FAIL;
    wcscpy_s(path,MAX_PATH,dir.c_str());return S_OK;
}
BOOL testExport(LPOPENFILENAMEW of){
    if(!exportChoice)return FALSE;
    of->nFilterIndex=exportChoice;exportChoice=0;
    exportPath=dir+(of->nFilterIndex==1?L"\\test.json":L"\\test.txt");
    return wcscpy_s(of->lpstrFile,of->nMaxFile,exportPath.c_str())==0;
}
LSTATUS noRegistry(HKEY,LPCWSTR,LPCWSTR,DWORD,LPDWORD,PVOID,LPDWORD){return ERROR_FILE_NOT_FOUND;}
LSTATUS noPriority(HKEY,LPCSTR,LPCSTR,DWORD,LPDWORD,PVOID,LPDWORD){return ERROR_FILE_NOT_FOUND;}
LSTATUS noPersist(HKEY,LPCWSTR,LPCWSTR,DWORD,LPCVOID,DWORD){return ERROR_SUCCESS;}
BOOL noNotifications(DWORD,PNOTIFYICONDATAW data){++trayCalls;notification=data->szInfo;return TRUE;}
function<void()> duringDialog;
int noDialog(HWND,LPCWSTR,LPCWSTR,UINT){
    ++dialogs;auto r=answer;answer=IDCANCEL;
    auto cb=std::move(duringDialog);duringDialog=nullptr;
    if(cb)cb();
    return r;
}
HINSTANCE noShell(HWND,LPCWSTR,LPCWSTR target,LPCWSTR,LPCWSTR,INT){
    wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);
    W local(path);local.resize(local.find_last_of(L"\\")+1);
    if(target&&W(target)==local+L"ThirdPartyNotices.txt")++referenceClicks;
    else ++shellCalls;
    return (HINSTANCE)42;
}
int menuResult(HMENU h){
    ++menus;menu.clear();checked=-1;
    for(int i=0;i<GetMenuItemCount(h);++i){
        wchar_t b[512]{};
        GetMenuStringW(h,i,b,512,MF_BYPOSITION);
        menu.emplace_back(b);
        if(GetMenuState(h,i,MF_BYPOSITION)&MF_CHECKED)checked=i;
    }
    int v=choose;choose=0;return v;
}
// Optional integration check: let Windows create an actual menu, observe the
// menu loop on this thread and dismiss it without sending desktop keystrokes.
void CALLBACK dismiss(HWND,UINT,UINT_PTR timer,DWORD){
    KillTimer(nullptr,timer);
    GUITHREADINFO info{sizeof info};
    if(GetGUIThreadInfo(GetCurrentThreadId(),&info)&&(info.flags&GUI_INMENUMODE))++nativeMenus;
    EndMenu();
}
BOOL testMenu(HMENU h,UINT flags,int x,int y,HWND owner,LPTPMPARAMS params){
    int simulated=menuResult(h);
    if(!runNativeMenu)return simulated;
    if(auto timer=SetTimer(nullptr,0,60,dismiss)){
        TrackPopupMenuEx(h,flags,x,y,owner,params);KillTimer(nullptr,timer);
    }
    return 0;
}
BOOL testTray(HMENU h,UINT flags,int x,int y,int reserved,HWND owner,const RECT* r){
    int simulated=menuResult(h);
    if(!runNativeMenu)return simulated;
    if(auto timer=SetTimer(nullptr,0,60,dismiss)){
        TrackPopupMenu(h,flags,x,y,reserved,owner,r);KillTimer(nullptr,timer);
    }
    return 0;
}
}
#define home qa::folder
#define SHGetFolderPathW qa::testFolder
#define GetSaveFileNameW qa::testExport
#define RegGetValueW qa::noRegistry
#define RegGetValueA qa::noPriority
#define RegSetKeyValueW qa::noPersist
#define Shell_NotifyIconW qa::noNotifications
#define ShellExecuteW qa::noShell
#define MessageBoxW qa::noDialog
#define TrackPopupMenuEx qa::testMenu
#define TrackPopupMenu qa::testTray
#define SetForegroundWindow(x) ((void)0)
// This fixture supplies its own endpoints. Letting every mock window discover
// the user's audio devices also starts unrelated COM and audio service workers
// asynchronously in the middle of the GUI resource measurements.
#define waveInGetNumDevs() 0u
#define waveOutGetNumDevs() 0u
#define wWinMain MainUnderTest
#include "../native/main.cpp"
#undef wWinMain
#undef waveOutGetNumDevs
#undef waveInGetNumDevs
#undef home
#undef SHGetFolderPathW
#undef GetSaveFileNameW
#undef RegGetValueW
#undef RegGetValueA
#undef RegSetKeyValueW
#undef Shell_NotifyIconW
#undef MessageBoxW
#undef ShellExecuteW
#undef TrackPopupMenuEx
#undef TrackPopupMenu
#undef SetForegroundWindow
namespace qa {
LRESULT CALLBACK procedure(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_CREATE||msg==WM_DESTROY)return 0;
    return wndProc(h,msg,w,l);
}
State fixture(){
    State v;
    v.model=L"QDC507";v.fw=L"Fixture";v.mode=3;v.sim=L"已就绪";v.ready=true;v.format=L"PDU";
    v.mask=v.original="42000001E20B0E18DF";v.lock={0,0,0,0};v.signal={L"-93",L"-9",L"-64",L"18"};
    v.band=L"LTE BAND 3";v.tech=L"FDD LTE";v.carrier=L"示例运营商";v.channel=L"1300";
    v.cells={{1300,43,L"-93",L"-9",true},{1350,57,L"-96",L"-10"}};
    v.list={{"1","IPV4V6","demo",true},{"3","IP","test"}};
    v.time=L"09:30:05";v.storage=L"ME   3 / 24";v.phone=L"+12025550123";
    v.attached=L"已附着";v.reg=L"本地注册";v.link.route=L"IPv4 + IPv6   示例网卡";
    return v;
}
Message sms(string index,W sender,W body){
    Message m{sender,L"2025-01-10 09:30",body};
    m.parts.push_back({"ME",index,"FF"+index});return m;
}
struct Window {
    App a;
    HWND h=nullptr;
    Window(){
        h=CreateWindowW(L"DJI4G.Review",L"QA",WS_POPUP|WS_CLIPCHILDREN,-6400,-6400,px(width),px(height),
            nullptr,nullptr,GetModuleHandleW(nullptr),&a);
        ensure(h!=nullptr,L"window");
        a.kick.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        a.init();a.recovery=false;a.ranking=false;
        auto r=make_unique<Job>();r->gotState=true;r->state=fixture();a.finish(std::move(r));
        a.sms={sms("01",L"12345",L"甲"),sms("02",L"12346",L"乙"),sms("03",L"12347",L"丙")};
        a.loaded=true;a.updateSms();
        a.book.save(-1,L"示例联系人",L"12345");
        a.book.remember(L"已接",L"12346");
        a.priorities={{0,1300,43},{0,1350,57},{3},{5}};a.updateQueue(0,false);
        a.items[Mic]={L"USB & Microphone",L"Headset"};a.items[Speaker]={L"扬声器",L"耳机"};
        a.ports.mic={0,1};a.ports.play={1,2};a.select(Mic,0);a.select(Speaker,0);
        a.controls();
    }
    ~Window(){DestroyWindow(h);}
    HWND ctl(int id){return a.ctl.at(id);}
    bool visible(int id){return (GetWindowLongPtrW(ctl(id),GWL_STYLE)&WS_VISIBLE)!=0;}
    bool enabled(int id){return IsWindowEnabled(ctl(id));}
    void send(int id,int code=BN_CLICKED){SendMessageW(h,WM_COMMAND,MAKEWPARAM(id,code),LPARAM(ctl(id)));}
    void click(int id){
        if(!visible(id)||!enabled(id)){printf("unexpected inactive control %d tab=%d\n",id,a.tab);ok(false,"control accessible");return;}
        SendMessageW(ctl(id),BM_CLICK,0,0);
    }
    void finishInbox(){
        if(!a.pending)return;
        ok(a.pending->kind==Task::AllSms||a.pending->kind==Task::ReadOnlySms,"only mailbox request queued");
        a.pending->messages=a.sms;a.pending->capacity=L"ME   3 / 24";a.finish(std::move(a.pending));
    }
    void page(int id){click(id);ok(a.tab==id,"page navigation");if(id==Sms)finishInbox();}
    void selectRow(int id,int index){SendMessageW(ctl(id),LB_SETCURSEL,index,0);send(id,LBN_SELCHANGE);}
    void verifyLayout(){
        RECT client{};GetClientRect(h,&client);
        vector<pair<int,RECT>> visibleItems;
        for(auto [id,ctrl]:a.ctl)if(visible(id)){
            RECT box{};GetWindowRect(ctrl,&box);MapWindowPoints(nullptr,h,(POINT*)&box,2);
            ok(box.left>=0&&box.top>=0&&box.right<=client.right&&box.bottom<=client.bottom,"control out of bounds");
            for(auto& [other,rect]:visibleItems){
                RECT hit{};
                if(IntersectRect(&hit,&box,&rect)){
                    printf("Overlap tab %d: controls %d vs %d, %ld x %ld\n",a.tab,id,other,hit.right-hit.left,hit.bottom-hit.top);
                    ok(false,"overlapping controls");
                }
            }
            visibleItems.push_back({id,box});
        }
        for(int id:{Overview,Sms,Network,Air,Diagnostics,Voice,Optimize,People,Options})
            ok(visible(id),"missing persistent button");
        ok(visible(Refresh)==!a.guide&&visible(Export)==!a.guide,"overview actions follow guide");
    }
    void dropdown(int id,int target){
        int before=a.sel(id),n=menus;auto opts=a.items[id];
        choose=0;click(id);
        ok(menus==n+1&&menu.size()==opts.size()&&checked==before,"menu current selection");
        ok(a.sel(id)==before,"menu cancel changes value");
        choose=target+1;click(id);
        ok(a.sel(id)==target&&a.get(id)==opts.at(target),"dropdown command selection");
    }
    void connectionChanges(){
        AudioPorts p;p.mic={0,1};p.play={0,1};
        p.micNames={L"同名输入",L"同名输入"};p.playNames={L"同名输出",L"同名输出"};
        p.micIds={L"mic1",L"mic2"};p.playIds={L"play1",L"play2"};
        a.selectedMic=L"mic2";a.selectedSpeaker=L"play2";a.applyDevices(p);
        ok(a.sel(Mic)==1&&a.sel(Speaker)==1,"stable endpoint selection among identical names");
        auto removed=p;
        removed.micIds.pop_back();removed.playIds.pop_back();
        removed.mic.pop_back();removed.play.pop_back();removed.micNames.pop_back();removed.playNames.pop_back();
        a.applyDevices(removed);a.applyDevices(removed);
        ok(a.sel(Mic)<0&&a.sel(Speaker)<0&&!a.audioReady(),"do not switch to another mic or loudspeaker");
        swap(p.micIds[0],p.micIds[1]);swap(p.playIds[0],p.playIds[1]);
        a.applyDevices(p);
        ok(a.sel(Mic)==0&&a.sel(Speaker)==0,"restored device with a new index");
        page(Voice);a.callState({0,L"12345",true});a.bridge=make_unique<VoiceBridge>();
        a.micMuted=true;a.voiceControls();click(AttachAudio);
        ok(!a.bridge&&a.micMuted,"disconnect must retain mute");
        a.bridge=make_unique<VoiceBridge>();a.retrySound(5);
        ok(!a.bridge&&a.micMuted,"stream failure must retain mute");
        a.callState({});ok(!a.micMuted,"new calls start with a clean mute state");
        page(Overview);
        a.start({},true);
        a.route.state=0;a.route.scheduledStart=true;a.warmUntil=12345;
        auto other=a.pc;other.roots=1;other.path=L"next";other.arrival=100;
        auto before=a.deviceEpoch.load();a.adoptLayout(other);
        ok(a.deviceEpoch.load()!=before&&!a.route.scheduledStart&&!a.warmUntil,"arrival invalidates delayed startup");
        ok(!a.s.ready&&a.sms.empty()&&a.display.empty()&&!a.loaded,"disconnect purges cached modem data");
        a.pending->state=fixture();a.pending->gotState=true;a.finish(std::move(a.pending));
        ok(!a.s.ready,"ignore late read from previous device");
        SendMessageW(h,wmIncoming,before,a.arrivals.keep(make_unique<Message>(sms("02",L"12345",L"test"))));
        SendMessageW(h,wmCall,before,a.callsIn.keep(make_unique<Call>(Call{4,L"12345",true})));
        ok(a.sms.empty()&&a.currentCall.status<0,"ignore old notifications");
    }
    void navigation(){
        using DS=pcsetup::State;
        pcsetup::Layout usb;
        ok(usb.state()==DS::Missing,"no USB device");
        usb.roots=1;usb.management=1;usb.composite=usb.network=usb.vendor=usb.unbound=true;usb.path=L"mock";
        ok(usb.state()==DS::Unsupported,"do not assume a modem from VID/PID");
        usb.audio6=true;ok(usb.state()==DS::InUse,"unknown arrival cannot authorize setup");
        usb.arrival=1;ok(usb.state()==DS::NeedsDriver,"audio only variant supported");
        auto swapped=usb;++swapped.arrival;
        ok(!swapped.matches(usb)&&swapped.ticket()!=usb.ticket(),"same-port device replacement invalidates approval");
        usb.audio6=false;usb.debug6=true;usb.audio7=true;
        ok(usb.state()==DS::NeedsDriver,"known ADB layout");
        usb.network=false;ok(usb.state()==DS::Unsupported,"never touch a non-RNDIS layout");
        usb.network=true;usb.vendor=false;ok(usb.state()==DS::Unsupported,"never replace other functions");
        usb.vendor=true;usb.roots=2;ok(usb.state()==DS::Multiple,"refuse multiple devices");
        usb.roots=1;usb.unbound=false;ok(usb.state()==DS::InUse,"no existing driver overwrite");
        usb.winusb=usb.adbDriver=true;ok(usb.state()==DS::Ready,"already installed");
        a.pc=usb;a.ports.source=a.ports.sink=1;
        page(Overview);click(Guide);verifyLayout();
        ok(a.guide&&visible(GuideDone)&&visible(GuideTest)&&visible(GuideTools),"inline guide");
        ok(!a.route.automatic&&!a.route.mayProbe()&&a.route.dormant()&&!a.route.running(),"first run stays offline");
        ok(a.get(GuidePhone)==L"一键启用通话","explicit audio opt-in");
        a.route.live=true;
        a.scheduleRoute(10);a.routeTimer();
        ok(!a.route.running()&&!a.route.automatic&&!a.route.probeDue,"default timer neither probes nor downloads");
        a.route.live=false;
        a.finishVoiceSetup(0,usb);
        ok(!a.route.automatic,"a ready cache is not an opt-in");
        for(int status:{11,12,13,14,16,19,20,24,25,26,27}){
            a.route.enableOnceReady=true;
            a.finishVoiceSetup(status,usb);
            ok(!a.route.automatic&&!a.route.enableOnceReady,"failed or external route cannot enable automatic voice");
        }
        a.route.enableOnceReady=true;
        auto different=usb;++different.arrival;
        a.finishVoiceSetup(10,different);KillTimer(h,8);
        ok(!a.route.automatic&&!a.route.enableOnceReady&&a.route.state==11,"arrival change prevents pending setup");
        a.route.enableOnceReady=true;
        a.callState({4,L"",true});
        a.finishVoiceSetup(10,usb);
        ok(!a.route.enableOnceReady&&!a.route.automatic,"incoming call cancels pending opt-in");
        a.callState({});
        for(int status:{10,0}){
            a.route.enableOnceReady=true;
            a.finishVoiceSetup(status,usb);
            ok(a.route.automatic&&!a.route.enableOnceReady&&!a.route.running(),"same authorized module enables automatic voice once");
            a.setVoiceAuto(false);
        }
        a.route.state=-1;a.controls();
        click(GuideTools);ok(menu.size()==3&&!a.route.running()&&!a.route.automatic,"manual fallback can be dismissed");
        click(GuidePhone);ok(!a.route.live&&!a.route.running()&&!a.route.automatic,"isolated UI cannot activate voice");
        W id;
        ok(a.route.download.create(id)&&id.size()==32,"private progress mapping");
        if(a.route.download.data){
            auto& r=a.route;
            r.active=RouteOp::Prepare;r.enableOnceReady=true;
            r.download.data[0]=145;a.controls();verifyLayout();
            ok(r.detail().find(L"45%")!=W::npos&&!visible(GuideTools)&&a.get(GuidePhone)==L"取消下载","download progress");
            r.download.data[0]=382;ok(r.detail().find(L"82%")!=W::npos,"voice progress");
            page(Voice);verifyLayout();
            ok(visible(VoiceGuide)&&!enabled(Dial)&&!visible(AudioCheck),"no dial during setup");
            click(VoiceGuide);
            ok(r.download.cancelled()&&!r.enableOnceReady&&!r.automatic&&!enabled(VoiceGuide),"cancel never enables automatic startup");
            ok(r.finish()==27&&!r.download.data&&!r.running(),"cancel wins race with completion");
            r.state=27;a.controls();verifyLayout();
            ok(visible(VoiceGuide)&&a.get(VoiceGuide)==L"重新启用通话","cancel has a retry button");
            page(Overview);click(Guide);
        }
        for(int status:{12,19,23,24,25,26,27}){
            a.route.state=status;a.guideControls();verifyLayout();
            ok(visible(GuideTools)&&enabled(GuidePhone)&&!a.route.mayProbe(),"fallback stays local until user clicks");
        }
        a.route.state=19;a.guideControls();verifyLayout();ok(visible(GuideTools),"missing tools help");
        click(GuideDone);ok(!a.guide&&visible(Guide)&&!visible(GuidePhone),"guide dismissal");
        click(Guide);click(GuideTest);ok(a.tab==Voice&&a.testOpen&&!a.guide,"guided audio check");
        click(DeviceTests);a.route.state=10;a.route.automatic=true;
        // The guided device test refreshes endpoint choices. Restore the
        // synthetic pair even on a CI host with no local audio hardware.
        a.items[Mic]={L"USB & Microphone",L"Headset"};a.items[Speaker]={L"扬声器",L"耳机"};
        a.ports.mic={0,1};a.ports.play={1,2};a.select(Mic,0);a.select(Speaker,0);a.controls();
        for(int id:{Overview,Network,Air,Diagnostics,People,Options,Voice,Sms,Optimize}){
            page(id);verifyLayout();
        }
        page(Options);auto beforeLinks=referenceClicks;click(Credits);verifyLayout();
        ok(visible(SourceLinks)&&!visible(ExitApp)&&!visible(Launch)&&referenceClicks==beforeLinks,"attribution is offline");
        click(SourceLinks);ok(referenceClicks==beforeLinks+1,"reference list uses the local installed notice only on click");
        click(Credits);verifyLayout();ok(!visible(SourceLinks)&&visible(ExitApp),"close attribution");
        page(Air);click(Priority);verifyLayout();
        ok(!visible(PickCell)&&!visible(FirstBand+3)&&visible(Queue),"priority subpage");
        selectRow(Queue,1);click(RaiseAim);ok(a.priorities.front().f==1350,"move up");
        click(LowerAim);ok(a.priorities.front().f==1300,"move down");click(DropAim);
        ok(a.priorities.size()==3,"remove target");click(Priority);
        click(SelectNone);click(FirstBand+3);click(FirstBand+5);click(AddBands);
        ok(a.priorities.size()==3,"deduplicate bands");dropdown(PickCell,1);
        ok(a.get(Freq)==L"1350"&&a.get(Pci)==L"57","cell picker populates both fields");
        click(AddCell);click(AddFreq);ok(a.priorities.size()==5,"add cell and frequency");
        click(Priority);click(RunPlan);ok(!a.pending&&!a.testing,"cancel priority confirmation");click(Priority);
        page(Network);dropdown(Mode,0);click(SetMode);ok(!a.pending,"cancel mode confirmation");
        dropdown(Cid,1);ok(a.get(Apn)==L"test","profile APN");
        a.set(Apn,L"foo.net");click(SetApn);ok(!a.pending,"cancel APN confirmation");
        page(Voice);ok(!visible(RingEnabled)&&visible(Mic)&&!visible(Mute)&&!visible(VoiceReset),"simple phone view");
        click(RouteHelp);verifyLayout();ok(visible(RingEnabled)&&!visible(Mic)&&visible(VoiceReset),"advanced panel");
        click(RingEnabled);ok(!a.ringEnabled&&a.get(RingEnabled)==L"已关闭","disable ring");
        click(RingEnabled);ok(a.ringEnabled&&!a.ringer.active(),"enable ringtone without idle playback");
        dropdown(VoiceGain,2);ok(a.route.level==4,"adjust receive gain");
        dropdown(VoiceGain,0);click(VoiceAuto);ok(!a.route.automatic&&!a.route.scheduledStart,"disable automatic route");
        click(VoiceAuto);ok(a.route.automatic&&!a.route.live&&!a.route.running(),"isolated preview never launches a helper");
        click(RouteHelp);dropdown(Mic,1);dropdown(Speaker,1);verifyLayout();
        click(DeviceTests);verifyLayout();ok(a.testOpen&&!visible(Hang)&&visible(TestStop),"audio subpage");
        ok(!visible(RingEnabled)&&visible(TestUsb)&&!visible(TestReturn),"USB test is explicit");
        a.ports.source=3;a.ports.sink=4;
        a.usbTest=make_unique<UsbTrial>();a.usbPage=true;++a.usbGeneration;a.testControls();
        ok(!enabled(TestUsb)&&!enabled(ClipStart)&&enabled(TestStop),"probe and local recording are mutually exclusive");
        a.usbTest->done=1;SendMessageW(h,wmUsbTrial,a.usbGeneration-1,0);
        ok(a.usbResults.empty(),"stale USB completion ignored");
        SendMessageW(h,wmUsbTrial,a.usbGeneration,0);ok(a.usbResults.size()==1&&a.usbTest,"partial USB results");
        a.usbTest->done=3;SendMessageW(h,wmUsbTrial,a.usbGeneration,0);
        ok(!a.usbTest&&a.usbResults.size()==3&&visible(TestReturn)&&!visible(PlayClip),"completed USB table");
        verifyLayout();click(TestReturn);ok(!a.usbPage&&visible(PlayClip),"return to 5-second recorder");
        a.usbTest=make_unique<UsbTrial>();a.usbPage=true;a.testControls();
        auto token=a.usbGeneration;click(TestStop);SendMessageW(h,wmUsbTrial,token,0);
        ok(!a.usbTest&&!a.soundBusy()&&a.usbGeneration!=token,"stopped USB check cannot reappear");
        click(TestReturn);
        a.items[TestIn]={L"麦克风 A",L"麦克风 B"};a.items[TestOut]={L"输出 A",L"输出 B"};
        a.items[Mic]=a.items[TestIn];a.items[Speaker]=a.items[TestOut];
        a.ports.mic={0,1};a.ports.play={1,2};a.select(TestIn,0);a.select(TestOut,0);a.testControls();
        dropdown(TestIn,1);dropdown(TestOut,1);ok(a.sel(Mic)==1&&a.sel(Speaker)==1,"audio choices propagate");
        page(Optimize);ok(!a.testOpen&&!visible(FromDial)&&!visible(TestOut),"leave audio test");
        click(Leader);verifyLayout();dropdown(Scope,2);dropdown(Repeats,1);
        click(Begin);ok(!a.testing&&!a.pending,"speed confirm cancelled");
        click(LiveGraph);verifyLayout();
        page(People);click(Recents);verifyLayout();click(Directory);verifyLayout();
        page(Sms);click(Compose);verifyLayout();click(Compose);
        click(Batch);verifyLayout();click(MarkAll);ok(a.marked.size()==3,"select all");click(Batch);
        click(RemoveSms);ok(menu.size()==2&&a.sms.size()==3,"SMS deletion menu cancelled");
        choose=2;click(RemoveSms);ok(!a.pending&&a.sms.size()==3,"permanent deletion confirmation cancelled");
        choose=1;click(RemoveSms);ok(!a.pending&&a.sms.size()==2,"display-only removal");
        dropdown(MessageStore,1);ok(a.pending&&a.pending->store=="SM","correct SIM request");finishInbox();
        dropdown(MessageStore,0);ok(a.pending&&a.pending->store=="ME","correct module request");finishInbox();
        a.trayMenu();ok(menu.size()==4&&menu[0]==L"打开 DJI 4G"&&menu.back()==L"退出","tray popup");
        ok(!shellCalls,"no shell launched");
    }
    void recoveryCases(){
        using opt::Purpose;
        ensure(opt::journal()==dir+L"\\SpeedTest.pending",L"isolated recovery files");
        auto live=fixture();live.lock={2,1300,43,0};
        opt::Config original{3,live.mask,{0,0,0,0}},current{3,live.mask,live.lock};
        auto read=[&](unsigned id){
            auto j=make_unique<Job>();j->state=live;j->gotState=true;
            j->record=opt::inspect(id);a.finish(std::move(j));
        };
        opt::saveConfig(original,77);
        read(77);page(Air);click(Priority);verifyLayout();
        ok(a.recovery&&a.retainedAim==0&&a.activeAim<0&&a.get(RunPlan)==L"继续监测","recognize retained legacy lock without re-arming");
        ok(enabled(RunPlan)&&enabled(UndoPlan)&&!enabled(ApplyBands)&&!enabled(SetMode),"resume and restore available without conflicting writes");
        click(RunPlan);ok(!a.pending&&a.activeAim<0,"cancel resume confirmation");
        answer=IDOK;click(RunPlan);
        ok(a.pending&&a.pending->kind==Task::ResumePlan&&a.pending->survey.expected.matches(current)&&!a.pending->survey.changes,"resume sends only read job");
        if(!a.pending)return;
        a.pending->state=live;a.pending->gotState=true;a.pending->record=opt::inspect(77);
        a.pending->committed=current;a.finish(std::move(a.pending));
        ok(a.activeAim==0&&a.get(RunPlan)==L"暂停监测","resume selected lock");
        click(RunPlan);ok(!a.pending&&a.activeAim<0&&a.retainedAim==0,"pause retains lock");
        click(UndoPlan);ok(!a.pending&&opt::pendingRestore(),"cancel restore retains journal");
        page(Optimize);click(Leader);verifyLayout();
        ok(enabled(Begin)&&visible(Begin)&&!enabled(Scope)&&enabled(Repeats)&&a.sel(Scope)==0,"current connection test is available under retained lock");
        answer=IDOK;click(Begin);
        ok(a.pending&&a.pending->kind==Task::Speed&&!a.pending->survey.changes&&enabled(CancelTest),"current speed request stays read-only");
        if(!a.pending)return;
        click(CancelTest);ok(a.cancelTest,"can cancel current-only speed while record exists");
        a.pending->state=live;a.pending->gotState=true;a.pending->record=opt::inspect(77);
        a.pending->note=L"已取消";a.finish(std::move(a.pending));
        ok(a.retainedAim==0&&a.testStatus.find(L"已取消")!=W::npos,"read-only survey does not hide results");
        click(RestoreTest);ok(a.tab==Air&&a.orderOpen,"open recovery panel without writes");
        read(89);ok(a.retainedAim<0&&!a.recordVerified&&!enabled(UndoPlan)&&!enabled(RunPlan),"wrong module blocked");
        live.lock.status=1;read(77);ok(a.retainedAim<0&&!enabled(RunPlan),"pending lock ineligible");
        live.lock.status=0;live.mask="4";read(77);ok(a.retainedAim<0,"wrong pool blocked");
        live.lock={0,0,0,0};read(77);ok(a.retainedAim==2,"retained single-band mask");
        live.mask=live.original;read(77);ok(a.recordRestored&&a.get(UndoPlan)==L"清除恢复记录","detect already restored state");
        click(UndoPlan);ok(a.pending&&a.pending->kind==Task::ClearRecord,"clear submits only local cleanup");
        a.pending.reset();a.busy=false;
        bool refused=false;
        try{opt::clearRestored(77,current);}catch(const W&){refused=true;}
        ok(refused&&opt::pendingRestore(),"clear checks live config again");
        opt::clearRestored(77,original);ok(!opt::pendingRestore(),"matched original cleanup");
        for(auto purpose:{Purpose::Survey,Purpose::Priority}){
            opt::saveConfig(original,77,purpose);
            live.lock=current.lock;read(77);
            ok((a.retainedAim==0)==(purpose==Purpose::Priority),"distinguish interrupted survey from priority");
            opt::clearRestored(77,original);
        }
        read(77);ok(!a.recovery&&a.retainedAim<0,"clear stale state");
    }
    void keyboardAndTimers(){
        ShowWindow(h,SW_SHOWNOACTIVATE);
        auto key=[&](int id,int vk,bool alt=false,bool repeat=false){
            MSG m{ctl(id),UINT(alt?WM_SYSKEYDOWN:WM_KEYDOWN),WPARAM(vk),(alt?1L<<29:0)|(repeat?1L<<30:0)};
            return a.shortcut(m);
        };
        page(Network);
        int count=menus;
        ok(key(Mode,VK_F4)&&key(Cid,VK_DOWN,true)&&menus==count+2,"F4 and Alt+Down open picker");
        ok(!key(Mode,VK_F4,true)&&!key(Apn,VK_F4),"leave Alt+F4 and text keys to Windows");
        ok(key(Cid,VK_RETURN)&&menus==count+3,"Enter opens focused button");
        ok(key(Cid,VK_RETURN,false,true)&&menus==count+3,"held key does not reopen menu");
        page(Voice);click(DeviceTests);ok(key(DeviceTests,VK_ESCAPE)&&!a.testOpen,"Escape leaves device tests");
        page(Air);click(Priority);ok(key(Priority,VK_ESCAPE)&&!a.orderOpen,"Escape leaves priority");
        page(Sms);click(Batch);ok(key(MarkAll,VK_ESCAPE)&&!a.batch,"Escape leaves multiselect");
        click(Compose);a.set(Body,L"草稿");ok(key(Body,VK_ESCAPE)&&!a.composing&&a.get(Body)==L"草稿","Escape preserves draft");
        a.autoBody=false;page(Overview);click(Sms);
        ok(a.pending&&a.pending->kind==Task::ReadOnlySms&&!a.pending->all,"notification-only tab loads only read records");
        finishInbox();
        page(Optimize);click(Leader);ok(key(Leader,VK_ESCAPE)&&!a.ranking,"Escape leaves ranking");
        auto tick=[&](int id){SendMessageW(h,WM_TIMER,id,0);};
        tick(1);ok(a.pending&&a.pending->kind==Task::Sample,"live sample started");
        a.activeAim=0;a.committed={3,a.s.mask,a.s.lock};a.activePool=a.s.original;
        tick(2);tick(2);tick(5);tick(5);
        ok(a.readDue&&a.observeDue,"full refresh and monitoring survive sample");
        if(!a.pending)return;
        a.finish(std::move(a.pending));
        ok(a.pending&&a.pending->kind==Task::ObservePlan&&!a.observeDue,"watchdog gets next slot");
        if(!a.pending)return;
        a.pending->observation={3,1300,43,-91,-8};a.pending->attached=true;a.finish(std::move(a.pending));
        ok(a.pending&&a.pending->kind==Task::Read&&!a.readDue,"full refresh gets its turn");
        if(!a.pending)return;
        a.pausePlan();a.pending->state=fixture();a.pending->gotState=true;a.finish(std::move(a.pending));
        ok(!a.pending&&!a.busy,"coalesced duplicates");
        page(Voice);a.bookOK=false;a.callState({4,L"12345",true});
        tick(2);click(Answer);ok(a.queuedCallAction==Answer&&a.pending&&a.pending->kind==Task::Read,"queue answer during quiet read");
        if(!a.pending)return;
        a.finish(std::move(a.pending));
        ok(a.pending&&a.pending->kind==Task::AnswerCall,"answer runs after read");
        if(!a.pending)return;
        a.pending->error=L"模拟来电结束";a.finish(std::move(a.pending));a.callState({});
        a.callState({4,L"12345",true});tick(2);click(Answer);
        a.callState({4,L"12346",true});a.finish(std::move(a.pending));
        ok(!a.pending&&!a.queuedCallAction,"never answer the replacement caller");
        a.callState({});page(Overview);
        ok(key(Overview,VK_F5)&&a.pending&&a.pending->kind==Task::Read,"F5 reads parameters");
        if(!a.pending)return;
        a.finish(std::move(a.pending));
        page(Optimize);click(Leader);int asks=dialogs;
        a.start(Job{},true);click(Begin);
        ok(a.deferredButton==Begin&&dialogs==asks,"speed dialog waits for quiet update");
        a.pending->gotState=true;a.finish(std::move(a.pending));
        ok(!a.deferredButton&&!a.pending&&dialogs==asks+1,"deferred dialog appears exactly once, cancel starts nothing");
        a.start(Job{},true);click(Begin);page(Overview);
        a.pending->gotState=true;a.finish(std::move(a.pending));
        ok(!a.deferredButton&&!a.pending&&dialogs==asks+1,"page switch drops deferred dialog");
        ShowWindow(h,SW_HIDE);tick(1);tick(2);ok(!a.pending,"hidden window performs no live reads");
        a.modal=true;a.trayMenu();ok(menus==count+3,"no nested tray menu");a.modal=false;
    }
    void editCases(){
        page(Network);
        ok(!enabled(SetMode)&&!enabled(SetApn),"no-op radio saves disabled");
        dropdown(Cid,1);a.set(Apn,L"draft.demo");
        ok(enabled(SetApn),"edited APN can be saved");
        choose=2;click(Cid);ok(a.get(Apn)==L"draft.demo","same profile choice preserves edit");
        a.set(Apn,L"draft.demo");
        auto r=make_unique<Job>();r->gotState=true;r->state=fixture();reverse(r->state.list.begin(),r->state.list.end());
        a.quietRefresh=true;a.finish(std::move(r));
        ok(a.sel(Cid)==0&&a.editable.front().cid=="3"&&a.get(Apn)==L"draft.demo","APN draft follows CID after refresh");
        page(Air);
        ok(!enabled(ApplyBands)&&!enabled(ResetBands)&&!enabled(Unlock),"unchanged bands and already-unlocked state");
        a.set(Pci,L"504");ok(!enabled(AddCell)&&!enabled(LockCell)&&enabled(LockFreq),"invalid PCI keeps frequency action");
        a.set(Freq,L"262144");ok(!enabled(AddFreq)&&!enabled(LockFreq),"invalid EARFCN disabled");
        dropdown(PickCell,1);ok(enabled(AddCell)&&enabled(LockCell)&&enabled(AddFreq),"picker enables valid controls");
        click(SelectNone);ok(!enabled(AddBands)&&!enabled(ApplyBands)&&enabled(SelectAll),"empty bands cannot be applied");
        click(FirstBand+3);ok(enabled(AddBands)&&enabled(ApplyBands),"single selection available");
        click(ApplyBands);ok(!a.pending,"cancel band write");
        click(LockCell);ok(!a.pending,"cancel cell write");
        page(Diagnostics);int was=a.sel(Mode);click(RestoreMode);
        ok(!a.pending&&a.sel(Mode)==was,"cancel restore keeps original mode selection");
        page(Optimize);a.history.clear();a.positions.clear();a.controls();
        ok(!enabled(Mark),"empty history not eligible for placement");
        auto now=GetTickCount64();
        for(int i=9;i>=0;--i)a.record({3,1300,43,-99,-10,L"09:35:00",now-i*1000});
        ok(enabled(Mark),"ten samples enable mark");click(Mark);
        ok(!enabled(Mark)&&a.positions.size()==1&&a.placementCount()==0,"cannot reuse same antenna readings");
        ok(opt::freshSamples(a.history,0,now+2600)==0,"stale history not eligible");
        for(int i=0;i<67;++i)a.record({3,1300,43,-99,-10,L"09:36:00",now+1+i});
        ok(a.history.size()==60,"bounded live chart");
        click(ClearMarks);ok(a.positions.empty(),"clear positions");
        page(People);click(NewPerson);
        a.set(PersonName,L"测试");a.set(PersonPhone,L"12347");click(SavePerson);
        ok(a.book.people.size()==2&&a.personIndex>=0,"create encrypted contact");
        a.set(PersonName,L"改名");click(SavePerson);
        ok(a.book.name(L"12347")==L"改名","edit new contact");
        click(DeletePerson);ok(a.book.people.size()==2,"cancel contact delete");
        answer=IDYES;click(DeletePerson);ok(a.book.people.size()==1,"delete synthetic contact");
        click(Recents);answer=IDYES;click(ForgetCalls);
        ok(a.book.recent.empty()&&!visible(Persons)&&!enabled(ForgetCalls),"clear synthetic history");
        page(Sms);click(Batch);click(MarkAll);
        choose=1;click(MessageStore);
        ok(!a.pending&&a.marked.size()==3,"reselecting same store preserves checked rows");
        if(a.pending)return;
        auto changed=a.sms.front();changed.parts[0].pdu="EEEE";changed.body=L"新短信";
        a.incoming(make_unique<Message>(changed));
        ok(a.marked.size()==2&&a.sms.size()==3&&!a.checked(0),"reused slot receives no prior delete mark");
        choose=2;answer=IDYES;click(RemoveSms);
        ok(a.pending&&a.pending->kind==Task::DeleteSms&&a.pending->erase.size()==2&&
           !containsSlot(a.pending->erase,changed),"permanent delete job contains only selected slots");
        if(!a.pending)return;
        a.pending->messages={changed};a.finish(std::move(a.pending));
        ok(a.display.size()==1&&a.marked.empty(),"deletion readback reconciles marks");
        if(a.batch)click(Batch);
        a.autoBody=false;a.incoming(make_unique<Message>(sms("11",L"12345",L"测试")));
        ok(a.display.size()==1,"late body ignored after notification-only preference");
        a.autoBody=true;
        int opened=menus;
        a.start(Job{},true);click(RemoveSms);
        ok(menus==opened+1,"quiet update must not swallow delete menu");
        a.pending->gotState=true;a.finish(std::move(a.pending));
        page(Voice);a.callState({0,L"12345",true});a.bridge=make_unique<VoiceBridge>();a.audioGeneration=42;
        SendMessageW(h,wmAudioError,41,1);ok(bool(a.bridge),"late stream failure ignored");
        SendMessageW(h,wmAudioError,42,2);ok(!a.bridge&&a.soundInfo.find(L"下行")!=W::npos,"one-direction audio failure explained");
        // Only a synthetic wait is active. There is no child process, worker,
        // real call, audio device or external helper in this test.
        a.route.live=true;a.route.automatic=true;a.route.active=RouteOp::Renew;a.route.state=0;
        a.bridge=make_unique<VoiceBridge>();a.bridge->path=1;a.micMuted=true;a.bridge->mute=true;
        auto& rx=a.bridge->down;rx.frames=300;rx.maximum=1;rx.completed=292;
        a.voiceMeter();
        ok(a.soundDetail.find(L"接近静音")!=W::npos,"dither warning");
        SendMessageW(h,wmAudioError,42,3);
        ok(a.route.retried&&a.route.attaching&&!a.bridge&&a.micMuted,"one quiet recovery preserves mute");
        a.route.active=RouteOp::None;
        a.routeDone(RouteOp::Renew,0);
        ok(a.pending&&a.pending->kind==Task::UseAudio&&a.pending->afterRoute&&a.acceptAudioJob(*a.pending),"revalidate call before mic after route");
        a.callState({0,L"54321",true});
        ok(a.pending&&!a.acceptAudioJob(*a.pending)&&!a.route.attaching,"another call cannot inherit a route completion");
        a.busy=false;a.pending.reset();a.route.live=false;
        a.bridge=make_unique<VoiceBridge>();a.bridge->path=1;
        a.bridge->down.frames=350;a.bridge->down.maximum=1;a.route.retried=true;
        SendMessageW(h,wmAudioError,42,3);
        ok(bool(a.bridge)&&!a.route.attaching,"no repeated reconnects in a quiet call");
        a.bridge->down.maximum=14000;a.bridge->down.signal=41;a.bridge->down.completed=340;
        a.callState({});
        ok(!a.bridge&&a.soundDetail.find(L"340")!=W::npos&&a.lastAudio.find(L"54321")==W::npos,"retain signal metrics without peer or recording");
        a.callState({});
        ok(a.soundDetail.find(L"340")!=W::npos,"idle events keep last audio diagnosis");
        a.currentCall={};
    }
    void watchCases(){
        page(Air);click(Priority);
        auto watch=[&](bool attached,opt::Signal sample){
            a.observePlan();
            if(!a.pending||a.pending->kind!=Task::ObservePlan){ok(false,"monitor job expected");return;}
            a.pending->attached=attached;a.pending->observation=sample;
            a.finish(std::move(a.pending));
        };
        a.activeAim=0;a.activePool=a.s.original;a.recovery=a.recordVerified=true;
        a.committed={3,a.s.mask,{2,1300,43,0}};a.controls();
        for(int i=0;i<4;++i)watch(true,{});
        ok(a.lossCount==0&&!a.pending,"missing signal fields alone do not trigger failover");
        watch(false,{});watch(false,{});ok(!a.pending&&a.lossCount==2,"debounce two misses");
        watch(true,{3,1300,43,-95,-12});ok(a.lossCount==0&&!a.pending,"stable cell resets strikes");
        watch(false,{});watch(false,{});watch(false,{});
        ok(a.pending&&a.pending->kind==Task::Speed&&a.pending->survey.priority&&a.pending->survey.cursor==1&&
           a.pending->survey.targets.front().f==1350,"third real loss schedules next priority");
        click(UndoPlan);ok(a.cancelTest,"cancel scheduled fallback");
        a.pending.reset();a.pausePlan();
    }
    void menuFlows(){
        ensure(startupLink()==dir+L"\\DJI4G Desktop.lnk",L"temporary startup folder");
        page(Options);
        ok(!a.autoStart&&!startup(),"initial startup flag isolated");
        click(Launch);ok(a.autoStart&&startup(),"temporary login shortcut created");
        a.trayMenu();ok(checked==1,"tray reflects enabled startup");
        choose=2;a.trayMenu();ok(!a.autoStart&&!startup(),"tray removes temporary login shortcut");
        click(Auto);ok(!a.autoRead,"pause status refresh");click(Auto);ok(a.autoRead,"resume status refresh");
        click(OpenFolder);ok(shellCalls==1,"backup folder opens via shell");
        page(Diagnostics);
        click(Watch);ok(!a.listening,"pause listener");click(Watch);ok(a.listening,"resume listener");
        click(TestToast);ok(notification.find(L"测试")!=W::npos,"test notification");
        Message m=sms("21",L"12345",L"示例内容");
        a.notify(false,&m);ok(notification==m.body,"preview body included");
        click(AutoBody);a.notify(false,&m);ok(notification.find(m.body)==W::npos,"preview body excluded");click(AutoBody);
        click(Reconnect);ok(a.pending&&a.pending->kind==Task::Reconnect,"management reconnect action");
        if(!a.pending)return;
        a.pending->state=fixture();a.pending->gotState=true;a.finish(std::move(a.pending));
        click(Export);ok(exportPath.empty(),"save dialog cancelled");
        for(int filter:{1,2}){
            exportChoice=filter;click(Export);
            auto h=_wfopen(exportPath.c_str(),L"rb");
            ok(h!=nullptr,"snapshot saved");
            if(!h)continue;
            string content(32768,0);auto size=fread(content.data(),1,content.size(),h);content.resize(size);
            fclose(h);DeleteFileW(exportPath.c_str());
            ok(!content.empty()&&content.find("Fixture")!=string::npos&&content.find("12025550123")==string::npos,"snapshot omits subscriber number");
            ok((filter==1)==(content.find("\"Contexts\"")!=string::npos),"correct snapshot format");
        }
        auto csv=resultCsv({{{3},{3,1300,43,-98,-10,L"12:00:01"},{{8,3,44},{6,1,22}}}},
            {{{3,1300,43,-96,-10,L"12:01:01"},-97,-10}},{{3,1300,43,-98,-10,L"12:02:01"}});
        ok(csv.find(L"7.000,2.000,33.0,2")!=W::npos,"CSV contains medians and both completed runs");
        int rows=0;
        for(size_t start=0,end=0;(end=csv.find(L"\r\n",start))!=W::npos;start=end+2){
            auto row=csv.substr(start,end-start);++rows;
            ok(count(row.begin(),row.end(),L',')==12,"CSV column count");
        }
        ok(rows==6,"CSV includes all payload types");
        page(Voice);a.set(CallNum,L"12345");click(Dial);ok(!a.pending,"cancel outgoing call");
        answer=IDOK;click(Dial);ok(a.pending&&a.pending->kind==Task::DialCall&&a.pending->value=="12345","confirmed dial job isolated");
        if(!a.pending)return;
        a.pending->error=L"模拟结束";a.finish(std::move(a.pending));
        page(Sms);click(Compose);a.set(Phone,L"12345");a.set(Body,L"测试");
        click(Send);ok(!a.pending&&a.get(Body)==L"测试","cancel send keeps draft");
        answer=IDOK;click(Send);ok(a.pending&&a.pending->kind==Task::Submit&&!a.pending->value.empty(),"mock submit with PDU");
        if(!a.pending)return;
        a.pending->error=L"模拟发送失败";a.finish(std::move(a.pending));ok(a.get(Body)==L"测试","send failure retains draft");
        answer=IDOK;click(Send);
        if(!a.pending){ok(false,"retry submits one job");return;}
        a.finish(std::move(a.pending));ok(a.get(Body).empty(),"confirmed send clears draft");
    }
    void popupSmoke(){
        ShowWindow(h,SW_SHOWNOACTIVATE);
        runNativeMenu=true;page(Network);click(Mode);page(Sms);click(RemoveSms);page(Voice);click(RouteHelp);click(VoiceGain);a.trayMenu();
        runNativeMenu=false;ShowWindow(h,SW_HIDE);
        printf("Native Windows popup loops: %d/4\n",nativeMenus);
        ok(nativeMenus==4&&!a.modal&&!a.pending,"native popup dismissal");
    }
    void stress(){
        ShowWindow(h,SW_SHOWNOACTIVATE);
        auto cycle=[&]{
            for(int id:{Overview,Sms,Network,Air,Diagnostics,Voice,Optimize,People,Options}){
                a.page(id);
                if(id==Sms)finishInbox();
                if(id==Overview){click(Guide);click(GuideDone);}
                if(id==Voice){click(RouteHelp);click(RouteHelp);}
                if(id==Air){click(Priority);click(Priority);}
                if(id==Optimize){click(Leader);click(LiveGraph);}
                if(id==Network)click(Mode);
                RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
                // Keep the window responsive during long paint runs. The real
                // application services its queue between user interactions too.
                MSG msg{};
                for(int n=0;n<32&&PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);++n){
                    if(msg.message==WM_QUIT){ok(false,"unexpected UI thread shutdown");return;}
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
            }
        };
        for(int i=0;i<4;++i)cycle();
        auto proc=GetCurrentProcess();DWORD start=0,end=0;
        auto gdi=GetGuiResources(proc,GR_GDIOBJECTS),user=GetGuiResources(proc,GR_USEROBJECTS);
        GetProcessHandleCount(proc,&start);
        for(int i=0;i<40;++i)cycle();
        GetProcessHandleCount(proc,&end);
        auto gdi2=GetGuiResources(proc,GR_GDIOBJECTS),user2=GetGuiResources(proc,GR_USEROBJECTS);
        printf("360 page changes after warm-up: GDI %lu -> %lu, USER %lu -> %lu, handles %lu -> %lu\n",gdi,gdi2,user,user2,start,end);
        ok(gdi2<=gdi+1&&user2<=user+1&&end<=start+4,"unbounded GUI resources");
        ShowWindow(h,SW_HIDE);
    }
    void panelGeometry(){
        a.bookOK=false;
        a.callState({4,L"12345",true});
        auto panel=a.callPanel;
        RECT box{};GetClientRect(panel,&box);
        ok(box.bottom==px(48)&&box.right<=px(220),"compact single-row incoming pill");
        auto region=CreateRectRgn(0,0,0,0);
        ok(GetWindowRgn(panel,region)>0&&!PtInRegion(region,0,0)&&PtInRegion(region,px(1),box.bottom/2),
           "pill shape");
        for(int id:{Answer,Hang}){
            auto b=GetDlgItem(panel,id);
            RECT r{};GetClientRect(b,&r);
            ok(r.right==r.bottom&&r.right==px(34)&&GetWindowRgn(b,region)>0&&
               !PtInRegion(region,0,0)&&PtInRegion(region,r.right/2,r.bottom/2),"round phone button with center hit");
        }
        DeleteObject(region);
        ok(callui::palette(a).primary!=callui::palette(a).base,"legible theme");
        a.callState({0,L"12345",true});
        auto dc=GetDC(panel);
        auto fits=[&](const W& t){
            auto old=SelectObject(dc,font(13,600));SIZE size{};
            GetTextExtentPoint32W(dc,t.c_str(),int(t.size()),&size);SelectObject(dc,old);
            auto r=callui::clockRect(a);
            return r.right-r.left>=size.cx;
        };
        ok(fits(L"01:23"),"minute display not clipped");
        a.connectedAt=GetTickCount64()-3723000;
        SendMessageW(panel,WM_TIMER,1,0);
        ok(a.longClock&&fits(L"01:02:03"),"hour display gets wider only when needed");
        ReleaseDC(panel,dc);
        a.callState({});
    }
    static void coldTray(){
        App a;
        HWND h=CreateWindowW(L"DJI4G.Review",L"QA",WS_POPUP,-6400,-6400,px(width),px(height),
            nullptr,nullptr,GetModuleHandleW(nullptr),&a);
        ensure(h!=nullptr,L"tray");
        a.bookOK=false;a.kick.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        auto ring=[&](){a.callState({4,L"12345",true,1});};
        ring();
        ok(a.callPanel&&!a.initialized&&!IsWindowVisible(h),"incoming on cold tray keeps main controls unallocated");
        SendDlgItemMessageW(a.callPanel,Hang,BM_CLICK,0,0);
        ok(!a.initialized&&a.pending&&a.pending->kind==Task::DropCall,"reject from tray without constructing controls");
        if(a.pending)a.finish(std::move(a.pending));
        ring();
        ok(a.ringAcknowledged&&!IsWindowEnabled(GetDlgItem(a.callPanel,Answer)),"delayed CLCC cannot trigger a second ring");
        a.callState({});
        ok(!a.callPanel&&!a.ringAcknowledged&&!a.initialized,"tray cleanup");
        ring();SendDlgItemMessageW(a.callPanel,Answer,BM_CLICK,0,0);
        ok(a.initialized&&!IsWindowVisible(h)&&a.pending&&a.pending->kind==Task::AnswerCall&&!a.loaded,
           "tray answer initializes audio controls only on request without opening the inbox");
        if(a.pending){a.pending->error=L"模拟模块繁忙";a.finish(std::move(a.pending));}
        ok(!a.ringAcknowledged&&IsWindowEnabled(GetDlgItem(a.callPanel,Answer)),"retry after failed answer");
        a.callState({});DestroyWindow(h);
    }
    void panelCases(){
        a.bookOK=false;
        auto call=[&](Call c){SendMessageW(h,wmCall,a.deviceEpoch.load(),a.callsIn.keep(make_unique<Call>(std::move(c))));};
        auto ticket=a.callsIn.keep(make_unique<Call>());
        ok(a.callsIn.take(ticket)&&!a.callsIn.take(ticket),"one delivery per background result");
        for(auto code:{wmIncoming,wmDone,wmBench,wmCall})SendMessageW(h,code,a.deviceEpoch.load(),-1);
        ok(!a.pending&&!a.callPanel&&a.callsIn.items.empty(),"missing results ignored");
        auto push=[&](int id){SendDlgItemMessageW(a.callPanel,id,BM_CLICK,0,0);};
        auto shown=[&](int id){return (GetWindowLongPtrW(GetDlgItem(a.callPanel,id),GWL_STYLE)&WS_VISIBLE)!=0;};
        ok(!a.callPanel&&!a.connectedAt&&!a.ringer.active(),"no idle overlay, clock or sound");
        int beforeAlerts=trayCalls;
        a.listening=false;call({4,L"12345",true});
        ok(!a.callPanel&&!a.ringer.active()&&trayCalls==beforeAlerts,"foreground poll respects paused incoming alerts");
        call({0,L"12345",true});
        ok(a.callPanel&&shown(Hang),"established call retains hangup during pause");
        call({});a.listening=true;
        auto first=calls({"+CLCC: 1,1,0,0,0,\"12345\""});
        auto second=calls({"+CLCC: 2,1,4,0,0"});
        ok(first.slot==1&&second.slot==2&&!sameParty(first,second),"CLCC identity separates anonymous replacement");
        call(first);call({4,L"",true,1});
        ok(a.panelName.empty()&&a.panelNumber==L"未知号码"&&!a.connectedAt,"new private caller cannot inherit live name or timer");
        a.start({},true);push(Answer);call(second);
        if(a.pending)a.finish(std::move(a.pending));
        ok(!a.queuedCallAction&&!a.pending,"slot change drops queued answer even with no caller ID");
        call({});
        call({4,L"",true});
        auto panel=a.callPanel;auto flags=GetWindowLongPtrW(panel,GWL_EXSTYLE);
        ok(panel&&(flags&WS_EX_NOACTIVATE)&&(flags&WS_EX_TOOLWINDOW)&&shown(Answer)&&shown(Hang)&&
           !a.connectedAt&&a.panelNumber==L"未知号码","no focus steal and both incoming actions");
        call({4,L"12345",true});
        ok(a.callPanel==panel&&a.panelName==L"示例联系人"&&a.panelNumber==L"12345","late caller ID updates same panel");
        wchar_t title[256]{};GetWindowTextW(panel,title,256);
        ok(W(title).find(L"12345")==W::npos&&W(title).find(a.panelName)==W::npos,"no peer in window title");
        push(Answer);push(Answer);
        ok(a.callActing&&a.pending&&a.pending->kind==Task::AnswerCall&&!a.queuedCallAction&&
           !IsWindowEnabled(GetDlgItem(panel,Hang)),"one answer even on repeated clicks");
        if(!a.pending)return;
        call({0,L"",true});
        ULONGLONG start=a.connectedAt;
        ok(start&&a.callPanel==panel&&a.panelNumber==L"12345"&&!shown(Answer)&&shown(Hang),"connected, no duplicate control");
        call({0,L"12345",true});
        ok(a.connectedAt==start&&callui::elapsed(10,60123)==L"01:00"&&
           callui::elapsed(10,3723000+10)==L"01:02:03","duration starts at connection and survives repeated events");
        a.finish(std::move(a.pending));
        ok(a.pending&&a.pending->kind==Task::UseAudio&&!a.callActing,"only connected answer asks to attach audio");
        if(!a.pending)return;
        a.finish(std::move(a.pending));
        ok(!a.bridge&&a.soundInfo.find(L"语音桥未就绪")!=W::npos,"no microphone before bridge readiness");
        push(Hang);
        ok(a.pending&&a.pending->kind==Task::DropCall&&!a.bridge,"hangup from panel");
        call({});
        if(a.pending)a.finish(std::move(a.pending));
        ok(!a.callPanel&&!IsWindow(panel)&&!a.connectedAt&&a.panelName.empty()&&a.panelNumber.empty(),"hangup removes panel");
        call({2,L"12346",false});call({3,L"12346",false});
        ok(a.callPanel&&!shown(Answer)&&shown(Hang)&&!a.connectedAt,"outgoing before answer has no timer");
        call({});call({4,L"12345",true});
        a.modal=true;push(Answer);
        ok(a.queuedCallAction==Answer&&!a.pending,"modal defers answer");
        call({4,L"12346",true});a.modal=false;a.drain();
        ok(!a.queuedCallAction&&!a.pending&&a.panelName.empty(),"a replacement call cannot inherit an answer");
        a.modal=true;push(Hang);a.modal=false;SendMessageW(a.callPanel,WM_TIMER,2,0);
        ok(a.pending&&a.pending->kind==Task::DropCall,"pending reject resumes when modal closes in tray");
        call({});if(a.pending)a.finish(std::move(a.pending));
        call({4,L"12345",true});a.start({},true);push(Answer);call({});
        if(a.pending)a.finish(std::move(a.pending));
        ok(!a.callPanel&&!a.pending&&!a.queuedCallAction&&!a.audioDeadline,"withdrawn call stays closed after a queued click");
        auto cycle=[&](){call({4,L"12345",true});call({0,L"12345",true});call({});};
        for(int i=0;i<4;++i)cycle();
        auto proc=GetCurrentProcess();DWORD before=0,after=0;
        auto gdi=GetGuiResources(proc,GR_GDIOBJECTS),user=GetGuiResources(proc,GR_USEROBJECTS);
        GetProcessHandleCount(proc,&before);
        for(int i=0;i<100;++i)cycle();
        GetProcessHandleCount(proc,&after);
        auto gdi2=GetGuiResources(proc,GR_GDIOBJECTS),user2=GetGuiResources(proc,GR_USEROBJECTS);
        printf("100 calls: GDI %lu -> %lu, USER %lu -> %lu, handles %lu -> %lu\n",gdi,gdi2,user,user2,before,after);
        ok(!a.callPanel&&!a.connectedAt&&!a.ringer.active()&&gdi2<=gdi+1&&user2<=user+1&&after<=before+4,"call panel cleanup");
    }
    void interruptProbe(){
        page(Voice);click(DeviceTests);
        a.usbTest=make_unique<UsbTrial>();a.usbPage=true;
        auto generation=++a.usbGeneration;
        a.bookOK=false;a.callState({4,L"12345",true});
        ok(!a.testOpen&&!a.usbTest&&!a.usbPage&&visible(Answer)&&enabled(Answer),"incoming call cancels USB test");
        SendMessageW(h,wmUsbTrial,generation,0);
        ok(a.usbResults.empty()&&!a.pending&&!a.bridge,"stale completion cannot attach audio or answer");
        a.callState({});
    }
    void longSms(){
        page(Sms);a.sms.clear();a.updateSms();
        int before=trayCalls;
        auto part=[&](int seq){
            auto v=sms(to_string(seq),L"12345",W(1,L"甲乙丙"[seq-1]));
            v.total=3;v.ref=8;v.seq=seq;
            SendMessageW(h,wmIncoming,a.deviceEpoch.load(),a.arrivals.keep(make_unique<Message>(v)));
        };
        part(3);part(1);part(1);
        ok(trayCalls==before&&!a.newCount&&a.display.size()==1&&a.display[0].partial()&&
           a.display[0].received==2&&a.get(Detail).find(L"缺第 2 段")!=W::npos,"one row, no notification until complete");
        click(Batch);click(MarkAll);ok(a.marked.size()==1,"partial can be selected");
        part(2);part(3);part(2);
        ok(a.marked.empty()&&!a.checked(0),"new fragment is never silently added to a delete selection");
        ok(a.display.size()==1&&a.selectedMessage==0&&a.get(Detail)==L"甲乙丙"&&
           SendMessageW(ctl(Messages),LB_GETCOUNT,0,0)==1,"assembled selection and detail follow last segment");
        ok(trayCalls==before+1&&notification==L"甲乙丙"&&a.newCount==1,"one complete SMS preview and badge");
        click(Batch);click(Reply);
        ok(a.composing&&a.get(Phone)==L"12345"&&a.get(Body).empty()&&!a.pending,"one reply composer");
        a.set(Body,L"知道了");part(1);
        ok(a.get(Body)==L"知道了"&&a.composing&&trayCalls==before+1,"late duplicate leaves reply draft unchanged");
        answer=IDOK;auto count=dialogs;click(Send);auto submitted=a.pending.get();send(Send);
        ok(a.pending&&a.pending.get()==submitted&&a.pending->kind==Task::Submit&&
           a.pending->value==submit(L"12345",L"知道了")&&dialogs==count+1,"nested send cannot submit twice");
        if(!a.pending)return;
        a.finish(std::move(a.pending));click(Compose);click(Batch);click(MarkAll);
        ok(a.marked.size()==1&&a.marked[0].size()==3,"one row retains all three PDU slots");
        choose=2;answer=IDYES;click(RemoveSms);
        ok(a.pending&&a.pending->kind==Task::DeleteSms&&a.pending->erase.size()==3,"delete exactly the joined slots");
        if(!a.pending)return;
        a.finish(std::move(a.pending));
        part(2);a.flushSms(GetTickCount64()+12000);
        duringDialog=[&]{part(1);};choose=2;answer=IDYES;click(RemoveSms);
        ok(!a.pending&&a.display.size()==1&&a.display[0].received==2&&a.note.find(L"所选短信已变化")!=W::npos,
           "a fragment arriving during confirmation invalidates permanent deletion");
        part(3);
        ok(trayCalls==before+2&&a.display.size()==1&&a.get(Detail)==L"甲乙丙","timeout warns once, late completion replaces the partial row");
        a.forgetNotices();a.autoBody=false;
        part(1);part(3);part(2);a.flushSms(GetTickCount64()+6000);
        ok(trayCalls==before+3&&notification.find(L"甲")==W::npos&&!a.pending,"notification-only burst is private");
        part(1);a.listening=false;a.flushSms(GetTickCount64()+6000);
        ok(trayCalls==before+3&&!a.notices.genericDue,"listener pause suppresses deferred notice");
    }
    void regressions(){
        page(Sms);
        click(Batch);
        auto firstClick=[&]{
            SendMessageW(ctl(Messages),WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px(15),px(30)));
            SendMessageW(ctl(Messages),WM_LBUTTONUP,0,MAKELPARAM(px(15),px(30)));
        };
        firstClick();ok(a.checked(0),"checkbox on first row must be clickable");
        firstClick();ok(!a.checked(0),"click current row again to deselect");
        SendMessageW(ctl(Messages),WM_KEYDOWN,VK_DOWN,0);ok(a.marked.empty(),"arrow navigation should not toggle a checkbox");
        SendMessageW(ctl(Messages),WM_KEYDOWN,VK_SPACE,0);ok(a.checked(1),"Space toggles checkbox on focused SMS");
        click(Batch);selectRow(Messages,1);
        auto parts=a.display[1].parts;
        a.sms.insert(a.sms.begin(),sms("04",L"12348",L"丁"));a.updateSms();
        ok(a.display[a.selectedMessage].parts==parts,"incoming message loses selected thread");
        a.autoBody=false;
        ShowWindow(h,SW_SHOWNOACTIVATE);
        a.incoming(make_unique<Message>());
        ok(!a.pending,"notification-only arrival should not fetch all SMS");
        finishInbox();ShowWindow(h,SW_HIDE);
        a.set(Phone,L"12345");a.set(Body,L"草稿");selectRow(Messages,2);
        click(Reply);ok(a.get(Phone)==L"12345"&&a.get(Body)==L"草稿","reply silently redirects another draft");
        page(People);a.openPerson(L"12345");a.set(Lookup,L"notfound");
        ok(a.rows.empty()&&!visible(Persons),"empty-state text hidden behind contacts list");
        ok(!enabled(DeletePerson),"invisible stale contact still deletable");
        page(Air);click(Priority);a.priorities.clear();a.updateQueue(0,false);
        ok(!visible(Queue),"empty priority guide hidden behind list box");
        click(Priority);a.s.ready=false;a.s.cells.clear();a.choices.clear();a.s.mask.clear();a.s.original.clear();
        a.controls();
        ok(!enabled(AddBands)&&!enabled(AddCell)&&!enabled(AddFreq),"offline add actions enabled with stale data");
        page(Voice);a.currentCall={4,L"12345",true};a.voiceAction(Answer,0);
        ok(a.pending&&a.pending->kind==Task::AnswerCall,"answer command isolated");
        a.callState({4,L"12345",true});
        ok(a.audioDeadline>GetTickCount64(),"delayed answer loses audio request on repeated RING");
        a.callState({0,L"12345",true});
        ok(a.wantAudio,"accepted call queues audio during answer confirmation");
        a.callState({0,L"12348",true});
        ok(!a.wantAudio&&!a.bridge,"changed peer cannot inherit pending microphone");
        a.currentCall={};a.busy=false;a.pending.reset();
    }
};
}
int main(int argc,char** argv){
    using namespace qa;
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX init{sizeof init,ICC_STANDARD_CLASSES};InitCommonControlsEx(&init);
    wchar_t tmp[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,tmp))return 2;
    dir=W(tmp)+L"DJI4G-QA-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64());
    if(!CreateDirectoryW(dir.c_str(),nullptr))return 2;
    WNDCLASSW wc{};wc.lpfnWndProc=procedure;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"DJI4G.Review";
    if(!RegisterClassW(&wc))return 2;
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 2;
    try{
        for(int scale:{80,96,120,144,192}){
            dpi=scale;Window window;window.navigation();window.panelGeometry();
        }
        dpi=96;{Window window;window.regressions();}
        Window::coldTray();
        {Window window;window.panelCases();}
        {Window window;window.interruptProbe();}
        {Window window;window.longSms();}
        {Window window;window.connectionChanges();}
        {Window window;window.recoveryCases();}
        {Window window;window.keyboardAndTimers();}
        {Window window;window.editCases();}
        {Window window;window.watchCases();}
        // Login shortcut creation starts Shell COM services asynchronously.
        // Measure page resources before that unrelated, one-time startup.
        {Window window;window.stress();}
        {Window window;window.menuFlows();}
        if(argc>1&&string(argv[1])=="--popup-smoke"){Window window;window.popupSmoke();}
    }catch(const W&){ok(false,"uncaught client error");}
    catch(const std::exception& e){ok(false,e.what());}
    DeleteFileW((dir+L"\\SpeedTest.pending").c_str());
    DeleteFileW((dir+L"\\Contacts.dat").c_str());
    DeleteFileW((dir+L"\\DJI4G Desktop.lnk").c_str());
    RemoveDirectoryW((dir+L"\\Backups").c_str());
    ok(!!RemoveDirectoryW(dir.c_str()),"no test data left");
    CoUninitialize();
    printf("UI: %d checks, %d popup interactions, %d dialogs, %d failures\n",checks,menus,dialogs,errors);
    return errors?1:0;
}
