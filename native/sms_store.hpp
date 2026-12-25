#pragma once
#include "device.hpp"
struct Mailbox{
    string read,write,receive;
    W capacity;
    bool same(const Mailbox& m)const{return read==m.read&&write==m.write&&receive==m.receive;}
};
inline bool allowedBox(const string& s){return s=="ME"||s=="SM"||s=="MT"||s=="SR";}
template<class Port> Mailbox mailbox(Port& at){
    auto f=split(at.query("AT+CPMS?","+CPMS:"));
    ensure(f.size()>=9,L"无法读取短信存储位置");
    Mailbox b{plain(f[0]),plain(f[3]),plain(f[6]),wide(plain(f[0])+"   "+f[1]+" / "+f[2])};
    ensure(allowedBox(b.read)&&allowedBox(b.write)&&allowedBox(b.receive),L"不支持的短信存储");
    return b;
}
// Select only the read/delete store. Keep the write and receive stores unchanged.
template<class Port,class Fn> void withMailbox(Port& at,const string& name,Fn fn){
    ensure(name=="ME"||name=="SM",L"请选择模块或 SIM 卡");
    auto original=mailbox(at);
    if(original.read==name){fn();return;}
    auto restore=[&]{
        try{
            at.ask("AT+CPMS=\""+original.read+"\"",10000);
            if(mailbox(at).same(original))return;
        }catch(...){}
        throw W(L"短信存储恢复未确认，请刷新后核实");
    };
    try{
        at.ask("AT+CPMS=\""+name+"\"",10000);
        auto selected=mailbox(at);
        ensure(selected.read==name&&selected.write==original.write&&selected.receive==original.receive,L"短信存储切换未确认");
        fn();
    }catch(...){restore();throw;}
    restore();
}
inline bool containsSlot(const vector<SmsSlot>& parts,const Message& m){
    return !m.parts.empty()&&find(parts.begin(),parts.end(),m.parts.front())!=parts.end();
}
template<class Port> void eraseParts(Port& at,const string& name,vector<SmsSlot> parts,size_t& deleted){
    ensure(!parts.empty()&&mailbox(at).read==name&&(name=="ME"||name=="SM"),L"短信来源已变化，请重新加载");
    for(auto& p:parts)ensure(p.store==name&&validSlot(p.index)&&!p.pdu.empty(),L"短信索引无效");
    sort(parts.begin(),parts.end(),[](auto& a,auto& b){return stoi(a.index)>stoi(b.index);});
    auto verify=[&](const SmsSlot& p){
        auto reply=at.ask("AT+CMGR="+p.index,8000);
        for(size_t i=0;i+1<reply.size();++i)if(reply[i].find("+CMGR:")==0&&reply[i+1]==p.pdu)return;
        throw W(L"原短信已变化，请重新加载");
    };
    for(size_t i=0;i<parts.size();++i){
        ensure(i==0||stoi(parts[i-1].index)!=stoi(parts[i].index),L"短信索引重复");
        verify(parts[i]);
    }
    for(auto& p:parts){
        if(parts.size()>1){ensure(mailbox(at).read==name,L"短信存储区已变化");verify(p);}
        at.ask("AT+CMGD="+p.index+",0",15000);
        ++deleted;
    }
}
