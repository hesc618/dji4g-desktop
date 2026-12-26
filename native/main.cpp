#include "paint.hpp"
#include "actions.hpp"
#include "radio_ui.hpp"
#include "messages_ui.hpp"
#include "voice_route_ui.hpp"
#include "voice_ui.hpp"
#include "people_ui.hpp"
#include "priority_ui.hpp"
#include "optimizer_ui.hpp"
#include "audio_ui.hpp"
#include "guide_ui.hpp"
static LRESULT CALLBACK wndProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto app=(App*)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(msg==WM_NCCREATE){
        app=(App*)((CREATESTRUCTW*)l)->lpCreateParams;
        app->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)app);
    }
    if(!app)return DefWindowProcW(h,msg,w,l);
    auto& a=*app;
    if(msg==a.restart){a.addTray();return 0;}
    switch(msg){
    case WM_CREATE:
        try{a.book.read(home()+L"\\Contacts.dat");}catch(...){a.bookOK=false;}
        a.autoStart=startup();a.addTray();
        try{a.launch();}catch(...){return -1;}return 0;
    case WM_CLOSE:case wmHide:a.hide();return 0;
    case wmQuit:a.quit();return 0;
    case wmShow:a.show();return 0;
    case WM_SYSCOMMAND:if((w&0xFFF0)==SC_MINIMIZE){a.hide();return 0;}break;
    case WM_SIZE:if(w==SIZE_MINIMIZED)a.hide();break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(h,&ps);
        auto back=CreateCompatibleDC(dc);
        RECT r=ps.rcPaint;
        auto bmp=CreateCompatibleBitmap(dc,r.right-r.left,r.bottom-r.top);
        auto old=SelectObject(back,bmp);
        SetViewportOrgEx(back,-r.left,-r.top,nullptr);
        if(a.initialized)a.paint({back});
        BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,back,r.left,r.top,SRCCOPY);
        SelectObject(back,old);DeleteObject(bmp);DeleteDC(back);
        EndPaint(h,&ps);return 0;}
    case WM_PRINTCLIENT:if(a.initialized)a.paint({(HDC)w});return 0;
    case WM_MEASUREITEM:
        if(w==Queue||w==Persons){((MEASUREITEMSTRUCT*)l)->itemHeight=px(49);return TRUE;}
        if(w==Messages){((MEASUREITEMSTRUCT*)l)->itemHeight=px(65);return TRUE;}break;
    case WM_DRAWITEM:
        if(w==Messages)a.paintRow(*(DRAWITEMSTRUCT*)l);
        else if(w==Queue||w==Persons)a.paintList(*(DRAWITEMSTRUCT*)l);
        else a.drawButton(*(DRAWITEMSTRUCT*)l);
        return TRUE;
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:
        SetTextColor((HDC)w,ink);SetBkColor((HDC)w,white);return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_COMMAND:if(a.initialized)a.command(LOWORD(w),HIWORD(w));return 0;
    case wmDone:a.finish(unique_ptr<Job>((Job*)l));return 0;
    case MM_WIM_DATA:case MM_WOM_DONE:a.testEvent(msg,w,l);return 0;
    case wmUsbTrial:a.receiveUsbTest(w);return 0;
    case WM_TIMER:
        if(w==10){a.flushSms(GetTickCount64());return 0;}
        if(w==9){
            if(!a.route.preparing()){KillTimer(h,9);return 0;}
            if(!a.initialized||!IsWindowVisible(h)||IsIconic(h))return 0;
            auto& view=a.route.download;
            auto now=view.progress();
            if(now==view.painted)return 0;
            view.painted=now;
            if(a.guide||a.tab==Voice){
                auto r=a.guide?rc(290,299,478,64):rc(618,149,323,37);
                InvalidateRect(h,&r,FALSE);
            }
            return 0;
        }
        if(w==8){KillTimer(h,8);a.checkComputer();return 0;}
        if(w==7){a.prepared();return 0;}
        if(w==6){a.routeTimer();return 0;}
        if(w==5){if(a.activeAim>=0)a.observeDue=true;a.drain();return 0;}
        if(w==4){a.testEvent(msg,w,l);return 0;}
        if(w==3){a.addTray();return 0;}
        if(!IsWindowVisible(h)||IsIconic(h))return 0;
        if(w==2&&a.autoRead)a.readDue=true;
        a.drain();
        if(w==1)a.voiceMeter();
        if(w==1&&a.tab==Overview&&!a.guide&&a.s.link.index){
            a.rates.sample(a.s.link.index);
            auto graph=rc(432,115,526,152),totals=rc(709,548,239,32);
            InvalidateRect(h,&graph,FALSE);InvalidateRect(h,&totals,FALSE);
        }
        if(w==1&&a.tab==Optimize&&!a.ranking&&!a.busy&&!a.modal&&!a.testing&&a.s.ready&&a.currentCall.status<0){
            Job j;j.kind=Task::Sample;a.start(std::move(j),true);
        }
        return 0;
    case wmBench:{
        unique_ptr<opt::Update> u((opt::Update*)l);a.progress(std::move(*u));return 0;}
    case wmRouteResult:
        if(w==a.route.sequence&&a.route.running()){
            auto op=a.route.active;
            int result=a.route.finish(l!=0);
            if(a.routeEpoch==a.deviceEpoch.load()||op==RouteOp::Tools||op==RouteOp::Import)
                a.routeDone(op,result);
            else{
                a.route.enableOnceReady=false;
                a.route.state=-1;a.scheduleRoute(150);
                if(a.initialized){a.controls();a.redraw();}
            }
        }
        return 0;
    case wmAudioError:
        if(a.bridge&&w==a.audioGeneration)a.retrySound(int(l));
        return 0;
    case wmCall:{
        unique_ptr<Call> c((Call*)l);
        if(!w||w==a.deviceEpoch.load())a.callState(c?*c:Call{});
        return 0;}
    case wmIncoming:{
        unique_ptr<Message> m((Message*)l);
        if(!w||w==a.deviceEpoch.load())a.incoming(std::move(m));
        return 0;}
    case wmWatch:
        a.watchLabel=w==1?L"USB 事件监听中":w==2?L"容量检查 · 30 秒":w==3?L"等待重连":L"已暂停";
        a.redraw();return 0;
    case WM_DEVICECHANGE:case WM_POWERBROADCAST:
        if((msg==WM_DEVICECHANGE&&w==7)||(msg==WM_POWERBROADCAST&&w==18)){
            SetEvent(a.kick.h);SetTimer(h,8,900,nullptr);
            KillTimer(h,6);a.route.scheduledStart=false;
            a.route.retries=0;a.scheduleRoute(1600);
        }
        break;
    case wmTray:
        if(l==NIN_BALLOONUSERCLICK){
            bool refresh=!a.voiceToast&&a.tab==Sms&&IsWindowVisible(h);
            a.show();a.page(a.voiceToast?Voice:Sms);if(refresh)a.loadInbox();
        }
        if(l==WM_LBUTTONUP)a.show();
        if(l==WM_RBUTTONUP)a.trayMenu();
        return 0;
    case WM_DESTROY:
        a.usbTest.reset();
        KillTimer(h,6);a.route.live=false;a.route.cancelSetup();a.route.finish();a.sound.reset();a.bridge.reset();a.halt();
        {MSG m{};while(PeekMessageW(&m,h,wmBench,wmBench,PM_REMOVE))delete (opt::Update*)m.lParam;
        while(PeekMessageW(&m,h,wmCall,wmCall,PM_REMOVE))delete (Call*)m.lParam;
        while(PeekMessageW(&m,h,wmIncoming,wmIncoming,PM_REMOVE))delete (Message*)m.lParam;
        while(PeekMessageW(&m,h,wmDone,wmDone,PM_REMOVE))delete (Job*)m.lParam;}
        Shell_NotifyIconW(NIM_DELETE,&a.tray);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int){
    const W setup=L"--prepare-device ";
    if(W(args).rfind(setup,0)==0){
        try{return pcsetup::bind(W(args).substr(setup.size()));}catch(...){return pcsetup::Failed;}
    }
    Handle single;
    single.h=CreateMutexW(nullptr,FALSE,L"Local\\DJI4G.Native.2");
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        HWND old=nullptr;
        for(int i=0;i<30&&!old;i++){old=FindWindowW(appClass,nullptr);if(!old)Sleep(50);}
        if(old&&W(args)!=L"--tray")PostMessageW(old,wmShow,0,0);
        return 0;
    }
    SetProcessDPIAware();
    dpi=GetDpiForSystem();
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX c{sizeof c,ICC_STANDARD_CLASSES};InitCommonControlsEx(&c);
    WNDCLASSW wc{};
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.lpfnWndProc=wndProc;wc.hInstance=instance;wc.lpszClassName=appClass;
    if(!RegisterClassW(&wc))return 1;
    RECT area{};SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT bounds{};
    for(;;){
        bounds=rc(0,0,width,height);AdjustWindowRectEx(&bounds,style,FALSE,0);
        if(dpi<=60||(bounds.right-bounds.left<=area.right-area.left&&bounds.bottom-bounds.top<=area.bottom-area.top))break;
        dpi-=2;
    }
    App app;
    int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
    HWND window=CreateWindowExW(0,appClass,L"DJI 4G   ·   一代模块",style,
        (area.right+area.left-w)/2,(area.bottom+area.top-h)/2,w,h,nullptr,nullptr,instance,&app);
    if(!window)return 2;
    if(W(args)!=L"--tray")app.show();
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0){
        if(!app.shortcut(m)&&!IsDialogMessageW(window,&m)){TranslateMessage(&m);DispatchMessageW(&m);}
    }
    CoUninitialize();
    return 0;
}
