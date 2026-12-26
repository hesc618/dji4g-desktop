#pragma once
#include "device.hpp"

enum class RouteOp { None,Probe,Start,Stop,Renew,Import,Tools };
struct VoiceRoute {
    bool live=false,automatic=true,scheduledStart=false,probeDue=false;
    bool attaching=false,recheck=false,retried=false;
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
    bool available()const{return state==0||state==20;}
    bool needStart()const{return automatic&&state==10;}
    static W name(RouteOp op){
        switch(op){
        case RouteOp::Start:return L"Start";
        case RouteOp::Stop:return L"Stop";
        case RouteOp::Renew:return L"Renew";
        case RouteOp::Import:return L"Import";
        case RouteOp::Tools:return L"Tools";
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
        default:break;
        }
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
        default:return L"待检测";
        }
    }
    W detail()const{
        if(scheduledStart)return L"即将启动临时语音桥，可能短暂断网";
        if(active==RouteOp::Renew)return L"正在建立本次通话的独立语音通道";
        if(active==RouteOp::Start)return L"正在启用临时音频路由，可能短暂断网";
        if(running())return L"正在处理语音桥，请稍候";
        switch(state){
        case 0:return automatic?L"接通后自动使用所选麦克风和扬声器":L"已就绪 · 自动启动已关闭";
        case 10:return L"可在高级设置中开启自动连接";
        case 11:return L"请检查模块的 ADB 连接和授权";
        case 12:return L"请在高级设置中导入兼容的 APK";
        case 13:return L"语音通道已被占用，未中断其他应用";
        case 14:return L"双向通道未就绪，可点重新检测";
        case 15:return L"已有语音助手运行中，稍后重新检测";
        case 17:return L"自动连接已关闭，可在高级设置中启用";
        case 19:return L"缺少连接工具，请打开使用引导";
        case 20:return L"复用外部语音桥，不接管其他应用";
        case 21:return L"语音助手超时，请重新检测";
        case 22:return L"语音助手启动失败，请检查完整安装";
        case 23:return L"工具不完整或签名无效，请重新选择";
        default:return automatic?L"自动检测语音桥 · 接通后启用音频":L"自动启动已关闭 · 可手动启用";
        }
    }
    static void CALLBACK onExit(void* ctx,BOOLEAN timed){
        auto& r=*static_cast<VoiceRoute*>(ctx);
        PostMessageW(r.owner,r.message,r.sequence,timed?1:0);
    }
    // The wait exists only while a one-shot helper runs. No resident PowerShell,
    // polling loop or wait on the UI/AT threads.
    bool launch(HWND h,UINT msg,RouteOp op,const W& script){
        if(!live||running()||GetFileAttributesW(script.c_str())==INVALID_FILE_ATTRIBUTES)return false;
        wchar_t sys[MAX_PATH]{};
        if(!GetSystemDirectoryW(sys,MAX_PATH))return false;
        W shell=W(sys)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        W cmd=L"\""+shell+L"\" -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -WindowStyle Hidden -File \""+
            script+L"\" -Client -Action "+name(op);
        STARTUPINFOW si{sizeof si};PROCESS_INFORMATION pi{};
        if(!CreateProcessW(shell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,nullptr,&si,&pi))return false;
        CloseHandle(pi.hThread);
        process=pi.hProcess;owner=h;message=msg;++sequence;
        if(!RegisterWaitForSingleObject(&wait,process,onExit,this,op==RouteOp::Import||op==RouteOp::Tools?INFINITE:45000,WT_EXECUTEONLYONCE)){
            CloseHandle(process);process=nullptr;wait=nullptr;return false;
        }
        active=op;return true;
    }
    int finish(bool timeout=false){
        if(wait){UnregisterWaitEx(wait,INVALID_HANDLE_VALUE);wait=nullptr;}
        DWORD code=22;
        if(process){
            if(timeout&&WaitForSingleObject(process,0)==WAIT_TIMEOUT)TerminateProcess(process,21);
            if(!GetExitCodeProcess(process,&code))code=22;
            CloseHandle(process);process=nullptr;
        }
        active=RouteOp::None;
        return timeout?21:(code==0||(code>=10&&code<=20)||code==23)?int(code):22;
    }
    VoiceRoute()=default;
    VoiceRoute(const VoiceRoute&)=delete;
    ~VoiceRoute(){finish();}
};
