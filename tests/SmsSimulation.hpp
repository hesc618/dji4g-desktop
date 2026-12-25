#pragma once
#include "../native/sms_store.hpp"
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