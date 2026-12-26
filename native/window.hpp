#pragma once
#include "watch.hpp"
#include "contacts.hpp"
#include "optimizer.hpp"
#include "audio_test.hpp"
#include "voice_route.hpp"
#include "device_setup.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <cmath>
#include <deque>
#include <cstdio>
constexpr int width=998,height=648,side=185;
constexpr UINT wmTray=WM_APP+1,wmDone=WM_APP+2,wmShow=WM_APP+3,wmHide=WM_APP+4,wmQuit=WM_APP+5,wmIncoming=WM_APP+6,wmWatch=WM_APP+7,wmCall=WM_APP+8,wmAudioError=WM_APP+9,wmBench=WM_APP+10,wmRouteResult=WM_APP+11;
constexpr wchar_t appClass[]=L"DJI4G.Client.2";
constexpr UINT wmUsbTrial=WM_APP+12;
constexpr wchar_t prefs[]=L"Software\\DJI4G\\Desktop";
enum Id{Overview=100,Sms,Network,Options,Refresh,Export,LoadRead,LoadAll,Messages,Detail,Phone,Body,Send,Mode,SetMode,Cid,Apn,SetApn,Launch,Auto,OpenFolder,ExitApp,Clear,Air,Diagnostics,PickCell,Freq,Pci,LockFreq,LockCell,Unlock,ApplyBands,ResetBands,SelectNone,SelectAll,Watch,TestToast,Reconnect,RestoreMode,CopyReport,Snapshot,Compose,CopyText,Reply,OwnNumber,AutoBody,Voice,CallNum,Dial,Answer,Hang,Mute,Mic,Speaker,AudioCheck=155,AttachAudio,Pad=170,Optimize=200,LiveGraph,Leader,Mark,ClearMarks,Scope,Repeats,Begin,CancelTest,RestoreTest,Previous,Next,SaveResults,FieldReport,MessageStore=220,RemoveSms,Batch,MarkAll,SaveSender,DeviceTests=230,TestIn,TestOut,MeterStart,ClipStart,TestBeep,AudioSettings,ClearClip,PlayClip,TestStop,RescanAudio,People=245,Directory,Recents,Lookup,Persons,PersonName,PersonPhone,NewPerson,SavePerson,DeletePerson,ToDial,ToSms,ForgetCalls,FromDial,BookSms,Priority=265,AddBands,AddFreq,AddCell,Queue,RaiseAim,LowerAim,DropAim,RunPlan,UndoPlan,RouteHelp,VoiceGain,VoiceAuto,VoiceInspect,VoiceReset,VoiceStop=281,
        Guide,GuideDone,GuideUsb,GuidePhone,GuideTest,GuideTools,VoiceGuide,Credits,SourceLinks,
        RingEnabled,TestUsb,TestReturn,FirstBand=300};
inline bool picker(int id){
    switch(id){
        case VoiceGain:case Mode:case Cid:case PickCell:case Mic:case Speaker:
        case Scope:case Repeats:case MessageStore:case TestIn:case TestOut:return true;
        default:return false;
    }
}
inline bool hasMenu(int id){return picker(id)||id==RemoveSms||id==GuideTools;}
enum class Task{Read,ReadOnlySms,AllSms,DeleteSms,Submit,Radio,ChangeApn,Band,CellLock,Reconnect,Sample,Speed,ObservePlan,ResumePlan,ClearRecord,DialCall,AnswerCall,DropCall,Tone,UseAudio};
struct Job{
    Task kind=Task::Read;
    UINT_PTR deviceEpoch=0;
    W deviceTicket;
    int mode=-1;
    Lock target;
    Call targetCall;
    bool afterRoute=false;
    UINT_PTR callId=0;
    Profile profile;
    string value;
    State state;
    opt::Signal observation;
    opt::Survey survey;
    int winner=-1;
    bool attached=false;
    opt::Config committed;
    opt::Record record;
    vector<Message> messages;
    vector<SmsSlot> erase;
    string store="ME";
    W capacity;
    bool all=true;
    W error,note;
    bool gotState=false,unlockPending=false;
};
inline W exePath(){
    wchar_t p[32768]{};GetModuleFileNameW(nullptr,p,32768);return p;
}
inline W startupLink(){
    wchar_t folder[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,0,folder)))return {};
    return W(folder)+L"\\DJI4G Desktop.lnk";
}
inline bool startup(){
    return GetFileAttributesW(startupLink().c_str())!=INVALID_FILE_ATTRIBUTES;
}
inline bool setStartup(bool on){
    W path=startupLink();
    if(path.empty())return false;
    if(!on)return !!DeleteFileW(path.c_str());
    IShellLinkW* link=nullptr;
    IPersistFile* file=nullptr;
    bool ok=SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))&&
        SUCCEEDED(link->SetPath(exePath().c_str()))&&SUCCEEDED(link->SetArguments(L"--tray"))&&
        SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))&&SUCCEEDED(file->Save(path.c_str(),TRUE));
    if(file)file->Release();
    if(link)link->Release();
    return ok;
}
inline W amount(double v){
    int unit=0;
    while(v>=1024&&unit<4){v/=1024;unit++;}
    wchar_t b[48];swprintf_s(b,v<10&&unit?L"%.1f":L"%.0f",v);
    static const W units[]={L" B",L" KiB",L" MiB",L" GiB",L" TiB"};
    return W(b)+units[unit];
}
constexpr COLORREF bg=RGB(243,247,249),nav=RGB(17,37,53),white=RGB(255,255,255),ink=RGB(22,45,63),
    muted=RGB(87,110,127),accent=RGB(0,119,111),mint=RGB(87,221,188),faint=RGB(221,231,236),blue=RGB(55,113,206);
