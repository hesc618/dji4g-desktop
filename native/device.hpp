#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0a00
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <winusb.h>
#include <shlobj.h>
#include <memory>
#include <map>
#include <array>
#include <functional>
#include "sms.hpp"

inline W timestamp(bool file=false){
    SYSTEMTIME t;GetLocalTime(&t);
    wchar_t s[64];
    if(file)swprintf_s(s,L"%04u%02u%02u-%02u%02u%02u-%03u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    else swprintf_s(s,L"%02u:%02u:%02u",t.wHour,t.wMinute,t.wSecond);
    return s;
}
struct Handle{
    HANDLE h=INVALID_HANDLE_VALUE;
    Handle()=default;
    Handle(const Handle&)=delete;
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
inline void ensure(bool ok,const W& why){if(!ok)throw why;}
inline W home(){
    wchar_t s[MAX_PATH]{};
    ensure(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,s)==S_OK,L"无法定位本地数据目录");
    W dir=W(s)+L"\\DJI4G";
    CreateDirectoryW(dir.c_str(),nullptr);
    return dir;
}
inline void saveFile(const W& path,const W& data){
    int size=WideCharToMultiByte(CP_UTF8,0,data.c_str(),-1,nullptr,0,nullptr,nullptr);
    vector<char> bytes(size);
    WideCharToMultiByte(CP_UTF8,0,data.c_str(),-1,bytes.data(),size,nullptr,nullptr);
    Handle file;
    file.h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    DWORD n=0;
    ensure(file.h!=INVALID_HANDLE_VALUE&&size>0&&WriteFile(file.h,bytes.data(),size-1,&n,nullptr)&&n==DWORD(size-1),L"保存失败，请检查文件路径");
}
struct Link{
    ULONG index=0,v4=0,v6=0,mtu=0;
    W name,ip,gateway,route,ports;
    bool up=false,dhcp=false;
    bool primary()const{return index&&(v4==index||v6==index);}
};
inline pair<ULONG,ULONG> routes(){
    SOCKADDR_IN a{};a.sin_family=AF_INET;InetPtonW(AF_INET,L"203.0.113.1",&a.sin_addr);
    SOCKADDR_IN6 b{};b.sin6_family=AF_INET6;InetPtonW(AF_INET6,L"2001:db8::1",&b.sin6_addr);
    DWORD v4=0,v6=0;
    if(GetBestInterfaceEx((sockaddr*)&a,&v4))v4=0;
    if(GetBestInterfaceEx((sockaddr*)&b,&v6))v6=0;
    return {v4,v6};
}
inline W ipstr(SOCKET_ADDRESS x){
    wchar_t ip[64]{};
    if(!x.lpSockaddr||x.lpSockaddr->sa_family!=AF_INET)return {};
    InetNtopW(AF_INET,&reinterpret_cast<sockaddr_in*>(x.lpSockaddr)->sin_addr,ip,64);
    return ip;
}
struct DevList{
    HDEVINFO h;
    ~DevList(){if(h!=INVALID_HANDLE_VALUE)SetupDiDestroyDeviceInfoList(h);}
};
inline constexpr GUID managementClass={0xb539fb68,0x6165,0x47ca,{0xac,0x17,0x1e,0x29,0xd3,0xf6,0xf2,0x2c}};
inline Link linkInfo(){
    Link info;
    DevList dev{SetupDiGetClassDevsW(nullptr,L"USB",nullptr,DIGCF_PRESENT|DIGCF_ALLCLASSES)};
    SP_DEVINFO_DATA d{};d.cbSize=sizeof d;
    W guid;
    for(DWORD i=0;SetupDiEnumDeviceInfo(dev.h,i,&d);i++){
        wchar_t id[512]{};
        if(!SetupDiGetDeviceInstanceIdW(dev.h,&d,id,512,nullptr))continue;
        W name=id;
        if(name.find(L"USB\\VID_2CA3&PID_4006&MI_")!=0)continue;
        W mi=name.substr(name.find(L"MI_"),5);
        wchar_t service[128]{};
        SetupDiGetDeviceRegistryPropertyW(dev.h,&d,SPDRP_SERVICE,nullptr,(BYTE*)service,sizeof service,nullptr);
        if(service[0])info.ports+=mi+L" "+service+L"    ";
        if(mi!=L"MI_00")continue;
        auto key=SetupDiOpenDevRegKey(dev.h,&d,DICS_FLAG_GLOBAL,0,DIREG_DRV,KEY_READ);
        if(key!=INVALID_HANDLE_VALUE){
            wchar_t buf[128]{};DWORD n=sizeof buf;
            auto ok=RegQueryValueExW(key,L"NetCfgInstanceId",nullptr,nullptr,(BYTE*)buf,&n);
            RegCloseKey(key);
            if(ok==ERROR_SUCCESS)guid=buf;
        }
    }
    auto [v4,v6]=routes();info.v4=v4;info.v6=v6;
    ULONG size=16384;
    vector<BYTE> mem(size);
    ULONG status=0;
    for(int n=0;n<3;n++){
        mem.resize(size);
        status=GetAdaptersAddresses(AF_UNSPEC,GAA_FLAG_INCLUDE_GATEWAYS|GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,(IP_ADAPTER_ADDRESSES*)mem.data(),&size);
        if(status!=ERROR_BUFFER_OVERFLOW)break;
    }
    W a4=L"—",a6=L"—";
    if(!status)for(auto a=(IP_ADAPTER_ADDRESSES*)mem.data();a;a=a->Next){
        if(v4&&a->IfIndex==v4)a4=a->FriendlyName;
        if(v6&&a->Ipv6IfIndex==v6)a6=a->FriendlyName;
        if(guid.empty()||_wcsicmp(wide(a->AdapterName).c_str(),guid.c_str()))continue;
        info.index=a->IfIndex;info.name=a->FriendlyName;info.mtu=a->Mtu;info.up=a->OperStatus==IfOperStatusUp;info.dhcp=a->Dhcpv4Enabled;

        for(auto p=a->FirstUnicastAddress;p;p=p->Next)if(!(info.ip=ipstr(p->Address)).empty())break;
        for(auto p=a->FirstGatewayAddress;p;p=p->Next)if(!(info.gateway=ipstr(p->Address)).empty())break;
    }
    info.route=a4==a6?L"IPv4 + IPv6   "+a4:L"IPv4   "+a4+L"   /   IPv6   "+a6;
    return info;
}
struct Rejected{W text;};
struct Stream {
    string fragment;
    bool callEvent=false;
    Lines events;
    Lines feed(const char* bytes,size_t n){
        fragment.append(bytes,n);
        Lines response;
        size_t start=0;
        for(;;){
            auto j=fragment.find_first_of("\r\n",start);
            if(j==string::npos)break;
            auto line=trim(fragment.substr(start,j-start));start=j+1;
            if(line.empty())continue;
            if(line=="RING"||line.find("+CRING:")==0||line.find("+CLIP:")==0||line.find("VOICE CALL")==0||
                line=="NO CARRIER"||line=="BUSY"||line=="NO ANSWER")callEvent=true;
            if(line.find("+CMTI:")==0){
                auto p=split(line.substr(6));
                if(p.size()==2 && (p[0]=="\"ME\""||p[0]=="\"SM\""||p[0]=="\"MT\"") &&
                    !p[1].empty()&&p[1].size()<6&&p[1].find_first_not_of("0123456789")==string::npos&&events.size()<128)
                    events.push_back(plain(p[0])+","+p[1]);
            }else response.push_back(std::move(line));
        }
        fragment.erase(0,start);
        if(fragment.size()>8192)fragment.clear();
        return response;
    }
};
class At {
    Handle file;
    struct Usb {
        WINUSB_INTERFACE_HANDLE h=nullptr;
        ~Usb(){if(h)WinUsb_Free(h);}
    } usb;
    void write(const string& s){
        ULONG n=0;
        ensure(WinUsb_WritePipe(usb.h,4,(PUCHAR)s.data(),ULONG(s.size()),&n,nullptr)&&n==s.size(),L"管理口写入失败");
    }
    Lines receive(const string& echo,int timeout,bool prompt=false){
        auto end=GetTickCount64()+timeout;
        Lines result;size_t total=0;
        while(GetTickCount64()<end&&total<262144){
            UCHAR bytes[4096];ULONG n=0;
            if(!WinUsb_ReadPipe(usb.h,0x86,bytes,sizeof bytes,&n,nullptr)){
                if(GetLastError()==ERROR_SEM_TIMEOUT)continue;
                throw W(L"管理口已断开");
            }
            total+=n;
            for(auto& line:stream.feed((char*)bytes,n)){
                if(line==echo)continue;
                if(line=="OK"){ensure(!prompt,L"未收到短信提示");return result;}
                if(echo.find("ATD")==0&&(line=="NO CARRIER"||line=="BUSY"||line=="NO ANSWER"))throw Rejected{wide(line)};
                if(line=="ERROR"||line.find("+CME ERROR")==0||line.find("+CMS ERROR")==0)throw Rejected{wide(line)};
                result.push_back(std::move(line));
            }
            if(prompt&&trim(stream.fragment)==">"){stream.fragment.clear();return {};}
        }
        throw W(L"等待模块响应超时");
    }
public:
    At(){
        auto g=managementClass;
        wchar_t path[4096]{};
        ensure(CM_Get_Device_Interface_ListW(&g,nullptr,path,4096,0)==CR_SUCCESS,L"无法枚举管理口");
        W identity=path;
        for(auto& ch:identity)ch=towlower(ch);
        ensure(*path&&
            wcslen(path)<4095&&!path[wcslen(path)+1]&&identity.find(LR"(\\?\usb#vid_2ca3&pid_4006&mi_04#)")==0,
            L"请连接一台已配置 MI_04 WinUSB 的一代模块");
        // Store a stable local key only, not the USB instance path.
        for(auto ch:identity)deviceKey=(deviceKey^ch)*1099511628211ULL;
        file.h=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        ensure(file.h!=INVALID_HANDLE_VALUE&&WinUsb_Initialize(file.h,&usb.h),L"管理口不可用或正被占用");
        USB_INTERFACE_DESCRIPTOR desc{};
        ensure(WinUsb_QueryInterfaceSettings(usb.h,0,&desc)&&desc.bInterfaceNumber==4&&desc.bInterfaceClass==255&&desc.bNumEndpoints==3,L"USB 布局不符");
        int hits=0;
        for(UCHAR i=0;i<3;i++){
            WINUSB_PIPE_INFORMATION pipe{};
            if(WinUsb_QueryPipe(usb.h,0,i,&pipe)&&pipe.PipeType==UsbdPipeTypeBulk&&pipe.MaximumPacketSize==512&&(pipe.PipeId==4||pipe.PipeId==0x86)){
                ULONG ms=2200;
                ensure(WinUsb_SetPipePolicy(usb.h,pipe.PipeId,PIPE_TRANSFER_TIMEOUT,sizeof ms,&ms),L"管理口超时设置失败");
                hits|=pipe.PipeId==4?1:2;
            }
        }
        ensure(hits==3,L"USB 端点不匹配");
        ask("AT");
        for(const auto& line:ask("ATI")){
            if(line.find("QDC507")==0)model=line;
            if(line.find("Revision:")==0)firmware=trim(line.substr(9));
        }
        ensure(model=="QDC507",L"未识别为 QDC507");
    }
    ULONGLONG deviceKey=14695981039346656037ULL;
    string model,firmware;
    W phone;
    bool phoneQueried=false;
    Stream stream;
    // Idle read has no deadline in the USB driver. Stop or work signals wake this thread.
    void idle(HANDLE stop,HANDLE work,DWORD timeout){
        Handle ready;
        ready.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ensure(ready.h!=nullptr,L"无法创建接收事件");
        OVERLAPPED ov{};ov.hEvent=ready.h;
        UCHAR bytes[4096];ULONG n=0,ms=0;
        ensure(WinUsb_SetPipePolicy(usb.h,0x86,PIPE_TRANSFER_TIMEOUT,sizeof ms,&ms),L"无法配置异步读取");
        BOOL ok=WinUsb_ReadPipe(usb.h,0x86,bytes,sizeof bytes,&n,&ov);
        DWORD err=ok?0:GetLastError();
        bool cancelled=false;
        if(err==ERROR_IO_PENDING){
            HANDLE waits[]={stop,work,ready.h};
            auto r=WaitForMultipleObjects(3,waits,FALSE,timeout);
            if(r!=WAIT_OBJECT_0+2){
                cancelled=true;
                CancelIoEx(file.h,&ov);
            }
            ok=WinUsb_GetOverlappedResult(usb.h,&ov,&n,TRUE);
            err=ok?0:GetLastError();
        }
        ms=2200;
        ensure(WinUsb_SetPipePolicy(usb.h,0x86,PIPE_TRANSFER_TIMEOUT,sizeof ms,&ms),L"管理口已断开");
        if(cancelled&&err==ERROR_OPERATION_ABORTED)return;
        ensure(ok,L"事件监听中断");
        if(n)stream.feed((char*)bytes,n);
        else if(!cancelled)WaitForSingleObject(stop,150);
    }
    Message readSlot(const string& index,const string& store="ME"){
        ensure(index.size()&&index.size()<6&&index.find_first_not_of("0123456789")==string::npos,L"短信索引无效");
        auto lines=ask("AT+CMGR="+index,8000);
        for(size_t i=0;i+1<lines.size();i++)if(lines[i].find("+CMGR:")==0){
            auto m=decode(lines[i+1]);m.unread=true;m.parts.push_back({store,index,lines[i+1]});return m;
        }
        throw W(L"短信需要手动打开");
    }
    Lines ask(const string& cmd,int timeout=4500){
        write(cmd+"\r");return receive(cmd,timeout);
    }
    string query(const string& cmd,const string& prefix){
        for(auto& l:ask(cmd))if(l.find(prefix)==0)return trim(l.substr(prefix.size()));
        throw W(L"设备应答缺少 "+wide(prefix));
    }
    string qcfg(const string& key){return query("AT+QCFG=\""+key+"\"","+QCFG: \""+key+"\",");}
    void checkSms(){
        ensure(query("AT+CPIN?","+CPIN:")=="READY",L"SIM 尚未就绪");
        ensure(query("AT+CMGF?","+CMGF:")=="0",L"当前短信格式不是 PDU");
    }
    vector<Message> messages(bool all,const string& storage="ME"){checkSms();return inbox(ask(all?"AT+CMGL=4":"AT+CMGL=1",30000),storage);}
    W sendMessage(const string& pdu){
        checkSms();
        auto cmd="AT+CMGS="+to_string(pdu.size()/2-1);
        try{write(cmd+"\r");receive(cmd,10000,true);}
        catch(const Rejected&){throw;}
        catch(...){try{write("\x1b");}catch(...){}throw W(L"短信提示超时，未提交正文");}
        try{
            write(pdu+"\x1a");
            for(auto& l:receive(pdu,120000))if(l.find("+CMGS:")==0)return L"已提交，参考号 "+wide(trim(l.substr(6)));
        }catch(const Rejected&){throw;}catch(...){}
        throw W(L"提交结果未知，请核实后再发送");
    }
};
