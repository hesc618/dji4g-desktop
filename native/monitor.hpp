#pragma once
#include "window.hpp"
#include "benchmark.hpp"
#include "sms_store.hpp"
struct VoiceSession {
    Call last;
    UINT_PTR epoch=0;
    bool pcm=false;
    int queryFailures=0;
    ULONGLONG nextCheck=0,linger=0;
    template<class Port> W requestPcm(Port& at){
        if(!pcm){
            try{at.ask("AT+QPCMV=1,2");pcm=true;}
            catch(const Rejected&){return L"QPCMV 被拒绝，仅连接 USB 声卡。无声时请改用语音桥";}
        }
        return L"模块已接受 QPCMV 临时路由，挂断后请求关闭";
    }
    template<class Port> void releasePcm(Port& at){
        if(!pcm)return;
        pcm=false;
        at.ask("AT+QPCMV=0");
    }
    void sync(At& at,HWND window,bool force=false){
        auto now=GetTickCount64();
        if(!force&&!at.stream.callEvent&&now<nextCheck)return;
        at.stream.callEvent=false;
        Call c;
        try{c=calls(at.ask("AT+CLCC"));}
        catch(const Rejected&){
            nextCheck=now+1500;
            if(last.status>=0&&++queryFailures>=2){
                PostMessageW(window,wmCall,epoch,0);last={};linger=now+10000;
            }else if(last.status<0&&now>=linger)nextCheck=now+30000;
            return;
        }
        queryFailures=0;
        nextCheck=now+(c.status>=0||now<linger?1300:120000);
        if(!c.number.empty()&&c.status>=0&&c.number.size()>24)c.number.resize(24);
        if(force||last.status!=c.status||last.number!=c.number||last.inbound!=c.inbound){
            auto p=new Call(c);
            if(!PostMessageW(window,wmCall,epoch,(LPARAM)p))delete p;
        }
        last=c;
        if(c.status<0&&pcm){try{releasePcm(at);}catch(const Rejected&){}}
    }
    void run(At& at,Job& j,HWND h){
        auto c=calls(at.ask("AT+CLCC"));
        if(j.kind==Task::DialCall){
            ensure(c.status<0,L"已有通话，请先结束");
            at.ask(dialCommand(wide(j.value)),30000);
            linger=GetTickCount64()+10000;
        }else if(j.kind==Task::AnswerCall){
            ensure(c.status==4&&sameParty(j.targetCall,c),L"原来电已结束或已切换");
            at.ask("ATA",15000);linger=GetTickCount64()+5000;
        }else if(j.kind==Task::DropCall){
            ensure(c.status>=0&&sameParty(j.targetCall,c),L"原语音通话已结束或已切换");
            at.ask("AT+CHUP",10000);linger=GetTickCount64()+2500;
        }else if(j.kind==Task::Tone){
            ensure(c.status==0&&j.value.size()==1&&j.value.find_first_not_of("0123456789#*")==string::npos,L"请在接通后发送按键");
            at.ask("AT+VTS=\""+j.value+"\"");
        }else if(j.kind==Task::UseAudio){
            ensure(c.status==0&&sameParty(j.targetCall,c),L"原通话尚未接通或已切换");
            if(j.value=="AT")j.note=requestPcm(at);
        }
        if(j.note.empty())j.note=L"语音状态已更新";
        sync(at,h,true);
    }
};
inline void runJob(At& at,Job& j){
    if(j.kind==Task::ReadOnlySms||j.kind==Task::AllSms||j.kind==Task::DeleteSms){
        size_t deleted=0;
        try{
            withMailbox(at,j.store,[&]{
                if(j.kind==Task::DeleteSms){
                    at.checkSms();
                    eraseParts(at,j.store,j.erase,deleted);
                }
                j.messages=at.messages(j.all,j.store);
                j.capacity=mailbox(at).capacity;
                if(deleted){
                    for(auto& m:j.messages)ensure(!containsSlot(j.erase,m),L"删除后回读仍存在原短信");
                }
            });
        }catch(...){
            if(deleted)throw W(L"已提交删除 "+to_wstring(deleted)+L" 段，未完成全部核对，请刷新原存储区");
            throw;
        }
        j.note=deleted?L"已从"+W(j.store=="ME"?L"模块":L"SIM 卡")+L"删除 "+to_wstring(deleted)+L" 段并回读":
            L"已加载 "+to_wstring(assemble(j.messages).size())+L" 条短信";
    }else if(j.kind==Task::Submit)j.note=at.sendMessage(j.value);
    else{
        auto before=readState(at,linkInfo());
        if(j.kind==Task::ResumePlan){
            auto original=opt::inspect(at.deviceKey);
            opt::Config live{before.mode,before.mask,before.lock};
            ensure(j.winner>=0&&before.ready&&before.original==j.survey.allowed&&live.matches(j.survey.expected)&&
                opt::retained(original,live,before.original,j.survey.targets)==j.winner,L"模块或锁定已变化，请刷新后重试");
            j.committed=live;j.state=std::move(before);
            j.note=L"已核对现有锁定，继续后台监测";
        }else if(j.kind==Task::ClearRecord){
            opt::clearRestored(at.deviceKey,{before.mode,before.mask,before.lock});
            j.state=std::move(before);j.note=L"确认原配置已生效，已清除本机恢复记录";
        }else if(j.kind!=Task::Read&&j.kind!=Task::Reconnect){
            ensure(!opt::pendingRestore(),L"有保留的锁定或待恢复的配置，请先核对优先级");
            ensure(calls(at.ask("AT+CLCC")).status<0,L"通话期间暂停修改网络");
            ensure(before.fw==j.state.fw,L"设备已变化，请刷新");
            if(j.kind==Task::Radio)ensure(before.mode==j.state.mode,L"制式已变化，请刷新");
            backup(before);
            if(j.kind==Task::Radio)setMode(at,before.mode,j.mode);
            else if(j.kind==Task::ChangeApn)setAPN(at,j.profile,j.value);
            else if(j.kind==Task::Band)applyMask(at,j.state.mask,j.value);
            else if(j.kind==Task::CellLock)applyLock(at,j.target);
            j.state=readState(at,linkInfo());
            j.note=L"配置已回读，原值已备份。请检查注册和实际驻留小区。";
            if(j.kind==Task::CellLock&&j.state.lock.status==1)j.note=L"配置已记录，尚未生效。请先确保有备用网络，再考虑断电重连。";
        }else{
            j.state=std::move(before);
            j.note=j.state.link.primary()?L"模块正在供网":L"当前默认出口为其他网络";
            j.note+=L"     ·     "+j.state.link.ports;
        }
        j.gotState=true;
    }
}
void App::launch(){
    stop.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    kick.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!stop.h||!kick.h)throw W(L"无法创建监听事件");
    // Only an explicit preference can enable temporary module audio changes
    // or notification previews. A cache may survive an uninstall.
    DWORD seen=0,size=sizeof seen;
    guide=RegGetValueW(HKEY_CURRENT_USER,prefs,L"GuideSeen",RRF_RT_REG_DWORD,nullptr,&seen,&size)!=ERROR_SUCCESS||!seen;
    route.automatic=false;autoBody=false;
    DWORD on=1,n=sizeof on;
    if(RegGetValueW(HKEY_CURRENT_USER,prefs,L"Listen",RRF_RT_REG_DWORD,nullptr,&on,&n)==ERROR_SUCCESS)listening=on!=0;
    on=1;n=sizeof on;
    if(RegGetValueW(HKEY_CURRENT_USER,prefs,L"AutoBody",RRF_RT_REG_DWORD,nullptr,&on,&n)==ERROR_SUCCESS)autoBody=on!=0;
    n=sizeof on;
    if(RegGetValueW(HKEY_CURRENT_USER,prefs,L"AutoBridge",RRF_RT_REG_DWORD,nullptr,&on,&n)==ERROR_SUCCESS)route.automatic=on!=0;
    n=sizeof on;
    if(RegGetValueW(HKEY_CURRENT_USER,prefs,L"VoiceGain",RRF_RT_REG_DWORD,nullptr,&on,&n)==ERROR_SUCCESS&&(on==2||on==4))route.level=on;
    worker=thread([this]{dispatch();});
    pc=pcsetup::inspect();
    route.live=true;scheduleRoute(850);
}
void App::dispatch(){
    unique_ptr<At> at;
    SmsWatch watcher;VoiceSession voice;
    UINT_PTR epoch=deviceEpoch.load();voice.epoch=epoch;
    W attachment;
    auto resetVoice=[&](){
        if(voice.last.status>=0||voice.linger)PostMessageW(window,wmCall,voice.epoch,0);
        voice={};voice.epoch=epoch;
    };
    auto releasePcm=[&](){
        // Never send cleanup to a device that replaced the original one.
        if(at&&voice.epoch==deviceEpoch.load())try{voice.releasePcm(*at);}catch(...){}
    };
    HANDLE waits[]={stop.h,kick.h};
    int state=-1;
    auto status=[&](int code){
        if(state!=code){PostMessageW(window,wmWatch,code,0);state=code;}
    };
    auto postSms=[&](unique_ptr<Message> m){
        auto raw=m.release();
        if(!PostMessageW(window,wmIncoming,epoch,(LPARAM)raw))delete raw;
    };
    while(WaitForSingleObject(stop.h,0)!=WAIT_OBJECT_0){
        unique_ptr<Job> j;
        {
            lock_guard<mutex> guard(gate);
            ResetEvent(kick.h);
            j=std::move(pending);
        }
        if(epoch!=deviceEpoch.load()){
            epoch=deviceEpoch.load();at.reset();resetVoice();attachment.clear();
        }
        if(!listening&&!j&&voice.last.status<0&&GetTickCount64()>=voice.linger){
            releasePcm();at.reset();status(0);
            WaitForMultipleObjects(2,waits,FALSE,INFINITE);continue;
        }
        W error;
        bool waitForDevice=false;
        vector<unique_ptr<Message>> afterInbox;
        auto announce=[&](unique_ptr<Message> m){
            // Post the completed inbox before arrivals that supersede that snapshot.
            if(j&&(j->kind==Task::ReadOnlySms||j->kind==Task::AllSms||j->kind==Task::DeleteSms))
                afterInbox.push_back(std::move(m));
            else postSms(std::move(m));
        };
        try{
            if(j&&j->kind==Task::Reconnect){releasePcm();at.reset();resetVoice();}
            if(!at){
                auto attached=pcsetup::inspect();
                waitForDevice=!attached.roots||attached.state()==pcsetup::State::NeedsDriver;
                ensure(attached.roots==1&&attached.winusb,L"请连接一台模块并在使用引导中检查管理口");
                attachment=attached.ticket();
                at=make_unique<At>();
                watcher=SmsWatch{};
                if(listening){
                    try{
                        auto values=split(at->query("AT+CNMI?","+CNMI:"));
                        auto port=at->query("AT+QURCCFG=\"urcport\"","+QURCCFG:");
                        watcher.eventMode=values.size()>=2&&values[0]!="0"&&values[1]=="1"&&port.find("usbat")!=string::npos;
                    }catch(const Rejected&){}
                }
            }
            if(j)ensure(j->deviceEpoch==epoch&&j->deviceTicket==attachment,L"连接已变化，请重新读取模块");
            auto dispatchEvents=[&](){
                auto notifications=std::move(at->stream.events);at->stream.events.clear();
                for(auto& key:notifications){
                    if(!listening||!watcher.unique(key,GetTickCount64()))continue;
                    auto f=split(key);auto m=make_unique<Message>();
                    try{
                        if(watcher.store.empty())watcher.count(at->query("AT+CPMS?","+CPMS:"));
                        if(autoBody&&f[0]==watcher.store&&at->query("AT+CMGF?","+CMGF:")=="0")*m=at->readSlot(f[1],f[0]);
                    }catch(...){}
                    announce(std::move(m));
                }
                auto now=GetTickCount64();
                bool snapshot=j&&j->all&&(j->kind==Task::AllSms||j->kind==Task::DeleteSms);
                if(now>=watcher.next||!notifications.empty()||snapshot){
                    try{
                        auto used=at->query("AT+CPMS?","+CPMS:");
                        int count=watcher.count(used);
                        if(count>0&&at->stream.events.empty()&&listening){
                            vector<Message> fresh;
                            if(autoBody)try{
                                // A simultaneous CMGL=4 has already marked these slots read.
                                // Retain their UDH instead of posting a second anonymous alert.
                                if(snapshot&&j->store==watcher.store)
                                    fresh=watcher.snapshot(j->messages,count,now);
                                if(int(fresh.size())<count){
                                    at->checkSms();
                                    auto extra=watcher.recent(inbox(at->ask("AT+CMGL=0",15000),watcher.store),
                                                              count-int(fresh.size()),now);
                                    for(auto& m:extra)fresh.push_back(std::move(m));
                                }
                            }catch(const Rejected&){}
                            if(fresh.empty())announce(make_unique<Message>());
                            // Incoming inserts at the front. Present the newest last.
                            for(auto it=fresh.rbegin();it!=fresh.rend();++it)
                                announce(make_unique<Message>(std::move(*it)));
                        }
                    }catch(const Rejected&){}
                    watcher.next=now+(watcher.eventMode?120000:30000);
                }
            };
            if(j&&j->kind==Task::Sample)j->observation=opt::sample(*at);
            else if(j&&j->kind==Task::ObservePlan){
                opt::loadConfig(at->deviceKey);
                ensure(opt::config(*at).matches(j->survey.expected),L"配置已变化，优先级监测暂停");
                j->observation=opt::sample(*at);
                auto attached=at->query("AT+CGATT?","+CGATT:");
                ensure(attached=="0"||attached=="1",L"无法确认附着状态");
                j->attached=attached=="1";
            }
            else if(j&&j->kind==Task::Speed){
                opt::Engine engine{*at,stop.h,cancelTest,[&](opt::Update u){
                    auto p=new opt::Update(std::move(u));
                    if(!PostMessageW(window,wmBench,0,(LPARAM)p))delete p;
                },[&]{
                    if(!at->stream.events.empty())dispatchEvents();
                    if(at->stream.callEvent)voice.sync(*at,window);
                    if(voice.last.status>=0)throw opt::Cancel{};
                }};
                engine.run(j->survey,*j);
                if(j->unlockPending){
                    opt::completeUnlock(at,*j,[&](W t){engine.progress(t);});
                    if(!at)throw W(L"等待模块重新连接，请再次核实原配置");
                    watcher=SmsWatch{};resetVoice();
                    watcher.eventMode=j->gotState&&j->state.cnmi.find(L",1,")!=W::npos&&j->state.urc.find(L"usbat")!=W::npos;
                }
            }else if(j&&j->kind>=Task::DialCall)voice.run(*at,*j,window);
            else if(j)runJob(*at,*j);
            if(j&&j->kind==Task::DeleteSms)watcher.erased(j->erase);
            if(j&&j->gotState)j->record=opt::inspect(at->deviceKey);
            voice.sync(*at,window);
            if(listening||voice.last.status>=0||GetTickCount64()<voice.linger){
                dispatchEvents();
                status(!listening?0:watcher.eventMode?1:2);
                auto now=GetTickCount64();auto wake=min(watcher.next,voice.nextCheck);
                if(!j&&!at->stream.callEvent&&at->stream.events.empty())
                    at->idle(stop.h,kick.h,DWORD(wake>now?wake-now:0));
            }else{releasePcm();at.reset();}
        }catch(const Rejected& e){
            W stage;
            if(j)switch(j->kind){
                case Task::UseAudio:stage=L"通话状态检查";break;
                case Task::DialCall:stage=L"拨号或通话查询";break;
                case Task::AnswerCall:stage=L"接听";break;
                case Task::DropCall:stage=L"挂断";break;
                case Task::Tone:stage=L"按键音";break;
                default:break;
            }
            error=stage+L"模块返回 "+e.text;
        }
        catch(const W& e){error=e;at.reset();}
        catch(...){error=L"请检查设备连接";at.reset();}
        if(!error.empty()&&!at){resetVoice();status(3);}
        if(j){
            j->error=error;
            auto raw=j.release();
            if(!PostMessageW(window,wmDone,0,(LPARAM)raw))delete raw;
        }
        for(auto& m:afterInbox)postSms(std::move(m));
        if(!error.empty()&&!at&&listening)
            WaitForMultipleObjects(2,waits,FALSE,waitForDevice?INFINITE:8000);
    }
    releasePcm();
}
void App::start(Job j,bool quiet){
    if(busy||quitting||modal){if(!quiet&&busy){note=L"正在访问模块，请稍后重试";redraw();}return;}
    quietRefresh=quiet;
    j.deviceEpoch=deviceEpoch.load();j.deviceTicket=pc.ticket();
    if(j.kind==Task::Read||j.kind==Task::Reconnect)refreshDevice=false;
    busy=true;editingLocked=!quiet&&j.kind!=Task::Read&&j.kind!=Task::Sample;
    j.state=s;
    if(j.kind==Task::ReadOnlySms||j.kind==Task::AllSms||j.kind==Task::DeleteSms){
        j.store=messageStore();
        j.all=j.kind==Task::DeleteSms?showAll:j.kind==Task::AllSms;
    }
    if(!quiet)note=j.kind==Task::Read?L"正在更新…":j.kind==Task::Submit?L"正在提交短信…":L"正在访问模块…";
    if(!quiet){controls();redraw();}
    lock_guard<mutex> guard(gate);
    pending=make_unique<Job>(std::move(j));SetEvent(kick.h);
}
void App::notify(bool test,const Message* message){
    voiceToast=false;
    NOTIFYICONDATAW data=tray;
    data.uFlags=NIF_INFO;
    data.dwInfoFlags=NIIF_INFO|NIIF_RESPECT_QUIET_TIME;
    wcscpy_s(data.szInfoTitle,test?L"DJI 4G · 通知测试":L"DJI 4G · 新短信");
    wcscpy_s(data.szInfo,test?L"Windows 通知通道测试。此提示不代表真实来信。":L"模块收到新短信，点击打开收件箱。");
    if(!test&&autoBody&&message&&!message->from.empty()){
        auto heading=L"新短信  ·  "+personLabel(message->from);
        auto body=message->body;
        if(message->partial())heading+=L"  ·  已收 "+to_wstring(message->received)+L"/"+to_wstring(message->total)+L" 段";
        if(body.size()>246){
            body.resize(246);
            if(body.back()>=0xD800&&body.back()<=0xDBFF)body.pop_back();
            body+=L"…";
        }
        if(body.empty())body=L"点击打开收件箱。";
        wcsncpy_s(data.szInfoTitle,heading.c_str(),_TRUNCATE);
        wcsncpy_s(data.szInfo,body.c_str(),_TRUNCATE);
    }
    if(!Shell_NotifyIconW(NIM_MODIFY,&data))note=L"通知请求失败，请检查系统托盘";
    else if(test)note=L"已提交通知测试，请检查 Windows 通知和勿扰设置";
    redraw();
}
void App::updateSms(){
    if(!initialized)return;
    auto h=ctl[Messages];
    auto partsAt=[&](int i){return i>=0&&i<int(display.size())?display[i].parts:vector<SmsSlot>{};};
    auto old=partsAt(selectedMessage);
    int top=int(SendMessageW(h,LB_GETTOPINDEX,0,0));
    auto anchor=partsAt(top);
    display=assemble(sms);
    auto indexOf=[&](const vector<SmsSlot>& parts,int fallback){
        if(!parts.empty())for(int i=0;i<int(display.size());++i)
            if(find(display[i].parts.begin(),display[i].parts.end(),parts.front())!=display[i].parts.end())return i;
        return fallback;
    };
    int next=display.empty()?-1:indexOf(old,clamp(selectedMessage,0,int(display.size())-1));
    marked.erase(remove_if(marked.begin(),marked.end(),[&](auto& parts){
        return none_of(display.begin(),display.end(),[&](auto& m){return parts==m.parts;});
    }),marked.end());
    if(display.empty())batch=false;
    bool shown=GetWindowLongPtrW(ctl[Messages],GWL_STYLE)&WS_VISIBLE;
    if(shown)SendMessageW(ctl[Messages],WM_SETREDRAW,FALSE,0);
    SendMessageW(ctl[Messages],LB_RESETCONTENT,0,0);
    for(auto& m:display)SendMessageW(ctl[Messages],LB_ADDSTRING,0,(LPARAM)m.from.c_str());
    if(shown)SendMessageW(ctl[Messages],WM_SETREDRAW,TRUE,0);
    chooseMessage(next);
    if(next>=0&&(top>0||batch))SendMessageW(h,LB_SETTOPINDEX,indexOf(anchor,max(top,0)),0);
    InvalidateRect(ctl[Messages],nullptr,FALSE);
    redraw();
}
void App::flushSms(ULONGLONG now){
    KillTimer(window,10);
    if(!listening||quitting){notices.clear();return;}
    auto emit=[&](const Message& m){
        ++newCount;lastSms=timestamp();notify(false,&m);
        if(initialized){
            note=m.partial()?L"长短信尚未收齐，补齐后将更新原消息":
                !autoBody?L"收到新短信 · 只提醒模式，点击「全部短信」查看":L"收到新短信，可在「短信」页查看";
            InvalidateRect(ctl[Sms],nullptr,FALSE);redraw();
        }
    };
    auto next=notices.flush(now,emit);
    if(next&&!SetTimer(window,10,UINT(next>now?next-now:1),nullptr))notices.flush(now,emit,true);
}
void App::incoming(unique_ptr<Message> m){
    if(!listening||quitting)return;
    const auto now=GetTickCount64();
    if(!autoBody)*m=Message{};
    if(autoBody&&!m->from.empty()&&!m->parts.empty()&&m->parts.front().store==messageStore()&&showAll){
        const auto& slot=m->parts.front();
        auto existing=find_if(sms.begin(),sms.end(),[&](auto& p){
            return !p.parts.empty()&&p.parts[0].store==slot.store&&p.parts[0].index==slot.index;
        });
        if(existing==sms.end()||existing->parts!=m->parts){
            if(existing!=sms.end())sms.erase(existing);
            sms.insert(sms.begin(),*m);
            if(!loaded&&sms.size()>128)sms.pop_back();
            updateSms();
        }
    }
    notices.push(*m,now,sms);
    flushSms(now);
}
