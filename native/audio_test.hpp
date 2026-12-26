#pragma once
#include "voice.hpp"
#include <cmath>

// A short-lived worker, created only by the explicit USB-test button. Window
// messages carry the run number, never pointers into a worker that may be gone.
struct UsbTrial {
    Handle cancel;
    thread worker;
    array<UsbTestResult,3> results{};
    atomic<unsigned> done{0};
    void start(AudioPorts ports,HWND owner,UINT msg,UINT_PTR generation){
        cancel.h=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ensure(cancel.h!=nullptr,L"无法创建 USB 测试事件");
        worker=thread([this,ports=std::move(ports),owner,msg,generation]{
            for(unsigned i=0;i<results.size();++i){
                if(WaitForSingleObject(cancel.h,0)!=WAIT_TIMEOUT)return;
                try{results[i]=testUsbTransport(ports,int(i+1),cancel.h);}
                catch(...){results[i].mode=int(i+1);results[i].fault=E_FAIL;}
                done=i+1;
                if(!PostMessageW(owner,msg,generation,0))return;
            }
        });
    }
    ~UsbTrial(){if(worker.joinable()){SetEvent(cancel.h);worker.join();}}
};

// The test uses the same 8 kHz mono path as a call. All WinMM callbacks are
// window messages; the UI thread owns the buffers for the whole session.
struct SoundTest{
    enum Phase {Idle, Meter, Recording, Tone, Replay};
    static constexpr int rate=8000,seconds=5,chunk=320,frames=rate*seconds;
    struct InputBlock{WAVEHDR hdr{};array<short,chunk> data{};};
    array<InputBlock,8> blocks{};
    HWAVEIN in=nullptr;
    HWAVEOUT out=nullptr;
    WAVEHDR playback{};
    vector<short> clip,tone;
    array<int,frames/chunk> envelope{};
    Phase phase=Idle;
    int peak=0,level=0,queued=0,received=0,clipPeak=0;
    ULONGLONG started=0;
    W status=L"选择设备后开始测试";
    bool input()const{return phase==Meter||phase==Recording;}
    bool active()const{return phase!=Idle;}
    static int measure(const short* p,int n){
        int high=0;for(int i=0;i<n;i++)high=max(high,abs(int(p[i])));
        return high;
    }
    static int percent(int n){return min(100,(n*100+16384)/32768);}
    static W db(int n){return n?to_wstring(int(round(20*log10(n/32768.0))))+L" dBFS":L"静音";}
    static W feedback(int n){
        if(n<33)return L"几乎无信号，检查静音、权限和输入设备";
        if(n<1036)return L"输入偏低，试着靠近麦克风";
        if(n>=32440)return L"接近削波，建议降低输入音量";
        return L"检测到声音，可回放检查清晰度";
    }
    void discard(){
        if(!clip.empty())SecureZeroMemory(clip.data(),clip.size()*sizeof(short));
        clip.clear();clipPeak=0;envelope.fill(0);
    }
    void end(){
        phase=Idle;
        if(in){
            waveInReset(in);
            for(auto& b:blocks){
                if(b.hdr.dwFlags&WHDR_PREPARED)waveInUnprepareHeader(in,&b.hdr,sizeof(WAVEHDR));
                SecureZeroMemory(b.data.data(),sizeof b.data);
                b.hdr={};
            }
            waveInClose(in);in=nullptr;
        }
        if(out){
            waveOutReset(out);
            if(playback.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(out,&playback,sizeof playback);
            waveOutClose(out);out=nullptr;playback={};
        }
        level=0;
    }
    void reset(){
        end();discard();peak=0;status=L"设备测试已停止";
    }
    ~SoundTest(){end();discard();}
    void queue(InputBlock& b){
        b.hdr.dwBytesRecorded=0;
        ensure(waveInAddBuffer(in,&b.hdr,sizeof b.hdr)==MMSYSERR_NOERROR,L"无法提交录音缓冲区");
        queued+=chunk;
    }
    void capture(HWND window,int id,bool save){
        ensure(!active(),L"请先停止当前测试");
        auto f=pcm();
        ensure(waveInOpen(&in,id,&f,(DWORD_PTR)window,0,CALLBACK_WINDOW)==0,L"无法打开麦克风，请检查系统权限或设备占用");
        queued=received=peak=0;
        phase=save?Recording:Meter;
        for(auto& b:blocks){
            b.hdr={};b.hdr.lpData=(LPSTR)b.data.data();b.hdr.dwBufferLength=sizeof b.data;
            ensure(!waveInPrepareHeader(in,&b.hdr,sizeof b.hdr),L"无法准备麦克风缓冲区");
            queue(b);
        }
        ensure(waveInStart(in)==0,L"无法启动麦克风");
        if(save){discard();clip.reserve(frames);}
        started=GetTickCount64();
        status=save?L"正在录音，请说一句话":L"正在检测电平，15 秒后自动停止";
    }
    void append(const short* data,int n){
        level=measure(data,n);peak=max(peak,level);
        if(phase!=Recording)return;
        n=min(n,frames-int(clip.size()));
        for(int i=0;i<n;i++){
            auto& bar=envelope[(clip.size()+i)/chunk];bar=max(bar,abs(int(data[i])));
        }
        clip.insert(clip.end(),data,data+n);clipPeak=max(clipPeak,level);
    }
    void inputReady(HWAVEIN h,WAVEHDR* hdr){
        if(!input()||in!=h)return;
        for(auto& b:blocks)if(&b.hdr==hdr){
            if(!(hdr->dwFlags&WHDR_DONE))return;
            int n=min(chunk,int(hdr->dwBytesRecorded/sizeof(short)));
            ensure(n>0,L"录音设备已中断");
            append(b.data.data(),n);received+=n;
            if(phase==Recording&&clip.size()>=frames){
                end();status=feedback(clipPeak);return;
            }
            if(phase==Meter||queued<frames||n<chunk)queue(b);
            return;
        }
    }
    static vector<short> testTone(){
        vector<short> s(rate);
        for(int i=0;i<rate;i++){
            double fade=min(1.0,min(i,rate-1-i)/400.0);
            s[i]=short(3500*fade*sin(2*3.141592653589793*600*i/rate));
        }
        return s;
    }
    void play(HWND window,int id,bool test){
        ensure(!active()&&(test||!clip.empty()),L"请先录制一段声音");
        if(test&&tone.empty())tone=testTone();
        auto& v=test?tone:clip;
        auto f=pcm();
        ensure(!waveOutOpen(&out,id,&f,(DWORD_PTR)window,0,CALLBACK_WINDOW),L"无法打开播放设备，请检查设备占用");
        phase=test?Tone:Replay;
        playback={};playback.lpData=(LPSTR)v.data();playback.dwBufferLength=DWORD(v.size()*sizeof(short));
        ensure(!waveOutPrepareHeader(out,&playback,sizeof playback)&&!waveOutWrite(out,&playback,sizeof playback),L"无法播放测试音频");
        started=GetTickCount64();status=test?L"正在播放 1 秒测试音":L"正在回放录音";
    }
    void outputDone(HWAVEOUT h,WAVEHDR* p){
        if(!out||out!=h||p!=&playback||!(playback.dwFlags&WHDR_DONE))return;
        bool test=phase==Tone;end();
        status=test?L"测试音播放完成，请确认是否听到声音":L"录音回放结束";
    }
    void tick(){
        if(!active())return;
        auto elapsed=GetTickCount64()-started;
        if(phase==Meter&&elapsed>15000){end();status=feedback(peak);}
        else if((phase==Recording&&elapsed>6800)||(!input()&&elapsed>7500)){
            end();status=L"设备超时，请重新检测设备";
        }
    }
};
