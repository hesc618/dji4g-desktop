#pragma once
#include "radio.hpp"

inline const array<W,4> modes={L"自动选择",L"仅 2G · GSM",L"仅 3G · WCDMA",L"仅 4G · LTE"};
inline W simLabel(const string& code){
    static const map<string,W> states={{"READY",L"已就绪"},{"SIM PIN",L"需要 PIN"},{"SIM PUK",L"需要 PUK"},{"10",L"未插卡"},{"11",L"需要 PIN"},{"12",L"需要 PUK"},{"13",L"卡故障"},{"14",L"卡忙"},{"15",L"卡异常"},{"17",L"需要 PIN2"},{"18",L"需要 PUK2"},{"SIM not inserted",L"未插卡"}};
    auto i=states.find(code);return i==states.end()?wide(code):i->second;
}
inline bool validAPN(const string& s){
    if(s.empty()||s.size()>100)return false;
    for(auto label:split(s,'.')){
        if(label.empty()||label.size()>63||label.front()=='-'||label.back()=='-'||
           label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=string::npos)return false;
        for(auto& ch:label)ch=(char)tolower(ch);
        if(label=="sos"||label=="ims"||label=="emergency")return false;
    }
    return s.find_first_of(" \t\r\n")==string::npos;
}
struct Profile{
    string cid,type,apn;
    bool active=false;
    bool editable()const{return (cid=="1"||cid=="3"||cid=="4")&&validAPN(apn)&&(type=="IP"||type=="IPV4V6"||type=="IPV6");}
};
inline vector<Profile> profiles(At& at){
    vector<Profile> out;
    for(auto& l:at.ask("AT+CGDCONT?"))if(l.find("+CGDCONT:")==0){
        auto f=split(l.substr(9));
        if(f.size()>=3)out.push_back({f[0],plain(f[1]),plain(f[2])});
    }
    for(auto& l:at.ask("AT+CGACT?"))if(l.find("+CGACT:")==0){
        auto f=split(l.substr(7));
        if(f.size()>1)for(auto& p:out)if(p.cid==f[0])p.active=f[1]=="1";
    }
    return out;
}
struct State{
    string mask,original;
    Lock lock;
    vector<Cell> cells;
    W cnmi,urc,phone;
    Link link;
    W time,model,fw,sim,reg,attached,carrier,tech,plmn,band,channel,storage,format,csq,usbnet,usbcfg;
    array<W,4> signal;
    vector<Profile> list;
    int mode=-1;
    bool ready=false;
    W modeText()const{return mode<0?L"未知":modes.at(mode);}
    W json() const {
        auto q=[](const W& x){
            W result=L"\"";
            for(wchar_t c:x){
                if(c==L'"'||c==L'\\')result+=L'\\';
                if(c<32)result+=L"\\u00"+wide(hex2(c));else result+=c;
            }
            return result+L"\"";
        };
        W fields=L"{\r\n";
        auto field=[&](const W& key,const W& val){fields+=L"  "+q(key)+L": "+q(val)+L",\r\n";};
        field(L"CapturedAt",timestamp(true));field(L"RadioTime",time);field(L"Adapter",link.name);
        field(L"IPv4",link.ip);field(L"Gateway",link.gateway);field(L"MTU",to_wstring(link.mtu));
        field(L"RouteSummary",link.route);field(L"Ports",link.ports);
        field(L"LTE_Bands",wide(mask));field(L"LTE_Original",wide(original));field(L"CellLock",lock.label());
        field(L"CNMI",cnmi);field(L"URC",urc);
        field(L"Model",model);field(L"Firmware",fw);field(L"Sim",sim);field(L"Registration",reg);field(L"Attached",attached);
        field(L"Operator",carrier);field(L"Technology",tech);field(L"PLMN",plmn);field(L"Band",band);field(L"Channel",channel);
        field(L"UsbNet",usbnet);field(L"UsbCfg",usbcfg);field(L"CSQ",csq);field(L"Storage",storage);field(L"Format",format);
        field(L"RSRP",signal[0]);field(L"RSRQ",signal[1]);field(L"RSSI",signal[2]);field(L"SINRraw",signal[3]);field(L"Scan",to_wstring(mode));
        fields+=L"  \"Contexts\": [";
        for(size_t i=0;i<list.size();i++){
            const auto& p=list[i];
            if(i)fields+=L",";
            fields+=L"\r\n    {\"cid\":"+q(wide(p.cid))+L",\"type\":"+q(wide(p.type))+L",\"apn\":"+q(wide(p.apn))+
                L",\"active\":"+(p.active?L"true":L"false")+L"}";
        }
        return fields+L"\r\n  ]\r\n}\r\n";
    }
    W report()const{
        W text=L"DJI 4G   "+time+L"\r\n"+model+L"  "+fw+L"\r\n"+carrier+L"  "+tech+L"  "+band+L"  "+channel+L"  "+plmn+
            L"\r\n制式  "+modeText()+L"  SIM "+sim+L"  "+reg+L"  "+attached+L"\r\n短信容量  "+storage+L"  "+format+
            L"\r\nRSRP / RSRQ / RSSI / SINR(raw)  "+signal[0]+L" / "+signal[1]+L" / "+signal[2]+L" / "+signal[3]+
            L"  CSQ "+csq+L"\r\nUSB  "+usbnet+L"  "+usbcfg+L"\r\n"+link.ports+L"\r\n"+link.name+L"  "+link.ip+L"  "+link.gateway+L"  MTU "+to_wstring(link.mtu)+L"\r\n"+link.route;
        text+=L"\r\nLTE  "+wide(mask)+L"   原始  "+wide(original)+L"\r\n小区锁  "+lock.label()+L"\r\nCNMI  "+cnmi+L"   URC  "+urc;
        for(auto& c:cells)text+=L"\r\n"+c.label();
        for(auto& p:list)text+=L"\r\nCID "+wide(p.cid+"   "+p.type+"   "+p.apn)+(p.active?L"  激活":L"");
        return text;
    }
};
inline int getMode(At& at){
    auto s=at.qcfg("nwscanmode");
    return s.size()==1&&s[0]>='0'&&s[0]<='3'?s[0]-'0':-1;
}
inline State readState(At& at,Link link){
    State s;s.link=std::move(link);
    s.model=wide(at.model);s.fw=wide(at.firmware);
    auto optional=[](auto f){try{f();}catch(const Rejected&){}};
    optional([&]{s.mode=getMode(at);});
    optional([&]{s.mask=readMask(at);try{s.original=originalBands(s.fw,s.mask);}catch(const W&){}});
    optional([&]{s.lock=readLock(at);});
    optional([&]{s.cnmi=wide(at.query("AT+CNMI?","+CNMI:"));});
    optional([&]{s.urc=wide(at.query("AT+QURCCFG=\"urcport\"","+QURCCFG:"));});
    optional([&]{s.usbnet=wide(at.qcfg("usbnet"));});
    optional([&]{s.usbcfg=wide(at.qcfg("usbcfg"));});
    try{
        auto pin=at.query("AT+CPIN?","+CPIN:");
        s.sim=simLabel(pin);s.ready=pin=="READY";
    }catch(const Rejected& e){auto i=e.text.find(L": ");s.sim=i==W::npos?e.text:simLabel(string(e.text.begin()+i+2,e.text.end()));}
    if(s.ready&&!at.phoneQueried){
        optional([&]{
            for(const auto& line:at.ask("AT+CNUM"))if(line.find("+CNUM:")==0){
                auto fields=split(line.substr(6));
                if(fields.size()<2)continue;
                auto num=plain(fields[1]);
                if(!num.empty()&&num.size()<=20&&num.find_first_not_of("+0123456789")==string::npos){at.phone=wide(num);break;}
            }
        });
        at.phoneQueried=true;
    }
    if(!s.ready){at.phoneQueried=false;at.phone.clear();}
    s.phone=at.phone;
    optional([&]{s.attached=at.query("AT+CGATT?","+CGATT:")=="1"?L"已附着":L"未附着";});
    optional([&]{
        auto r=split(at.query("AT+CEREG?","+CEREG:"));
        if(r.size()<2)return;
        static const W names[]={L"未注册",L"本地注册",L"正在搜网",L"注册被拒",L"未知",L"漫游注册"};
        if(r[1].size()==1&&r[1][0]>='0'&&r[1][0]<='5')s.reg=names[r[1][0]-'0'];
    });
    optional([&]{
        auto n=split(at.query("AT+QNWINFO","+QNWINFO:"));
        if(n.size()>=4){s.tech=wide(plain(n[0]));s.plmn=wide(plain(n[1]));s.band=wide(plain(n[2]));s.channel=wide(n[3]);}
    });
    optional([&]{
        auto n=split(at.query("AT+COPS?","+COPS:"));
        if(n.size()>2){s.carrier=wide(plain(n[2]));if(s.carrier==L"CHN-UNICOM")s.carrier=L"中国联通";}
    });
    optional([&]{s.csq=wide(at.query("AT+CSQ","+CSQ:"));});
    optional([&]{
        for(auto& l:at.ask("AT+QENG=\"servingcell\""))if(l.find("+QENG:")==0){
            auto f=split(l);addCell(s.cells,f,true);
            if(f.size()>=17&&plain(f[2])=="LTE")for(int i=0;i<4;i++)s.signal[i]=wide(f[13+i]);
        }
    });
    optional([&]{readNeighbors(at,s.cells);});
    optional([&]{s.list=profiles(at);});
    optional([&]{
        auto n=split(at.query("AT+CPMS?","+CPMS:"));
        if(n.size()>=3)s.storage=wide(plain(n[0])+"   "+n[1]+" / "+n[2]);
    });
    optional([&]{s.format=at.query("AT+CMGF?","+CMGF:")=="0"?L"PDU":L"文本";});
    s.time=timestamp();
    return s;
}
inline W backup(const State& before){
    W dir=home()+L"\\Backups";
    CreateDirectoryW(dir.c_str(),nullptr);
    W path=dir+L"\\"+timestamp(true)+L".txt";
    saveFile(path,before.report());
    return path;
}
inline void setMode(At& at,int old,int target){
    ensure(target>=0&&target<4&&old>=0&&old!=target,L"制式未改变");
    ensure(getMode(at)==old,L"制式已经变化，请刷新");
    at.ask("AT+QCFG=\"nwscanmode\","+to_string(target)+",1",20000);
    for(int i=0;i<12;i++){
        Sleep(400);
        if(getMode(at)==target)return;
    }
    throw W(L"制式未确认，请稍后刷新");
}
inline string apnCmd(const Profile& old,const string& value){
    ensure(old.editable()&&validAPN(value)&&_stricmp(old.apn.c_str(),value.c_str())!=0,L"请填写不同且有效的普通数据 APN");
    return "AT+CGDCONT="+old.cid+",\""+old.type+"\",\""+value+"\"";
}
inline void setAPN(At& at,const Profile& old,const string& value){
    auto match=[&](const string& apn){
        for(auto& p:profiles(at))if(p.cid==old.cid&&p.type==old.type&&p.apn==apn)return true;
        return false;
    };
    ensure(match(old.apn),L"接入点已变化，请刷新");
    at.ask(apnCmd(old,value),20000);
    ensure(match(value),L"APN 回读不同，请重新读取");
}
