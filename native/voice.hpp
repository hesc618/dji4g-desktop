#pragma once
#include "model.hpp"
#include <mmsystem.h>
#include <atomic>
#include <thread>
struct Call {
    int status=-1;
    W number;
    bool inbound=false;
    bool ringing()const{return status==4||status==5;}
    W label()const{
        static const W labels[]={L"通话中",L"已保持",L"拨号中",L"等待接听",L"来电",L"呼叫等待"};
        return status>=0&&status<6?labels[status]:L"待机";
    }
};
inline Call calls(const Lines& lines){
    Call result;
    for(auto& l:lines){
        if(l.find("+CLCC:")!=0)continue;
        auto f=split(l.substr(6));
        if(f.size()<5||f[3]!="0")continue; // type 1 is a data call on this firmware
        int st=number(f[2],5);
        if(st<0)continue;
        if(result.status<0||st==0||st==4)result={st,f.size()>5?wide(plain(f[5])):L"",f[1]=="1"};
    }
    return result;
}
inline string dialCommand(W phone){
    bool intl=!phone.empty()&&phone[0]==L'+';
    W n=phone.substr(intl?1:0);
    ensure(n.size()>=3&&n.size()<=15&&n.find_first_not_of(L"0123456789")==W::npos,L"请输入 3–15 位号码，可使用 + 区号");
    return "ATD"+string(phone.begin(),phone.end())+";";
}
struct AudioPorts{
    int source=-1,sink=-1;
    static void assign(int& index,int device){index=index==-1?device:-2;}
    vector<int> mic,play;
    vector<W> micNames,playNames;
    void find(){
        *this={};
        for(UINT i=0;i<waveInGetNumDevs();++i){
            WAVEINCAPSW c{};
            if(waveInGetDevCapsW(i,&c,sizeof c))continue;
            W name=c.szPname;
            if(name.find(L"AC Interface")!=W::npos)assign(source,i);
            else{mic.push_back(i);micNames.push_back(name);}
        }
        for(UINT i=0;i<waveOutGetNumDevs();++i){
            WAVEOUTCAPSW c{};
            if(waveOutGetDevCapsW(i,&c,sizeof c))continue;
            W name=c.szPname;
            if(name.find(L"AC Interface")!=W::npos)assign(sink,i);
            else{play.push_back(i);playNames.push_back(name);}
        }
    }
    bool usb()const{return source>=0&&sink>=0;}
};
inline WAVEFORMATEX pcm(){return {WAVE_FORMAT_PCM,1,8000,16000,2,16,0};}
struct AudioPipe {
    struct Block{WAVEHDR header{};char pcm[320]{};};
    array<Block,5> input{};
    array<Block,8> output{};
    HWAVEIN in=nullptr;
    HWAVEOUT out=nullptr;
    Handle ready;
    size_t head=0,tail=0;
    atomic<unsigned> peak{0},frames{0};
    static unsigned level(const char* buf,DWORD bytes){
        unsigned value=0;
        for(DWORD n=0;n+1<bytes;n+=2){short x;memcpy(&x,buf+n,2);value=max(value,unsigned(abs(int(x))));}
        return value;
    }
    void open(int from,int to){
        ready.h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        auto f=pcm();
        ensure(ready.h&&waveOutOpen(&out,to,&f,0,0,CALLBACK_NULL)==0,L"无法打开音频播放设备");
        ensure(waveInOpen(&in,from,&f,(DWORD_PTR)ready.h,0,CALLBACK_EVENT)==0,L"无法打开麦克风，请检查系统权限");
        for(auto& b:output){
            auto& h=b.header;h.lpData=b.pcm;h.dwBufferLength=sizeof b.pcm;
            ensure(!waveOutPrepareHeader(out,&h,sizeof h),L"播放缓冲失败");
        }
        for(auto& b:input){
            auto& h=b.header;h.lpData=b.pcm;h.dwBufferLength=sizeof b.pcm;
            ensure(!waveInPrepareHeader(in,&h,sizeof h)&&!waveInAddBuffer(in,&h,sizeof h),L"采集缓冲失败");
        }
        ensure(!waveInStart(in),L"采集启动失败");
    }
    bool pump(bool mute){
        for(size_t i=0;i<input.size();i++){
            auto& a=input[head].header;if(!(a.dwFlags&WHDR_DONE))break;
            auto& b=output[tail].header;
            if(!(b.dwFlags&WHDR_INQUEUE)){
                memset(b.lpData,0,b.dwBufferLength);
                if(!mute)memcpy(b.lpData,a.lpData,min(a.dwBytesRecorded,b.dwBufferLength));
                if(waveOutWrite(out,&b,sizeof b))return false;
                unsigned value=level(b.lpData,b.dwBufferLength),prev=peak.load();
                while(prev<value&&!peak.compare_exchange_weak(prev,value)){}
                ++frames;
                tail=(tail+1)%output.size();
            }
            a.dwBytesRecorded=0;
            if(waveInAddBuffer(in,&a,sizeof a))return false;
            head=(head+1)%input.size();
        }
        return true;
    }
    ~AudioPipe(){
        if(in){
            waveInReset(in);
            for(auto& b:input)if(b.header.dwFlags&WHDR_PREPARED)waveInUnprepareHeader(in,&b.header,sizeof(WAVEHDR));
            waveInClose(in);
        }
        if(out){
            waveOutReset(out);
            for(auto& b:output)if(b.header.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(out,&b.header,sizeof(WAVEHDR));
            waveOutClose(out);
        }
    }
};
struct AudioProgress {
    unsigned frames=0;
    ULONGLONG last=0;
    bool advancing(unsigned count,ULONGLONG now){
        if(count!=frames){frames=count;last=now;}
        return now-last<4000;
    }
};
struct VoiceBridge{
    AudioPipe up,down;
    Handle cancel;
    atomic<bool> mute{false};
    thread io;
    void begin(const AudioPorts& ports,int mic,int speaker,HWND window,UINT failed,UINT_PTR generation){
        ensure(ports.usb()&&mic>=0&&speaker>=0,L"未找到双向音频设备");
        cancel.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ensure(cancel.h!=nullptr,L"无法创建音频事件");
        down.open(ports.source,speaker);up.open(mic,ports.sink);
        io=thread([this,window,failed,generation]{
            AudioProgress input{0,GetTickCount64()},output=input;
            HANDLE events[]={cancel.h,up.ready.h,down.ready.h};
            for(;;){
                auto r=WaitForMultipleObjects(3,events,FALSE,4000);
                if(r==WAIT_OBJECT_0)return;
                if((r!=WAIT_OBJECT_0+1&&r!=WAIT_OBJECT_0+2)||!up.pump(mute)||!down.pump(false)){
                    PostMessageW(window,failed,generation,0);return;
                }
                auto now=GetTickCount64();
                bool tx=input.advancing(up.frames.load(),now),rx=output.advancing(down.frames.load(),now);
                if(!tx||!rx){
                    PostMessageW(window,failed,generation,tx?2:rx?1:0);return;
                }
            }
        });
    }
    ~VoiceBridge(){if(io.joinable()){SetEvent(cancel.h);io.join();}}
};
