#pragma once
#include "voice.hpp"
struct SmsWatch{
    int used=-1,dueEvents=0;
    string store;
    map<string,ULONGLONG> seen;
    bool eventMode=false;
    ULONGLONG next=0;
    bool count(const string& value){
        auto f=split(value);if(f.size()<3)return false;
        int n=number(f[1],99999);if(n<0)return false;
        auto name=plain(f[0]);
        bool fresh=name==store&&used>=0&&n>used+dueEvents;
        store=name;used=n;dueEvents=0;return fresh;
    }
    bool unique(const string& key,ULONGLONG now){
        for(auto i=seen.begin();i!=seen.end();)if(now-i->second>=30000)i=seen.erase(i);else ++i;
        if(seen.count(key))return false;
        if(seen.size()>=128)seen.erase(seen.begin());
        seen[key]=now;dueEvents++;
        return true;
    }
};
