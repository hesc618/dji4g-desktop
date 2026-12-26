#pragma once
#include "model.hpp"
#include <cmath>
#include <deque>
#include <sstream>
#include <atomic>

namespace opt {
inline W fmt(double x,int digits=1){
    wchar_t buf[64];swprintf_s(buf,L"%.*f",digits,x);return buf;
}
inline W delta(double x){return (x>0?L"+":L"")+fmt(x);}
inline double median(vector<double> v){
    if(v.empty())return 0;
    sort(v.begin(),v.end());return (v[(v.size()-1)/2]+v[v.size()/2])/2;
}
struct Signal{
    int band=0,f=-1,p=-1,rsrp=0,rsrq=0;
    W time;
    ULONGLONG tick=0;
    bool valid()const{return band>0&&f>=0&&p>=0&&rsrp>=-150&&rsrp<0&&rsrq>=-40&&rsrq<0;}
    bool same(const Signal& a)const{return f==a.f&&p==a.p&&band==a.band;}
    W label()const{return L"B"+to_wstring(band)+L"   "+to_wstring(f)+L" / PCI "+to_wstring(p);}
};
inline int signedValue(const string& s){
    if(s.size()<2||s[0]!='-'||s.size()>4||s.find_first_not_of("0123456789",1)!=string::npos)return 0;
    return atoi(s.c_str());
}
inline Signal parseSignal(const Lines& lines){
    for(auto& l:lines)if(l.find("+QENG:")==0){
        auto f=split(l);
        if(f.size()>=15&&plain(f[2])=="LTE")
            return {number(f[9],256),number(f[8],262143),number(f[7],503),signedValue(f[13]),signedValue(f[14]),timestamp(),GetTickCount64()};
    }
    return {};
}
inline Signal sample(At& at){return parseSignal(at.ask("AT+QENG=\"servingcell\""));}
struct Position{
    Signal cell;
    double power,quality;
};
inline int freshSamples(const deque<Signal>& history,ULONGLONG after,ULONGLONG now){
    if(history.empty()||now-history.back().tick>=2500)return 0;
    auto& latest=history.back();
    int n=0;
    for(auto it=history.rbegin();it!=history.rend()&&n<10;++it){
        if(!it->valid()||!it->same(latest)||it->tick<=after||latest.tick-it->tick>13000)break;
        ++n;
    }
    return n;
}
inline Position position(const deque<Signal>& hist){
    ensure(hist.size()>=10,L"请保持当前位置，等待 10 个读数");
    auto& now=hist.back();
    vector<double> pow,q;
    for(size_t i=hist.size()-10;i<hist.size();i++){
        auto& v=hist[i];
        ensure(v.valid()&&v.same(now)&&now.tick-v.tick<=13000,L"等待同一小区连续稳定 10 个读数");
        pow.push_back(v.rsrp);q.push_back(v.rsrq);
    }
    return {now,median(pow),median(q)};
}
struct Aim{
    int band=0,f=-1,p=-1;
    W label()const{
        if(band)return L"B"+to_wstring(band);
        if(f<0)return L"当前驻留";
        return to_wstring(f)+(p<0?L"":L" / "+to_wstring(p));
    }
    bool accepts(const Signal& a)const{return a.valid()&&(!band||band==a.band)&&(f<0||f==a.f)&&(p<0||p==a.p);}
};
inline vector<Aim> plan(int scope,const vector<Cell>& cells,const string& selected){
    vector<Aim> out;
    if(!scope)out.push_back({});
    else if(scope==3){
        for(int b:bands(selected))out.push_back({b});
    }else for(auto& c:cells){
        if(c.freq<0||c.pci<0)continue;
        Aim a{0,c.freq,scope==2?c.pci:-1};
        if(none_of(out.begin(),out.end(),[&](auto& x){return a.f==x.f&&a.p==x.p;}))out.push_back(a);
    }
    return out;
}
inline bool appendAim(vector<Aim>& queue,Aim a){
    if(a.band){
        ensure(a.f==-1&&a.p==-1,L"频段候选无效");
        bandCommand(flipBand("0",a.band));
    }else{
        ensure(a.p>=-1,L"小区候选无效");
        lockCommand({a.p<0?1:2,a.f,a.p});
    }
    for(auto& i:queue)if(i.band==a.band&&i.f==a.f&&i.p==a.p)return false;
    ensure(queue.size()<64,L"最多 64 个候选项");
    queue.push_back(a);return true;
}
inline string packAims(const vector<Aim>& queue){
    ostringstream s;for(auto a:queue)s<<a.band<<' '<<a.f<<' '<<a.p<<' ';return s.str();
}
inline vector<Aim> unpackAims(const string& text){
    vector<Aim> result;istringstream in(text);
    while(in>>ws&&!in.eof()){
        Aim a;ensure(bool(in>>a.band>>a.f>>a.p),L"优先列表无效");
        appendAim(result,a);
    }
    return result;
}
struct Run{double down=0,up=0,ms=0;};
struct Result{
    Aim aim;
    Signal cell;
    vector<Run> runs;
    W error;
    Run summary()const{
        vector<double> d,u,m;
        for(auto r:runs){d.push_back(r.down);u.push_back(r.up);m.push_back(r.ms);}
        return {median(d),median(u),median(m)};
    }
    bool ok()const{return !runs.empty()&&error.empty()&&aim.accepts(cell);}
    double score()const{
        if(!ok())return -1;
        auto x=summary();
        return pow(x.down,.6)*pow(x.up,.3)/pow(max(x.ms,1.),.1);
    }
};
inline void rankRows(vector<Result>& rows){
    stable_sort(rows.begin(),rows.end(),[](auto& a,auto& b){return a.score()>b.score();});
}
struct Config{
    int mode=-1;
    string mask;
    Lock lock;
    bool known()const{return mode>=0&&mode<=3&&!mask.empty()&&mask!="0"&&lock.action>=0&&lock.action<=2&&lock.status>=0;}
    bool matches(const Config& b)const{return mode==b.mode&&mask==b.mask&&lock.matches(b.lock)&&lock.status==0;}
};
inline Config config(At& at){return {getMode(at),readMask(at),readLock(at)};}
inline W journal(){return home()+L"\\SpeedTest.pending";}
inline bool pendingRestore(){return GetFileAttributesW(journal().c_str())!=INVALID_FILE_ATTRIBUTES;}
// Legacy records are still valid for recovery. New records distinguish a retained
// priority lock from an interrupted survey, even when both target the same cell.
enum class Purpose {Legacy,Survey,Priority};
struct Record {
    bool exists=false,verified=false;
    Purpose purpose=Purpose::Legacy;
    Config original;
};
inline string serialize(const Config& c,ULONGLONG key,Purpose purpose=Purpose::Legacy){
    ostringstream out;
    out<<"LTE1 "<<key<<" "<<c.mode<<" "<<c.mask<<" "<<c.lock.action<<" "<<c.lock.freq<<" "<<c.lock.pci;
    if(purpose!=Purpose::Legacy)out<<(purpose==Purpose::Priority?" PRIORITY":" SURVEY");
    out<<"\n";
    return out.str();
}
inline Config decodeConfig(const string& text,ULONGLONG key,Purpose* purpose=nullptr){
    istringstream in(text);string tag;ULONGLONG id=0;Config c;
    in>>tag>>id>>c.mode>>c.mask>>c.lock.action>>c.lock.freq>>c.lock.pci;c.lock.status=0;
    ensure(in&&tag=="LTE1"&&id==key,L"请连接原模块，核对恢复记录");
    string use;
    in>>ws;
    if(!in.eof()){
        in>>use>>ws;
        ensure(in.eof()&&(use=="PRIORITY"||use=="SURVEY"),L"恢复记录格式无效");
    }
    if(purpose)*purpose=use=="PRIORITY"?Purpose::Priority:use=="SURVEY"?Purpose::Survey:Purpose::Legacy;
    c.mask=normalize(c.mask);lockCommand(c.lock);bandCommand(c.mask);
    ensure(c.known(),L"恢复记录无效");return c;
}
inline void saveConfig(const Config& c,ULONGLONG key,Purpose purpose=Purpose::Legacy){
    auto data=serialize(c,key,purpose);auto tmp=journal()+L".tmp";
    {Handle h;h.h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    DWORD n=0;
    ensure(h.h!=INVALID_HANDLE_VALUE&&WriteFile(h.h,data.data(),DWORD(data.size()),&n,nullptr)&&n==data.size()&&FlushFileBuffers(h.h),L"无法保存恢复记录");}
    ensure(MoveFileExW(tmp.c_str(),journal().c_str(),MOVEFILE_WRITE_THROUGH),L"存在未完成的恢复，请先核对");
}
inline Config loadConfig(ULONGLONG key,Purpose* purpose=nullptr){
    Handle h;h.h=CreateFileW(journal().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    char buf[256]{};DWORD n=0;
    ensure(h.h!=INVALID_HANDLE_VALUE&&ReadFile(h.h,buf,sizeof buf,&n,nullptr)&&n<sizeof buf,L"没有可用的恢复记录");
    return decodeConfig(string(buf,n),key,purpose);
}
inline Record inspect(ULONGLONG key){
    Record r;r.exists=pendingRestore();
    if(r.exists)try{r.original=loadConfig(key,&r.purpose);r.verified=true;}catch(const W&){}
    return r;
}
inline int retained(const Record& record,const Config& live,const string& pool,const vector<Aim>& queue){
    if(!record.verified||record.purpose==Purpose::Survey||!live.known()||live.mode!=3||
       live.lock.status!=0||pool.empty()||pool=="0"||live.matches(record.original))return -1;
    for(size_t i=0;i<queue.size();++i){
        const auto& a=queue[i];
        if(a.band){
            if(live.lock.action==0&&hasBand(pool,a.band)&&live.mask==flipBand("0",a.band))return int(i);
        }else if(live.mask==pool&&live.lock.matches({a.p<0?1:2,a.f,a.p,0}))return int(i);
    }
    return -1;
}
inline void clearRestored(ULONGLONG key,const Config& live){
    ensure(live.known()&&live.matches(loadConfig(key)),L"当前配置尚未恢复，保留恢复记录");
    ensure(DeleteFileW(journal().c_str())!=FALSE,L"无法清除恢复记录");
}
// A failed write can still take effect. Restore from fresh reads, including on cancellation.
template<class Radio> void tune(Radio& r,const Aim& a){
    if(!a.band&&a.f<0)return;
    r.mode(3);
    if(a.band){
        r.lock({0});
        r.mask(flipBand("0",a.band));
    }else r.lock({a.p<0?1:2,a.f,max(0,a.p)});
}
template<class R> void prefer(R& r,const Aim& a,const string& pool){
    if(!a.band)r.mask(pool);
    tune(r,a);
}
inline bool lostService(int& strikes,bool ok){
    if(ok)strikes=0;else ++strikes;
    return strikes>=3;
}
template<class Radio> bool restore(Radio& r,const Config& old){
    auto attempt=[](auto action){try{action();}catch(...){}};
    if(old.lock.action==0)attempt([&]{r.lock({0});});
    attempt([&]{r.mask(old.mask);});
    if(old.lock.action>0)attempt([&]{r.lock(old.lock);});
    attempt([&]{r.mode(old.mode);});
    return r.read().matches(old);
}
struct Radio{
    At& at;
    Config read(){return config(at);}
    void mode(int target){
        int now=getMode(at);
        if(now!=target)setMode(at,now,target);
    }
    void mask(const string& target){
        auto now=readMask(at);
        if(now!=target)applyMask(at,now,target);
    }
    void lock(Lock target){
        auto now=readLock(at);
        if(!now.matches(target))applyLock(at,target);
        ensure(readLock(at).status==0,L"锁定配置待生效");
    }
};
struct Update{
    W text;
    Signal sample;
    Result result;
    bool finished=false;
    int step=0;
};
struct Survey{
    vector<Aim> targets;
    int rounds=1;
    bool changes=false,recover=false,priority=false;
    int cursor=0;
    Config expected;
    string allowed;
};
}