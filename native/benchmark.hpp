#pragma once
#include "optimizer.hpp"
#include "voice.hpp"

namespace opt {
struct Cancel{};
struct BadRun{W why;};
struct Child{
    HANDLE h=nullptr;
    ~Child(){
        if(!h)return;
        if(WaitForSingleObject(h,0)==WAIT_TIMEOUT){TerminateProcess(h,1);WaitForSingleObject(h,2000);}
        CloseHandle(h);
    }
};
struct Transfer{double rate=0,ms=0;};
constexpr DWORD downBytes=2097152,upBytes=262144;
inline MIB_IF_ROW2 counters(ULONG index){
    MIB_IF_ROW2 row{};row.InterfaceIndex=index;
    if(!index||GetIfEntry2(&row)!=NO_ERROR||row.OperStatus!=IfOperStatusUp)throw BadRun{L"模块网卡离线"};
    return row;
}
inline Transfer parseTransfer(const string& out,const W& ip,DWORD bytes,bool up){
    istringstream in(out);string src;int http=0;double size=0,dns=0,connect=0,tls=0,first=0,total=0;
    in>>src>>http>>size>>dns>>connect>>tls>>first>>total;
    if(!in||wide(src)!=ip||http!=200||size!=bytes)throw BadRun{L"出口或响应异常"};
    // Exclude setup, but include the upload acknowledgement in the upload duration.
    double dt=total-(up?tls:first);
    if(!(dt>0&&connect>=dns))throw BadRun{L"无效的计时结果"};
    return {bytes*8e-6/dt,1000*(connect-dns)};
}
inline bool routable(const Link& net){
    return net.index&&net.up&&!net.ip.empty()&&!net.gateway.empty()&&net.ip.find(L"169.254.")!=0;
}
inline void renewModule(ULONG index){
    ULONG n=0;
    if(!index||GetInterfaceInfo(nullptr,&n)!=ERROR_INSUFFICIENT_BUFFER||!n)return;
    vector<BYTE> info(n);
    auto list=reinterpret_cast<IP_INTERFACE_INFO*>(info.data());
    if(GetInterfaceInfo(list,&n)!=NO_ERROR)return;
    for(int i=0;i<list->NumAdapters;i++)if(list->Adapter[i].Index==index){
        IpRenewAddress(&list->Adapter[i]);return;
    }
}
inline Transfer transfer(const Link& net,bool up,DWORD bytes,const function<void(HANDLE)>& pump){
    IN_ADDR ip{};
    if(!routable(net)||InetPtonW(AF_INET,net.ip.c_str(),&ip)!=1)throw BadRun{L"模块无 IPv4 地址或网关"};
    auto before=counters(net.index);
    wchar_t sys[MAX_PATH]{};
    ensure(GetSystemDirectoryW(sys,MAX_PATH)>0,L"找不到系统目录");
    W curl=W(sys)+L"\\curl.exe";
    W cmd=L"\""+curl+L"\" -q -4 --silent --noproxy \"*\" --interface "+net.ip+
        L" --connect-timeout 6 --max-time 32 -o NUL -w \"%{local_ip} %{response_code} "+
        (up?L"%{size_upload}":L"%{size_download}")+
        L" %{time_namelookup} %{time_connect} %{time_appconnect} %{time_starttransfer} %{time_total}\" ";
    if(up)cmd+=L"-H \"Expect:\" -H \"Content-Type: application/octet-stream\" --data-binary @- https://speed.cloudflare.com/__up";
    else cmd+=L"https://speed.cloudflare.com/__down?bytes="+to_wstring(bytes)+L"&t="+to_wstring(GetTickCount64());
    SECURITY_ATTRIBUTES sa{sizeof sa,nullptr,TRUE};
    Handle inRead,inWrite,outRead,outWrite;
    ensure(CreatePipe(&inRead.h,&inWrite.h,&sa,0)&&CreatePipe(&outRead.h,&outWrite.h,&sa,0)&&
        SetHandleInformation(inWrite.h,HANDLE_FLAG_INHERIT,0)&&SetHandleInformation(outRead.h,HANDLE_FLAG_INHERIT,0),L"测速管道创建失败");
    STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=inRead.h;si.hStdOutput=si.hStdError=outWrite.h;
    PROCESS_INFORMATION pi{};
    ensure(CreateProcessW(curl.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,sys,&si,&pi),L"请检查 Windows 系统 curl.exe");
    Child child{pi.hProcess};CloseHandle(pi.hThread);
    auto close=[](Handle& x){CloseHandle(x.h);x.h=nullptr;};
    close(inRead);close(outWrite);
    if(up){
        vector<BYTE> zeros(bytes);DWORD n=0;
        if(!WriteFile(inWrite.h,zeros.data(),bytes,&n,nullptr)||n!=bytes)throw BadRun{L"上传准备失败"};
    }
    close(inWrite);
    auto end=GetTickCount64()+36000;
    while(WaitForSingleObject(child.h,0)==WAIT_TIMEOUT){
        if(GetTickCount64()>end)throw BadRun{L"测速超时"};
        pump(child.h);
    }
    DWORD code=0,n=0;char result[512]{};
    if(!GetExitCodeProcess(child.h,&code)||code||!ReadFile(outRead.h,result,sizeof result-1,&n,nullptr))
        throw BadRun{(up?L"上传失败 · curl ":L"下载失败 · curl ")+to_wstring(code)};
    auto after=counters(net.index);
    auto a=up?before.OutOctets:before.InOctets,b=up?after.OutOctets:after.InOctets;
    if(bytes>=upBytes&&(b<a||b-a<bytes))throw BadRun{L"网卡流量未核实"};
    return parseTransfer(string(result,n),net.ip,bytes,up);
}
struct Engine {
    At& at;
    HANDLE stop;
    atomic<bool>& cancel;
    function<void(Update)> post;
    function<void()> events;
    int step=0;
    Signal measuring;
    ULONGLONG nextSample=0;
    void check(){
        if(cancel||WaitForSingleObject(stop,0)==WAIT_OBJECT_0)throw Cancel{};
        events();
    }
    void progress(W text,Signal v={}){
        post({text,v,{},false,step});
    }
    void wait(HANDLE child){
        at.idle(stop,child?child:stopWait(),250);
        check();
        if(measuring.valid()&&GetTickCount64()>=nextSample){
            verify();nextSample=GetTickCount64()+1000;
        }
    }
    Handle timer;
    HANDLE stopWait(){
        if(timer.h==INVALID_HANDLE_VALUE)timer.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ensure(timer.h!=nullptr,L"无法等待注册");return timer.h;
    }
    void verify(){
        auto v=sample(at);
        if(!v.valid()||!measuring.same(v))throw BadRun{L"测试中切换小区"};
        progress(L"",v);
    }
    Link waitData(const Aim& target){
        auto end=GetTickCount64()+18000;
        for(;;){
            check();
            auto net=linkInfo();
            progress(L"确认数据链路   "+target.label());
            try{
                transfer(net,false,4096,[&](HANDLE child){wait(child);});
                if(target.accepts(sample(at)))return net;
            }catch(const BadRun&){}
            if(GetTickCount64()>=end)throw BadRun{L"驻留后网络不可用"};
            for(int i=0;i<5;i++)wait(nullptr);
        }
    }
    Signal settle(const Aim& target){
        auto end=GetTickCount64()+25000;
        Signal last;
        do{
            check();
            auto v=sample(at);
            progress(L"等待驻留   "+target.label(),v);
            if(target.accepts(v)&&last.same(v)&&last.valid()&&at.query("AT+CGATT?","+CGATT:")=="1")return v;
            last=v;
            for(int i=0;i<4;i++)wait(nullptr);
        }while(GetTickCount64()<end);
        throw BadRun{L"未驻留或未附着"};
    }
    void run(const Survey& plan,Job& j){
        Radio radio{at};
        Config old;
        bool armed=false;
        W error;
        try{
            ensure(calls(at.ask("AT+CLCC")).status<0,L"请先结束通话");
            if(plan.recover){
                old=loadConfig(at.deviceKey);armed=true;
            }else{
                if(plan.priority&&plan.cursor>0){
                    old=loadConfig(at.deviceKey);
                    ensure(radio.read().matches(plan.expected),L"已暂停优先级，当前配置与上次结果不符");
                    armed=true;
                }else if(plan.changes){
                    ensure(!pendingRestore(),L"请先核对优先级或恢复记录");
                    auto live=readState(at,linkInfo());
                    old=radio.read();
                    ensure(old.known()&&old.lock.status==0&&old.matches({j.state.mode,j.state.mask,j.state.lock})&&live.fw==j.state.fw,L"配置已变化或待生效，请刷新后再试");
                    ensure(old.mode==3||!old.lock.action,L"请核对原制式与锁定状态");
                    if(plan.priority){
                        ensure(plan.allowed==live.original&&!plan.allowed.empty(),L"原始频段列表已变化");
                    }else{
                    progress(L"预检模块网络，尚未写入");
                    try{transfer(live.link,false,4096,[&](HANDLE child){wait(child);});}
                    catch(const BadRun&){
                        for(int i=0;i<4;i++)wait(nullptr);
                        transfer(linkInfo(),false,4096,[&](HANDLE child){wait(child);});
                    }
                    }
                    check();
                    backup(live);saveConfig(old,at.deviceKey,plan.priority?Purpose::Priority:Purpose::Survey);armed=true;
                }
                step=plan.cursor;
                for(auto aim:plan.targets){
                    check();++step;
                    Result result;result.aim=aim;
                    progress(L"准备测试   "+aim.label());
                    if(plan.priority){
                        if(aim.band)ensure(hasBand(plan.allowed,aim.band),L"频段超出原始范围");
                        progress(L"按优先级尝试   "+aim.label());
                        prefer(radio,aim,plan.allowed);
                        try{
                            settle(aim);check();
                            auto locked=radio.read();
                            Lock target{aim.band?0:aim.p<0?1:2,aim.f,max(0,aim.p)};
                            Config expected{3,aim.band?flipBand("0",aim.band):plan.allowed,target};
                            ensure(locked.matches(expected),L"优先级配置与回读不符");
                            j.state=readState(at,linkInfo());j.gotState=true;
                            check();
                            if(!aim.accepts(sample(at)))throw BadRun{L"驻留已变化"};
                            j.committed=locked;j.winner=step-1;
                            j.note=L"优先级 "+to_wstring(step)+L" · "+aim.label()+L"  已驻留，后台监测中";
                            return;
                        }catch(const BadRun&){continue;}
                    }
                    if(plan.changes)tune(radio,aim);
                    try{
                        result.cell=settle(aim);
                        auto net=plan.changes?waitData(aim):linkInfo();
                        result.cell=sample(at);
                        if(!aim.accepts(result.cell))throw BadRun{L"驻留状态已变化"};
                        measuring=result.cell;
                        for(int i=1;i<=plan.rounds;i++){
                            W prefix=measuring.label()+L"   ·   "+to_wstring(i)+L"/"+to_wstring(plan.rounds);
                            check();verify();progress(prefix+L"   下载");
                            auto cb=[&](HANDLE child){wait(child);};
                            auto down=transfer(net,false,downBytes,cb);
                            check();verify();progress(prefix+L"   上传");
                            auto up=transfer(net,true,upBytes,cb);
                            check();verify();
                            result.runs.push_back({down.rate,up.rate,(down.ms+up.ms)/2});
                        }
                    }catch(const BadRun& e){result.error=e.why;}
                    measuring={};post({L"完成   "+aim.label(),{},result,true,step});
                }
                if(plan.priority)error=L"所有候选均未持续驻留";
            }
        }catch(const Cancel&){error=L"已取消";}
        catch(const BadRun& e){error=L"网络预检失败 · "+e.why;}
        catch(const W& e){error=e;}
        catch(const Rejected& e){error=L"模块拒绝操作 · "+e.text;}
        catch(...){error=L"测试异常";}
        if(armed){
            progress(L"正在恢复测试前的制式、频段和小区锁");
            bool ok=false;
            try{ok=restore(radio,old);}catch(...){}
            if(ok&&DeleteFileW(journal().c_str()))j.note=L"原配置已恢复并回读核实";
            else{
                j.note=L"恢复待核实，请检查小区锁状态并点击「恢复原配置」";
                try{
                    auto current=config(at);
                    j.unlockPending=old.lock.action==0&&current.lock.action==0&&current.lock.status==1&&
                        current.mode==old.mode&&current.mask==old.mask;
                }catch(...){}
            }
        }else j.note=L"未写入模块配置";
        if(!error.empty())j.note=error+L"   ·   "+j.note;
        else if(!plan.recover)j.note=L"测速结束   ·   "+j.note;
        try{j.state=readState(at,linkInfo());j.gotState=true;}catch(...){}
    }
};
// A pending unlock is not a completed restore. Only this specific state permits one restart.
inline bool completeUnlock(unique_ptr<At>& port,Job& j,const function<void(W)>& progress){
    if(!j.unlockPending||!port||!pendingRestore())return false;
    auto old=loadConfig(port->deviceKey);
    auto now=config(*port);
    if(old.lock.action!=0||now.lock.action!=0||old.mode!=now.mode||old.mask!=now.mask)return false;
    auto key=port->deviceKey;
    if(now.lock.status==1){
        if(calls(port->ask("AT+CLCC")).status>=0)return false;
        progress(L"解锁待生效，正在重启模块并核对原配置…");
        try{port->ask("AT+CFUN=1,1",8000);}
        catch(const Rejected&){return false;}
        catch(const W&){} // USB can disappear before the final OK.
        port.reset();j.gotState=false;
        auto end=GetTickCount64()+60000;
        Sleep(2400);
        do{
            try{
                if(!port)port=make_unique<At>();
                if(port->deviceKey!=key)return false;
                now=config(*port);
                if(now.matches(old))break;
            }catch(...){port.reset();}
            Sleep(1200);
        }while(GetTickCount64()<end);
    }
    if(!port||!now.matches(old)||!DeleteFileW(journal().c_str()))return false;
    auto offset=j.note.find(L"恢复待核实");
    j.note=(offset==W::npos?W{}:j.note.substr(0,offset))+L"小区锁已解除，原制式和频段已回读核实";
    progress(L"核对模块网卡地址与网关…");
    Link net=linkInfo();
    for(int i=0;i<8&&!routable(net);i++){Sleep(1000);net=linkInfo();}
    if(!routable(net)&&net.index&&net.up&&net.dhcp){
        progress(L"仅续租模块网卡的 DHCP 地址…");
        renewModule(net.index);
        for(int i=0;i<6&&!routable(net);i++){Sleep(1000);net=linkInfo();}
    }
    if(!routable(net))j.note+=L"，网卡地址或网关尚未恢复";
    try{j.state=readState(*port,linkInfo());j.gotState=true;}catch(...){}
    return true;
}
}