#pragma once
#include "window.hpp"
#include "monitor.hpp"
void App::finish(unique_ptr<Job> j){

    bool silent=quietRefresh;
    busy=false;editingLocked=false;quietRefresh=false;
    if(j->deviceEpoch&&j->deviceEpoch!=deviceEpoch.load()&&!quitting){
        if(j->kind==Task::Speed){
            testing=false;applying=false;restoring=false;
            recovery=opt::pendingRestore();
            testStatus=recovery?L"设备重新连接，原配置待核实":L"设备重新连接，请重新检查当前参数";
        }
        note=L"设备已变化，已忽略旧连接返回的结果";
        if(initialized){controls();redraw();drain();}
        return;
    }
    if(j->kind==Task::AnswerCall||j->kind==Task::DropCall){
        if(!j->error.empty()&&callActing)ringAcknowledged=false;
        callActing=false;panelButtons();updateRinger();
    }
    resumeProbe();
    if(!initialized&&j->kind==Task::DropCall){
        if(quitting)DestroyWindow(window);
        return;
    }
    if(j->kind==Task::ObservePlan&&!quitting){
        if(!j->error.empty()){
            pausePlan();retainedAim=-1;recordVerified=false;recordRestored=false;
            updateQueue(0,false);note=L"优先级监测暂停，请刷新并核对模块与配置";controls();redraw();
        }else if(activeAim>=0&&j->attached&&!j->observation.valid()){
            // Missing engineering data alone is not evidence of a service loss.
            lossCount=0;
        }else if(activeAim>=0&&currentCall.status<0&&!modal&&
                 opt::lostService(lossCount,j->attached&&priorities.at(activeAim).accepts(j->observation))){
            runPriority(activeAim+1);
        }
        drain();return;
    }
    if(j->kind==Task::ResumePlan)planFinished(*j);
    if(j->kind==Task::Speed){
        testing=false;recovery=opt::pendingRestore();
        resumeProbe();
        testStatus=j->error.empty()?j->note:j->error;
        planFinished(*j);
        if(recovery&&activeAim<0&&(j->survey.recover||j->survey.changes))testStatus=L"配置待核实，请到「优先级」查看";
        if(!j->survey.priority&&!j->survey.recover&&none_of(results.begin(),results.end(),[](auto& r){return r.ok();})&&(!recovery||!j->survey.changes))
            testStatus=L"无有效结果 · "+testStatus;
    }
    if(j->kind==Task::Sample&&!quitting){
        record(j->observation);
        if(!j->error.empty())note=j->error;
        drain();return;
    }
    if(!quitting&&j->kind==Task::UseAudio&&acceptAudioJob(*j)){
        if(j->error.empty())connectSound(j->afterRoute);
        else{resetAttachment();soundInfo=L"通话状态未确认，请重新接入";}
    }
    if((j->kind==Task::DialCall||j->kind==Task::AnswerCall)&&!j->error.empty()){audioDeadline=0;wantAudio=false;warmUntil=0;}
    if(quitting){DestroyWindow(window);return;}
    if(j->gotState){
        if(s.mode!=j->state.mode||j->kind==Task::Radio)select(Mode,j->state.mode);
        vector<Profile> next;
        for(auto& p:j->state.list)if(p.editable())next.push_back(p);
        bool changed=!equal(next.begin(),next.end(),editable.begin(),editable.end(),[](auto& a,auto& b){
            return a.cid==b.cid&&a.apn==b.apn&&a.type==b.type;
        });
        if(changed){
            auto last=sel(Cid);
            Profile previous;
            if(last>=0&&last<int(editable.size()))previous=editable[last];
            auto draft=get(Apn);
            editable=std::move(next);
            items[Cid].clear();select(Cid,-1);
            for(auto& p:editable)add(Cid,L"CID "+wide(p.cid+"     "+p.apn+"   /   "+p.type));
            auto profile=find_if(editable.begin(),editable.end(),[&](auto& p){return p.cid==previous.cid;});
            select(Cid,profile==editable.end()?0:int(profile-editable.begin()));
            bool keepDraft=profile!=editable.end()&&profile->apn==previous.apn&&profile->type==previous.type&&
                           j->kind==Task::Read&&draft!=wide(previous.apn);
            if(!keepDraft)command(Cid,CBN_SELCHANGE);
        }
        updateAir(j->state,j->kind!=Task::Read&&j->kind!=Task::Speed);
        bool gainedInbox=!s.ready||s.format!=L"PDU";
        s=std::move(j->state);
        if(tab==Sms&&gainedInbox&&s.ready&&s.format==L"PDU"&&!loaded)inboxQueued=true;
        syncRecord(j->record);
        if(!s.ready){forgetNotices();if(!sms.empty()||loaded)command(Clear,0);}
        if(IsWindowVisible(window)&&rates.index!=s.link.index)rates.sample(s.link.index);
    }
    if(!j->gotState&&(j->kind==Task::ResumePlan||j->kind==Task::ClearRecord||
        (j->kind==Task::Speed&&(j->survey.changes||j->survey.recover))))syncRecord({opt::pendingRestore()});
    if(j->error.empty()){
        if(j->kind==Task::Submit)set(Body,L"");
        if(j->kind==Task::ReadOnlySms||j->kind==Task::AllSms||j->kind==Task::DeleteSms){
            loaded=true;capacity=j->capacity;showAll=j->all;
            if(j->store=="ME")s.storage=capacity;
            sms=std::move(j->messages);
            if(j->kind==Task::DeleteSms)notices.erase(j->erase);
            if(autoBody&&listening){notices.include(sms,GetTickCount64());flushSms(GetTickCount64());}
            updateSms();if(showAll)newCount=0;InvalidateRect(ctl[Sms],nullptr,FALSE);
        }
        if(!silent||note.empty()){
            note=j->note;
            if((j->kind==Task::Read||j->kind==Task::Reconnect)&&recovery)
                note+=L"    ·    "+planLabel()+L"（频段与小区 → 优先级）";
        }
    }else{
        note=j->error;
        if(j->kind==Task::DeleteSms){notices.erase(j->erase);command(Clear,0);inboxQueued=tab==Sms;}
        if(j->kind==Task::Read||j->kind==Task::Reconnect){
            s={};syncRecord({opt::pendingRestore()});rates={};command(Clear,0);
            editable.clear();items[Cid].clear();select(Cid,-1);
            set(Apn,L"");select(Mode,-1);updateAir(s,true);
        }
        if(j->kind==Task::ChangeApn||j->kind==Task::Radio)note+=L"。请先刷新核实配置，避免重复写入。";
    }
    controls();
    if(silent&&j->error.empty()&&(tab==Sms||tab==Voice||tab==Options)){
        auto stamp=rc(215,60,520,28);InvalidateRect(window,&stamp,FALSE);
        if(tab==Sms){auto storage=rc(234,547,177,30);InvalidateRect(window,&storage,FALSE);}
        if(tab==Voice){auto sim=rc(342,119,213,30);InvalidateRect(window,&sim,FALSE);}
    }else redraw();
    drain();
}
// Coalesce timer requests into single flags. A one-second signal sample must
// never starve the full status read or the independent priority watchdog.
void App::drain(){
    if(!initialized||busy||quitting||modal)return;
    if(queuedCallAction){
        int id=queuedCallAction;queuedCallAction=0;
        bool valid=currentCall.status>=0&&sameParty(queuedParty,currentCall)&&
            (id==Hang||currentCall.status==queuedParty.status);
        queuedParty={};
        if(valid)voiceAction(id,0);
        else{panelButtons();updateRinger();}
        if(busy)return;
    }
    if(route.recheck){
        route.recheck=false;
        if(route.attaching&&!bridge&&currentCall.status==0&&sameParty(preparingCall,currentCall)){
            Job j;j.kind=Task::UseAudio;j.targetCall=preparingCall;j.callId=callId;j.afterRoute=true;
            start(std::move(j));return;
        }
        resetAttachment();
    }
    if(wantAudio){
        wantAudio=false;
        if(currentCall.status==0&&!bridge&&sameParty(expectedAudio,currentCall))voiceAction(AttachAudio,0);
        if(busy)return;
    }
    bool front=IsWindowVisible(window)&&!IsIconic(window);
    if(refreshDevice&&front){
        refreshDevice=false;start({},true);return;
    }
    if(deferredButton){
        int id=deferredButton;deferredButton=0;
        HWND button=ctl.at(id);
        if(front&&IsWindowVisible(button)&&IsWindowEnabled(button))command(id,BN_CLICKED);
        if(busy)return;
    }
    if(inboxQueued&&tab==Sms&&front){
        loadInbox();if(busy)return;
    }
    if(observeDue&&currentCall.status<0&&!testing){
        observeDue=false;
        if(activeAim>=0){observePlan();if(busy)return;}
    }
    if(readDue&&front&&autoRead){
        readDue=false;start(Job{},true);
    }
}
bool App::shortcut(const MSG& msg){
    if(!initialized||modal||quitting||(msg.message!=WM_KEYDOWN&&msg.message!=WM_SYSKEYDOWN))return false;
    HWND h=msg.hwnd;
    if(h!=window&&!IsChild(window,h))return false;
    int id=GetDlgCtrlID(h);
    bool repeated=(msg.lParam&(1L<<30))!=0;
    bool alt=(msg.lParam&(1L<<29))!=0;
    if(msg.wParam==VK_F5&&!alt){
        if(!repeated&&IsWindowEnabled(ctl[Refresh]))command(Refresh,0);
        return true;
    }
    if(msg.wParam==VK_ESCAPE&&!alt){
        if(repeated)return true;
        if(tab==Voice&&testOpen)leaveTest();
        else if(tab==Voice&&voiceAdvanced){voiceAdvanced=false;voiceControls();redraw();}
        else if(tab==Overview&&guide)command(GuideDone,0);
        else if(tab==Air&&orderOpen)command(Priority,0);
        else if(tab==Sms&&batch)command(Batch,0);
        else if(tab==Sms&&composing)command(Compose,0);
        else if(tab==Optimize&&ranking&&!testing)command(LiveGraph,0);
        else return false;
        if(!IsWindowVisible(h))SetFocus(ctl[tab]);
        return true;
    }
    if(h==window||!IsWindowEnabled(h)||!(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE))return false;
    if(hasMenu(id)&&((msg.wParam==VK_F4&&!alt)||(msg.wParam==VK_DOWN&&alt))){
        if(!repeated)command(id,BN_CLICKED);
        return true;
    }
    if(msg.wParam==VK_RETURN&&!alt){
        wchar_t cls[20]{};
        if(GetClassNameW(h,cls,20)&&_wcsicmp(cls,L"Button")==0){
            if(!repeated)SendMessageW(h,BM_CLICK,0,0);
            return true;
        }
    }
    return false;
}
void App::command(int id,int code){
    if((id>=Overview&&id<=Options)||id==Air||id==Diagnostics||id==Voice||id==Optimize||id==People){page(id);return;}
    // A visible action can be clicked while a background read is finishing.
    // Defer the UI action, not a confirmed write. Re-evaluate eligibility and
    // show the normal dialog only if this button is still on screen.
    if(code==BN_CLICKED&&!modal&&busy&&quietRefresh&&
       (id==Begin||id==UndoPlan||(id==RunPlan&&activeAim<0)||id==LoadRead||id==LoadAll||id==Reconnect||id==Dial)){
        deferredButton=id;note=L"后台读取完成后继续当前操作";redraw();return;
    }
    auto confirm=[&](const W& message){
        modal=true;
        int result=MessageBoxW(window,message.c_str(),L"DJI 4G",MB_OKCANCEL|MB_ICONINFORMATION);
        modal=false;return result==IDOK;
    };
    try{
        Job j;
        if(id==VoiceGuide&&tab==Voice&&!testOpen){
            if(route.preparing()||(pc.voice()&&ports.usb()&&route.missingPackages()))prepareVoice();
            else{page(Overview);guideAction(Guide);}
            return;
        }
        if(id>=Guide&&id<=GuideTools){guideAction(id);return;}
        if((id>=Directory&&id<=BookSms)||id==SaveSender){peopleAction(id,code);return;}
        if(id>=Priority&&id<=UndoPlan){priorityAction(id,code);return;}
        if(picker(id)&&code==BN_CLICKED){pick(id);return;}
        if((id>=DeviceTests&&id<=RescanAudio)||id==TestUsb||id==TestReturn){testCommand(id,code);return;}
        if(id>=Voice&&id<Optimize){voiceAction(id,code);return;}
        if(id>Optimize&&id<=FieldReport){if(code==BN_CLICKED)optimizerAction(id);else redraw();return;}
        switch(id){
        default:extra(id,code);break;
        case Credits:
            if(tab==Options){credits=!credits;controls();redraw();}
            break;
        case SourceLinks:{
            if(tab!=Options||!credits)break;
            W path=exePath();path.resize(path.find_last_of(L"\\")+1);
            path+=L"ThirdPartyNotices.txt";
            ensure(INT_PTR(ShellExecuteW(window,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32,
                   L"请在安装目录中查看 ThirdPartyNotices.txt");
            break;}
        case RouteHelp:case VoiceGain:case VoiceAuto:case VoiceInspect:case VoiceReset:case RingEnabled:case VoiceStop:
            routeAction(id);break;
        case ExitApp:quit();break;
        case Refresh:start();break;
        case Launch:
            ensure(setStartup(!autoStart),L"无法保存登录启动设置");
            autoStart=startup();if(initialized)controls();break;
        case Auto:{
            autoRead=!autoRead;DWORD v=autoRead;
            RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"AutoRead",REG_DWORD,&v,sizeof v);
            controls();timers();break;}
        case OpenFolder:{
            W dir=home()+L"\\Backups";
            CreateDirectoryW(dir.c_str(),nullptr);
            ShellExecuteW(window,L"open",dir.c_str(),nullptr,nullptr,SW_SHOW);break;}
        case Export:{
            wchar_t path[1024]=L"DJI4G.json";
            OPENFILENAMEW of{sizeof of};of.hwndOwner=window;
            of.lpstrFile=path;of.nMaxFile=1024;of.lpstrDefExt=L"json";
            of.lpstrFilter=L"JSON 快照\0*.json\0文本快照\0*.txt\0";of.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
            modal=true;auto ok=GetSaveFileNameW(&of);modal=false;
            if(ok){saveFile(path,of.nFilterIndex==2?s.report():s.json());note=L"已导出参数快照";redraw();}
            break;}
        case Mode:case Apn:
            if(code==CBN_SELCHANGE||code==EN_CHANGE)radioControls();
            break;
        case Cid:
            if(code==CBN_SELCHANGE){
                int i=sel(Cid);set(Apn,i>=0&&i<int(editable.size())?wide(editable[i].apn):L"");radioControls();
            }
            break;
        case SetMode:{
            j.mode=sel(Mode);
            ensure(j.mode>=0&&j.mode!=s.mode,L"制式未改变");
            if(confirm(s.modeText()+L" → "+modes.at(j.mode)+L"\n\n模块将重新搜网，可能暂时断网。")){
                j.kind=Task::Radio;start(std::move(j));
            }
            break;}
        case SetApn:{
            int i=sel(Cid);ensure(i>=0&&i<int(editable.size()),L"请选择数据接入点");
            j.profile=editable.at(i);auto text=get(Apn);
            ensure(all_of(text.begin(),text.end(),[](auto c){return c<128;}),L"APN 仅支持英文、数字、点和短横线");
            j.value=string(text.begin(),text.end());
            apnCmd(j.profile,j.value);
            if(confirm(L"CID "+wide(j.profile.cid)+L"   "+wide(j.profile.apn)+L" → "+text+L"\n\n修改接入点可能中断模块网络。")){
                j.kind=Task::ChangeApn;start(std::move(j));
            }
            break;}
        case MessageStore:
            if(code==CBN_SELCHANGE){command(Clear,0);loadInbox();}break;
        case Batch:batch=!batch;marked.clear();smsControls();InvalidateRect(ctl[Messages],nullptr,FALSE);redraw();break;
        case MarkAll:{
            bool all=allMarked();marked.clear();
            if(!all)for(auto& m:display)if(!m.parts.empty())marked.push_back(m.parts);
            smsControls();InvalidateRect(ctl[Messages],nullptr,FALSE);redraw();break;}
        case RemoveSms:removeSms();break;
        case Clear:
            batch=false;marked.clear();capacity.clear();sms.clear();loaded=false;newCount=0;updateSms();InvalidateRect(ctl[Sms],nullptr,FALSE);break;
        case Body:if(code==EN_CHANGE)redraw();break;
        case Messages:
            if(code==LBN_SELCHANGE){
                auto i=SendMessageW(ctl[Messages],LB_GETCURSEL,0,0);
                if(i>=0&&size_t(i)<display.size()){
                    composing=false;chooseMessage(int(i));newCount=0;InvalidateRect(ctl[Sms],nullptr,FALSE);}
            }
            break;
        case LoadAll:case LoadRead:
            j.kind=id==LoadAll?Task::AllSms:Task::ReadOnlySms;start(std::move(j));break;
        case Send:{
            if(busy||modal||quitting||!composing||tab!=Sms)break;
            auto phone=get(Phone),body=get(Body);
            j.value=submit(phone,body);
            if(confirm(L"发送至 "+phone+L"   ·   运营商可能收费\n\n"+body)){j.kind=Task::Submit;start(std::move(j));}
            break;}
        }
    }catch(const W& e){note=e;redraw();}
}
void App::timers(){
    KillTimer(window,1);KillTimer(window,2);readDue=false;
    if(IsWindowVisible(window)&&!IsIconic(window)){
        SetTimer(window,1,1000,nullptr);
        if(autoRead)SetTimer(window,2,15000,nullptr);
    }
}
void App::show(){
    if(!initialized){init();updateSms();}
    bool hidden=!IsWindowVisible(window)||IsIconic(window);
    ShowWindow(window,SW_RESTORE);
    if(!IsWindowVisible(window))ShowWindow(window,SW_SHOW);
    SetForegroundWindow(window);
    if(hidden){rates={};timers();if(tab==Sms)inboxQueued=true;if(!busy)start();else readDue=autoRead;}
}
void App::addTray(){
    tray.cbSize=sizeof tray;tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    tray.uCallbackMessage=wmTray;
    tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
    wcscpy_s(tray.szTip,L"DJI 4G  ·  单击打开，右键退出");
    trayOK=Shell_NotifyIconW(NIM_ADD,&tray);
    if(!trayOK)trayOK=Shell_NotifyIconW(NIM_MODIFY,&tray);
    if(!trayOK)SetTimer(window,3,5000,nullptr);
    else KillTimer(window,3);
}
void App::hide(){
    deferredButton=0;
    if(testOpen)leaveTest();
    if(!trayOK){addTray();if(!trayOK){quit();return;}}
    ShowWindow(window,SW_HIDE);timers();
}
void App::quit(){
    if(testing)cancelTest=true;
    if(modal)return;
    if(route.picking()){
        show();note=L"请先完成或取消文件选择，再退出";redraw();return;
    }
    closePanel();route.cancelSetup();
    if(busy){quitting=true;ShowWindow(window,SW_HIDE);timers();}
    else DestroyWindow(window);
}
void App::trayMenu(){
    if(modal||quitting)return;
    auto menu=CreatePopupMenu();if(!menu)return;
    POINT p;GetCursorPos(&p);
    AppendMenuW(menu,MF_STRING,1,L"打开 DJI 4G");
    AppendMenuW(menu,MF_STRING|(autoStart?MF_CHECKED:0),2,L"登录后启动");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,3,L"退出");
    SetForegroundWindow(window);
    modal=true;
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_WORKAREA|TPM_RIGHTBUTTON,p.x,p.y,0,window,nullptr);
    DestroyMenu(menu);modal=false;
    PostMessageW(window,WM_NULL,0,0);
    if(id==1)show();else if(id==2)command(Launch,0);else if(id==3)quit();
}
