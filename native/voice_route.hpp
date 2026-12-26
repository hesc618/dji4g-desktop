#pragma once
#include "device.hpp"

enum class RouteOp { None,Probe,Start,Stop,Renew,Import,Tools,Prepare };
// Exists only for an explicit first-use download. Two 32-bit fields used by
// Windows PowerShell: stage + percentage, and a cooperative cancel request.
struct DownloadView {
    HANDLE mapping=nullptr;
    volatile LONG* data=nullptr;
    LONG painted=-1;
    void close(){
        if(data){UnmapViewOfFile(const_cast<LONG*>(data));data=nullptr;}
        if(mapping){CloseHandle(mapping);mapping=nullptr;}
        painted=-1;
    }
    bool create(W& id){
        close();
        GUID guid{};wchar_t formatted[40]{};
        if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,formatted,40))return false;
        id.clear();
        for(auto c:formatted)if(iswxdigit(c))id+=c;
        if(id.size()!=32)return false;
        W key=L"Local\\DJI4G.Voice."+id;
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,8,key.c_str());
        if(!mapping||GetLastError()==ERROR_ALREADY_EXISTS){close();return false;}
        data=static_cast<volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,8));
        if(!data){close();return false;}
        return true;
    }
    void cancel(){if(data)InterlockedExchange(data+1,1);}
    bool cancelled()const{return data&&data[1]!=0;}
    LONG progress()const{return data?data[0]:0;}
    W text()const{
        auto value=progress();
        if(cancelled())return L"正在取消下载…";
        if(value>=500)return L"正在复核本机通话组件…";
        if(value>=400)return L"正在校验语音组件…";
        if(value>=300)return L"正在下载语音组件  ·  "+to_wstring(value-300)+L"%";
        if(value>=200)return L"正在校验连接工具…";
        if(value>=100)return L"正在下载连接工具  ·  "+to_wstring(value-100)+L"%";
        return L"正在检查本机已有的通话组件…";
    }
    DownloadView()=default;
    DownloadView(const DownloadView&)=delete;
    ~DownloadView(){close();}
};
struct VoiceRoute {
    bool live=false,automatic=false,scheduledStart=false,probeDue=false;
    bool attaching=false,recheck=false,retried=false;
    bool enableOnceReady=false,inspectOnce=false;
    DownloadView download;
    unsigned level=1,retries=0;
    ULONGLONG checked=0;
    int state=-1;
    RouteOp active=RouteOp::None;
    HANDLE process=nullptr,wait=nullptr;
    HWND owner=nullptr;
    UINT message=0;
    UINT_PTR sequence=0;
    bool running()const{return active!=RouteOp::None;}
    bool picking()const{return active==RouteOp::Import||active==RouteOp::Tools;}
    bool missingTools()const{return state==19||state==23;}
    bool preparing()const{return active==RouteOp::Prepare;}
    bool setupError()const{return state>=24&&state<=27;}
    bool dormant()const{return !automatic&&state<0;}
    bool mayProbe()const{return automatic||inspectOnce||enableOnceReady;}
    bool missingPackages()const{return dormant()||missingTools()||state==12||setupError();}
    bool canEnable()const{return !automatic&&(state==10||state==17||state==0);}
    void cancelSetup(){enableOnceReady=false;inspectOnce=false;download.cancel();}
    bool available()const{return state==0||state==20;}
    bool needStart()const{return automatic&&state==10;}
    static W name(RouteOp op){
        switch(op){
        case RouteOp::Start:return L"Start";
        case RouteOp::Stop:return L"Stop";
        case RouteOp::Renew:return L"Renew";
        case RouteOp::Import:return L"Import";
        case RouteOp::Tools:return L"Tools";
        case RouteOp::Prepare:return L"Prepare";
        default:return L"Probe";
        }
    }
    W label()const{
        if(scheduledStart)return L"即将启动";
        switch(active){
        case RouteOp::Probe:return L"检测中";
        case RouteOp::Start:return L"启动中";
        case RouteOp::Stop:return L"停止中";
        case RouteOp::Renew:return L"重建中";
        case RouteOp::Import:return L"导入中";
        case RouteOp::Tools:return L"选择中";
        case RouteOp::Prepare:return L"准备中";
        default:break;
        }
        if(dormant())return L"未启用";
        switch(state){
        case 0:return L"已就绪";
        case 10:return L"待启动";
        case 11:return L"未连接";
        case 12:return L"缺少组件";
        case 13:return L"被占用";
        case 14:return L"启动失败";
        case 15:return L"操作中";
        case 16:return L"已缓存";
        case 17:return L"已停止";
        case 18:return L"已取消";
        case 19:return L"缺少 ADB";
        case 20:return L"外部就绪";
        case 21:return L"检测超时";
        case 22:return L"助手异常";
        case 23:return L"工具无效";
        case 24:return L"下载失败";
        case 25:return L"校验失败";
        case 26:return L"保存失败";
        case 27:return L"已取消";
        default:return L"待检测";
        }
    }
    W detail()const{
        if(scheduledStart)return L"即将启动临时语音桥，可能短暂断网";
        if(preparing())return download.text();
        if(enableOnceReady)return L"正在核对模块连接和授权…";
        if(active==RouteOp::Renew)return L"正在建立本次通话的独立语音通道";
        if(active==RouteOp::Start)return L"正在启用临时音频路由，可能短暂断网";
        if(running())return L"正在处理语音桥，请稍候";
        if(dormant())return L"电脑通话音频按需启用";
        switch(state){
        case 0:return automatic?L"接通后自动使用所选麦克风和扬声器":L"已就绪 · 自动启动已关闭";
        case 10:return L"可在高级设置中开启自动连接";
        case 11:return L"请检查模块的 ADB 连接和授权";
        case 12:return L"可从 GitHub 自动获取缺少的语音组件";
        case 13:return L"语音通道已被占用，未中断其他应用";
        case 14:return L"双向通道未就绪，可点重新检测";
        case 15:return L"已有语音助手运行中，稍后重新检测";
        case 17:return L"自动连接已关闭，可在高级设置中启用";
        case 19:return L"可从 GitHub 自动获取连接工具及语音组件";
        case 20:return L"复用外部语音桥，不接管其他应用";
        case 21:return L"语音助手超时，请重新检测";
        case 22:return L"语音助手启动失败，请检查完整安装";
        case 23:return L"连接工具无效，可重新下载或手动选择";
        case 24:return L"无法下载，请检查 GitHub 连接后重试";
        case 25:return L"文件校验失败，未使用异常组件";
        case 26:return L"无法保存组件，请检查磁盘空间和写入权限";
        case 27:return L"已取消，可再次启用并复用已校验的组件";
        default:return automatic?L"自动检测语音桥 · 接通后启用音频":L"自动启动已关闭 · 可手动启用";
        }
    }
    static void CALLBACK onExit(void* ctx,BOOLEAN timed){
        auto& r=*static_cast<VoiceRoute*>(ctx);
        PostMessageW(r.owner,r.message,r.sequence,timed?1:0);
    }
    // Process exit always signals completion. Only a first-use download
    // needs a short-lived progress display, never a resident PowerShell.
    bool launch(HWND h,UINT msg,RouteOp op,const W& script){
        if(!live||running()||GetFileAttributesW(script.c_str())==INVALID_FILE_ATTRIBUTES)return false;
        wchar_t sys[MAX_PATH]{};
        if(!GetSystemDirectoryW(sys,MAX_PATH))return false;
        W shell=W(sys)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        W cmd=L"\""+shell+L"\" -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -WindowStyle Hidden -File \""+
            script+L"\" -Client -Action "+name(op);
        if(op==RouteOp::Prepare){
            W id;
            if(!download.create(id))return false;
            cmd+=L" -DownloadId "+id;
        }
        STARTUPINFOW si{sizeof si};PROCESS_INFORMATION pi{};
        if(!CreateProcessW(shell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,nullptr,&si,&pi)){download.close();return false;}
        CloseHandle(pi.hThread);
        process=pi.hProcess;owner=h;message=msg;++sequence;
        DWORD timeout=op==RouteOp::Import||op==RouteOp::Tools?INFINITE:op==RouteOp::Prepare?210000:45000;
        if(!RegisterWaitForSingleObject(&wait,process,onExit,this,timeout,WT_EXECUTEONLYONCE)){
            download.cancel();download.close();
            CloseHandle(process);process=nullptr;wait=nullptr;return false;
        }
        if(op==RouteOp::Prepare)SetTimer(owner,9,250,nullptr);
        active=op;return true;
    }
    int finish(bool timeout=false){
        bool installing=preparing();
        bool cancelled=download.cancelled();
        if(installing&&owner)KillTimer(owner,9);
        if(wait){UnregisterWaitEx(wait,INVALID_HANDLE_VALUE);wait=nullptr;}
        DWORD code=22;
        if(process){
            if(timeout&&WaitForSingleObject(process,0)==WAIT_TIMEOUT)TerminateProcess(process,21);
            if(!GetExitCodeProcess(process,&code))code=22;
            CloseHandle(process);process=nullptr;
        }
        active=RouteOp::None;
        download.close();
        if(installing&&(cancelled||timeout))return cancelled?27:24;
        if(installing&&code>=24&&code<=27)return int(code);
        return timeout?21:(code==0||(code>=10&&code<=20)||code==23)?int(code):22;
    }
    VoiceRoute()=default;
    VoiceRoute(const VoiceRoute&)=delete;
    ~VoiceRoute(){cancelSetup();finish();}
};
