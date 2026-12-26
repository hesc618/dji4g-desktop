#pragma once
#include "voice.hpp"
struct SmsWatch{
    int used=-1,dueEvents=0;
    string store;
    map<string,ULONGLONG> seen;
    bool eventMode=false;
    ULONGLONG next=0;
    int count(const string& value){
        auto f=split(value);if(f.size()<3)return false;
        int n=number(f[1],99999);if(n<0)return false;
        auto name=plain(f[0]);
        int fresh=name==store&&used>=0?max(0,n-used-dueEvents):0;
        if(name!=store||n<used)seen.clear();
        store=name;used=n;dueEvents=0;return fresh;
    }
    void erased(const vector<SmsSlot>& parts){
        for(auto& part:parts){
            seen.erase(part.store+","+part.index);
            if(part.store==store&&used>0)--used;
        }
    }
    bool unique(const string& key,ULONGLONG now,bool event=true){
        for(auto i=seen.begin();i!=seen.end();)if(now-i->second>=30000)i=seen.erase(i);else ++i;
        if(seen.count(key))return false;
        if(seen.size()>=128)seen.erase(seen.begin());
        seen[key]=now;
        if(event&&key.compare(0,store.size()+1,store+",")==0)++dueEvents;
        return true;
    }
    // CMGL may also return older unread records. Use newest-first results and
    // do not repeat a row already announced via +CMTI.
    vector<Message> recent(vector<Message> inbox,int count,ULONGLONG now){
        vector<Message> fresh;
        for(auto& m:inbox){
            if(int(fresh.size())>=count)break;
            if(m.parts.empty())continue;
            const auto& p=m.parts.front();
            if(unique(p.store+","+p.index,now,false))fresh.push_back(std::move(m));
        }
        return fresh;
    }
};
