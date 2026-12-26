#pragma once
#include "model.hpp"
#include "usb_audio.hpp"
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
    vector<W> micNames,playNames,micIds,playIds;
    W usbIn,usbOut,usbInName,usbOutName;
    bool same(const AudioPorts& other)const{
        return source==other.source&&sink==other.sink&&mic==other.mic&&play==other.play&&
            micIds==other.micIds&&playIds==other.playIds&&usbIn==other.usbIn&&usbOut==other.usbOut&&
            micNames==other.micNames&&playNames==other.playNames;
    }
    void find(){
        *this={};
        for(UINT i=0;i<waveInGetNumDevs();++i){
            WAVEINCAPSW c{};
            if(waveInGetDevCapsW(i,&c,sizeof c))continue;
            W name=c.szPname,id=audioEndpoint(true,i);
            if(moduleEndpoint(id,name)){assign(source,i);usbInName=name;}
            else{mic.push_back(i);micNames.push_back(name);micIds.push_back(id);}
        }
        for(UINT i=0;i<waveOutGetNumDevs();++i){
            WAVEOUTCAPSW c{};
            if(waveOutGetDevCapsW(i,&c,sizeof c))continue;
            W name=c.szPname,id=audioEndpoint(false,i);
            if(moduleEndpoint(id,name)){assign(sink,i);usbOutName=name;}
            else{play.push_back(i);playNames.push_back(name);playIds.push_back(id);}
        }
        usbIn=audioEndpoint(true,source);usbOut=audioEndpoint(false,sink);
        // Older devices may not expose an endpoint ID. In that case, require
        // the same name and index instead of silently choosing another port.
        auto names=[](vector<W>& labels,vector<W>& ids,const vector<int>& indices){
            const auto before=labels;
            for(size_t i=0;i<labels.size();++i){
                if(ids[i].empty())ids[i]=L"legacy:"+to_wstring(indices[i])+L":"+labels[i];
                if(count(before.begin(),before.end(),labels[i])>1)labels[i]+=L"  ("+to_wstring(indices[i]+1)+L")";
            }
        };
        names(micNames,micIds,mic);names(playNames,playIds,play);
    }
    bool usb()const{return source>=0&&sink>=0;}
};
struct AudioPipe {
    struct Block{WAVEHDR header{};char pcm[320]{};};
    array<Block,5> input{};
    array<Block,8> output{};
    HWAVEIN in=nullptr;
    HWAVEOUT out=nullptr;
    Handle ready;
    size_t head=0,tail=0;
    static constexpr unsigned floorPeak=4; // ignore conversion dither, e.g. ±1 = -90 dBFS
    atomic<unsigned> peak{0},frames{0},maximum{0},signal{0},completed{0},dropped{0};
    static unsigned level(const char* buf,DWORD bytes){
        unsigned value=0;
        for(DWORD n=0;n+1<bytes;n+=2){short x;memcpy(&x,buf+n,2);value=max(value,unsigned(abs(int(x))));}
        return value;
    }
    void measure(const char* buf,DWORD bytes){
        unsigned value=level(buf,bytes),prev=peak.load();
        while(prev<value&&!peak.compare_exchange_weak(prev,value)){}
        if(maximum.load()<value)maximum=value; // one writer
        if(value>floorPeak)++signal;
        ++frames;
    }
    static void amplify(char* buf,DWORD bytes,unsigned gain){
        if(gain!=2&&gain!=4)return;
        for(DWORD i=0;i+1<bytes;i+=2){
            short x;memcpy(&x,buf+i,2);
            x=short(clamp(int(x)*int(gain),-32768,32767));
            memcpy(buf+i,&x,2);
        }
    }
    bool digitalSilence()const{return frames.load()>=300&&maximum.load()<=floorPeak;}
    void openOutput(int to){
        auto f=pcm();
        ensure(!waveOutOpen(&out,to,&f,0,0,CALLBACK_NULL),L"无法打开音频播放设备");
        for(auto& b:output){
            auto& h=b.header;h.lpData=b.pcm;h.dwBufferLength=sizeof b.pcm;
            ensure(!waveOutPrepareHeader(out,&h,sizeof h),L"播放缓冲失败");
        }
    }
    void openInput(int from){
        ready.h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        auto f=pcm();
        ensure(ready.h&&!waveInOpen(&in,from,&f,(DWORD_PTR)ready.h,0,CALLBACK_EVENT),L"无法打开采集设备，请检查系统权限");
        for(auto& b:input){
            auto& h=b.header;h.lpData=b.pcm;h.dwBufferLength=sizeof b.pcm;
            ensure(!waveInPrepareHeader(in,&h,sizeof h)&&!waveInAddBuffer(in,&h,sizeof h),L"采集缓冲失败");
        }
        ensure(!waveInStart(in),L"采集启动失败");
    }
    bool play(const char* src,unsigned gain){
        // Count completions from the output driver separately from received frames.
        for(auto& x:output)if(x.header.dwUser&&(x.header.dwFlags&WHDR_DONE)){
            x.header.dwUser=0;++completed;
        }
        auto& b=output[tail].header;
        if(b.dwFlags&WHDR_INQUEUE){++dropped;return true;}
        memcpy(b.lpData,src,b.dwBufferLength);
        amplify(b.lpData,b.dwBufferLength,gain);
        b.dwUser=1;
        if(waveOutWrite(out,&b,sizeof b))return false;
        tail=(tail+1)%output.size();
        return true;
    }
    bool pump(bool mute,PcmFifo* queue=nullptr,unsigned gain=1){
        for(size_t i=0;i<input.size();i++){
            auto& a=input[head].header;if(!(a.dwFlags&WHDR_DONE))break;
            DWORD n=min(a.dwBytesRecorded,a.dwBufferLength)&~1u;
            if(n){
                if(mute)memset(a.lpData,0,n);
                memset(a.lpData+n,0,a.dwBufferLength-n);
                measure(a.lpData,n);
                if(queue)queue->push(a.lpData,n/2);
                else if(!play(a.lpData,gain))return false;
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
// An idle USB transport check. Only the modem's two pins are opened. No
// local mic or speakers, no recording, no AT commands and no ADB activity.
struct UsbTestResult {
    int mode=UsbAuto;
    unsigned rx=0,tx=0,peak=0,gaps=0;
    DWORD elapsed=0;
    HRESULT fault=S_OK;
    bool passed()const{
        // Samples, not bytes. Allow a short startup and the last queued block.
        return SUCCEEDED(fault)&&elapsed>=1000&&min(rx,tx)>=elapsed*6&&max(rx,tx)<=elapsed*11;
    }
};
inline UsbTestResult testUsbTransport(const AudioPorts& ports,int mode,HANDLE cancel,DWORD duration=2000){
    UsbTestResult r;r.mode=mode;
    auto fail=[&](HRESULT hr=E_FAIL){r.fault=FAILED(hr)?hr:E_FAIL;return r;};
    if(!ports.usb()||!cancel||mode<UsbExclusive||mode>UsbWinMM)return fail(E_INVALIDARG);
    VoiceApartment apartment;
    if(FAILED(apartment.hr))return fail(apartment.hr);
    AudioPorts current;current.find();
    if(!ports.same(current)||WaitForSingleObject(cancel,0)!=WAIT_TIMEOUT)return fail(E_ABORT);
    // An ambiguous legacy friendly name is insufficient for an automatic
    // transport check. Confirm both USB parents before touching either pin.
    if(!moduleEndpoint(current.usbIn,L"")||!moduleEndpoint(current.usbOut,L""))return fail(E_INVALIDARG);
    try{
        UsbDuplex u;
        AudioPipe compat;
        if(mode==UsbWinMM){
            compat.openInput(ports.source);
            compat.openOutput(ports.sink);
        }else if(!u.open(ports.source,ports.sink,mode==UsbShared))
            return fail(FAILED(u.rx.result)?u.rx.result:u.tx.result);
        HANDLE events[]={cancel,mode==UsbWinMM?compat.ready.h:u.rx.tick.h,u.tx.tick.h};
        auto start=GetTickCount64();
        while(r.elapsed<duration){
            DWORD w=WaitForMultipleObjects(mode==UsbWinMM?2:3,events,FALSE,duration-r.elapsed);
            r.elapsed=DWORD(GetTickCount64()-start);
            if(w==WAIT_OBJECT_0)return fail(E_ABORT);
            if(w==WAIT_TIMEOUT)break;
            if(w==WAIT_FAILED)return fail();
            if(mode==UsbWinMM){
                if(!compat.pump(false,&u.downlink))return fail();
                char silence[320]{};
                while(u.downlink.used>=160){
                    short block[160];u.downlink.pop(block,160);
                    if(!compat.play(silence,1))return fail();
                }
                r.rx=compat.frames*160;r.tx=compat.completed*160;
                r.peak=compat.maximum;r.gaps=compat.dropped;
            }else{
                if(w==WAIT_OBJECT_0+1){
                    if(!u.receive())return fail(u.rx.result);
                    while(u.downlink.used>=160){
                        char block[320];u.downlink.pop(block,160);
                        r.peak=max(r.peak,AudioPipe::level(block,sizeof block));
                    }
                }else if(!u.transmit(true))return fail(u.tx.result);
                r.rx=u.readSamples;r.tx=u.writtenSamples;r.gaps=u.discontinuities;
            }
        }
        return r;
    }catch(...){return fail();}
}
struct VoiceBridge{
    AudioPipe up,down;
    Handle cancel;
    atomic<bool> mute{false};
    atomic<unsigned> gain{1};
    atomic<int> path{UsbAuto};
    atomic<bool> sharedHost{false};
    atomic<unsigned> rxGaps{0},txUnderruns{0};
    thread io;
    void begin(const AudioPorts& ports,int mic,int speaker,HWND window,UINT failed,UINT_PTR generation,int policy=UsbAuto){
        ensure(ports.usb()&&find(ports.mic.begin(),ports.mic.end(),mic)!=ports.mic.end()&&
               find(ports.play.begin(),ports.play.end(),speaker)!=ports.play.end()&&
               mic!=ports.source&&speaker!=ports.sink,L"请选择独立的电脑麦克风和扬声器");
        ensure(policy>=UsbAuto&&policy<=UsbWinMM,L"请选择 USB 音频传输方式");
        cancel.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ensure(cancel.h!=nullptr,L"无法创建音频事件");
        io=thread([this,ports,mic,speaker,window,failed,generation,policy]{
            VoiceApartment apartment;
            try{
                AudioPorts current;current.find();
                if(!ports.same(current)){PostMessageW(window,failed,generation,7);return;}
                unique_ptr<UsbDuplex> usb,local;
                if(SUCCEEDED(apartment.hr)&&policy!=UsbWinMM){
                    for(int attempt:{UsbExclusive,UsbShared}){
                        if(policy!=UsbAuto&&policy!=attempt)continue;
                        if(WaitForSingleObject(cancel.h,0)==WAIT_OBJECT_0)return;
                        usb=make_unique<UsbDuplex>();
                        if(usb->open(ports.source,ports.sink,attempt==UsbShared))break;
                        usb.reset();
                    }
                }
                if(!usb&&policy!=UsbAuto&&policy!=UsbWinMM){PostMessageW(window,failed,generation,8);return;}
                if(WaitForSingleObject(cancel.h,0)==WAIT_OBJECT_0)return;
                if(usb&&usb->shared){
                    local=make_unique<UsbDuplex>();
                    if(!local->open(mic,speaker,true))local.reset();
                }
                if(!local){
                    down.openOutput(speaker);
                    if(!usb){down.openInput(ports.source);up.openOutput(ports.sink);}
                    up.openInput(mic);
                }
                sharedHost=bool(local);
                path=usb?(usb->shared?UsbShared:UsbExclusive):UsbWinMM;
                auto result=process(usb.get(),local.get(),window,failed,generation);
                if(result>=0)PostMessageW(window,failed,generation,result);
            }catch(const W&){
                PostMessageW(window,failed,generation,!down.out?4:!up.in?5:0);
            }catch(...){PostMessageW(window,failed,generation,0);}
        });
    }
    // The two hardware clocks are independent. Transfer 20 ms at a time,
    // dropping the oldest samples on overflow and rendering silence on underrun.
    static void transfer(PcmFifo& src,PcmFifo& dst,AudioPipe& meter,bool muted,unsigned volume){
        // A shared endpoint can produce half-packets. Silence a partial capture
        // too, so that unmuting cannot forward samples acquired while muted.
        if(muted){dst.clear();src.data.fill(0);}
        while(src.used>=PcmFifo::packet){
            char block[PcmFifo::packet*2];
            src.pop(block,PcmFifo::packet);
            meter.measure(block,sizeof block);
            AudioPipe::amplify(block,sizeof block,volume);
            dst.push(block,PcmFifo::packet);
        }
        meter.dropped=dst.drops/PcmFifo::packet;
    }
    int process(UsbDuplex* usb,UsbDuplex* local,HWND notify,UINT notice,UINT_PTR token){
        AudioProgress input{0,GetTickCount64()},output=input,render=input,modem=input;
        HANDLE events[]={cancel.h,local?local->rx.tick.h:up.ready.h,usb?usb->rx.tick.h:down.ready.h,
                         usb?usb->tx.tick.h:nullptr,local?local->tx.tick.h:nullptr};
        DWORD count=local?5:usb?4:3;
        bool reported=false;
        while(true){
            auto r=WaitForMultipleObjects(count,events,FALSE,4000);
            if(r==WAIT_OBJECT_0)return -1;
            if(r>=WAIT_OBJECT_0+count)return 0;
            if(local){
                if(r==WAIT_OBJECT_0+1){
                    if(!local->receive())return 1;
                    transfer(local->downlink,usb->uplink,up,mute,1);
                }
                if(r==WAIT_OBJECT_0+4){
                    if(!local->transmit(false))return 4;
                    down.completed=local->writtenSamples/160;
                }
            }else if(!up.pump(mute,usb?&usb->uplink:nullptr))return 1;
            if(usb){
                if(r==WAIT_OBJECT_0+3){
                    if(!usb->transmit(mute))return 6;
                    txUnderruns=usb->underruns;
                    up.completed=usb->writtenSamples/160;
                }
                if(r==WAIT_OBJECT_0+2){
                    if(!usb->receive())return 2;
                    rxGaps=usb->discontinuities;
                    if(local)transfer(usb->downlink,local->uplink,down,false,gain);
                    else while(usb->downlink.used>=PcmFifo::packet){
                        char buffer[PcmFifo::packet*2];
                        usb->downlink.pop(buffer,PcmFifo::packet);
                        down.measure(buffer,sizeof buffer);
                        if(!down.play(buffer,gain))return 4;
                    }
                }
            }else if(!down.pump(false,nullptr,gain))return 2;
            auto now=GetTickCount64();
            if(!input.advancing(up.frames.load(),now))return 1;
            if(!output.advancing(down.frames.load(),now))return 2;
            if(!render.advancing(down.completed.load(),now))return 4;
            if(!modem.advancing(up.completed.load(),now))return 6;
            if(!reported&&down.digitalSilence()){
                reported=true;
                // A quiet call can be real. Let the UI decide whether to retry once.
                PostMessageW(notify,notice,token,3);
            }
        }
    }
    ~VoiceBridge(){if(io.joinable()){SetEvent(cancel.h);io.join();}}
};
