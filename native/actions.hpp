#pragma once
#include "window.hpp"
#include "monitor.hpp"
void App::finish(unique_ptr<Job> j){

    bool silent=quietRefresh;
    busy=false;editingLocked=false;quietRefresh=false;
    if(j->kind==Task::ObservePlan&&!quitting){
        if(!j->error.empty()){
            activeAim=-1;KillTimer(window,5);note=L"优先级监测暂停，请核对模块与配置";controls();redraw();
        }else if(activeAim>=0&&opt::lostService(lossCount,j->attached&&priorities.at(activeAim).accepts(j->observation))&&currentCall.status<0&&!modal){
            runPriority(activeAim+1);
        }
        if(busy||(!inboxQueued&&!wantAudio))return;
    }
    if(j->kind==Task::Speed){
        testing=false;recovery=opt::pendingRestore();
        testStatus=j->error.empty()?j->note:j->error;
        planFinished(*j);
        if(recovery&&activeAim<0)testStatus=L"恢复待核实，请连接原模块后点击「恢复原配置」";
        if(!j->survey.priority&&!j->survey.recover&&none_of(results.begin(),results.end(),[](auto& r){return r.ok();})&&!recovery)
            testStatus=L"无有效结果 · "+testStatus;
    }
    if(j->kind==Task::Sample&&!quitting){
        record(j->observation);
        if(!j->error.empty())note=j->error;
        if(!inboxQueued&&!wantAudio)return;
    }
    if(!quitting&&j->kind==Task::UseAudio&&j->error.empty()&&currentCall.status==0)beginSound();
    if(j->kind==Task::UseAudio&&!j->error.empty())soundInfo=L"通话状态未确认，请重新接入";
    if((j->kind==Task::DialCall||j->kind==Task::AnswerCall)&&!j->error.empty()){audioDeadline=0;wantAudio=false;}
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
            editable=std::move(next);
            items[Cid].clear();select(Cid,-1);
            for(auto& p:editable)add(Cid,L"CID "+wide(p.cid+"     "+p.apn+"   /   "+p.type));
            select(Cid,last>=0&&last<int(editable.size())?last:0);
            command(Cid,CBN_SELCHANGE);
        }
        updateAir(j->state,j->kind!=Task::Read&&j->kind!=Task::Speed);
        s=std::move(j->state);
        if(!s.ready&&(!sms.empty()||loaded))command(Clear,0);
        if(IsWindowVisible(window)&&rates.index!=s.link.index)rates.sample(s.link.index);
    }
    if(j->error.empty()){
        if(j->kind==Task::Submit)set(Body,L"");
        if(j->kind==Task::ReadOnlySms||j->kind==Task::AllSms||j->kind==Task::DeleteSms){
            loaded=true;capacity=j->capacity;showAll=j->all;
            if(j->store=="ME")s.storage=capacity;
            sms=std::move(j->messages);
            updateSms();newCount=0;InvalidateRect(ctl[Sms],nullptr,FALSE);
        }
        if(!silent||note.empty())note=j->note;
    }else{
        note=j->error;
        if(j->kind==Task::DeleteSms){command(Clear,0);inboxQueued=tab==Sms;}
        if(j->kind==Task::Read){
            s={};rates={};command(Clear,0);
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
    if(wantAudio&&currentCall.status==0&&!bridge&&!modal){
        wantAudio=false;voiceAction(AttachAudio,0);
    }
    if(inboxQueued&&tab==Sms)loadInbox();
}
void App::command(int id,int code){
    if((id>=Overview&&id<=Options)||id==Air||id==Diagnostics||id==Voice||id==Optimize||id==People){page(id);return;}
    auto confirm=[&](const W& message){
        modal=true;
        int result=MessageBoxW(window,message.c_str(),L"DJI 4G",MB_OKCANCEL|MB_ICONINFORMATION);
        modal=false;return result==IDOK;
    };
    try{
        Job j;
        if((id>=Directory&&id<=BookSms)||id==SaveSender){peopleAction(id,code);return;}
        if(id>=Priority&&id<=UndoPlan){priorityAction(id,code);return;}
        if((id==Route||id==Mode||id==Cid||id==PickCell||id==Mic||id==Speaker||id==Scope||id==Repeats||id==MessageStore||id==TestIn||id==TestOut)&&code==BN_CLICKED){pick(id);return;}
        if(id>=DeviceTests&&id<=RescanAudio){testCommand(id,code);return;}
        if(id>=Voice&&id<Optimize){voiceAction(id,code);return;}
        if(id>Optimize&&id<=FieldReport){if(code==BN_CLICKED)optimizerAction(id);else redraw();return;}
        switch(id){
        default:extra(id,code);break;
        case RouteHelp:{
            if(busy||currentCall.status>=0||testing)return;
            int choice=popup(RouteHelp,{L"查看模块语音状态",L"从本地 APK 启动语音桥…",L"停止本工具的语音桥"});
            if(choice<0)return;
            if(choice==1&&!confirm(L"将核对已授权的 QDC507，在模块内存中加载所选 APK 的第三方驱动，可能短暂断网。请只使用可信文件。"))return;
            W path=exePath();path.resize(path.find_last_of(L"\\")+1);
            W script=path+L"VoiceRoute.ps1";
            ensure(GetFileAttributesW(script.c_str())!=INVALID_FILE_ATTRIBUTES,L"缺少 VoiceRoute.ps1，请使用完整安装包");
            wchar_t sys[MAX_PATH]{};
            GetSystemDirectoryW(sys,MAX_PATH);
            W shell=W(sys)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
            W params=L"-NoProfile -ExecutionPolicy RemoteSigned -WindowStyle Hidden -File \""+script+L"\" -Interactive -Action "+(choice==0?L"Status":choice==1?L"Start":L"Stop");
            ensure((INT_PTR)ShellExecuteW(window,L"open",shell.c_str(),params.c_str(),nullptr,SW_HIDE)>32,L"无法启动语音助手");
            note=L"已启动语音助手，请等待状态窗口";redraw();break;}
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
        case Cid:
            if(code==CBN_SELCHANGE){
                int i=sel(Cid);set(Apn,i>=0&&i<int(editable.size())?wide(editable[i].apn):L"");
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
            bool all=marked.size()==display.size();marked.clear();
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
                    if(batch){
                        auto& parts=display[i].parts;
                        auto it=find(marked.begin(),marked.end(),parts);
                        if(it!=marked.end())marked.erase(it);else if(!parts.empty())marked.push_back(parts);
                        InvalidateRect(ctl[Messages],nullptr,FALSE);
                    }
                    composing=false;chooseMessage(int(i));newCount=0;InvalidateRect(ctl[Sms],nullptr,FALSE);}
            }
            break;
        case LoadAll:case LoadRead:
            j.kind=id==LoadAll?Task::AllSms:Task::ReadOnlySms;start(std::move(j));break;
        case Send:{
            auto phone=get(Phone),body=get(Body);
            j.value=submit(phone,body);
            if(confirm(L"发送至 "+phone+L"   ·   运营商可能收费\n\n"+body)){j.kind=Task::Submit;start(std::move(j));}
            break;}
        }
    }catch(const W& e){note=e;redraw();}
}
void App::timers(){
    KillTimer(window,1);KillTimer(window,2);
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
    if(hidden){rates={};timers();if(!busy)start();if(tab==Sms)inboxQueued=true;}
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
    if(testOpen)leaveTest();
    if(!trayOK){addTray();if(!trayOK){quit();return;}}
    ShowWindow(window,SW_HIDE);timers();
}
void App::quit(){
    if(testing)cancelTest=true;
    if(modal)return;
    if(busy){quitting=true;ShowWindow(window,SW_HIDE);timers();}
    else DestroyWindow(window);
}
void App::trayMenu(){
    auto menu=CreatePopupMenu();POINT p;GetCursorPos(&p);
    AppendMenuW(menu,MF_STRING,1,L"打开 DJI 4G");
    AppendMenuW(menu,MF_STRING|(autoStart?MF_CHECKED:0),2,L"登录后启动");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,3,L"退出");
    SetForegroundWindow(window);
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,window,nullptr);
    DestroyMenu(menu);
    PostMessageW(window,WM_NULL,0,0);
    if(id==1)show();else if(id==2)command(Launch,0);else if(id==3)quit();
}
