#pragma once
#include "device.hpp"
#include <mmsystem.h>
#include <mmddk.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

// PCM throughout the phone path is signed mono 8 kHz. The USB clock is
// independent of the PC mic, so a missing mic packet must not stop USB OUT.
inline WAVEFORMATEX pcm(){return {WAVE_FORMAT_PCM,1,8000,16000,2,16,0};}
struct PcmFifo {
    static constexpr size_t packet=160;
    array<short,packet*6> data{};
    size_t head=0,used=0;
    unsigned drops=0;
    void push(const void* input,size_t n){
        auto p=(const unsigned char*)input;
        for(size_t i=0;i<n;++i){
            if(used==data.size()){head=(head+1)%data.size();--used;++drops;}
            auto& x=data[(head+used++)%data.size()];
            if(p)memcpy(&x,p+2*i,2);else x=0;
        }
    }
    size_t pop(void* out,size_t n){
        const size_t count=min(used,n);
        auto p=(unsigned char*)out;
        for(size_t i=0;i<count;++i){
            memcpy(p+2*i,&data[head],2);head=(head+1)%data.size();
        }
        used-=count;
        if(n>count)memset(p+count*2,0,(n-count)*2);
        return count;
    }
    void clear(){used=0;head=0;}
};
template<class T> struct AudioCom {
    T* p=nullptr;
    AudioCom()=default;
    AudioCom(const AudioCom&)=delete;
    ~AudioCom(){reset();}
    void reset(){if(p){p->Release();p=nullptr;}}
    T* operator->()const{return p;}
};
struct VoiceApartment {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~VoiceApartment(){if(SUCCEEDED(hr))CoUninitialize();}
};
inline W audioEndpoint(bool input,int index){
    auto query=[&](UINT msg,void* p,DWORD_PTR bytes){
        return input?waveInMessage((HWAVEIN)(UINT_PTR)index,msg,(DWORD_PTR)p,bytes)
                    :waveOutMessage((HWAVEOUT)(UINT_PTR)index,msg,(DWORD_PTR)p,bytes);
    };
    DWORD bytes=0;
    if(index<0||query(DRV_QUERYFUNCTIONINSTANCEIDSIZE,&bytes,0)||bytes<2||bytes>65536)return {};
    vector<wchar_t> id(bytes/sizeof(wchar_t)+1);
    if(query(DRV_QUERYFUNCTIONINSTANCEID,id.data(),bytes))return {};
    return id.data();
}
struct UsbStream {
    Handle tick;
    AudioCom<IAudioClient> audio;
    UINT32 samples=0;
    HRESULT result=S_OK;
    bool started=false;
    bool check(HRESULT hr){result=hr;return SUCCEEDED(hr);}
    bool open(IMMDeviceEnumerator* devices,bool capture,int index){
        // Map the *selected* wave device to its endpoint. The default
        // communications endpoint can be the modem itself on Windows.
        auto id=audioEndpoint(capture,index);
        if(id.empty())return check(E_INVALIDARG);
        AudioCom<IMMDevice> device;
        if(!check(devices->GetDevice(id.data(),&device.p)))return false;
        auto format=pcm();
        REFERENCE_TIME period=200000; // 20 ms, aligned to the driver's hardware buffer
        for(int i=0;i<2;++i){
            if(!check(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&audio.p)))return false;
            HRESULT hr=audio->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                         period,period,&format,nullptr);
            if(!i&&hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED){
                UINT32 count=0;
                if(!check(audio->GetBufferSize(&count))||!count||count>960)return false;
                period=1250LL*count;audio.reset();continue;
            }
            if(!check(hr)||!check(audio->GetBufferSize(&samples))||!samples||samples>960)return false;
            tick.h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            return tick.h&&check(audio->SetEventHandle(tick.h));
        }
        return false;
    }
    bool start(){return started=check(audio->Start());}
    void stop(){if(started){audio->Stop();started=false;}}
    ~UsbStream(){stop();}
};
struct UsbDuplex {
    UsbStream rx,tx;
    AudioCom<IAudioCaptureClient> fromRadio;
    AudioCom<IAudioRenderClient> toRadio;
    PcmFifo uplink,downlink;
    unsigned readSamples=0,writtenSamples=0,underruns=0,discontinuities=0;
    bool open(int source,int sink){
        AudioCom<IMMDeviceEnumerator> devices;
        if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices.p))))return false;
        // On these gadgets touching playback before capture can leave RX at
        // digital zero. Start capture before even opening the USB playback pin.
        if(!rx.open(devices.p,true,source)||!rx.check(rx.audio->GetService(IID_PPV_ARGS(&fromRadio.p)))||!rx.start())return false;
        if(!tx.open(devices.p,false,sink)||!tx.check(tx.audio->GetService(IID_PPV_ARGS(&toRadio.p))))return false;
        return transmit(true)&&tx.start();
    }
    bool transmit(bool muted){
        BYTE* dst=nullptr;
        if(!tx.check(toRadio->GetBuffer(tx.samples,&dst)))return false;
        if(muted)uplink.clear();
        auto n=uplink.pop(dst,tx.samples);
        if(!muted&&n<tx.samples)++underruns;
        if(!tx.check(toRadio->ReleaseBuffer(tx.samples,n?0:AUDCLNT_BUFFERFLAGS_SILENT)))return false;
        writtenSamples+=tx.samples;
        return true;
    }
    bool receive(){
        BYTE* src=nullptr;
        UINT32 n=0;DWORD flags=0;
        auto hr=fromRadio->GetBuffer(&src,&n,&flags,nullptr,nullptr);
        if(hr==AUDCLNT_S_BUFFER_EMPTY)return true;
        if(!rx.check(hr))return false;
        if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)++discontinuities;
        downlink.push((flags&AUDCLNT_BUFFERFLAGS_SILENT)?nullptr:src,n);
        readSamples+=n;
        return rx.check(fromRadio->ReleaseBuffer(n));
    }
    ~UsbDuplex(){tx.stop();rx.stop();}
};
