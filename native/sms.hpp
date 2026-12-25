#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <cstdint>
using namespace std;
using W=wstring;
using Lines=vector<string>;
inline string trim(const string& s){
    auto i=s.find_first_not_of(" \t\r\n");
    return i==string::npos?"":s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
inline Lines split(const string& s,char c=','){
    Lines out;
    for(size_t a=0;;){
        auto i=s.find(c,a);
        out.push_back(trim(s.substr(a,i-a)));
        if(i==string::npos)return out;
        a=i+1;
    }
}
inline string plain(string s){
    if(s.size()>=2&&s.front()=='"'&&s.back()=='"')return s.substr(1,s.size()-2);
    return s;
}
inline W wide(const string& s){return W(s.begin(),s.end());}
inline string hex2(int n){
    const char* h="0123456789ABCDEF";
    return string{h[(n>>4)&15],h[n&15]};
}
inline string submit(const W& phone,const W& body){
    auto intl=!phone.empty()&&phone.front()=='+';
    W num=phone.substr(intl?1:0);
    if(num.size()<3||num.size()>15||num.find_first_not_of(L"0123456789")!=W::npos)
        throw W(L"号码需要 3–15 位数字，可带 + 区号");
    if(body.size()>70||body.find_first_not_of(L" \t\r\n")==W::npos)throw W(L"单条短信限 1–70 个字符");
    string out="000100"+hex2(num.size())+(intl?"91":"81");
    if(num.size()%2)num+=L'F';
    for(size_t i=0;i<num.size();i+=2){out+=char(num[i+1]);out+=char(num[i]);}
    out+="0008"+hex2(body.size()*2);
    for(auto ch:body){
        if(ch>=0xD800&&ch<=0xDFFF)throw W(L"单条 UCS-2 短信不支持此表情");
        out+=hex2(ch>>8)+hex2(ch);
    }
    return out;
}
struct SmsSlot {
    string store,index,pdu;
    bool operator==(const SmsSlot& s)const{return store==s.store&&index==s.index&&pdu==s.pdu;}
};
inline bool validSlot(const string& s){
    return !s.empty()&&s.size()<=5&&s.find_first_not_of("0123456789")==string::npos;
}
struct Message {
    W from,time,body;
    bool unread=false,invalid=false;
    int ref=-1,total=1,seq=1;
    vector<SmsSlot> parts;
};
inline W gsm(const vector<uint8_t>& b,size_t bit,int count){
    static const W table=L"@£$¥èéùìòÇ\nØø\rÅåΔ_ΦΓΛΩΠΨΣΘΞ\x1b" L"ÆæßÉ !\"#¤%&'()*+,-./0123456789:;<=>?¡ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÑÜ§¿abcdefghijklmnopqrstuvwxyzäöñüà";
    static const W codes=L"\n\x14()/<=>@e",ext=L"\f^{}\\[~]|€";
    if(count<0||bit+count*7>b.size()*8)throw invalid_argument("udl");
    W text;bool esc=false;
    for(int i=0;i<count;i++,bit+=7){
        auto pos=bit/8;
        int v=((b[pos]+(pos+1<b.size()?256*b[pos+1]:0))>>(bit%8))&127;
        if(esc){auto j=codes.find(wchar_t(v));text+=j==W::npos?L'�':ext.at(j);esc=false;}
        else if(v==27)esc=true;
        else text+=table.at(v);
    }
    return text;
}
inline Message decode(const string& hex){
    vector<uint8_t> b;
    if(hex.size()>512||hex.size()%2||hex.find_first_not_of("0123456789abcdefABCDEF")!=string::npos)
        throw invalid_argument("hex");
    for(size_t i=0;i<hex.size();i+=2)b.push_back(uint8_t(stoi(hex.substr(i,2),nullptr,16)));
    size_t p=b.at(0)+1;
    auto next=[&](){return b.at(p++);};
    auto swap=[](int v){return wide(hex2((v>>4)|((v&15)<<4)));};
    Message m;
    int flags=next(),len=next(),ton=next()&112;
    if((flags&3)!=0)throw invalid_argument("mti");
    if(ton==80)m.from=gsm(b,p*8,len*4/7);
    else{
        for(int i=0;i<(len+1)/2;i++)m.from+=swap(b.at(p+i));
        m.from.resize(len);
        if(ton==16)m.from=L"+"+m.from;
    }
    p+=(len+1)/2+1;
    int dcs=next();
    for(auto prefix:{L"20",L"-",L"-",L" ",L":",L":"})m.time+=prefix+swap(next());
    next();
    int udl=next(),h=(flags&64)?b.at(p)+1:0;
    if(p+h>b.size())throw invalid_argument("udh");
    for(size_t j=p+1;j<p+h;){
        int type=b.at(j++),n=b.at(j++);
        if(j+n>p+h)throw invalid_argument("ie");
        if((type==0&&n==3)||(type==8&&n==4)){
            m.ref=type==0?b[j]:256+b[j]*256+b[j+1];
            m.seq=b[j+n-1];m.total=b[j+n-2];
            if(m.seq<1||m.seq>m.total)throw invalid_argument("UDH");
            m.body=L"["+to_wstring(m.seq)+L"/"+to_wstring(m.total)+L"] ";
        }
        j+=n;
    }
    int coding=dcs<64&&!(dcs&32)?dcs&12:dcs>=240?dcs&4:dcs>=224?8:dcs>=192?0:-1;
    if(coding==8){
        if(p+udl>b.size()||udl<h||(udl-h)%2)throw invalid_argument("ucs2");
        for(int i=h;i<udl;i+=2)m.body+=wchar_t(b[p+i]*256+b[p+i+1]);
    }else if(coding==0){
        int skip=(h*8+6)/7;
        m.body+=gsm(b,p*8+skip*7,udl-skip);
    }else {m.body=L"不支持的编码";m.invalid=true;}
    return m;
}
// Keep ambiguous and incomplete groups as separate, numbered fragments.
inline vector<Message> assemble(const vector<Message>& raw){
    vector<Message> result;
    vector<bool> consumed(raw.size());
    for(size_t i=0;i<raw.size();i++){
        if(consumed[i])continue;
        Message m=raw[i];
        if(m.ref>=0&&m.total>1){
            vector<int> slots(m.total,-1);
            bool valid=true;
            for(int j=0;j<int(raw.size());j++){
                const auto& p=raw[j];
                if(!m.parts.empty()&&!p.parts.empty()&&m.parts.front().store!=p.parts.front().store)continue;
                if(p.ref!=m.ref||p.from!=m.from||p.total!=m.total||p.time.substr(0,10)!=m.time.substr(0,10))continue;
                if(p.seq<1||p.seq>p.total||slots[p.seq-1]!=-1){valid=false;break;}
                slots[p.seq-1]=j;
            }
            if(valid&&find(slots.begin(),slots.end(),-1)==slots.end()){
                m.body.clear();m.seq=0;m.parts.clear();
                for(auto j:slots){
                    consumed[j]=true;
                    auto& p=raw[j];m.unread|=p.unread;
                    m.parts.insert(m.parts.end(),p.parts.begin(),p.parts.end());
                    auto cut=p.body.find(L"] ");
                    m.body+=p.body.substr(cut==W::npos?0:cut+2);
                }
            }
        }
        result.push_back(std::move(m));
    }
    return result;
}
inline vector<Message> inbox(const Lines& lines,const string& store="ME"){
    vector<Message> result;
    for(size_t i=0;i<lines.size();i++){
        if(lines[i].find("+CMGL:")!=0)continue;
        auto f=split(lines[i]);
        if(f.size()<2||(f[1]!="0"&&f[1]!="1"))continue;
        Message m;
        try{m=decode(lines.at(i+1));}
        catch(const exception&){m.invalid=true;m.from=L"无法解析";m.body=L"此条数据不完整或格式不支持";}
        auto index=trim(f[0].substr(6));
        if(i+1<lines.size()&&validSlot(index)){
            const auto& data=lines[i+1];
            if(!data.empty()&&data.size()<=512&&data.size()%2==0&&data.find_first_not_of("0123456789abcdefABCDEF")==string::npos)
                m.parts.push_back({store,index,data});
        }
        m.unread=f[1]=="0";
        result.push_back(std::move(m));
    }
    stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.time>b.time;});
    return result;
}
