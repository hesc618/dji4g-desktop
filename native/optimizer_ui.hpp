#pragma once
#include "window.hpp"
inline W fieldReportPath(){return home()+L"\\FieldReport\\index.html";}
void App::optimizerInit(){
    button(Optimize,L"信号优化",14,432,157,42);
    button(LiveGraph,L"实时与摆位",484,31,115);
    button(Leader,L"测速与排名",607,31,115);
    button(Mark,L"记录当前摆位",793,382,148);
    button(ClearMarks,L"重置对比",671,382,110);
    button(Scope,L"",239,126,267);
    items[Scope]={L"当前连接 · 不改配置",L"逐频点 · 附近 EARFCN",L"逐小区 · 附近 PCI",L"逐频段 · 已勾选频段"};
    select(Scope,0);
    button(Repeats,L"",518,126,146);items[Repeats]={L"快速 · 1 轮",L"中位数 · 3 轮"};select(Repeats,0);
    button(Begin,L"开始测速",790,126,150);
    button(CancelTest,L"停止并恢复",790,126,150);
    button(RestoreTest,L"恢复原配置",790,126,150);
    button(Previous,L"上一页",781,542,75,32);
    button(Next,L"下一页",865,542,75,32);
    button(SaveResults,L"导出 CSV",841,604,122,32);
    button(FieldReport,L"本机实测报告",684,604,144,32);
    hasReport=GetFileAttributesW(fieldReportPath().c_str())!=INVALID_FILE_ATTRIBUTES;
    recovery=opt::pendingRestore();
    if(recovery){ranking=true;note=testStatus=L"存在待核实的测速配置，请到「信号优化」恢复";}
}
void App::optimizerControls(){
    bool on=tab==Optimize,board=on&&ranking;
    for(int id:{LiveGraph,Leader,SaveResults})visible(id,on);
    visible(FieldReport,on&&hasReport);
    for(int id:{Mark,ClearMarks})visible(id,on&&!ranking);
    for(int id:{Scope,Repeats,Previous,Next})visible(id,board);
    visible(Begin,board&&!testing&&!recovery);
    visible(CancelTest,board&&testing);
    visible(RestoreTest,board&&!testing&&recovery);
    enabled(Begin,(!busy||quietRefresh)&&s.ready&&currentCall.status<0);
    enabled(RestoreTest,(!busy||quietRefresh)&&currentCall.status<0);
    enabled(CancelTest,testing&&!cancelTest&&!recovery);
    enabled(Repeats,!testing&&!recovery);enabled(Scope,!testing&&!recovery);
    enabled(LiveGraph,!testing);
    enabled(Previous,resultPage>0);enabled(Next,(resultPage+1)*5<int(results.size()));
    enabled(ClearMarks,!positions.empty());
    enabled(Mark,!testing&&positions.size()<4);
    enabled(SaveResults,!results.empty()||!positions.empty()||!history.empty());
}
void App::record(opt::Signal v){
    if(!v.tick){v.tick=GetTickCount64();v.time=timestamp();}
    if(!history.empty()&&v.tick>history.back().tick+3500)history.clear();
    history.push_back(std::move(v));
    while(history.size()>60)history.pop_front();
    if(tab==Optimize&&!ranking){
        enabled(SaveResults,true);
        auto area=rc(215,103,752,492);InvalidateRect(window,&area,FALSE);
    }
}
void App::progress(opt::Update u){
    if(!u.text.empty())testStatus=u.text;
    if(applying){if(!u.text.empty()){note=u.text;redraw();}return;}
    if(u.sample.valid())record(u.sample);
    testStep=u.step;
    if(u.finished){
        results.push_back(std::move(u.result));opt::rankRows(results);
        optimizerControls();
    }
    if(tab==Optimize&&ranking)redraw();
}
inline W resultCsv(const vector<opt::Result>& rows,const vector<opt::Position>& pos,const deque<opt::Signal>& hist){
    W out=L"\ufeff类型,目标,时间,频段,EARFCN,PCI,RSRP_dBm,RSRQ_dB,下载_Mbps,上传_Mbps,TCP_ms,有效轮数,状态\r\n";
    auto base=[](const opt::Signal& c){
        if(!c.valid())return c.time+L",,,,";
        return c.time+L","+to_wstring(c.band)+L","+to_wstring(c.f)+L","+to_wstring(c.p)+L",";
    };
    for(auto& v:rows){
        auto r=v.summary();out+=L"测速,"+v.aim.label()+L","+base(v.cell);
        if(v.ok())out+=to_wstring(v.cell.rsrp)+L","+to_wstring(v.cell.rsrq)+L","+opt::fmt(r.down,3)+L","+opt::fmt(r.up,3)+L","+opt::fmt(r.ms);
        else out+=L",,,,";
        out+=L","+to_wstring(v.runs.size())+L","+(v.ok()?L"有效":v.error)+L"\r\n";
        for(size_t i=0;i<v.runs.size();i++){
            auto& r=v.runs[i];
            out+=L"第 "+to_wstring(i+1)+L" 轮,"+v.aim.label()+L","+base(v.cell)+L",,"+
                opt::fmt(r.down,3)+L","+opt::fmt(r.up,3)+L","+opt::fmt(r.ms)+L",1,完成\r\n";
        }
    }
    int i=0;
    for(auto& p:pos)out+=L"摆位,"+W(1,wchar_t('A'+i++))+L","+base(p.cell)+opt::fmt(p.power)+L","+opt::fmt(p.quality)+L",,,,,\r\n";
    for(auto& v:hist)if(v.valid())out+=L"采样,,"+base(v)+to_wstring(v.rsrp)+L","+to_wstring(v.rsrq)+L",,,,,\r\n";
    return out;
}
void App::optimizerAction(int id){
    if(tab!=Optimize)return;
    if(id==LiveGraph||id==Leader){
        if(testing&&id==LiveGraph)return;
        ranking=id==Leader;InvalidateRect(ctl[LiveGraph],nullptr,FALSE);InvalidateRect(ctl[Leader],nullptr,FALSE);
    }else if(id==Mark){
        ensure(positions.size()<4,L"请重置对比后重新记录");
        ensure(!history.empty()&&GetTickCount64()-history.back().tick<2500,L"等待新读数");
        positions.push_back(opt::position(history));
        note=L"摆位 "+W(1,wchar_t('A'+positions.size()-1))+L" 已保存，调整位置后请保持至少 10 秒";
    }else if(id==ClearMarks){positions.clear();note=L"已清除摆位记录";}
    else if(id==FieldReport){
        ensure((INT_PTR)ShellExecuteW(window,L"open",fieldReportPath().c_str(),nullptr,nullptr,SW_SHOW)>32,L"未能打开本地报告");
    }else if(id==SaveResults){
        auto path=home()+L"\\Signal-"+timestamp(true)+L".csv";
        saveFile(path,resultCsv(results,positions,history));note=L"已保存  "+path;
        ShellExecuteW(window,L"open",home().c_str(),nullptr,nullptr,SW_SHOW);
    }else if(id==CancelTest){cancelTest=true;testStatus=L"正在停止，等待当前操作结束…";}
    else if(id==Previous||id==Next){
        resultPage=clamp(resultPage+(id==Next?1:-1),0,max(0,(int(results.size())-1)/5));
    }else if(id==Begin||id==RestoreTest){
        if(busy||testing||modal||quitting)return;
        Job j;j.kind=Task::Speed;
        auto& q=j.survey;q.recover=id==RestoreTest;
        W prompt=L"将核实原模块并恢复上次测速前的制式、频段和小区锁。解锁待生效时会重启模块一次，可能暂时断网。";
        if(!q.recover){
            ensure(!recovery,L"请先核实原配置");
            int scope=sel(Scope);q.rounds=sel(Repeats)==1?3:1;
            q.targets=opt::plan(scope,choices,selectedBands);q.changes=scope!=0;
            ensure(!q.targets.empty(),scope==3?L"请在「频段与小区」勾选候选频段，无需应用":L"未发现 LTE 小区，请刷新");
            W list;
            for(auto& a:q.targets)list+=(list.empty()?L"":L"、")+a.label();
            prompt=L"目标  "+list+L"\n每项 "+to_wstring(q.rounds)+L" 轮，预计净流量 "+
                opt::fmt(q.targets.size()*q.rounds*2.25,2)+L" MiB，另有协议开销。\n通过模块网卡访问 speed.cloudflare.com，上传内容为全零测试数据。\n\n";
            if(q.changes)prompt+=L"将临时写入模块设置，可能断网。请准备备用网络。\n结束或停止后自动恢复并回读，若解锁待生效，会自动重启模块一次。";
            else prompt+=L"仅测试当前连接，不修改模块配置。";
        }
        modal=true;int answer=MessageBoxW(window,prompt.c_str(),L"信号优化中心",MB_OKCANCEL|MB_ICONINFORMATION);
        modal=false;
        if(answer!=IDOK||busy||quitting)return;
        if(!q.recover){results.clear();resultPage=0;}
        if(q.recover)set(CancelTest,L"恢复中…");
        else set(CancelTest,q.changes?L"停止并恢复":L"停止测速");
        testStatus=q.recover?L"核对恢复记录":L"正在核实模块网络";
        testCount=int(q.targets.size());testStep=0;cancelTest=false;testing=true;
        start(std::move(j));return;
    }
    optimizerControls();redraw();
}
inline void signalTrace(Canvas c,const deque<opt::Signal>& points,int x,bool power){
    int w=327,y=196,h=102,lo=power?-130:-20,hi=power?-70:-2;
    COLORREF color=power?accent:blue;
    for(int i=0;i<4;i++){
        c.fill(x,y+i*h/3,w,1,RGB(228,237,241));
        c.text(to_wstring(hi-i*(hi-lo)/3),x-34,y+i*h/3-10,31,20,10,muted,400,DT_RIGHT);
    }
    auto pen=CreatePen(PS_SOLID,max(1,px(2)),color);auto old=SelectObject(c.dc,pen);
    int i=60-int(points.size());const opt::Signal* last=nullptr;
    for(auto& v:points){
        int xx=x+i++*w/59;
        if(!v.valid()){last=nullptr;continue;}
        int yy=y+h-(clamp(power?v.rsrp:v.rsrq,lo,hi)-lo)*h/(hi-lo);
        if(last&&last->same(v))LineTo(c.dc,px(xx),px(yy));
        else {MoveToEx(c.dc,px(xx),px(yy),nullptr);c.fill(xx-3,yy-3,6,6,last?RGB(218,131,50):color,3);}
        if(i==60)c.fill(xx-4,yy-4,8,8,color,4);
        last=&v;
    }
    SelectObject(c.dc,old);DeleteObject(pen);
}
void App::optimizerPage(Canvas c){
    using namespace opt;
    if(!ranking){
        c.card(215,103,752,247);
        Signal v=history.empty()?Signal{}:history.back();
        c.text(L"实时信号",239,116,140,28,17,ink,600);
        c.text(v.valid()?v.label()+L"    ·    "+v.time:L"等待 LTE 信号",403,116,535,28,14,accent,550,DT_RIGHT);
        c.text(L"RSRP   信号强度",239,152,158,28,13,muted);
        c.text(v.valid()?to_wstring(v.rsrp)+L" dBm":L"—",393,146,177,37,21,accent,600,DT_RIGHT);
        c.text(L"RSRQ   信号质量",610,152,158,28,13,muted);
        c.text(v.valid()?to_wstring(v.rsrq)+L" dB":L"—",761,146,179,37,21,blue,600,DT_RIGHT);
        signalTrace(c,history,263,true);signalTrace(c,history,628,false);
        c.text(L"最近 60 次采样    ·    约 1 秒一次    ·    橙点代表小区变化    ·    数值越接近 0 越好",239,311,696,26,12,muted);
        c.card(215,365,752,230);
        c.text(L"天线摆位",239,385,120,29,17,ink,600);
        int n=0;
        for(auto it=history.rbegin();it!=history.rend()&&it->valid()&&v.same(*it)&&n<10&&v.tick-it->tick<=13000;++it)++n;
        c.text(L"同一小区   "+to_wstring(n)+L" / 10",360,385,282,29,13,n==10?accent:muted,550);
        if(positions.empty()){
            c.fill(239,440,700,126,RGB(240,248,247),10);
            c.text(L"先记录原位 A，再移到窗边或转动天线",257,456,663,31,16,ink,600);
            c.text(L"每次移动后保持 10 秒。记录最近 10 次的中位数，最多对比 4 个位置。",257,494,663,24,13,muted);
            c.text(L"优先保留质量不下降、强度提高的摆位。小区变化时请重新建立基准。",257,522,663,24,13,muted);
        }else{
            c.text(L"位置",239,423,58,25,12,muted);
            c.text(L"频点 / PCI",307,423,126,25,12,muted);
            c.text(L"强度",440,423,117,25,12,muted);
            c.text(L"质量",559,423,110,25,12,muted);
            c.text(L"相对 A 的强度 / 质量变化",674,423,260,25,12,muted);
            auto& base=positions[0];
            for(int i=0;i<int(positions.size());i++){
                auto& p=positions[i];int y=452+i*33;
                bool same=p.cell.same(base.cell);
                c.fill(238,y-2,700,1,faint);
                c.text(W(1,wchar_t('A'+i)),248,y,38,30,15,accent,600);
                c.text(to_wstring(p.cell.f)+L" / "+to_wstring(p.cell.p),307,y,126,30,14);
                c.text(fmt(p.power)+L" dBm",440,y,117,30,14);
                c.text(fmt(p.quality)+L" dB",559,y,110,30,14);
                W compare=i==0?L"基准位置":!same?L"小区不同，不可直接比较":delta(p.power-base.power)+L" / "+delta(p.quality-base.quality)+L" dB";
                bool better=same&&p.quality>=base.quality&&p.power>base.power;
                c.text(compare+(better?L"   建议保留":L""),674,y,262,30,13,better?accent:muted,550);
            }
        }
        return;
    }
    c.card(215,103,752,147);
    auto targets=plan(sel(Scope),choices,selectedBands);
    c.text(to_wstring(testing?testCount:int(targets.size()))+L" 项",672,126,106,36,14,accent,600,DT_CENTER);
    W hint=sel(Scope)==3?L"在「频段与小区」勾选需要测试的频段，无需应用。":sel(Scope)==0?L"当前连接只测速，不改配置。":L"按当前和邻区列表逐项测试，临时修改设置，可能断网。";
    c.text(hint+L"每项约 "+fmt(sel(Repeats)?6.75:2.25,2)+L" MiB。",239,171,701,24,13,muted);
    c.text((testing&&testCount?to_wstring(testStep)+L" / "+to_wstring(testCount)+L"   ":L"")+testStatus,239,200,700,27,14,recovery?RGB(173,82,25):accent,550);
    if(testing&&testCount){c.fill(239,233,700,4,faint);c.fill(239,233,testStep*700/testCount,4,accent);}
    c.card(215,264,752,331);
    c.text(L"实测排名",239,279,135,30,17,ink,600);
    int good=int(count_if(results.begin(),results.end(),[](auto& r){return r.ok();}));
    W advice=L"按下载、上传、TCP 建连耗时综合排序";
    if(good>0)advice=(testing?L"暂列第一   ":good>1?L"推荐   ":L"仅一项有效   ")+results[0].cell.label();
    c.text(advice,380,279,559,30,14,good?accent:muted,550,DT_RIGHT);
    const int col[]={239,290,412,590,714,828};
    const W names[]={L"排名",L"目标",L"实际频段 / 频点 / PCI",L"下行 Mbps",L"上行 Mbps",L"TCP ms"};
    for(int i=0;i<6;i++)c.text(names[i],col[i],318,i==2?174:108,24,12,muted);
    if(results.empty()){
        c.text(testing?L"正在采集，完成后逐项显示":L"选择测试范围，比较模块的实际网速",241,391,691,35,17,ink,550,DT_CENTER);
        c.text(L"换小区、未驻留或网卡流量校验失败的记录不参与推荐",241,433,691,26,13,muted,400,DT_CENTER);
    }
    for(int i=0;i<5;i++){
        int k=resultPage*5+i;if(k>=int(results.size()))break;
        auto& r=results[k];int y=347+i*37;
        c.fill(239,y-1,701,1,faint);
        c.text(r.ok()?to_wstring(k+1):L"—",col[0],y,42,34,14,accent,600);
        c.text(r.aim.label(),col[1],y,119,34,13);
        if(!r.ok()){c.text(r.error,col[2],y,515,34,13,RGB(166,87,35));continue;}
        c.text(L"B"+to_wstring(r.cell.band)+L" / "+to_wstring(r.cell.f)+L" / "+to_wstring(r.cell.p),col[2],y,169,34,13);
        auto m=r.summary();c.text(fmt(m.down,2),col[3],y,116,34,14,accent,600);
        c.text(fmt(m.up,2),col[4],y,108,34,14,blue,550);
        c.text(fmt(m.ms,0),col[5],y,103,34,14);
    }
    c.text(L"有效 "+to_wstring(good)+L" / "+to_wstring(results.size())+L"    ·    仅供对比，不自动应用推荐项",239,542,451,32,13,muted);
    c.text(to_wstring(resultPage+1)+L" / "+to_wstring(max(1,(int(results.size())+4)/5)),683,542,83,32,13,ink,500,DT_CENTER);
}