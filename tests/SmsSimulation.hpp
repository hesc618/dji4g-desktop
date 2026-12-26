#pragma once
#include "../native/sms_store.hpp"
#include "../native/watch.hpp"
inline void checkSmsNotices(){
    auto piece=[](int n,int id=7){
        string pdu="004005912143F500086221528102030008050003"+hex2(id)+"03"+hex2(n)+"00"+hex2('A'+n-1);
        auto m=decode(pdu);m.parts={{"ME",to_string(n),pdu}};return m;
    };
    auto a=piece(1),b=piece(2),c=piece(3);b.unread=true;
    auto full=assemble({c,a,b,c});
    ensure(full.size()==1&&full[0].body==L"ABC"&&full[0].received==3&&full[0].unread&&
           full[0].parts.size()==3&&full[0].parts[1].index=="2",L"ordered assembled SMS");
    auto dup=a;dup.parts[0].index="4";
    auto copy=assemble({b,dup,a,c});
    ensure(copy.size()==1&&copy[0].parts.size()==4&&copy[0].body==L"ABC",L"duplicate slot kept, body once");
    auto middle=assemble({c,a});
    ensure(middle.size()==1&&middle[0].partial()&&middle[0].received==2&&middle[0].body==L"A〔缺第 2 段〕C",L"missing part");
    auto literal=a;literal.body=L"[1/3] [test] A";
    ensure(assemble({literal,b,c})[0].body==L"[1/3] [test] ABC",L"no stripping real content");
    auto alt=a;alt.time=L"2024-12-31 23:59:58";auto alt2=b;alt2.time=L"2025-01-01 00:00:02";
    ensure(assemble({alt2,alt}).size()==1,L"midnight");
    alt.time=L"2024-02-29 23:59:59";alt2.time=L"2024-03-01 00:00:00";
    ensure(assemble({alt,alt2}).size()==1,L"leap day");
    alt2.time=L"2024-03-01 15:00:00";
    ensure(assemble({alt,alt2}).size()==2,L"reused reference outside window");
    for(int i=0;i<5;++i){
        auto other=b;
        if(!i)other.from=L"54321";
        if(i==1)other.parts[0].store="SM";
        if(i==2)other.ref+=256;
        if(i==3)other.encoding+="X";
        if(i==4)other.total=4;
        ensure(assemble({a,other}).size()==2,L"different origin, store, reference, coding or length");
    }
    auto u=decode("004005912143F500086221528102030009060804000703010041");
    ensure(u.ref==263&&u.fragment()&&u.body==L"A"&&!sameSmsSeries(a,u),L"16-bit UDH");
    auto conflict=a;conflict.body=L"other";conflict.parts[0].index="9";
    ensure(assemble({a,conflict}).size()==2,L"conflicting fragments are not duplicates");
    for(auto& row:assemble({b,conflict,a,c}))
        ensure(row.parts.size()<3&&row.partial(),L"ambiguous same-second reference is not attached for deletion");
    auto a2=a,b2=b,c2=c;
    for(auto m:{&a2,&b2,&c2}){m->time=L"2026-12-25 18:21:00";m->body+=L"2";}
    auto reused=assemble({a,c2,b2,c,b,a2});
    ensure(reused.size()==2&&reused[0].body==L"ABC"&&reused[1].body==L"A2B2C2",L"reused reference with distinct timestamps");
    auto p=a,q1=b,r=c;
    p.time=L"2026-01-01 00:20:00";q1.time=L"2026-01-01 00:00:00";r.time=L"2026-01-01 00:40:00";
    ensure(assemble({q1,p,r}).size()==2,L"sliding timestamps cannot extend the series");
    SmsWatch watch;watch.count("\"ME\",0,23");
    auto snap=watch.snapshot({a,b,c},watch.count("\"ME\",1,23"),100);
    ensure(snap.size()==1&&snap[0].seq==2&&!watch.unique("ME,2",101),L"CMGL=4 consumes only the new unread PDU");
    vector<Message> sent;
    auto deliver=[&](const Message& m){sent.push_back(m);};
    array<int,3> order{1,2,3};
    do{
        SmsNotices events;sent.clear();
        for(int n:order){
            auto m=piece(n);events.push(m,100);events.flush(100,deliver);
            if(n!=order.back())ensure(sent.empty(),L"no per-fragment balloon");
            events.push(m,200);events.flush(200,deliver);
        }
        events.push(dup,500);events.flush(500,deliver);
        ensure(sent.size()==1&&sent[0].body==L"ABC"&&sent[0].parts.size()==3,L"one notice for every arrival order");
        ensure(!events.flush(1000+SmsNotices::keepMs,deliver)&&events.recent.empty(),L"expiration while idle");
    }while(next_permutation(order.begin(),order.end()));
    SmsNotices q;sent.clear();
    q.push(a,100);q.push(c,400);
    ensure(q.flush(500,deliver)==100+SmsNotices::waitMs&&sent.empty(),L"deadline is first arrival");
    q.flush(20000,deliver);q.push(b,30000);q.flush(40000,deliver);
    ensure(sent.size()==1&&sent[0].partial(),L"late completion refreshes without a second balloon");
    q.push(b2,31000);q.push(a2,31100);q.push(c2,31200);q.flush(32000,deliver);
    ensure(sent.size()==2&&sent.back().body==L"A2B2C2",L"remember late pieces before reference reuse");
    q.clear();sent.clear();q.push(a,300);
    q.include({a,c,b},350);q.flush(350,deliver);q.push(c,400);q.flush(400,deliver);
    ensure(sent.size()==1&&sent[0].body==L"ABC",L"CMGL snapshot and CMTI coalesce");
    q.clear();sent.clear();q.push(c,300,{b,a});q.flush(301,deliver);
    ensure(sent.size()==1&&sent.front().body==L"ABC",L"inbox predates arrival");
    q.clear();sent.clear();q.push(a,300);q.erase(a.parts);q.flush(30000,deliver);
    ensure(sent.empty(),L"deletion cancels queued fragments");
    q.clear();sent.clear();
    for(int n:{2,1,3})for(int ref:{7,8}){
        q.push(piece(n,ref),400);q.flush(400,deliver);
    }
    ensure(sent.size()==2,L"two interleaved SMS");
    q.clear();sent.clear();
    for(int n=0;n<4;++n){q.push({},1000+n*100);q.flush(1000+n*100,deliver);}
    ensure(sent.empty()&&!q.flush(4000,deliver)&&sent.size()==1&&sent[0].body.empty(),L"one private burst notice");
    sent.clear();q.clear();
    for(int i=0;i<300;++i){auto m=a;m.ref=i;q.push(m,100);q.flush(100,deliver);}
    ensure(q.recent.size()<=96,L"bounded partial notice queue");
    q.clear();sent.clear();
    Message single{L"12345",L"2026-01-01 00:01:00",L"hello"};single.parts={{"ME","2","AB01"}};
    q.push(single,100);q.flush(100,deliver);q.push(single,200);q.flush(200,deliver);
    single.parts[0].pdu="AB02";q.push(single,250);q.flush(250,deliver);
    ensure(sent.size()==2,L"single delivery and slot reuse");
}
struct FakeSim{
    string storage="ME";
    map<string,map<string,string>> db;
    vector<string> commands;
    bool fail=false;
    string query(string cmd,string){
        ensure(cmd=="AT+CPMS?",L"storage query");return "\""+storage+"\",2,20,\"ME\",0,20,\"ME\",0,20";
    }
    Lines ask(string cmd,int){
        commands.push_back(cmd);
        if(cmd=="AT+CPMS=\"ME\""){storage="ME";return {};}
        if(cmd=="AT+CPMS=\"SM\""){storage="SM";return {};}
        if(cmd.find("AT+CMGR=")==0)return {"+CMGR: 1,,10",db[storage].at(cmd.substr(8))};
        ensure(cmd.find("AT+CMGD=")==0&&cmd.substr(cmd.size()-2)==",0",L"only delete exact slot");
        if(fail)throw Rejected{L"ERROR"};
        db[storage].erase(cmd.substr(8,cmd.size()-10));return {};
    }
};
inline void checkSmsStore(){
    string a="004005912143F50008622152810203000A0500030102014F60597D";
    string b="004005912143F50008622152810203000A0500030102024E16754C";
    for(string target:{"ME","SM"}){
        FakeSim port;
        string other=target=="ME"?"SM":"ME";
        port.db[target]={{"0",a},{"12",b},{"4","1234"}};
        port.db[other]={{"0",a}};
        auto messages=inbox({"+CMGL: 0,0,,10",a,"+CMGL: 12,1,,10",b},target);
        auto merged=assemble(messages);
        ensure(merged.size()==1&&merged[0].parts.size()==2&&merged[0].parts[0].index=="0",L"long SMS slot identities");
        auto parts=merged[0].parts;size_t deleted=0;
        port.db[target]["0"]="FFFF";
        bool stopped=false;
        try{withMailbox(port,target,[&]{eraseParts(port,target,parts,deleted);});}catch(...){stopped=true;}
        ensure(stopped&&!deleted&&port.storage=="ME"&&port.db[target].size()==3,L"replaced slot");
        port.db[target]["0"]=a;port.fail=true;stopped=false;
        try{withMailbox(port,target,[&]{eraseParts(port,target,parts,deleted);});}catch(...){stopped=true;}
        ensure(stopped&&!deleted&&port.storage=="ME",L"restore after reject");
        port.fail=false;
        withMailbox(port,target,[&]{eraseParts(port,target,parts,deleted);});
        ensure(deleted==2&&port.storage=="ME"&&port.db[target].size()==1&&port.db[target].count("4")&&port.db[other].count("0"),L"delete scope");
        port.db[target]["0"]=a;
        withMailbox(port,target,[&]{eraseParts(port,target,{parts.front()},deleted);});
        ensure(deleted==3&&port.storage=="ME"&&port.db[target].size()==1,L"single delete");
        port.db[target]={{"0",a},{"12",b},{"4","1234"}};
        parts.push_back({target,"4","1234"});deleted=0;
        withMailbox(port,target,[&]{eraseParts(port,target,parts,deleted);});
        ensure(deleted==3&&port.db[target].empty()&&port.storage=="ME"&&port.db[other].count("0"),L"batch delete multipart plus single");
    }
}
