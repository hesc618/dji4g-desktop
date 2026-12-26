// Isolated test window. No tray, USB worker, calls or microphone capture.
#define wWinMain RealClient
#include "../native/main.cpp"
#undef wWinMain
static LRESULT CALLBACK fixture(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_CREATE)return 0;
    if(m==WM_APP+74){
        auto& a=*reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(a.callPanel)ShowWindow(a.callPanel,SW_HIDE);
        a.bookOK=false;
        a.callState({w%3==1?0:4,w%3==2?L"":L"12345",true});
        if(!a.callPanel)return 0;
        if(w%3==1&&GetTickCount64()>83000)a.connectedAt=GetTickCount64()-83000;
        a.panelDark=w>=3;a.panelContrast=false;
        RedrawWindow(a.callPanel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        SetWindowPos(a.callPanel,nullptr,-6400,-6400,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
        ShowWindow(a.callPanel,SW_SHOWNOACTIVATE);UpdateWindow(a.callPanel);
        return LRESULT(a.callPanel);
    }
    if(m==WM_APP+71){
        auto& a=*reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!a.testOpen)return 0;
        a.usbPage=true;
        a.usbResults={{UsbExclusive,16000,16800,0,0,2000},{UsbShared,16080,16240,1,0,2000},
                      {UsbWinMM,16160,15520,1,0,2000}};
        a.sound.status=L"已完成，实际听感需在通话中确认";a.testControls();a.redraw();
        return 0;
    }
    if(m==WM_APP+72){
        auto& a=*reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        const W parts[]={L"本月流量使用提醒\n\n",L"您的套餐剩余流量为 12.6 GB，",L"使用情况可在营业厅查询。"};
        if(a.tab!=Sms||a.sms.size()!=3)return 0;
        auto first=a.sms.front();a.sms.erase(a.sms.begin());
        for(int i:{2,0,1}){
            auto p=first;p.ref=17;p.total=3;p.seq=i+1;p.body=parts[i];p.parts={{"ME",to_string(10+i),hex2(40+i)}};
            a.sms.insert(a.sms.begin(),p);
        }
        a.capacity=L"ME    5 / 23";a.updateSms();return 0;
    }
    if(m==WM_APP+70){
        auto& app=*reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!app.testOpen)return 0;
        auto& s=app.sound;
        s.phase=SoundTest::Recording;
        for(int i=0;i<125;i++){
            short frame[320]{};
            double level=abs(sin(.16*i)*cos(.067*i));
            for(int j=0;j<320;j++)frame[j]=short(21000*level*sin(.28*j));
            s.append(frame,320);
        }
        s.end();s.status=SoundTest::feedback(s.clipPeak);app.testControls();app.redraw();
        return 0;
    }
    if(m==WM_CLOSE){DestroyWindow(h);return 0;}
    if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
    if(m==WM_COMMAND&&w!=Credits&&w!=Guide&&w!=RouteHelp&&w!=Overview&&w!=Options&&w!=Batch&&w!=MarkAll&&w!=People&&w!=Priority&&w!=DeviceTests&&w!=Optimize&&w!=LiveGraph&&w!=Leader&&w!=Sms&&w!=Compose&&w!=Voice&&w!=Diagnostics&&w!=Air&&w!=Network)return 0;
    if(m==WM_COMMAND&&w==DeviceTests){
        auto& a=*reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!a.testOpen){
            a.testOpen=true;a.voiceAdvanced=false;
            for(auto [i,ctrl]:a.ctl)if(i>=CallNum&&i<Optimize)a.visible(i,false);
            a.sound.status=L"选择输入和输出设备，开始测试";
            a.voiceControls();a.redraw();return 0;
        }
    }
    return wndProc(h,m,w,l);
}
int main(){
    SetProcessDPIAware();dpi=110;
    App a;
    auto inst=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.lpfnWndProc=fixture;wc.hInstance=inst;wc.lpszClassName=L"DJI4G.Preview";
    if(!RegisterClassW(&wc))return 1;
    auto h=CreateWindowW(wc.lpszClassName,L"UI fixture",WS_POPUP|WS_CLIPCHILDREN,-5000,-5000,px(width),px(height),nullptr,nullptr,inst,&a);
    if(!h)return 2;
    a.init();a.modal=true;a.recovery=false;a.ranking=false;
    State s;
    s.sim=L"已就绪";s.phone=L"+12025550123";s.model=L"QDC507";s.ready=true;s.mode=3;
    s.time=L"19:43:25";s.storage=L"ME    4 / 23";s.format=L"PDU";s.link.route=L"IPv4 + IPv6    WLAN";
    s.mask=s.original="42000001E20B0E18DF";s.band=L"LTE BAND 3";s.lock.action=0;
    s.cells={{1300,43,L"-107",L"-12",true},{1300,35,L"-111",L"-14"},{1350,43,L"-109",L"-8"},{1400,35,L"-116",L"-9"}};
    s.carrier=L"示例运营商";s.channel=L"1300";s.tech=L"FDD LTE";s.signal={L"-95",L"-9",L"-62",L"21"};
    s.reg=L"本地注册";s.attached=L"已附着";s.fw=L"QDC507 示例固件";s.usbnet=L"3";s.lock.status=0;
    s.link.name=L"模块网卡";s.link.up=true;s.link.ip=L"192.0.2.2";s.link.gateway=L"192.0.2.1";
    s.list={{"1","IPV4V6","demo",true},{"3","IP","example"}};
    auto j=make_unique<Job>();j->gotState=true;j->state=s;a.finish(std::move(j));
    a.sms={{L"54321",L"2025-01-15 19:36",L"本月流量使用提醒\n\n您的套餐剩余流量为 12.6 GB，使用情况可在营业厅查询。",true},
        {L"12345",L"2025-01-15 18:10",L"预约成功，明天下午见。"},
        {L"54321",L"2025-01-14 09:00",L"欢迎使用移动网络。"}};
    a.sms[0].parts={{"ME","0","A4F8"}};
    a.sms[1].parts={{"ME","1","F8A4"}};a.sms[2].parts={{"ME","2","FF00"}};
    a.book.save(-1,L"示例联系人",L"12345");
    a.priorities={{3},{5},{0,1300,23},{0,1300}};a.updateQueue(0,false);
    a.loaded=true;a.note=L"界面预览   ·   使用模拟数据";a.watchLabel=L"USB 事件监听中";
    a.updateSms();a.page(Sms);
    if(a.selectedMessage!=0||a.get(Detail)!=L"本月流量使用提醒\r\n\r\n您的套餐剩余流量为 12.6 GB，使用情况可在营业厅查询。")return 3;
    a.command(Batch,0);a.command(MarkAll,0);
    if(a.marked.size()!=3||!a.checked(1))return 6;
    a.toggleMark(0);
    if(a.marked.size()!=2||a.checked(0))return 7;
    reverse(a.sms.begin(),a.sms.end());a.updateSms();
    if(a.checked(2)||!a.checked(0))return 8;
    reverse(a.sms.begin(),a.sms.end());a.command(Batch,0);a.updateSms();
    a.page(People);a.openPerson(L"12345");
    if(a.get(PersonName)!=L"示例联系人")return 9;
    a.peopleAction(ToDial,0);
    if(a.tab!=Voice||a.get(CallNum)!=L"12345")return 10;
    a.page(Voice);a.currentCall={4,L""};a.voiceControls();
    if(!IsWindowEnabled(a.ctl[Answer])||IsWindowEnabled(a.ctl[Dial]))return 4;
    a.currentCall={0,L""};a.voiceControls();
    if(IsWindowEnabled(a.ctl[Answer])||!IsWindowEnabled(a.ctl[Hang]))return 5;
    a.currentCall={};a.voiceControls();a.page(Sms);
    auto tick=GetTickCount64();
    for(int i=0;i<60;i++){
        int k=i<30?0:5;
        a.record({3,i<17?1350:1300,43,-108+k+((i*11)%5),-14+(k/2)+int(sin(i*.6)*2),s.time,tick-59000+i*1000});
        if(i==29||i==59)a.positions.push_back(opt::position(a.history));
    }
    a.items[Scope][2]=L"逐小区 · 附近 PCI";a.select(Scope,2);
    a.results={{{0,1300,43},{3,1300,43,-107,-12},{{34.35,7.93,58}}},{{0,1300,35},{3,1300,35,-111,-14},{{17.26,3.57,69}}},{{0,1350,43},{3,1350,43,-109,-8},{{40.26,9.87,54}}},{{0,1400,35},{},{},L"未驻留或未附着"}};
    opt::rankRows(a.results);
    a.testStatus=L"模拟测速结束   ·   原配置已恢复并回读核实";
    a.pc.roots=1;a.pc.management=1;a.pc.path=L"preview";
    a.pc.network=a.pc.vendor=a.pc.composite=a.pc.winusb=a.pc.debug6=a.pc.audio7=a.pc.adbDriver=true;
    a.ports={};a.ports.source=1;a.ports.sink=1;a.ports.mic={0};a.ports.play={0};
    a.items[Mic]=a.items[TestIn]=a.ports.micNames={L"麦克风阵列  ·  内置音频"};
    a.items[Speaker]=a.items[TestOut]=a.ports.playNames={L"扬声器  ·  内置音频"};
    for(int id:{Mic,Speaker,TestIn,TestOut})a.select(id,0);
    a.route.automatic=GetEnvironmentVariableW(L"DJI4G_PREVIEW_FIRST_USE",nullptr,0)==0;
    a.route.state=a.route.automatic?0:-1;a.set(CallNum,L"");a.note=L"界面预览   ·   使用模拟数据";
    for(int i=0;i<60;++i)a.rates.hist.emplace_back(950000*(1.6+cos(.18*i))*(1.12+.22*sin(1.8*i)),300000*(1.3+sin(.35*i)));
    a.rates.rx=700000000;a.rates.tx=82000000;
    puts("Synthetic preview ready");
    ShowWindow(h,SW_SHOWNOACTIVATE);UpdateWindow(h);
    fflush(stdout);
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0)DispatchMessageW(&m);
    return 0;
}
