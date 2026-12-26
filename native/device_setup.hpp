#pragma once
#include "device.hpp"

// Inventory only. Match a single composite parent before considering its children.
// The *only* writable target is a driverless MI_04 on the known RNDIS layout.
namespace pcsetup {
enum class State { Missing, Multiple, Unsupported, InUse, NeedsDriver, Ready };
struct Layout {
    unsigned roots=0,management=0;
    bool composite=false,network=false,vendor=false,unbound=false,winusb=false;
    bool audio6=false,audio7=false,debug6=false,adbDriver=false;
    W path;
    ULONGLONG arrival=0;
    // A local change detector, not an identifier or an authorization secret.
    // Do not place the USB instance ID on the command line or in logs.
    W ticket()const{
        if(!arrival||path.empty())return {};
        ULONGLONG n=arrival;
        for(wchar_t ch:path)n=(n^ch)*1099511628211ULL;
        return to_wstring(n);
    }
    State state() const {
        if(!roots)return State::Missing;
        if(roots!=1||management>1)return State::Multiple;
        if(!composite||!network||management!=1||!vendor||path.empty()||
           !(audio6||(debug6&&audio7))||(audio6&&(debug6||audio7)))return State::Unsupported;
        if(winusb)return State::Ready;
        return unbound&&arrival?State::NeedsDriver:State::InUse;
    }
    bool voice()const{return state()==State::Ready&&debug6&&adbDriver;}
    bool matches(const Layout& other)const{
        return path==other.path&&arrival==other.arrival&&state()==other.state()&&adbDriver==other.adbDriver;
    }
};
inline bool hasManagementInterface(const W& instanceId){
    auto guid=managementClass;
    wchar_t list[4096]{};W id=instanceId;
    return CM_Get_Device_Interface_ListW(&guid,id.data(),list,4096,CM_GET_DEVICE_INTERFACE_LIST_PRESENT)==CR_SUCCESS&&
           *list&&wcslen(list)<4095&&!list[wcslen(list)+1];
}
inline W upper(W s){
    for(auto& ch:s)ch=towupper(ch);
    return s;
}
inline W instance(HDEVINFO set,SP_DEVINFO_DATA& dev){
    wchar_t id[MAX_DEVICE_ID_LEN]{};
    if(!SetupDiGetDeviceInstanceIdW(set,&dev,id,MAX_DEVICE_ID_LEN,nullptr))return {};
    return upper(id);
}
inline bool property(HDEVINFO set,SP_DEVINFO_DATA& dev,DWORD key,const W& match){
    wchar_t data[2048]{};DWORD kind=0,size=0;
    if(!SetupDiGetDeviceRegistryPropertyW(set,&dev,key,&kind,(BYTE*)data,sizeof(data)-sizeof(wchar_t),&size)||
       (kind!=REG_SZ&&kind!=REG_MULTI_SZ))return false;
    for(auto p=data;p<data+size/sizeof(wchar_t)&&*p;p+=wcslen(p)+1)
        if(upper(p)==match)return true;
    return false;
}
inline bool noService(HDEVINFO set,SP_DEVINFO_DATA& dev){
    wchar_t data[256]{};DWORD type=0;
    if(!SetupDiGetDeviceRegistryPropertyW(set,&dev,SPDRP_SERVICE,&type,(BYTE*)data,sizeof data,nullptr))
        return GetLastError()==ERROR_INVALID_DATA;
    return type==REG_SZ&&!*data;
}
inline Layout inspect(){
    const W base=LR"(USB\VID_2CA3&PID_4006)",rev=base+L"&REV_0318";
    Layout x;
    DevList list{SetupDiGetClassDevsW(nullptr,L"USB",nullptr,DIGCF_PRESENT|DIGCF_ALLCLASSES)};
    if(list.h==INVALID_HANDLE_VALUE)return x;
    SP_DEVINFO_DATA d{sizeof d};
    DEVINST parent=0;
    DWORD n=0;
    for(;SetupDiEnumDeviceInfo(list.h,n,&d);n++){
        if(instance(list.h,d).rfind(base+L"\\",0)!=0)continue;
        ++x.roots;parent=d.DevInst;
        x.composite=property(list.h,d,SPDRP_HARDWAREID,rev)&&property(list.h,d,SPDRP_SERVICE,L"USBCCGP");
    }
    if(GetLastError()!=ERROR_NO_MORE_ITEMS)return {};
    if(x.roots!=1||!x.composite)return x;
    for(DWORD i=0;i<n;i++){
        if(!SetupDiEnumDeviceInfo(list.h,i,&d))return {};
        W id=instance(list.h,d);
        if(id.rfind(base+L"&MI_",0)!=0)continue;
        DEVINST actual=0;
        if(CM_Get_Parent(&actual,d.DevInst,0)!=CR_SUCCESS||actual!=parent)continue;
        auto child=[&](const W& mi){
            return id.rfind(base+L"&MI_"+mi+L"\\",0)==0&&property(list.h,d,SPDRP_HARDWAREID,rev+L"&MI_"+mi);
        };
        auto compatible=[&](const W& cls){return property(list.h,d,SPDRP_COMPATIBLEIDS,L"USB\\CLASS_"+cls);};
        ULONG flags=0,problem=0;
        bool known=CM_Get_DevNode_Status(&flags,&problem,d.DevInst,0)==CR_SUCCESS;
        bool started=known&&!problem&&(flags&DN_STARTED);
        if(child(L"00")){
            x.network=started&&compatible(L"E0&SUBCLASS_01&PROT_03")&&property(list.h,d,SPDRP_SERVICE,L"USBRNDIS6");
        }else if(child(L"04")){
            ++x.management;x.path=id;
            // DEVPKEY_Device_LastArrivalDate changes even when another
            // identical module on the same port receives the same instance ID.
            constexpr DEVPROPKEY arrival={{0x83da6326,0x97a6,0x4088,{0x94,0x53,0xa1,0x92,0x3f,0x57,0x3b,0x29}},102};
            DEVPROPTYPE type=0;FILETIME time{};
            if(SetupDiGetDevicePropertyW(list.h,&d,&arrival,&type,(BYTE*)&time,sizeof time,nullptr,0)&&type==DEVPROP_TYPE_FILETIME)
                x.arrival=(ULONGLONG(time.dwHighDateTime)<<32)|time.dwLowDateTime;
            x.vendor=compatible(L"FF&SUBCLASS_00&PROT_00");
            x.unbound=known&&problem==28&&(flags&DN_HAS_PROBLEM)&&noService(list.h,d);
            x.winusb=started&&property(list.h,d,SPDRP_SERVICE,L"WINUSB")&&hasManagementInterface(id);
        }else if(child(L"06")){
            x.audio6=compatible(L"01&SUBCLASS_00&PROT_00");
            x.debug6=compatible(L"FF&SUBCLASS_42&PROT_01");
            x.adbDriver=x.debug6&&started&&property(list.h,d,SPDRP_SERVICE,L"WINUSB");
        }else if(child(L"07")){
            x.audio7=compatible(L"01&SUBCLASS_00&PROT_00");
        }
    }
    return x;
}

// Select the Microsoft inbox generic model by its hardware ID, not its
// translated description. Never stage an external INF or install by VID/PID.
struct Model {
    DevList set{SetupDiCreateDeviceInfoList(nullptr,nullptr)};
    SP_DEVINFO_DATA child{sizeof child};
    SP_DRVINFO_DATA_W selected{sizeof selected};
    bool find(const W& id){
        if(set.h==INVALID_HANDLE_VALUE)return false;
        wchar_t dir[MAX_PATH]{};
        auto n=GetSystemWindowsDirectoryW(dir,MAX_PATH);
        if(!n||n+16>=MAX_PATH)return false;
        W inf=W(dir)+L"\\INF\\winusb.inf";
        SP_DEVINSTALL_PARAMS_W p{sizeof p};
        if(!SetupDiGetDeviceInstallParamsW(set.h,nullptr,&p))return false;
        p.Flags|=DI_ENUMSINGLEINF|DI_QUIETINSTALL;
        p.FlagsEx|=DI_FLAGSEX_ALLOWEXCLUDEDDRVS;
        wcscpy_s(p.DriverPath,inf.c_str());
        if(!SetupDiSetDeviceInstallParamsW(set.h,nullptr,&p)||
           !SetupDiBuildDriverInfoList(set.h,nullptr,SPDIT_CLASSDRIVER)||
           !SetupDiOpenDeviceInfoW(set.h,id.c_str(),nullptr,DIOD_INHERIT_CLASSDRVS,&child))return false;
        int matches=0;
        SP_DRVINFO_DATA_W row{sizeof row};
        for(DWORD i=0;;++i){
            if(!SetupDiEnumDriverInfoW(set.h,&child,SPDIT_CLASSDRIVER,i,&row))
                return GetLastError()==ERROR_NO_MORE_ITEMS&&matches==1;
            if(_wcsicmp(row.ProviderName,L"Microsoft"))continue;
            alignas(SP_DRVINFO_DETAIL_DATA_W) BYTE buf[8192]{};
            auto detail=reinterpret_cast<SP_DRVINFO_DETAIL_DATA_W*>(buf);detail->cbSize=sizeof(*detail);
            if(!SetupDiGetDriverInfoDetailW(set.h,&child,&row,detail,sizeof buf,nullptr))return false;
            if(!_wcsicmp(detail->HardwareID,LR"(USB\MS_COMP_WINUSB)")&&
               !_wcsicmp(detail->SectionName,L"WINUSB")&&!_wcsicmp(detail->InfFileName,inf.c_str())){
                selected=row;++matches;
            }
        }
    }
};
enum Result { Installed=0, Restart=1, Changed=2, NoModel=3, Existing=4, Failed=5, Access=6 };
inline int bind(const W& ticket){
    auto x=inspect();
    if(ticket.empty()||x.state()!=State::NeedsDriver||x.ticket()!=ticket)return Changed;
    Model m;
    if(!m.find(x.path))return NoModel;
    // This helper exits immediately after one operation. Only load the
    // system copy of newdev, never a DLL beside the per-user executable.
    auto lib=LoadLibraryExW(L"newdev.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Install=BOOL(WINAPI*)(HWND,HDEVINFO,PSP_DEVINFO_DATA,PSP_DRVINFO_DATA_W,DWORD,PBOOL);
    auto install=lib?reinterpret_cast<Install>(GetProcAddress(lib,"DiInstallDevice")):nullptr;
    if(!install)return Failed;
    auto now=inspect();
    if(!now.matches(x)||now.ticket()!=ticket||instance(m.set.h,m.child)!=x.path)return Changed;
    W subkey=L"SYSTEM\\CurrentControlSet\\Enum\\"+x.path+L"\\Device Parameters";
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,subkey.c_str(),0,KEY_QUERY_VALUE|KEY_SET_VALUE,&key)!=ERROR_SUCCESS)return Access;
    constexpr wchar_t value[]=L"DeviceInterfaceGUIDs";
    constexpr wchar_t guid[]=L"{b539fb68-6165-47ca-ac17-1e29d3f6f22c}\0";
    int result=Existing;
    if(RegQueryValueExW(key,value,nullptr,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND&&
       RegQueryValueExW(key,L"DeviceInterfaceGUID",nullptr,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND){
        result=Access;
        if(RegSetValueExW(key,value,0,REG_MULTI_SZ,(const BYTE*)guid,sizeof guid)==ERROR_SUCCESS){
            BOOL restart=FALSE;
            if(install(nullptr,m.set.h,&m.child,&m.selected,0,&restart))result=restart?Restart:Installed;
            else{
                wchar_t stored[64]{};DWORD type=0,len=sizeof stored;
                if(RegQueryValueExW(key,value,nullptr,&type,(BYTE*)stored,&len)==ERROR_SUCCESS&&
                   type==REG_MULTI_SZ&&len==sizeof guid&&!memcmp(stored,guid,sizeof guid))
                    RegDeleteValueW(key,value);
                result=Failed;
            }
        }
    }
    RegCloseKey(key);return result;
}
}
