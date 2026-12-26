// Isolated test window. No tray, USB worker, calls or microphone capture.
#define wWinMain RealClient
#include "../native/main.cpp"
#undef wWinMain
static LRESULT CALLBACK fixture(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_CREATE)return 0;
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
    if(m==WM_COMMAND&&w!=Overview&&w!=Options&&w!=Batch&&w!=MarkAll&&w!=People&&w!=Priority&&w!=DeviceTests&&w!=Optimize&&w!=LiveGraph&&w!=Leader&&w!=Sms&&w!=Compose&&w!=Voice&&w!=Diagnostics&&w!=Air&&w!=Network)return 0;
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
    s.reg=L"本地注册";s.attached=L"已附着";s.fw=L"Fixture";s.usbnet=L"3";s.lock.status=0;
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
    auto f=pcm();
    printf("USB pair %d, 8kHz format query (0 = OK):\n",int(a.ports.usb()));
    for(int i=0;i<int(waveInGetNumDevs());i++)printf("Input %d: %d\n",i,int(waveInOpen(nullptr,i,&f,0,0,WAVE_FORMAT_QUERY)));
    for(int i=0;i<int(waveOutGetNumDevs());i++)printf("Output %d: %d\n",i,int(waveOutOpen(nullptr,i,&f,0,0,WAVE_FORMAT_QUERY)));
    ShowWindow(h,SW_SHOWNOACTIVATE);UpdateWindow(h);
    fflush(stdout);
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0)DispatchMessageW(&m);
    return 0;
}