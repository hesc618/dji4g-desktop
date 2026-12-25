#pragma once
#include "device.hpp"

inline string normalize(string x){
    for(auto& c:x)c=char(toupper((unsigned char)c));
    if(x.find("0X")==0)x.erase(0,2);
    ensure(!x.empty()&&x.size()<=64&&x.find_first_not_of("0123456789ABCDEF")==string::npos,L"无效的 LTE 掩码");
    auto i=x.find_first_not_of('0');
    return i==string::npos?"0":x.substr(i);
}
inline bool hasBand(const string& mask,int n){
    if(n<=0||size_t(n)>mask.size()*4)return false;
    char v=mask[mask.size()-1-(n-1)/4];
    return ((v<='9'?v-'0':v-'A'+10)&(1<<((n-1)%4)))!=0;
}
inline string flipBand(const string& m,int n){
    ensure(n>=1&&n<=256,L"频段超出范围");
    string x=normalize(m);
    while(x.size()*4<size_t(n))x="0"+x;
    char& v=x[x.size()-1-(n-1)/4];
    v="0123456789ABCDEF"[(v<='9'?v-'0':v-'A'+10)^(1<<((n-1)%4))];
    return normalize(x);
}
inline vector<int> bands(const string& mask){
    vector<int> out;
    for(int i=1;i<=int(mask.size()*4);i++)if(hasBand(mask,i))out.push_back(i);
    return out;
}
inline W bandText(const string& mask){
    W r;
    for(int i:bands(mask))r+=(r.empty()?L"B":L"  B")+to_wstring(i);
    return r;
}
inline int number(const string& s,int maxVal){
    if(s.empty()||s.size()>6||s.find_first_not_of("0123456789")!=string::npos)return -1;
    int v=atoi(s.c_str());
    return v>maxVal?-1:v;
}
struct Cell{
    int freq=-1,pci=-1;
    W power,quality;
    bool current=false;
    W label() const{
        return (current?W(L"当前"):W(L"邻区"))+L"     "+to_wstring(freq)+L"    /    PCI "+to_wstring(pci)+L"      "+power+L" dBm    "+quality+L" dB";
    }
};
struct Lock{
    int action=-1,freq=-1,pci=-1,status=-1;
    W label()const{
        if(action<0)return L"未获取";
        if(!action)return status==1?L"解锁待生效":L"未锁定";
        return L"频点 "+to_wstring(freq)+(action==2?L"   PCI "+to_wstring(pci):L"")+(status==1?L"   待生效":L"");
    }
    bool matches(const Lock& other)const{
        return action==other.action&&(!action||(freq==other.freq&&(action==1||pci==other.pci)));
    }
};
inline Lock parseLock(const string& value){
    auto f=split(value);
    if(f.empty())return {};
    Lock result{number(f[0],2)};
    if(f.size()>3)result.status=number(f[3],1);
    if(result.action>0){
        if(f.size()<3)return {};
        result.freq=number(f[1],262143);result.pci=number(f[2],503);
        if(result.freq<0||result.pci<0)return {};
    }
    return result;
}
inline string lockCommand(const Lock& l){
    ensure(l.action>=0&&l.action<=2,L"无效的锁定类型");
    string cmd="AT+QNWLOCK=\"common/lte\","+to_string(l.action);
    if(!l.action)return cmd;
    ensure(l.freq>=0&&l.freq<=262143&&(l.action==1||(l.pci>=0&&l.pci<=503)),L"请填写有效的 EARFCN 和 PCI（0–503）");
    return cmd+","+to_string(l.freq)+","+to_string(l.action==2?l.pci:0);
}
inline Lock readLock(At& at){return parseLock(at.query("AT+QNWLOCK=\"common/lte\"","+QNWLOCK: \"common/lte\","));}
inline string readMask(At& at){
    auto v=split(at.qcfg("band"));
    ensure(v.size()>=2,L"缺少 LTE 掩码");
    return normalize(v[1]);
}
inline string bandCommand(const string& mask){
    auto target=normalize(mask);
    ensure(target!="0"&&target!="40000000",L"请选择有效频段，保留值不能作为单独频段");
    return "AT+QCFG=\"band\",0,"+target+",0,1";
}
inline void applyMask(At& at,const string& oldMask,const string& target){
    ensure(target!=oldMask&&readMask(at)==oldMask,L"请刷新后重新选择频段");
    at.ask(bandCommand(target),20000);
    for(int i=0;i<8;i++){Sleep(400);if(readMask(at)==target)return;}
    throw W(L"频段未确认，请查看备份与当前掩码");
}
inline void applyLock(At& at,const Lock& target){
    auto before=readLock(at);
    ensure(before.action>=0&&!before.matches(target),L"当前锁定状态未改变");
    if(target.action)ensure(at.qcfg("nwscanmode")=="3",L"请先在网络设置中切换为仅 4G");
    at.ask(lockCommand(target),20000);
    for(int i=0;i<8;i++){Sleep(400);if(readLock(at).matches(target))return;}
    throw W(L"锁定状态回读不符");
}
inline void addCell(vector<Cell>& cells,const Lines& f,bool serving){
    if(serving?(f.size()<15||plain(f[2])!="LTE"):(f.size()<6||plain(f[1])!="LTE"))return;
    auto power=f[serving?13:5],quality=f[serving?14:4];
    Cell c{number(f[serving?8:2],262143),number(f[serving?7:3],503),wide(power),wide(quality),serving};
    if(c.freq<0||c.pci<0||(!serving&&atoi(power.c_str())>=0))return;
    for(auto& a:cells)if(a.freq==c.freq&&a.pci==c.pci)return;
    cells.push_back(c);
}
inline void readNeighbors(At& at,vector<Cell>& cells){
    for(auto& l:at.ask("AT+QENG=\"neighbourcell\""))if(l.find("+QENG:")==0)addCell(cells,split(l),false);
}
inline W radioFile(const W& firmware){
    W key=firmware;
    for(auto& c:key)if(!iswalnum(c))c='_';
    return home()+L"\\Bands-"+key+L".txt";
}
inline string originalBands(const W& firmware,const string& mask){
    if(mask.empty()||mask=="0"||firmware.empty())return {};
    auto path=radioFile(firmware);
    Handle h;h.h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h.h==INVALID_HANDLE_VALUE){
        if(GetLastError()!=ERROR_FILE_NOT_FOUND)return {};
        saveFile(path,wide(mask));return mask;
    }
    char buf[65];DWORD n=0;
    if(!ReadFile(h.h,buf,sizeof buf,&n,nullptr)||!n||n>=sizeof buf)return {};
    return normalize(string(buf,n));
}
