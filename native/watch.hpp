#pragma once
#include "voice.hpp"
// The URC stream identifies physical slots. Notifications must instead be
// keyed by logical SMS, even when CMGL and +CMTI overlap or arrive out of order.
struct SmsNotices {
    static constexpr ULONGLONG waitMs=10000,burstMs=2500,keepMs=30*60*1000;
    struct Entry{
        SmsBundle batch;
        ULONGLONG due=0,expires=0;
        bool announced=false;
    };
    vector<Entry> recent;
    ULONGLONG genericDue=0,genericLimit=0;
    void clear(){recent.clear();genericDue=genericLimit=0;}
    void erase(const vector<SmsSlot>& slots){
        recent.erase(remove_if(recent.begin(),recent.end(),[&](const auto& entry){
            for(auto& m:entry.batch.segments)for(auto& slot:m.parts)
                if(find(slots.begin(),slots.end(),slot)!=slots.end())return true;
            return false;
        }),recent.end());
    }
    void push(const Message& m,ULONGLONG now,const vector<Message>& known={}){
        // Without permission to read a PDU, no sender or UDH is available.
        // Debounce only this anonymous burst. Never open a mailbox to identify it.
        if(m.from.empty()){
            if(!genericDue)genericLimit=now+2*burstMs;
            genericDue=min(genericLimit,now+burstMs);
            return;
        }
        auto it=find_if(recent.begin(),recent.end(),[&](auto& e){
            if(e.expires<=now)return false;
            if(m.fragment())return e.batch.accepts(m,known);
            auto& first=e.batch.segments.front();
            return !m.parts.empty()&&first.parts==m.parts;
        });
        if(it==recent.end()){
            Entry e;e.due=m.fragment()?now+waitMs:now;e.expires=now+keepMs;
            recent.push_back(std::move(e));it=prev(recent.end());
        }
        auto& group=it->batch;
        // Remember missing sequences even after the single partial notice.
        // This keeps a later, different SMS that reuses the reference distinct.
        group.add(m);
        if(it->announced)return;
        if(m.fragment())for(auto& old:known)if(group.accepts(old,known))group.add(old);
        if(group.complete())it->due=now;
    }
    // A user-initiated inbox read may finish before the last slot event.
    // Use the already-read pieces without treating old inbox rows as arrivals.
    void include(const vector<Message>& raw,ULONGLONG now){
        for(auto& e:recent)if(e.batch.segments.front().fragment()&&!e.batch.complete()){
            for(auto& m:raw)if(e.batch.accepts(m,raw))e.batch.add(m);
            if(e.batch.complete())e.due=now;
        }
    }
    template<class Emit> ULONGLONG flush(ULONGLONG now,Emit emit,bool force=false){
        if(genericDue&&(force||genericDue<=now)){genericDue=genericLimit=0;emit(Message{});}
        for(auto& e:recent)if(!e.announced&&(force||e.due<=now)){
            e.announced=true;
            emit(e.batch.joined());
        }
        recent.erase(remove_if(recent.begin(),recent.end(),[&](const auto& e){return e.expires<=now;}),recent.end());
        // Bound even a stream of incomplete, unrelated messages. Evict already
        // announced entries first. Preserve the pending notice if all are busy.
        size_t parts=0;for(auto& e:recent)parts+=e.batch.segments.size();
        while(recent.size()>96||parts>512){
            auto old=find_if(recent.begin(),recent.end(),[](auto& e){return e.announced;});
            if(old==recent.end()){old=recent.begin();emit(old->batch.joined());}
            parts-=old->batch.segments.size();recent.erase(old);
        }
        ULONGLONG next=genericDue;
        for(auto& e:recent){
            auto when=e.announced?e.expires:e.due;
            if(!next||when<next)next=when;
        }
        return next;
    }
};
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
    vector<Message> snapshot(const vector<Message>& rows,int count,ULONGLONG now){
        vector<Message> unread;
        for(auto& m:rows)if(m.unread&&!m.parts.empty()&&m.parts.front().store==store)unread.push_back(m);
        return recent(std::move(unread),count,now);
    }
};