inline int dpi=96;
inline int px(int n){return MulDiv(n,dpi,96);}
inline RECT rc(int x,int y,int w,int h){return {px(x),px(y),px(x+w),px(y+h)};}
struct Fonts {
    map<pair<int,int>,HFONT> cache;
    HFONT operator()(int size,int bold=400){
        auto& f=cache[{px(size),bold}];
        if(!f)f=CreateFontW(-px(size),0,0,0,bold,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        return f;
    }
    ~Fonts(){for(auto& it:cache)DeleteObject(it.second);}
};
inline Fonts font;
struct Canvas{
    HDC dc;
    void fill(int x,int y,int w,int h,COLORREF c,int radius=0,COLORREF border=CLR_INVALID){
        box(rc(x,y,w,h),c,radius,border);
    }
    void box(RECT r,COLORREF c,int radius=0,COLORREF border=CLR_INVALID){
        SetDCBrushColor(dc,c);SetDCPenColor(dc,border);
        auto old=SelectObject(dc,GetStockObject(DC_BRUSH));
        auto line=SelectObject(dc,GetStockObject(border==CLR_INVALID?NULL_PEN:DC_PEN));
        int d=px(radius*2);
        if(radius)RoundRect(dc,r.left,r.top,r.right,r.bottom,d,d);
        else Rectangle(dc,r.left,r.top,r.right+1,r.bottom+1);
        SelectObject(dc,old);SelectObject(dc,line);
    }
    void text(const W& str,int x,int y,int w,int h,int size=14,COLORREF color=ink,int weight=400,UINT align=DT_LEFT){
        auto r=rc(x,y,w,h);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
        auto old=SelectObject(dc,font(size,weight));
        DrawTextW(dc,str.empty()?L"—":str.c_str(),-1,&r,DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|align);
        SelectObject(dc,old);
    }
    void card(int x,int y,int w,int h){fill(x,y,w,h,white,14,faint);}
    void bars(int x,int y,COLORREF c,int n=4){
        for(int i=0;i<4;i++)fill(x+i*6,y+15-i*5,4,7+i*5,i<n?c:RGB(197,216,218),2);
    }
    void row(const W& key,const W& value,int x,int y,int w){
        text(key,x,y,96,30,13,muted);
        text(value,x+92,y,w-92,30,14,ink,500,DT_RIGHT);
    }
};
struct Rates {
    ULONGLONG last=0,rx=0,tx=0,errors=0;
    ULONG index=0;
    deque<pair<double,double>> hist;
    void sample(ULONG id){
        if(index!=id){*this={};index=id;}
        if(!id)return;
        MIB_IF_ROW2 row{};row.InterfaceIndex=id;
        if(GetIfEntry2(&row)!=NO_ERROR){*this={};return;}
        auto now=GetTickCount64();
        if(last&&now>last+400&&now-last<4000&&row.InOctets>=rx&&row.OutOctets>=tx){
            double factor=1000.0/(now-last);
            hist.emplace_back((row.InOctets-rx)*factor,(row.OutOctets-tx)*factor);
            if(hist.size()>60)hist.pop_front();
        }else if(last&&now>last+4000)hist.clear();
        rx=row.InOctets;tx=row.OutOctets;last=now;errors=row.InErrors+row.OutErrors;
    }
    void plot(Canvas c){
        for(int j=0;j<4;j++)c.fill(454,179+j*23,486,1,RGB(232,239,243));
        double high=1;
        for(auto v:hist)high=max({high,v.first,v.second});
        for(int k=0;k<2;k++){
            HPEN pen=CreatePen(PS_SOLID,px(2),k?blue:accent);
            auto old=SelectObject(c.dc,pen);
            int i=60-int(hist.size());
            for(auto v:hist){
                auto x=px(454+i*486/59),y=px(248-int(66*(k?v.second:v.first)/high));
                if(i==60-int(hist.size()))MoveToEx(c.dc,x,y,nullptr);
                else LineTo(c.dc,x,y);
                i++;
            }
            SelectObject(c.dc,old);DeleteObject(pen);
        }
    }
};
// Window messages carry only a ticket. The client owns each result until
// the UI takes it once, posting fails, or shutdown discards pending results.
template<class T,UINT code> struct Results {
    mutex guard;
    UINT_PTR sequence=0;
    map<LPARAM,unique_ptr<T>> items;
    LPARAM keep(unique_ptr<T> value){
        lock_guard<mutex> lock(guard);
        auto key=LPARAM(++sequence);
        items.emplace(key,std::move(value));return key;
    }
    unique_ptr<T> take(LPARAM key){
        lock_guard<mutex> lock(guard);
        auto node=items.extract(key);
        return node.empty()?nullptr:std::move(node.mapped());
    }
    void post(HWND h,WPARAM epoch,unique_ptr<T> value){
        auto key=keep(std::move(value));
        if(!PostMessageW(h,code,epoch,key))take(key);
    }
};
struct App{
    HWND window=nullptr;
    NOTIFYICONDATAW tray{};
    UINT restart=RegisterWindowMessageW(L"TaskbarCreated");
    map<int,HWND> ctl;
    AddressBook book;
    bool bookOK=true,recents=false;
    vector<int> rows;
    int personIndex=-1;
    W personLabel(const W& number,bool full=false)const;
    void peopleInit();
    void peopleControls();
    void listPeople();
    void saveBook(AddressBook next);
    void openPerson(W number);
    void peopleAction(int id,int code);
    void peoplePage(Canvas c);
    int tab=Overview;
    bool guide=false;
    pcsetup::Layout pc;
    atomic<UINT_PTR> deviceEpoch{1};
    UINT_PTR routeEpoch=0;
    bool refreshDevice=false;
    void adoptLayout(pcsetup::Layout next);
    Handle setupTask;
    bool configuring()const{return setupTask.h&&setupTask.h!=INVALID_HANDLE_VALUE;}
    W setupInfo;
    void guideInit();
    void guideControls();
    void guidePage(Canvas c);
    void guideAction(int id);
    void rememberGuide();
    void checkComputer();
    void prepared();
    bool initialized=false,editingLocked=false,busy=false,quitting=false,autoRead=true,autoStart=false,trayOK=false,modal=false;
    State s;
    Rates rates;
    W note=L"准备读取模块";
    vector<Message> sms,display;
    int selectedMessage=-1;
    bool batch=false;
    vector<vector<SmsSlot>> marked;
    bool checked(int i)const{return i>=0&&i<int(display.size())&&find(marked.begin(),marked.end(),display[i].parts)!=marked.end();}
    bool composing=false,loaded=false,showAll=true;
    W capacity;
    string messageStore()const{return chosen.count(MessageStore)&&chosen.at(MessageStore)==1?"SM":"ME";}
    void removeSms();
    bool canRetarget(const W& number);
    bool allMarked()const;
    void toggleMark(int index);
    static LRESULT CALLBACK inboxKeys(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    atomic<bool> autoBody{true};
    void smsControls();
    void chooseMessage(int index);
    void paintSms(Canvas c);
    void paintList(const DRAWITEMSTRUCT& d);
    void paintRow(const DRAWITEMSTRUCT& d);
    vector<Profile> editable;
    thread worker;
    Handle stop,kick;
    mutex gate;
    unique_ptr<Job> pending;
    Results<Job,wmDone> replies;
    Results<Message,wmIncoming> arrivals;
    Results<Call,wmCall> callsIn;
    Results<opt::Update,wmBench> measurements;
    atomic<bool> listening{true};
    W watchLabel=L"正在连接",lastSms=L"尚未收到新短信";
    int newCount=0;
    SmsNotices notices;
    void flushSms(ULONGLONG now);
    void forgetNotices(){KillTimer(window,10);notices.clear();}
    bool voiceToast=false;
    bool inboxQueued=false,quietRefresh=false,readDue=false,observeDue=false;
    int queuedCallAction=0,deferredButton=0;
    Call queuedParty;
    void drain();
    bool shortcut(const MSG& msg);
    Call currentCall,expectedAudio;
    AudioPorts ports;
    SoundTest sound;
    unique_ptr<UsbTrial> usbTest;
    UINT_PTR usbGeneration=0;
    bool usbPage=false;
    vector<UsbTestResult> usbResults;
    void receiveUsbTest(UINT_PTR id);
    bool soundBusy()const{return sound.active()||bool(usbTest);}
    bool testOpen=false;
    void testButtons();
    void testControls();
    void leaveTest();
    void testCommand(int id,int code);
    void testEvent(UINT msg,WPARAM w,LPARAM l);
    void testPage(Canvas c);
    void findDevices();
    W selectedMic,selectedSpeaker;
    void applyDevices(AudioPorts next);
    void rememberDevice(int id);
    VoiceRoute route;
    UINT_PTR callId=0;
    Call preparingCall,warmingCall;
    ULONGLONG warmUntil=0;
    void warmSound();
    W soundDetail=L"接通后显示上下行电平和播放进度";
    W lastAudio;
    HWND callPanel=nullptr;
    CallRing ringer;
    ULONGLONG connectedAt=0;
    bool ringEnabled=true;
    bool callActing=false,ringAcknowledged=false;
    W panelName,panelNumber;
    bool panelDark=false,panelContrast=false,longClock=false;
    int panelWidth=0,peerWidth=0,clockWidth=0;
    void syncPanel(bool restart=false);
    void closePanel();
    void panelCommand(int id);
    void panelButtons();
    void drawPanel(HDC dc);
    void updateRinger();
    void scheduleRoute(UINT delay=700);
    void resumeProbe(){
        if(route.probeDue&&!route.running()&&!testing&&!soundBusy()&&currentCall.status<0)
            scheduleRoute(350);
    }
    bool audioReady()const{
        return ports.usb()&&route.available()&&!route.running()&&!route.scheduledStart&&selAudio();
    }
    bool selAudio()const{
        return chosen.count(Mic)&&chosen.at(Mic)>=0&&chosen.count(Speaker)&&chosen.at(Speaker)>=0&&
            !ports.mic.empty()&&!ports.play.empty();
    }
    bool runRoute(RouteOp op);
    void routeTimer();
    void routeDone(RouteOp op,int result);
    bool voiceAdvanced=false;
    bool credits=false;
    void routeAction(int id);
    void setVoiceAuto(bool on,bool check=true);
    void prepareVoice();
    void finishVoiceSetup(int status,const pcsetup::Layout& current);
    void connectSound(bool prepared);
    void retrySound(int reason);
    void releaseSound(bool remember);
    void resetAttachment();
    bool acceptAudioJob(const Job& j)const;
    unsigned upFrames=0,downFrames=0;
    UINT_PTR audioGeneration=0;
    void voiceMeter();
    bool wasIncoming=false,answered=false;
    bool micMuted=false,wantAudio=false;
    ULONGLONG audioDeadline=0;
    unique_ptr<VoiceBridge> bridge;
    W soundInfo=L"通话接通后才打开音频设备";
    void callState(Call c);
    void voiceAction(int id,int code);
    void voiceControls();
    void voicePage(Canvas c);
    void beginSound();
    void loadInbox();
    void voiceButtons();
    vector<opt::Aim> priorities;
    int activeAim=-1,retainedAim=-1,lossCount=0;
    bool recordVerified=false,recordRestored=false,restoring=false;
    void syncRecord(const opt::Record& r);
    void pausePlan();
    W planLabel()const;
    bool orderOpen=false,applying=false;
    opt::Config committed;
    void priorityInit();
    void priorityControls();
    void priorityPage(Canvas c);
    void priorityAction(int id,int code);
    void updateQueue(int index,bool persist=true);
    void runPriority(int cursor);
    void observePlan();
    void planFinished(Job& j);
    string selectedBands,bandPool,activePool;
    vector<Cell> choices;
    bool manualCell=false;
    bool ranking=false,testing=false,recovery=false,hasReport=false;
    atomic<bool> cancelTest{false};
    deque<opt::Signal> history;
    vector<opt::Position> positions;
    vector<opt::Result> results;
    W testStatus=L"测速只走模块网卡，结束后自动恢复原配置";
    int resultPage=0,testStep=0,testCount=0;
    int placementCount()const{
        return opt::freshSamples(history,positions.empty()?0:positions.back().cell.tick,GetTickCount64());
    }
    void optimizerPage(Canvas c);
    void optimizerControls();
    void optimizerInit();
    void optimizerAction(int id);
    void record(opt::Signal v);
    void progress(opt::Update u);
    void launch();
    void dispatch();
    void notify(bool test=false,const Message* message=nullptr);
    void incoming(unique_ptr<Message> m);
    void updateSms();
    void updateAir(const State& state,bool reset);
    void extra(int id,int code);
    void halt(){
        if(worker.joinable()){SetEvent(stop.h);worker.join();}
    }
    ~App(){closePanel();halt();}
    void redraw(){InvalidateRect(window,nullptr,FALSE);}
    void enabled(int id,bool on){auto h=ctl.at(id);if(!!IsWindowEnabled(h)!=on)EnableWindow(h,on);}
    void visible(int id,bool on){
        auto h=ctl.at(id);
        if(((GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)!=0)!=on)ShowWindow(h,on?SW_SHOWNA:SW_HIDE);
    }
    void set(int id,const W& value){if(get(id)!=value)SetWindowTextW(ctl.at(id),value.c_str());}
    W get(int id){
        HWND h=ctl.at(id);
        W t(GetWindowTextLengthW(h)+1,0);
        t.resize(GetWindowTextW(h,t.data(),int(t.size())));return t;
    }
    map<int,int> chosen;
    map<int,vector<W>> items;
    int sel(int id){return chosen.count(id)?chosen[id]:-1;}
    void select(int id,int index){
        auto& v=items[id];
        chosen[id]=index>=0&&index<int(v.size())?index:-1;
        set(id,chosen[id]<0?L"请选择":v[index]);
    }
    void add(int id,const W& v){items[id].push_back(v);}
    int popup(int id,const vector<W>& options,int current=-1){
        if(modal||options.empty())return -1;
        auto menu=CreatePopupMenu();if(!menu)return -1;
        for(size_t i=0;i<options.size();i++){
            W name;
            for(auto c:options[i]){name+=c;if(c=='&')name+=c;}
            AppendMenuW(menu,MF_STRING|(int(i)==current?MF_CHECKED:0),i+1,name.c_str());
        }
        RECT r{};GetWindowRect(ctl.at(id),&r);
        TPMPARAMS params{sizeof params,r};
        modal=true;
        bool right=id==RemoveSms||id==GuideTools;
        auto choice=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_WORKAREA|(right?TPM_RIGHTALIGN:TPM_LEFTALIGN),
                                     right?r.right:r.left,r.bottom,window,&params);
        DestroyMenu(menu);modal=false;
        return choice>0&&size_t(choice)<=options.size()?int(choice)-1:-1;
    }
    void pick(int id){
        auto options=items[id];
        if(options.empty())return;
        int index=popup(id,options,sel(id));
        if((id==Mic||id==Speaker)&&
           (tab!=Voice||testOpen||!IsWindowEnabled(ctl.at(id))))return;
        // Re-selecting the same profile or inbox must not discard local edits.
        // The cell picker also lets the user pin the currently suggested row.
        if(index>=0&&items[id]==options&&(index!=sel(id)||id==PickCell)){
            select(id,index);command(id,CBN_SELCHANGE);
        }
    }
    void control(int id,LPCWSTR cls,LPCWSTR name,int x,int y,int w,int h,DWORD style,DWORD ex=0){
        auto r=rc(x,y,w,h);
        auto hctl=CreateWindowExW(ex,cls,name,WS_CHILD|WS_TABSTOP|style,r.left,r.top,r.right-r.left,r.bottom-r.top,
            window,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        ctl[id]=hctl;
        SendMessageW(hctl,WM_SETFONT,(WPARAM)font(14),TRUE);
    }
    void button(int id,LPCWSTR name,int x,int y,int w,int h=36){
        control(id,L"BUTTON",name,x,y,w,h,BS_OWNERDRAW);
    }
    void init(){
        initialized=true;
        const pair<int,LPCWSTR> pages[]={{Overview,L"设备概览"},{Sms,L"短信"},{Network,L"网络设置"},
            {Air,L"频段与小区"},{Diagnostics,L"诊断与恢复"},{Voice,L"电话"},{Optimize,L"信号优化"},
            {People,L"通讯录"},{Options,L"偏好设置"}};
        int y=116;
        for(auto [id,label]:pages){button(id,label,14,y,157,44);y+=51;}
        testButtons();voiceButtons();optimizerInit();peopleInit();guideInit();
        button(Refresh,L"刷新",871,31,94);
        button(Export,L"导出快照",746,31,113);
        button(LoadRead,L"仅已读",234,159,134,33);
        button(LoadAll,L"全部短信",373,159,138,33);
        control(Messages,L"LISTBOX",L"",224,203,297,329,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|WS_VSCROLL|LBS_HASSTRINGS);
        SendMessageW(ctl[Messages],LB_SETITEMHEIGHT,0,px(65));
        SetWindowSubclass(ctl[Messages],inboxKeys,1,(DWORD_PTR)this);
        control(Detail,L"EDIT",L"",578,254,356,226,ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL);
        SendMessageW(ctl[Detail],WM_SETFONT,(WPARAM)font(16),TRUE);
        button(Clear,L"清空显示",414,547,96,30);
        button(Batch,L"多选",340,547,67,30);
        button(MarkAll,L"全选",234,547,96,30);
        button(SaveSender,L"存联系人",835,189,103,30);
        button(BookSms,L"通讯录",835,180,103,31);
        button(Compose,L"写短信",820,121,119,37);
        button(CopyText,L"复制正文",578,526,112,38);
        button(Reply,L"回复",704,526,108,38);
        button(RemoveSms,L"删除",826,526,113,38);
        button(MessageStore,L"模块短信",234,114,176,35);
        items[MessageStore]={L"模块短信 · ME",L"SIM 卡短信 · SM"};
        select(MessageStore,0);
        button(OwnNumber,L"本机号码",579,122,218,35);
        button(AutoBody,L"自动收取正文",778,201,158,37);
        control(Phone,L"EDIT",L"",584,229,346,29,ES_AUTOHSCROLL);
        control(Body,L"EDIT",L"",584,331,346,132,ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL);
        SendMessageW(ctl[Phone],EM_SETCUEBANNER,0,(LPARAM)L"输入手机号码");
        SendMessageW(ctl[Body],EM_SETCUEBANNER,0,(LPARAM)L"输入短信内容");
        button(Send,L"发送短信",803,526,136,38);
        button(Mode,L"请选择",238,190,226);
        for(auto& v:modes)add(Mode,v);
        button(SetMode,L"应用制式",478,190,115);
        button(Cid,L"请选择",238,381,234);
        control(Apn,L"EDIT",L"",498,386,253,29,ES_AUTOHSCROLL);
        SendMessageW(ctl[Apn],EM_SETLIMITTEXT,100,0);
        button(SetApn,L"保存接入点",799,381,139);
        button(Launch,L"登录后启动",799,147,138);
        button(Auto,L"自动读取",799,230,138);
        button(OpenFolder,L"打开备份目录",773,374,164);
        button(ExitApp,L"退出程序",810,508,127);
        button(Credits,L"参考与致谢",631,508,153);
        button(SourceLinks,L"完整来源与许可",801,508,139);
        button(SelectNone,L"清空",733,116,90,32);
        button(SelectAll,L"全选",838,116,100,32);
        button(ApplyBands,L"应用频段",814,277,124);
        button(ResetBands,L"恢复原频段",675,277,126);
        button(PickCell,L"选择附近小区",239,391,697);
        control(Freq,L"EDIT",L"",244,472,183,27,ES_NUMBER|ES_AUTOHSCROLL);
        control(Pci,L"EDIT",L"",464,472,126,27,ES_NUMBER|ES_AUTOHSCROLL);
        SendMessageW(ctl[Freq],EM_SETLIMITTEXT,6,0);
        SendMessageW(ctl[Pci],EM_SETLIMITTEXT,3,0);
        button(LockFreq,L"锁频点",621,467,93);
        button(LockCell,L"锁小区",724,467,99);
        button(Unlock,L"解锁",834,467,102);
        button(Watch,L"短信监听",651,127,137);
        button(TestToast,L"测试通知",800,127,137);
        button(Reconnect,L"重连管理口",239,529,147);
        button(RestoreMode,L"恢复自动制式",398,529,162);
        button(CopyReport,L"复制诊断",573,529,143);
        button(Snapshot,L"保存当前参数",729,529,204);
        DWORD value=1,n=sizeof value;
        if(RegGetValueW(HKEY_CURRENT_USER,prefs,L"AutoRead",RRF_RT_REG_DWORD,nullptr,&value,&n)==ERROR_SUCCESS)autoRead=value!=0;
        autoStart=startup();
        priorityInit();page(Overview);
    }
    void radioControls();
    void controls(){
        visible(Credits,tab==Options);
        visible(SourceLinks,tab==Options&&credits);
        set(Credits,credits?L"返回偏好设置":L"参考与致谢");
        for(int id:{Launch,Auto,OpenFolder,ExitApp})visible(id,tab==Options&&!credits);
        bool connected=!s.time.empty();
        bool lock=busy&&!quietRefresh;
        enabled(Refresh,!lock);enabled(Export,connected);
        radioControls();
        for(int id:{Send,LoadRead,LoadAll})enabled(id,!lock&&s.ready&&s.format==L"PDU");
        enabled(Phone,!editingLocked);enabled(Body,!editingLocked);
        set(Watch,listening?L"暂停短信和来电":L"开启短信和来电");
        set(AutoBody,autoBody?L"自动收取正文":L"只提醒");
        enabled(Reconnect,!lock&&currentCall.status<0);
        for(int id:{CopyReport,Snapshot})enabled(id,connected);
        set(Launch,autoStart?L"已开启":L"已关闭");
        set(Auto,autoRead?L"已开启":L"已关闭");
        smsControls();voiceControls();optimizerControls();peopleControls();priorityControls();guideControls();
    }
    void page(int id){
        if(id!=Options)credits=false;
        if(testOpen&&id!=Voice)leaveTest();
        if(id!=Overview&&guide){rememberGuide();guide=false;}
        if(tab==id&&id!=Overview&&initialized)return;
        if(id!=Voice)voiceAdvanced=false;
        tab=id;inboxQueued=false;deferredButton=0;
        for(auto [i,h]:ctl){
            bool show=i<=Export||(tab==Sms&&((i>=LoadRead&&i<=Send)||i==Clear))||
                (tab==Network&&i>=Mode&&i<=SetApn)||(tab==Options&&i>=Launch&&i<=ExitApp);
            show=show||i==Air||i==Diagnostics||(tab==Air&&((i>=PickCell&&i<=SelectAll)||i>=FirstBand))||
                (tab==Diagnostics&&((i>=Watch&&i<=Snapshot)||i==AutoBody));
            show=show||i==Voice||i==Optimize||(tab==Voice&&i>=CallNum&&i<Optimize);
            if(i>Optimize&&i<FirstBand)continue;
            if(i==Messages||i==Detail||i==Body||i==Phone||i==Send||(i>=Compose&&i<=OwnNumber))continue;
            visible(i,show);
            if(show)InvalidateRect(h,nullptr,FALSE);
        }
        controls();redraw();if(tab==Sms)loadInbox();if(tab==People)listPeople();
        if(tab==Voice&&GetTickCount64()-route.checked>10000)scheduleRoute(120);
    }
    void drawButton(const DRAWITEMSTRUCT& d);
    void paint(Canvas c);
    void start(Job job={},bool quiet=false);
    void finish(unique_ptr<Job> result);
    void command(int id,int code);
    void show();
    void hide();
    void quit();
    void addTray();
    void trayMenu();
    void timers();
};
