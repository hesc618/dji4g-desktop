#pragma once
#include "window.hpp"
void App::paintList(const DRAWITEMSTRUCT& d){
    if(d.itemID==UINT(-1))return;
    bool active=d.itemState&ODS_SELECTED;
    W title,sub,badge;
    if(d.CtlID==Queue){
        if(d.itemID>=priorities.size())return;
        auto a=priorities[d.itemID];
        title=a.band?L"LTE  "+a.label():L"EARFCN  "+to_wstring(a.f)+(a.p>=0?L"    ·    PCI  "+to_wstring(a.p):L"");
        sub=int(d.itemID)==activeAim?L"监测中":int(d.itemID)==retainedAim?L"锁定已保留 · 监测暂停":a.band?L"频段":a.p<0?L"同频小区":L"指定小区";
        badge=to_wstring(d.itemID+1);
    }else{
        if(d.itemID>=rows.size())return;
        auto& p=(recents?book.recent:book.people).at(rows[d.itemID]);
        title=personLabel(p.phone);sub=recents?p.name+L"    "+p.phone:p.phone;
        badge=title.empty()?L"?":title.substr(0,1);
    }
    int old=SaveDC(d.hDC);
    SetViewportOrgEx(d.hDC,d.rcItem.left,d.rcItem.top,nullptr);
    Canvas c{d.hDC};int w=MulDiv(d.rcItem.right-d.rcItem.left,96,dpi);
    c.fill(0,0,w,49,white);if(active)c.fill(2,1,w-4,47,RGB(224,246,241),8);
    c.fill(10,10,29,29,active?accent:RGB(230,244,241),15);
    c.text(badge,10,10,29,29,13,active?white:accent,600,DT_CENTER);
    c.text(title,51,3,w-59,23,14,active?accent:ink,600);
    c.text(sub,51,25,w-59,20,12,muted);
    RestoreDC(d.hDC,old);
}
void App::drawButton(const DRAWITEMSTRUCT& d){
    int id=d.CtlID;
    bool menu=id<=Options||id==Air||id==Diagnostics||id==Voice||id==Optimize||id==People,active=id==tab,disabled=d.itemState&ODS_DISABLED,down=d.itemState&ODS_SELECTED;
    bool primary=id==GuideDone||(id==GuideUsb&&pc.state()==pcsetup::State::NeedsDriver)||
        ((id==GuidePhone||id==VoiceGuide)&&!route.preparing()&&route.missingPackages())||
        (id==RingEnabled&&ringEnabled)||(id==VoiceAuto&&route.automatic)||(id==Directory&&!recents)||(id==Recents&&recents)||id==ToDial||id==SavePerson||id==RunPlan||(id==Batch&&batch)||id==ClipStart||id==TestBeep||id==PlayClip||id==DeviceTests||(id==LiveGraph&&!ranking)||(id==Leader&&ranking)||id==Begin||id==Mark||id==Dial||id==Answer||(id==Mute&&micMuted)||id==Refresh||id==Compose||id==Reply||id==Send||(id==LoadAll&&showAll)||(id==LoadRead&&!showAll)||id==SetMode||id==SetApn||(id==Auto&&autoRead)||(id==Launch&&autoStart);
    int w=MulDiv(d.rcItem.right,96,dpi),h=MulDiv(d.rcItem.bottom,96,dpi);
    Canvas c{d.hDC};
    c.box(d.rcItem,menu?nav:id<=Export||id==Guide||id==GuideDone?bg:white);
    auto label=get(id);
    auto chevron=[&](COLORREF color){
        auto pen=CreatePen(PS_SOLID,max(1,px(2)),color);
        auto old=SelectObject(d.hDC,pen);
        POINT v[]={{px(w-24),px(h/2-2)},{px(w-19),px(h/2+3)},{px(w-14),px(h/2-2)}};
        Polyline(d.hDC,v,3);SelectObject(d.hDC,old);DeleteObject(pen);
    };
    if(picker(id)){
        c.box(d.rcItem,disabled?bg:white,8,down?accent:RGB(189,208,218));
        c.text(label,13,0,w-49,h,14,disabled?muted:ink);
        chevron(disabled?muted:accent);
    }else if(id>=FirstBand){
        bool on=hasBand(selectedBands,id-FirstBand);
        c.box(d.rcItem,on?RGB(218,245,237):white,8,on?RGB(91,185,159):faint);
        c.text(label,0,0,w,h,14,on?accent:muted,on?600:400,DT_CENTER);
    }else if(menu){
        if(active||down)c.box(d.rcItem,RGB(31,67,79),10);
        COLORREF color=active?mint:RGB(193,211,221);
        HGDIOBJ old=SelectObject(d.hDC,GetStockObject(DC_PEN));
        SetDCPenColor(d.hDC,color);
        auto line=[&](int x,int y,int u,int v){MoveToEx(d.hDC,px(x),px(y),nullptr);LineTo(d.hDC,px(u),px(v));};
        if(id==Overview)for(int i:{18,28})for(int j:{14,24})c.fill(i,j,7,7,color,2);
        else if(id==Sms){
            c.fill(17,15,19,15,color,3);c.fill(18,16,17,13,active?RGB(31,67,79):nav,2);
            SetDCPenColor(d.hDC,color);line(18,16,26,23);line(26,23,35,16);
        }else if(id==Network){
            for(int i=0;i<3;i++){SetDCPenColor(d.hDC,color);line(17,15+7*i,36,15+7*i);c.fill(i==1?28:20,13+7*i,5,5,color,2);}
        }else if(id==Optimize){
            line(16,30,23,19);line(23,19,29,24);line(29,24,37,13);line(29,13,37,13);line(37,13,37,21);
        }else if(id==People){
            c.fill(21,10,11,11,color,6);c.fill(16,24,21,10,color,5);
        }else if(id==Voice){
            c.text(L"☎",14,0,25,h,19,color,400,DT_CENTER);
        }else if(id==Air)c.bars(16,10,color);
        else if(id==Diagnostics){
            line(15,22,21,22);line(21,22,25,13);line(25,13,29,31);line(29,31,33,22);line(33,22,39,22);
        }else{
            c.fill(17,13,18,18,color,9);c.fill(19,15,14,14,active?RGB(31,67,79):nav,7);c.fill(24,20,5,5,color,3);
        }
        SelectObject(d.hDC,old);
        c.text(label,50,0,w-55,h,15,color,active?600:400);
        if(id==Sms&&newCount){c.fill(113,11,31,23,accent,11);c.text(newCount>99?L"99+":to_wstring(newCount),113,11,31,23,12,white,600,DT_CENTER);}
    }else{
        c.box(d.rcItem,disabled?RGB(236,241,244):down?RGB(22,89,89):primary?accent:white,8,
            primary&&!disabled?CLR_INVALID:RGB(207,220,227));
        c.text(label,0,0,w-(hasMenu(id)?22:0),h,id>=Pad&&id<Optimize?19:13,disabled?RGB(140,158,169):primary||down?white:(id==DeletePerson||id==ForgetCalls||id==TestStop||id==CancelTest||id==RemoveSms||id==ExitApp||id==Hang)?RGB(176,64,55):ink,550,DT_CENTER);
    }
    if(hasMenu(id)&&!picker(id))chevron(disabled?muted:down?white:id==RemoveSms?RGB(176,64,55):accent);
    if((d.itemState&ODS_FOCUS)&&!(d.itemState&ODS_NOFOCUSRECT)){
        auto r=rc(4,4,w-8,h-8);DrawFocusRect(d.hDC,&r);
    }
}
void App::paint(Canvas c){
    c.fill(0,0,width,height,bg);
    c.fill(0,0,side,height,nav);
    c.fill(24,35,41,41,accent,12);c.bars(33,44,white);
    c.text(L"DJI 4G",77,28,102,34,22,white,700);
    c.text(L"一代模块",78,60,98,20,12,RGB(157,186,202));
    c.fill(24,587,136,1,RGB(47,69,85));
    c.fill(25,612,8,8,s.time.empty()?RGB(153,172,180):mint,4);
    c.text(s.time.empty()?L"等待模块":s.model+L"   ·   USB",43,600,134,31,13,white);
    W title=tab==People?L"联系人与通话":tab==Optimize?L"信号优化中心":tab==Overview?L"设备概览":tab==Sms?L"SIM 与短信":tab==Voice?(testOpen?L"通话设备测试":L"电话"):tab==Network?L"网络设置":tab==Air?L"频段与小区":tab==Diagnostics?L"诊断与恢复":L"偏好设置";
    c.text(guide?L"使用引导":title,215,23,300,43,25,ink,700);
    c.text(guide?L"连接一代 4G 模块，按需启用通话。":s.time.empty()?L"等待连接":s.link.route+L"    ·    "+s.time+L" 更新",216,67,516,20,12,muted);
    if(tab==People)peoplePage(c);
    else if(tab==Optimize)optimizerPage(c);
    else if(tab==Overview&&guide){guidePage(c);}
    else if(tab==Overview){
        c.card(215,103,752,173);
        int rsrp=_wtoi(s.signal[0].c_str());
        int level=!rsrp?0:rsrp>=-90?4:rsrp>=-100?3:rsrp>=-110?2:1;
        c.bars(239,127,accent,level);
        c.text(s.tech,273,123,144,29,15,accent,600);
        c.text(s.carrier,237,161,187,41,26,ink,700);
        c.text(s.band+(s.channel.empty()?L"":L"  ·  "+s.channel),239,210,191,24,13,muted);
        c.text(s.reg+L"   "+s.attached,239,234,196,22,12,muted);
        c.fill(428,125,1,127,faint);
        c.text(L"↓  下载",454,116,92,26,13,accent,600);c.text(L"↑  上传",636,116,92,26,13,blue,600);
        c.text(L"最近 60 秒",826,121,115,24,12,muted,400,DT_RIGHT);
        auto v=rates.hist.empty()?make_pair(0.,0.):rates.hist.back();
        c.text(rates.hist.empty()?L"—":amount(v.first)+L"/s",453,138,177,33,21,ink,600);
        c.text(rates.hist.empty()?L"—":amount(v.second)+L"/s",635,138,195,33,21,ink,600);
        rates.plot(c);
        const W names[]={L"RSRP",L"RSRQ",L"RSSI",L"SINR"};
        for(int j=0;j<4;j++){
            int x=215+j*191;
            c.card(x,291,179,95);
            c.text(names[j],x+19,304,130,23,13,muted,500);
            c.text(s.signal[j],x+18,328,85,40,25,ink,650);
            c.text(j==3?L"原值":j==1?L"dB":L"dBm",x+95,336,63,28,13,muted,400,DT_RIGHT);
        }
        c.card(215,402,370,192);c.card(598,402,369,192);
        c.text(L"模块信息",236,414,310,34,16,ink,600);
        c.row(L"固件",s.fw,236,455,326);
        c.row(L"SIM 卡",s.sim,236,486,326);
        c.row(L"网络制式",s.modeText(),236,517,326);
        c.row(L"短信存储",s.storage,236,548,326);
        c.text(L"数据连接",619,414,295,34,16,ink,600);
        c.row(L"网卡",s.link.name+(s.link.up?L"   ·   在线":L""),619,455,326);
        c.row(L"IPv4 地址",s.link.ip,619,486,326);
        c.row(L"网关",s.link.gateway,619,517,326);
        c.row(L"累计收发",amount(rates.rx)+L"  /  "+amount(rates.tx),619,548,326);
    }else if(tab==Voice){voicePage(c);
    }else if(tab==Sms){
        paintSms(c);
    }else if(tab==Network){
        c.card(215,103,752,171);
        c.text(L"蜂窝网络制式",238,119,320,31,17,ink,600);
        c.text(L"当前   "+s.modeText(),238,151,330,27,13,accent);
        c.text(recovery?L"保留了配置，请到「频段与小区 → 优先级」核对。":L"切换制式可能暂时断网，保存后自动核对。",238,233,375,24,13,muted);
        c.row(L"USB 模式",s.usbnet==L"3"?L"RNDIS  ·  3":s.usbnet,654,133,281);
        c.row(L"管理端口",s.time.empty()?L"—":L"MI_04  ·  WinUSB",654,167,281);
        c.row(L"当前频段",s.band,654,201,281);
        c.card(215,291,752,305);
        c.text(L"数据接入点",238,308,350,32,17,ink,600);
        c.text(L"连接配置",238,350,218,26,13,muted);
        c.text(L"APN",496,350,175,26,13,muted);
        c.fill(492,381,267,39,white,6,faint);
        c.text(currentCall.status>=0?L"通话期间暂停修改网络。":recovery?L"保留配置期间暂停写入，恢复后可编辑接入点。":L"保存时保留 IP 类型。激活中的连接可能拒绝修改。",238,433,639,26,13,muted);
        c.fill(238,474,699,1,faint);
        W active,idle;
        for(auto& p:s.list)(p.active?active:idle)+=wide(p.cid+"  "+p.apn+"       ");
        c.text(L"已激活",238,488,90,31,13,accent);
        c.text(active,341,488,589,31,14);
        c.text(L"未激活",238,526,90,31,13,muted);
        c.text(idle,341,526,589,31,14);
    }else if(tab==Air&&orderOpen)priorityPage(c);
    else if(tab==Air){
        c.card(215,103,752,226);
        c.text(L"LTE 频段",238,114,142,34,17,ink,600);
        c.text(L"已选 "+to_wstring(bands(selectedBands).size())+L" 个     ·     当前 "+s.band,390,117,335,31,13,accent);
        c.text(L"生效掩码    "+wide(s.mask),239,272,419,25,13,ink);
        c.text(recovery?planLabel()+L"  ·  在右上角「优先级」中管理":L"恢复值来自本机首次读取的频段配置",239,298,420,20,12,muted);
        c.card(215,343,752,253);
        c.text(L"LTE 小区",238,353,135,31,17,ink,600);
        c.text(L"锁定状态    "+s.lock.label(),422,354,514,28,14,accent,500,DT_RIGHT);
        c.text(L"频点  EARFCN",239,432,189,28,12,muted);
        c.text(L"小区  PCI",458,432,123,28,12,muted);
        c.fill(239,467,198,36,white,8,faint);c.fill(458,467,141,36,white,8,faint);
        c.text(recovery?L"配置保留中，暂停编辑":L"添加后在右上角调整顺序",736,532,203,36,13,accent,500,DT_RIGHT);
    }else if(tab==Diagnostics){
        c.card(215,103,752,156);
        c.text(L"短信与来电",239,120,149,34,17,ink,600);
        c.text(watchLabel,392,120,248,34,14,accent,600);
        c.text(L"事件上报    "+s.cnmi+L"      "+s.urc,239,173,682,25,14,ink);
        c.text(L"最近来信    "+lastSms+(autoBody?L"     ·     取正文可能将短信标为已读":L"     ·     只通知，不读取正文"),239,207,516,26,13,muted);
        c.card(215,275,752,321);
        c.text(L"网络与管理口",239,292,345,31,17,ink,600);
        c.row(L"USB 模式",s.usbnet==L"3"?L"RNDIS":s.usbnet,239,334,315);
        c.row(L"制式",s.modeText(),239,369,315);
        c.row(L"CSQ",s.csq,239,404,315);
        c.row(L"网卡 MTU",to_wstring(s.link.mtu),239,439,315);
        c.row(L"小区锁",s.lock.label(),603,334,332);
        c.row(L"频段掩码",wide(s.mask),603,369,332);
        c.row(L"注册",s.reg,603,404,332);
        c.row(L"默认出口",s.link.route,603,439,332);
        c.text(L"重连只重新打开管理口。恢复自动制式不会清除频段或小区锁，解锁请到「频段与小区」。",239,480,699,29,13,muted);
    }else if(credits){
        c.card(215,103,752,367);
        c.text(L"参考与致谢",239,123,641,35,18,ink,650);
        c.text(L"感谢这些作者和社区公开实现、记录实测结果，也感谢每一位参与验证的用户。",239,165,689,26,13,muted);
        auto row=[&](int y,LPCWSTR project,LPCWSTR why){
            c.fill(239,y,699,1,faint);
            c.text(project,239,y+9,328,29,14,ink,600);
            c.text(why,573,y+9,365,29,13,muted);
        };
        row(204,L"moluncn / MaVo",L"模块端语音组件和 PCM 桥接程序");
        row(254,L"Genymobile / scrcpy   ·   Android",L"Windows 版 ADB 连接工具的下载来源");
        row(304,L"kenneth-mid / CellBridge-for-b",L"每通电话重建音频会话的经验");
        row(354,L"SheldonJoO / DJiPhone-Kit",L"语音通道状态和通话过程的检查");
        row(404,L"LLVM-MinGW   ·   WiX Toolset",L"Windows 原生编译工具和安装包制作");
        c.card(215,479,752,117);
        c.text(L"DJI 4G Desktop   ·   MIT",239,495,380,35,16,ink,600);
        c.text(L"第三方组件遵循各自许可。完整列表可离线查看。",239,533,381,27,13,muted);
    }else{
        c.card(215,103,752,213);
        c.text(L"登录后在托盘启动",239,133,461,33,16,ink,600);
        c.text(L"仅当前 Windows 用户生效。单击托盘图标打开窗口。",239,167,546,28,13,muted);
        c.fill(239,207,697,1,faint);
        c.text(L"窗口打开时自动读取",239,216,461,33,16,ink,600);
        c.text(L"每 15 秒更新。隐藏后暂停刷新，已启用的通知与优先级监测继续运行。",239,251,552,28,13,muted);
        c.card(215,332,752,131);
        c.text(L"配置备份",239,355,398,33,16,ink,600);
        c.text(L"修改制式、APN、频段或小区前自动保存，不含短信。",239,392,484,30,13,muted);
        c.card(215,479,752,117);
        c.text(L"DJI 4G   ·   2.9.0",239,495,400,35,16,ink,600);
        c.text(L"Windows x64   ·   退出后停止托盘常驻",239,533,380,26,13,muted);
    }
    c.text(guide?L"可随时在「设备概览」重新打开使用引导。":note,217,604,tab==Optimize?(hasReport?451:615):747,32,13,muted);
}
