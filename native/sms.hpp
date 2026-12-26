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
    int received=0;
    // A 16-bit concatenation reference is offset by 256 to keep the two
    // namespaces separate. Ports, PID and DCS also have to agree.
    string encoding;
    int zoneMinutes=0;
    bool fragment()const{return !invalid&&ref>=0&&total>1&&total<=255&&seq>=1&&seq<=total;}
    bool partial()const{return received>0&&received<total;}
    string store()const{return parts.empty()?string{}:parts.front().store;}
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
    p+=(len+1)/2;
    int pid=next(),dcs=next();
    m.encoding=hex2(pid)+hex2(dcs);
    for(auto prefix:{L"20",L"-",L"-",L" ",L":",L":"})m.time+=prefix+swap(next());
    int zone=next();
    m.zoneMinutes=((zone&7)*10+(zone>>4))*((zone&8)?-15:15);
    int udl=next(),h=(flags&64)?b.at(p)+1:0;
    if(p+h>b.size())throw invalid_argument("udh");
    for(size_t j=p+1;j<p+h;){
        int type=b.at(j++),n=b.at(j++);
        if(j+n>p+h)throw invalid_argument("ie");
        if((type==0&&n==3)||(type==8&&n==4)){
            if(m.ref>=0)throw invalid_argument("multiple references");
            m.ref=type==0?b[j]:256+b[j]*256+b[j+1];
            m.seq=b[j+n-1];m.total=b[j+n-2];
            if(m.seq<1||m.seq>m.total)throw invalid_argument("UDH");
        }else if(type==4||type==5||type==36||type==37){
            m.encoding+=hex2(type)+hex2(n);
            for(int k=0;k<n;++k)m.encoding+=hex2(b[j+k]);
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
// Compare SMSC timestamps across midnight without using the PC's local time
// zone or DST rules. An 8-bit reference can be reused by the same sender.
inline int64_t smsSeconds(const Message& m){
    auto& t=m.time;
    if(t.size()!=19||t.substr(0,2)!=L"20")return -1;
    auto two=[&](int i){
        if(t[i]<'0'||t[i]>'9'||t[i+1]<'0'||t[i+1]>'9')return -1;
        return int(t[i]-'0')*10+int(t[i+1]-'0');
    };
    int y=two(2),mo=two(5),d=two(8),h=two(11),min=two(14),s=two(17);
    int days[]={31,28+(y%4==0),31,30,31,30,31,31,30,31,30,31};
    if(y<0||mo<1||mo>12||d<1||d>days[mo-1]||h<0||h>23||min<0||min>59||s<0||s>59)return -1;
    int64_t n=y*365+(y+3)/4+d;
    for(int i=1;i<mo;++i)n+=days[i-1];
    return ((n*24+h)*60+min-m.zoneMinutes)*60+s;
}
inline bool sameSmsSeries(const Message& a,const Message& b){
    if(!a.fragment()||!b.fragment()||a.ref!=b.ref||a.total!=b.total||a.from!=b.from||
       a.store()!=b.store()||a.encoding!=b.encoding)return false;
    auto x=smsSeconds(a),y=smsSeconds(b);
    if(x<0||y<0)return a.time==b.time;
    return max(x,y)-min(x,y)<=1800;
}
// The list and the notification queue share this representation. Text never
// contains a synthesized sequence prefix, even if it literally begins "[1/2]".
struct SmsBundle {
    vector<Message> segments;
    static bool samePart(const Message& a,const Message& b){
        return a.seq==b.seq&&a.body==b.body&&a.time==b.time&&a.zoneMinutes==b.zoneMinutes;
    }
    bool accepts(const Message& m,const vector<Message>& known={})const{
        if(segments.empty())return true;
        const auto& first=segments.front();
        if(!sameSmsSeries(first,m))return false;
        for(auto& a:segments){
            if(a.seq==m.seq)return samePart(a,m);
            // Never let a reordered sequence advance the 30-minute window.
            if(!sameSmsSeries(a,m))return false;
        }
        // If the sender reused a reference, restrict matching to the same
        // timestamp. At exactly the same second an ambiguous piece is kept
        // separate: never silently attach it to the wrong deletion group.
        for(auto& alt:known){
            if(alt.seq!=first.seq&&alt.seq!=m.seq)continue;
            auto& part=alt.seq==first.seq?first:m;
            if(samePart(alt,part)||!sameSmsSeries(alt,part))continue;
            if(first.time!=m.time||first.zoneMinutes!=m.zoneMinutes||
               (alt.time==part.time&&alt.zoneMinutes==part.zoneMinutes))return false;
        }
        return true;
    }
    bool add(const Message& m){
        auto it=lower_bound(segments.begin(),segments.end(),m.seq,[](auto& a,int n){return a.seq<n;});
        if(it==segments.end()||it->seq!=m.seq){segments.insert(it,m);return true;}
        it->unread|=m.unread;
        for(auto& p:m.parts)if(find(it->parts.begin(),it->parts.end(),p)==it->parts.end())it->parts.push_back(p);
        return false;
    }
    bool complete()const{return !segments.empty()&&int(segments.size())==segments.front().total;}
    Message joined()const{
        if(segments.empty())return {};
        auto out=segments.front();
        if(!out.fragment())return out;
        out.received=int(segments.size());out.seq=0;out.parts.clear();out.body.clear();
        auto missing=[&](int first,int last){
            if(first>last)return;
            out.body+=L"〔缺第 "+to_wstring(first);
            if(last>first)out.body+=L"–"+to_wstring(last);
            out.body+=L" 段〕";
        };
        int next=1;
        for(auto& p:segments){
            missing(next,p.seq-1);next=p.seq+1;
            out.body+=p.body;out.unread|=p.unread;
            out.parts.insert(out.parts.end(),p.parts.begin(),p.parts.end());
        }
        missing(next,out.total);
        return out;
    }
};
inline vector<Message> assemble(const vector<Message>& raw){
    vector<SmsBundle> groups;
    for(auto& m:raw){
        auto it=groups.end();
        if(m.fragment())it=find_if(groups.begin(),groups.end(),[&](auto& g){return g.accepts(m,raw);});
        if(it==groups.end())groups.emplace_back().add(m);
        else it->add(m);
    }
    vector<Message> result;
    result.reserve(groups.size());
    for(auto& g:groups)result.push_back(g.joined());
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
