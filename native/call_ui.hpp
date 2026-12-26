#pragma once
#include "window.hpp"

// A call owns this top-level window. It remains usable when the main window
// has never been shown, and never activates the application on an incoming call.
namespace callui {
constexpr int height=48,diameter=34,inset=7,gap=6,lead=15,spacing=8;
constexpr wchar_t className[]=L"DJI4G.CallPanel";
inline W elapsed(ULONGLONG start,ULONGLONG now){
    auto seconds=now>start?(now-start)/1000:0;
    wchar_t text[36];
    if(seconds>=3600)swprintf_s(text,L"%02llu:%02llu:%02llu",seconds/3600,seconds/60%60,seconds%60);
    else swprintf_s(text,L"%02llu:%02llu",seconds/60,seconds%60);
    return text;
}
struct Palette {COLORREF base,primary,secondary,border;};
inline Palette palette(const App& a){
    if(a.panelContrast)return {GetSysColor(COLOR_WINDOW),GetSysColor(COLOR_WINDOWTEXT),
        GetSysColor(COLOR_WINDOWTEXT),GetSysColor(COLOR_WINDOWTEXT)};
    return a.panelDark?Palette{RGB(31,31,31),RGB(250,250,250),RGB(204,204,204),RGB(84,84,84)}
                      :Palette{RGB(255,255,255),RGB(26,26,26),RGB(83,83,83),RGB(200,200,200)};
}
inline void readTheme(App& a){
    HIGHCONTRASTW hc{sizeof hc};
    a.panelContrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
    DWORD light=1;
    a.panelDark=GetRValue(GetSysColor(COLOR_WINDOW))<128;
    for(auto key:{L"AppsUseLightTheme",L"SystemUsesLightTheme"}){
        DWORD size=sizeof light;
        if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        key,RRF_RT_REG_DWORD,nullptr,&light,&size)==ERROR_SUCCESS){
            a.panelDark=!light;break;
        }
    }
}
inline void measure(App& a){
    a.longClock=a.connectedAt&&GetTickCount64()-a.connectedAt>=3600000;
    auto dc=GetDC(a.callPanel);
    auto width=[&](const W& text,int size,int weight){
        if(!dc)return int(text.size())*size+4;
        SIZE sz{};
        auto old=SelectObject(dc,font(size,weight));
        GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&sz);
        SelectObject(dc,old);
        return MulDiv(sz.cx,96,dpi)+4;
    };
    auto& name=a.panelName;auto& number=a.panelNumber;
    int value=name.empty()?width(number,14,600):max(width(name,14,600),width(number,12,400));
    a.peerWidth=clamp(value,56,164);
    a.clockWidth=a.currentCall.status==4?diameter:a.connectedAt?
        width(a.longClock?L"88:88:88":L"88:88",13,600):width(a.currentCall.label(),12,400);
    if(dc)ReleaseDC(a.callPanel,dc);
}
inline RECT clockRect(const App& a){return rc(lead+a.peerWidth+spacing,0,a.clockWidth,height);}
// Draw both handsets from the same curved path. Supersample only these
// small buttons, so the glyphs do not depend on an icon font or emoji.
inline void button(const App& a,const DRAWITEMSTRUCT& d){
    const bool hang=d.CtlID==Hang,pressed=d.itemState&ODS_SELECTED,disabled=d.itemState&ODS_DISABLED;
    auto p=palette(a);
    COLORREF color=disabled?p.border:hang?(pressed?RGB(181,28,46):RGB(219,48,65)):
        (pressed?RGB(0,118,68):RGB(0,158,89));
    COLORREF glyph=white;
    if(a.panelContrast){
        color=GetSysColor(disabled?COLOR_GRAYTEXT:pressed?COLOR_HIGHLIGHT:COLOR_WINDOWTEXT);
        glyph=GetSysColor(pressed?COLOR_HIGHLIGHTTEXT:COLOR_WINDOW);
    }
    auto dc=d.hDC;
    int w=d.rcItem.right,h=d.rcItem.bottom;
    if(w<=0||h<=0)return;
    auto mem=CreateCompatibleDC(dc);
    auto bmp=mem?CreateCompatibleBitmap(dc,w*4,h*4):nullptr;
    if(!bmp){
        if(mem)DeleteDC(mem);
        Canvas c{dc};c.box(d.rcItem,color,diameter/2);
        c.text(hang?L"挂":L"接",0,0,diameter,diameter,13,glyph,600,DT_CENTER);
        return;
    }
    auto old=SelectObject(mem,bmp);
    int state=SaveDC(mem);
    SelectObject(mem,GetStockObject(NULL_PEN));SelectObject(mem,GetStockObject(DC_BRUSH));
    SetDCBrushColor(mem,p.base);Rectangle(mem,0,0,w*4+1,h*4+1);
    SetDCBrushColor(mem,color);Ellipse(mem,0,0,w*4+1,h*4+1);
    SetDCBrushColor(mem,glyph);
    auto mapPoint=[&](double x,double y){
        x-=12;y-=12;
        if(!hang){double t=x;x=(y-t)*.707107;y=-(t+y)*.707107;}
        const auto k=(hang?.59:.67)/24.;
        return POINT{LONG(lround(w*4*(.5+k*x))),LONG(lround(h*4*(.5+k*y)))};
    };
    auto start=mapPoint(0,14);
    BeginPath(mem);MoveToEx(mem,start.x,start.y,nullptr);
    auto curve=[&](double x1,double y1,double x2,double y2,double x3,double y3){
        POINT q[]={mapPoint(x1,y1),mapPoint(x2,y2),mapPoint(x3,y3)};
        PolyBezierTo(mem,q,3);
    };
    curve(0,9,6,6.5,12,6.5);curve(18,6.5,24,9,24,14);
    curve(24,16,23,17,21.5,16.5);curve(20,16,17,15,17,14);
    curve(17,13,17.5,12,16,11.5);curve(14,10.5,10,10.5,8,11.5);
    curve(6.5,12,7,13,7,14);curve(7,15,4,16,2.5,16.5);curve(1,17,0,16,0,14);
    CloseFigure(mem);EndPath(mem);FillPath(mem);
    int saved=SaveDC(dc);SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
    StretchBlt(dc,0,0,w,h,mem,0,0,w*4,h*4,SRCCOPY);
    RestoreDC(dc,saved);
    RestoreDC(mem,state);SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
}
inline LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams);
    auto a=(App*)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(!a)return DefWindowProcW(h,m,w,l);
    switch(m){
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_NCHITTEST:{
        POINT pt{short(LOWORD(l)),short(HIWORD(l))};ScreenToClient(h,&pt);
        return ChildWindowFromPointEx(h,pt,CWP_SKIPINVISIBLE)==h?HTCAPTION:HTCLIENT;}
    case WM_CLOSE:return 0;
    case WM_ERASEBKGND:return 1;
    case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:case WM_DISPLAYCHANGE:case WM_SETTINGCHANGE:
        if(h==a->callPanel)a->syncPanel();
        return 0;
    case WM_COMMAND:
        if(h==a->callPanel&&HIWORD(w)==BN_CLICKED&&(LOWORD(w)==Answer||LOWORD(w)==Hang)&&
           (HWND)l==GetDlgItem(h,LOWORD(w))&&IsWindowEnabled((HWND)l))
            a->panelCommand(LOWORD(w));
        return 0;
    case WM_TIMER:
        if(w==1&&a->connectedAt){
            if(!a->longClock&&GetTickCount64()-a->connectedAt>=3600000)a->syncPanel();
            else{auto r=clockRect(*a);InvalidateRect(h,&r,FALSE);}
        }
        if(w==2&&!a->modal){
            KillTimer(h,2);
            a->drain();
        }
        return 0;
    case WM_DRAWITEM:button(*a,*(DRAWITEMSTRUCT*)l);return TRUE;
    case WM_PRINTCLIENT:a->drawPanel((HDC)w);return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        auto r=ps.rcPaint;int cx=r.right-r.left,cy=r.bottom-r.top;
        if(cx>0&&cy>0){
            auto back=CreateCompatibleDC(dc);
            auto bmp=CreateCompatibleBitmap(dc,cx,cy);
            if(back&&bmp){
                auto old=SelectObject(back,bmp);SetViewportOrgEx(back,-r.left,-r.top,nullptr);
                a->drawPanel(back);
                BitBlt(dc,r.left,r.top,cx,cy,back,r.left,r.top,SRCCOPY);
                SelectObject(back,old);
            }else a->drawPanel(dc);
            if(bmp)DeleteObject(bmp);
            if(back)DeleteDC(back);
        }
        EndPaint(h,&ps);return 0;}
    case WM_NCDESTROY:
        if(h==a->callPanel)a->callPanel=nullptr;
        SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
    }
    return DefWindowProcW(h,m,w,l);
}
inline HWND create(App* app){
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=proc;wc.lpszClassName=className;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return nullptr;
    auto h=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,className,L"DJI 4G 通话",
        WS_POPUP|WS_CLIPCHILDREN,0,0,0,0,nullptr,nullptr,instance,app);
    if(!h)return nullptr;
    for(int id:{Answer,Hang}){
        if(!CreateWindowExW(0,L"BUTTON",id==Answer?L"接听":L"挂断",WS_CHILD|BS_OWNERDRAW,
            0,0,0,0,h,(HMENU)(INT_PTR)id,instance,nullptr)){
            DestroyWindow(h);return nullptr;
        }
    }
    return h;
}
}
void App::panelButtons(){
    if(!callPanel)return;
    bool allow=!quitting&&!callActing&&!queuedCallAction;
    EnableWindow(GetDlgItem(callPanel,Answer),allow&&currentCall.status==4&&!ringAcknowledged);
    EnableWindow(GetDlgItem(callPanel,Hang),allow&&currentCall.status>=0);
}
void App::updateRinger(){
    if(!listening||!ringEnabled||quitting||currentCall.status!=4||ringAcknowledged||callActing||queuedCallAction||!worker.joinable()){
        ringer.stop();return;
    }
    if(ringer.active())return;
    // A saved output may have been unplugged. Never route a ringtone to
    // the modem's own uplink, or change the user's choice for phone calls.
    AudioPorts found;found.find();
    W target=selectedSpeaker;
    auto item=find(found.playIds.begin(),found.playIds.end(),target);
    if(item==found.playIds.end()){
        target=preferredEndpoint(false,found.playIds);
        item=find(found.playIds.begin(),found.playIds.end(),target);
    }
    if(item==found.playIds.end()||!ringer.start(found.play[item-found.playIds.begin()]))
        note=L"未能播放来电铃声，请检查扬声器";
}
void App::closePanel(){
    ringer.stop();
    if(callPanel)DestroyWindow(callPanel);
    callPanel=nullptr;connectedAt=0;callActing=false;ringAcknowledged=false;
    panelName.clear();panelNumber.clear();
}
void App::syncPanel(bool restart){
    if(restart||quitting||currentCall.status<0)closePanel();
    if(quitting||currentCall.status<0)return;
    if(currentCall.ringing()&&!listening){
        ringer.stop();
        if(callPanel)ShowWindow(callPanel,SW_HIDE);
        return;
    }
    bool ring=currentCall.status==4;
    bool fresh=!callPanel;
    if(fresh)callPanel=callui::create(this);
    updateRinger();
    if(!callPanel)return;
    callui::readTheme(*this);
    panelNumber=currentCall.number;
    panelName=book.name(panelNumber);
    if(panelNumber.empty())panelNumber=L"未知号码";
    if(!connectedAt&&currentCall.status==0){
        connectedAt=GetTickCount64();
        SetTimer(callPanel,1,1000,nullptr);
    }
    callui::measure(*this);
    const int hangAt=callui::lead+peerWidth+callui::spacing+clockWidth+callui::gap;
    panelWidth=hangAt+callui::diameter+callui::inset;
    auto place=[&](int id,int x){
        auto b=GetDlgItem(callPanel,id);
        int size=px(callui::diameter);
        MoveWindow(b,px(x),px(callui::inset),size,size,FALSE);
        auto circle=CreateEllipticRgn(-1,-1,size+2,size+2);
        if(circle&&!SetWindowRgn(b,circle,FALSE))DeleteObject(circle);
        ShowWindow(b,SW_SHOWNA);
    };
    if(ring)place(Answer,hangAt-callui::gap-callui::diameter);
    else ShowWindow(GetDlgItem(callPanel,Answer),SW_HIDE);
    place(Hang,hangAt);
    panelButtons();
    RECT pos{};GetWindowRect(callPanel,&pos);
    int w=px(panelWidth),h=px(callui::height);
    MONITORINFO info{sizeof info};
    GetMonitorInfoW(MonitorFromWindow(fresh?window:callPanel,MONITOR_DEFAULTTONEAREST),&info);
    RECT desk=info.rcWork;
    int x=fresh?desk.right-w-px(20):pos.right-w,y=fresh?desk.top+px(20):pos.top;
    x=max(int(desk.left),min(x,int(desk.right)-w));y=max(int(desk.top),min(y,int(desk.bottom)-h));
    SetWindowPos(callPanel,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE);
    auto region=CreateRoundRectRgn(0,0,w+1,h+1,h,h);
    if(region&&!SetWindowRgn(callPanel,region,FALSE))DeleteObject(region);
    SetWindowTextW(callPanel,(L"DJI 4G · "+currentCall.label()).c_str());
    RedrawWindow(callPanel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    if(worker.joinable())ShowWindow(callPanel,SW_SHOWNOACTIVATE);
}
void App::drawPanel(HDC dc){
    using namespace callui;
    Canvas c{dc};auto colors=palette(*this);
    c.fill(0,0,panelWidth,callui::height,colors.base);
    auto shape=CreateRoundRectRgn(0,0,px(panelWidth)+1,px(callui::height)+1,px(callui::height),px(callui::height));
    if(shape){
        SetDCBrushColor(dc,colors.border);
        FrameRgn(dc,shape,(HBRUSH)GetStockObject(DC_BRUSH),1,1);DeleteObject(shape);
    }
    if(panelName.empty())c.text(panelNumber,lead,0,peerWidth,callui::height,14,colors.primary,600);
    else{
        c.text(panelName,lead,4,peerWidth,21,14,colors.primary,600);
        c.text(panelNumber,lead,24,peerWidth,18,12,colors.secondary);
    }
    if(currentCall.status!=4){
        auto label=connectedAt?elapsed(connectedAt,GetTickCount64()):currentCall.label();
        c.text(label,lead+peerWidth+spacing,0,clockWidth,callui::height,connectedAt?13:12,
               colors.primary,connectedAt?600:400,DT_CENTER);
    }
}
void App::panelCommand(int id){
    if(quitting||callActing||queuedCallAction||currentCall.status<0||
       (id==Answer&&currentCall.status!=4)||(id!=Answer&&id!=Hang))return;
    // Rejecting a call on a cold tray startup needs no main window controls.
    // Answering needs the audio selectors, but never shows the main window.
    if(!initialized&&(id==Answer||modal||busy)){init();updateSms();}
    if(modal||busy){
        queuedCallAction=id;queuedParty=currentCall;
        if(modal)SetTimer(callPanel,2,250,nullptr);
        if(testing)cancelTest=true;
        ringer.stop();panelButtons();
        return;
    }
    voiceAction(id,0);
}
