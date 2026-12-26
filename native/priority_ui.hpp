#pragma once
#include "window.hpp"
inline constexpr wchar_t queueKey[]=L"Software\\DJI4G\\Radio";
void App::priorityInit(){
    button(Priority,L"优先级",582,31,140);
    button(AddBands,L"加入所选频段",239,532,160);
    button(AddFreq,L"加入此频点",413,532,147);
    button(AddCell,L"加入此小区",574,532,147);
    control(Queue,L"LISTBOX",L"",242,184,408,361,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL);
    button(RaiseAim,L"上移",698,188,111);
    button(LowerAim,L"下移",820,188,111);
    button(DropAim,L"移除选中项",698,238,233);
    button(RunPlan,L"按优先级锁定",698,446,233,42);
    button(UndoPlan,L"停止并恢复原配置",698,501,233,42);
    char data[4096]{};DWORD bytes=sizeof data;
    if(RegGetValueA(HKEY_CURRENT_USER,"Software\\DJI4G\\Radio","Priority",RRF_RT_REG_SZ,nullptr,data,&bytes)==ERROR_SUCCESS)
        try{priorities=opt::unpackAims(data);}catch(...){priorities.clear();}
    updateQueue(0,false);
}
void App::updateQueue(int index,bool persist){
    if(persist){
        auto data=opt::packAims(priorities);
        ensure(RegSetKeyValueW(HKEY_CURRENT_USER,queueKey,L"Priority",REG_SZ,wide(data).c_str(),DWORD((data.size()+1)*2))==ERROR_SUCCESS,L"未能保存优先顺序");
    }
    auto list=ctl.at(Queue);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    int i=0;
    for(auto& a:priorities){
        W row=to_wstring(i+1)+(i==activeAim?L"    ● 监测    ":i==retainedAim?L"    ● 保留    ":L"                 ")+(a.band?L"频段    ":a.p<0?L"频点    ":L"小区    ")+a.label();
        SendMessageW(list,LB_ADDSTRING,0,(LPARAM)row.c_str());++i;
    }
    if(i)SendMessageW(list,LB_SETCURSEL,clamp(index,0,i-1),0);
    priorityControls();redraw();
}
W App::planLabel()const{
    if(applying)return L"正在尝试候选项…";
    if(restoring)return L"正在核对并恢复…";
    if(activeAim>=0)return L"监测中 · "+priorities[activeAim].label();
    if(!recovery)return L"尚未启用";
    if(recordRestored)return L"原配置已生效 · 可清除记录";
    if(retainedAim>=0)return L"监测暂停 · 已保留第 "+to_wstring(retainedAim+1)+L" 项";
    return recordVerified?L"有待恢复的配置":L"请连接原模块并刷新";
}
void App::pausePlan(){
    KillTimer(window,5);lossCount=0;observeDue=false;
    activeAim=-1;
}
void App::syncRecord(const opt::Record& r){
    int previous=retainedAim,watching=activeAim;
    recovery=r.exists;recordVerified=r.verified;
    opt::Config live{s.mode,s.mask,s.lock};
    recordRestored=r.verified&&live.known()&&live.matches(r.original);
    retainedAim=opt::retained(r,live,s.original,priorities);
    if(activeAim>=0&&(!recordVerified||!live.matches(committed)||s.original!=activePool)){
        pausePlan();note=L"当前配置已变化，已暂停优先级监测";
    }
    if(recovery&&sel(Scope)!=0)select(Scope,0);
    if(previous!=retainedAim||watching!=activeAim)updateQueue(max(0,max(retainedAim,activeAim)),false);
}
void App::priorityControls(){
    bool air=tab==Air,open=air&&orderOpen,free=!testing&&activeAim<0&&!recovery;
    visible(Priority,air);
    set(Priority,orderOpen?L"返回频段与小区":L"优先级  ·  "+to_wstring(priorities.size()));
    for(int i=PickCell;i<=SelectAll;i++)visible(i,air&&!open);
    for(auto i=ctl.lower_bound(FirstBand);i!=ctl.end();++i)visible(i->first,air&&!open);
    for(int i=AddBands;i<=AddCell;++i)visible(i,air&&!open);
    enabled(AddBands,free&&!s.original.empty()&&!s.mask.empty()&&selectedBands!="0");
    auto inputValid=[&](int id,int limit){auto text=get(id);return number(string(text.begin(),text.end()),limit)>=0;};
    bool canAdd=free&&s.lock.action>=0&&!s.original.empty()&&inputValid(Freq,262143);
    enabled(AddFreq,canAdd);
    enabled(AddCell,canAdd&&inputValid(Pci,503));
    for(int i=Queue;i<=UndoPlan;++i)visible(i,open&&(i!=Queue||!priorities.empty()));
    int n=int(SendMessageW(ctl[Queue],LB_GETCURSEL,0,0));
    enabled(RaiseAim,free&&n>0);enabled(LowerAim,free&&n>=0&&n+1<int(priorities.size()));enabled(DropAim,free&&n>=0);
    bool watching=activeAim>=0,retained=retainedAim>=0;
    set(RunPlan,watching?L"暂停监测":retained?L"继续监测":L"按优先级锁定");
    set(UndoPlan,applying?L"停止并恢复":recordRestored?L"清除恢复记录":watching?L"停止并恢复原配置":L"恢复原配置");
    enabled(RunPlan,!testing&&(watching||((free||retained)&&(!busy||quietRefresh)&&!priorities.empty()&&s.ready&&currentCall.status<0)));
    enabled(UndoPlan,applying?!cancelTest:recordVerified&&!testing&&(!busy||quietRefresh)&&currentCall.status<0);
}
void App::priorityPage(Canvas c){
    c.card(215,103,453,492);c.card(676,103,291,492);
    c.text(L"候选顺序",240,120,245,31,18,ink,600);
    c.text(L"先尝试最上方的目标，按顺序向下回退",240,151,400,25,13,muted);
    if(priorities.empty()){
        c.text(L"尚未添加候选项",240,307,402,34,17,ink,600,DT_CENTER);
        c.text(L"返回「频段与小区」选择频段，或填写频点和 PCI",237,346,408,25,13,muted,400,DT_CENTER);
        c.text(L"点击下方的「加入」按钮后，再到此处排序",237,376,408,25,13,muted,400,DT_CENTER);
    }
    c.text(L"优先级设置",698,120,240,35,17,ink,600);
    c.text(L"每次只启用一个目标",698,300,239,23,14,ink,600);
    c.text(L"等待约 25 秒，未驻留则尝试下一项",698,332,246,23,12,muted);
    c.text(L"连续 3 次失去服务后切换下一项",698,358,246,23,12,muted);
    c.text(L"全部失败时恢复启用前的配置",698,384,246,23,12,muted);
    c.text(planLabel(),698,549,245,28,13,accent);
}
void App::runPriority(int cursor){
    Job j;j.kind=Task::Speed;
    auto& plan=j.survey;plan.priority=plan.changes=true;plan.cursor=cursor;plan.expected=committed;
    plan.allowed=cursor?activePool:s.original;
    if(!cursor)activePool=plan.allowed;
    if(plan.allowed.empty()||plan.allowed=="0"){note=L"未取得完整频段池，暂停切换";redraw();return;}
    plan.targets.assign(priorities.begin()+cursor,priorities.end());
    applying=true;testing=true;cancelTest=false;testStep=cursor;testCount=int(priorities.size());
    set(CancelTest,L"停止并恢复");testStatus=L"正在按优先级选择";
    KillTimer(window,5);observeDue=false;start(std::move(j));
}
void App::observePlan(){
    if(activeAim<0||busy||modal||quitting||currentCall.status>=0||testing)return;
    Job j;j.kind=Task::ObservePlan;j.survey.expected=committed;start(std::move(j),true);
}
void App::planFinished(Job& j){
    if(!j.survey.priority&&!j.survey.recover&&j.kind!=Task::ResumePlan)return;
    applying=false;restoring=false;activeAim=j.error.empty()?j.winner:-1;lossCount=0;
    KillTimer(window,5);observeDue=false;
    if(activeAim>=0){
        committed=j.committed;activePool=j.survey.allowed;
        SetTimer(window,5,20000,nullptr);
    }
    updateQueue(max(0,activeAim),false);
}
void App::priorityAction(int id,int code){
    if(tab!=Air)return;
    if(id==Priority){orderOpen=!orderOpen;controls();redraw();return;}
    if(id==Queue){if(code==LBN_SELCHANGE)priorityControls();return;}
    if(id==UndoPlan){
        if(applying){cancelTest=true;priorityControls();return;}
        if(!recordVerified||busy||testing||currentCall.status>=0)return;
        if(recordRestored){
            Job j;j.kind=Task::ClearRecord;pausePlan();start(std::move(j));return;
        }
        modal=true;auto answer=MessageBoxW(window,L"恢复原制式、频段与小区锁？可能短时断网，解锁待生效时将重启模块一次。",L"恢复配置",MB_OKCANCEL);
        modal=false;if(answer!=IDOK||busy||currentCall.status>=0)return;
        KillTimer(window,5);testing=restoring=true;cancelTest=false;
        testStep=testCount=0;set(CancelTest,L"恢复中…");testStatus=L"正在核对原配置";
        Job j;j.kind=Task::Speed;j.survey.recover=true;start(std::move(j));return;
    }
    if(id==RunPlan&&activeAim>=0&&!testing){
        int index=activeAim;pausePlan();updateQueue(index,false);
        note=L"已暂停自动回退，保留模块当前锁定";controls();redraw();return;
    }
    if(id==RunPlan&&retainedAim>=0&&!testing&&!busy&&s.ready&&currentCall.status<0){
        modal=true;
        int answer=MessageBoxW(window,L"继续监测当前锁定？启动时只核对配置。连续三次失去服务后会自动尝试后续候选，可能短时断网。全部失败时恢复原配置，必要时重启模块。",L"继续优先级监测",MB_OKCANCEL|MB_ICONINFORMATION);
        modal=false;
        if(answer==IDOK&&!busy&&currentCall.status<0&&retainedAim>=0){
            Job j;j.kind=Task::ResumePlan;j.winner=retainedAim;
            j.survey.expected={s.mode,s.mask,s.lock};j.survey.allowed=s.original;j.survey.targets=priorities;
            start(std::move(j));
        }
        return;
    }
    if(testing||activeAim>=0||recovery)return;
    int i=int(SendMessageW(ctl[Queue],LB_GETCURSEL,0,0));
    if(id==RunPlan){
        if(busy||priorities.empty()||currentCall.status>=0)return;
        ensure(!s.original.empty(),L"缺少原始频段池，请刷新");
        for(auto a:priorities)ensure(!a.band||hasBand(s.original,a.band),L"列表含本模块不支持的频段");
        modal=true;auto answer=MessageBoxW(window,L"将备份配置并依次锁定，仅 4G。尝试频点或小区时放开到原始频段范围。失去服务后自动尝试下一项，可能断网。全部失败时恢复，必要时重启模块。退出应用后停止监测，已写入的锁定仍保留。",L"启用优先级",MB_OKCANCEL);
        modal=false;if(answer==IDOK&&!busy&&currentCall.status<0)runPriority(0);return;
    }
    if(id==AddBands||id==AddFreq||id==AddCell){
        auto next=priorities;
        if(id==AddBands)for(int b:bands(selectedBands))opt::appendAim(next,{b});
        else{
            auto value=[&](int id,int limit){auto n=get(id);return number(string(n.begin(),n.end()),limit);};
            int p=id==AddCell?value(Pci,503):-1;
            ensure(id!=AddCell||p>=0,L"请选择有效小区");
            opt::appendAim(next,{0,value(Freq,262143),p});
        }
        ensure(!next.empty(),L"请先选择频段");
        i=int(priorities.size());priorities=std::move(next);note=L"已更新优先级列表，重复项已忽略";
    }else if(i>=0&&i<int(priorities.size())){
        if(id==DropAim)priorities.erase(priorities.begin()+i);
        else if(id==RaiseAim&&i>0){swap(priorities[i],priorities[i-1]);--i;}
        else if(id==LowerAim&&i+1<int(priorities.size())){swap(priorities[i],priorities[i+1]);++i;}
    }
    updateQueue(i);
}
