// Drive WinMM's callback state machine with local buffers only. No real endpoints.
#include "../native/model.hpp"
#include "../native/usb_audio.hpp"
#include <cstdio>
namespace sim{
    int captures=0,playbacks=0,headers=0,writes=0;
    bool deny=false,denyPlay=false,denyPrepare=false,denyWrite=false,looped=false;
    HWAVEIN mic=(HWAVEIN)42;
    HWAVEOUT speaker=(HWAVEOUT)43;
    MMRESULT openIn(HWAVEIN* h,int,WAVEFORMATEX* f,DWORD_PTR,DWORD_PTR,DWORD){
        ensure(!captures&&f->nSamplesPerSec==8000,L"input");
        if(deny)return MMSYSERR_ERROR;
        ++captures;*h=mic;return 0;
    }
    MMRESULT openOut(HWAVEOUT* h,int,WAVEFORMATEX* f,DWORD_PTR,DWORD_PTR,DWORD){
        ensure(!playbacks&&f->nChannels==1,L"output");
        if(denyPlay)return MMSYSERR_ERROR;
        ++playbacks;*h=speaker;return 0;
    }
    MMRESULT prepare(HANDLE,WAVEHDR* p,UINT){
        if(denyPrepare)return MMSYSERR_ERROR;
        ++headers;p->dwFlags=WHDR_PREPARED;return 0;
    }
    MMRESULT unprepare(HANDLE,WAVEHDR* p,UINT){--headers;p->dwFlags=0;return 0;}
    MMRESULT submit(HANDLE,WAVEHDR* p,UINT){
        ensure((p->dwFlags&WHDR_PREPARED)&&p->dwBufferLength>0,L"header");
        if(denyWrite)return MMSYSERR_ERROR;
        looped=(p->dwFlags&WHDR_BEGINLOOP)&&(p->dwFlags&WHDR_ENDLOOP)&&p->dwLoops==MAXDWORD;
        p->dwFlags=WHDR_INQUEUE|WHDR_PREPARED;++writes;return 0;
    }
    MMRESULT ok(HANDLE){return 0;}
    MMRESULT closeIn(HWAVEIN){--captures;return 0;}
    MMRESULT closeOut(HWAVEOUT){--playbacks;return 0;}
}
#define waveInOpen sim::openIn
#define waveOutOpen sim::openOut
#define waveInStart sim::ok
#define waveInReset sim::ok
#define waveOutReset sim::ok
#define waveInClose sim::closeIn
#define waveOutClose sim::closeOut
#define waveInPrepareHeader sim::prepare
#define waveOutPrepareHeader sim::prepare
#define waveInUnprepareHeader sim::unprepare
#define waveOutUnprepareHeader sim::unprepare
#define waveInAddBuffer sim::submit
#define waveOutWrite sim::submit
#include "../native/audio_test.hpp"
int main(){
    try{
        UsbTestResult probe{UsbShared,16000,16000,1,0,2000};
        ensure(probe.passed(),L"silent USB frames still prove transport");
        probe.rx=0;ensure(!probe.passed(),L"playback alone is insufficient");
        probe.rx=16000;probe.fault=E_ABORT;ensure(!probe.passed(),L"cancelled USB probe");
        for(int t=0;t<100;++t){
            CallRing ring;
            int before=sim::writes;
            ensure(!ring.start(-1)&&ring.start(0)&&ring.start(0),L"ringing is idempotent");
            ensure(sim::playbacks==1&&sim::headers==1&&sim::looped&&sim::writes==before+1&&
                !sim::captures&&ring.header.dwBufferLength==48000,L"one repeating buffer, no microphone");
            auto peak=[&](int start,int count){
                return AudioPipe::level((char*)(ring.samples.data()+start),count*2);
            };
            ensure(peak(0,2720)>4000&&!peak(2720,1520)&&peak(4240,2720)>4000&&!peak(6960,17040),
                L"two pulses with quiet gaps");
            ring.stop();ring.stop();
            ensure(!ring.active()&&!sim::headers&&!sim::playbacks&&!ring.samples.capacity(),L"stop releases all ring resources");
        }
        for(auto flag:{&sim::denyPlay,&sim::denyPrepare,&sim::denyWrite}){
            CallRing ring;*flag=true;
            ensure(!ring.start(0)&&!ring.active()&&!sim::headers&&!sim::playbacks,L"unavailable audio output cleanly stops");
            *flag=false;
            ensure(ring.start(0),L"subsequent ring retries");
        }
        ensure(!sim::headers&&!sim::playbacks,L"ring destructor");
        puts("100 ringtone lifecycles and open / prepare / write failure recovery passed.");
        // Simulate the call path independently of the device-test page.
        for(int t=0;t<100;++t){
            AudioPipe pipe;pipe.openOutput(0);pipe.openInput(0);
            auto deliver=[&](bool mute,PcmFifo* queue){
                auto& h=pipe.input[pipe.head].header;
                const short sample=-2048;
                memcpy(h.lpData,&sample,2);h.dwBytesRecorded=320;
                h.dwFlags=WHDR_PREPARED|WHDR_DONE;
                ensure(pipe.pump(mute,queue,2),L"transfer");
            };
            deliver(false,nullptr);
            auto& out=pipe.output[0].header;
            ensure(pipe.frames==1&&pipe.signal==1&&pipe.completed==0&&
                AudioPipe::level(out.lpData,320)==4096,L"gain only at render");
            out.dwFlags=WHDR_PREPARED|WHDR_DONE;
            deliver(true,nullptr);
            ensure(pipe.frames==2&&pipe.signal==1&&pipe.completed==1&&
                !AudioPipe::level(pipe.output[1].header.lpData,320),L"mute and completion accounting");
            PcmFifo q;
            deliver(false,&q);deliver(true,&q);
            short samples[320]{};
            ensure(q.pop(samples,320)==320&&samples[0]==-2048&&!samples[160],L"USB microphone queue");
        }
        ensure(!sim::captures&&!sim::playbacks&&!sim::headers,L"call stream cleanup");
        puts("100 synthetic call connections, mute, gain, playback and cleanup passed.");
        SoundTest a;
        for(int t=0;t<100;++t){
            a.capture(nullptr,0,true);
            for(int k=0;k<125;k++){
                auto& b=a.blocks[k%8];b.hdr.dwFlags=WHDR_PREPARED|WHDR_DONE;b.hdr.dwBytesRecorded=640;
                b.data.fill(short(1000+k));b.data[5]=-30000;
                a.inputReady(sim::mic,&b.hdr);
            }
            ensure(!a.active()&&a.clip.size()==40000&&a.clipPeak==30000&&a.envelope.back()==30000,L"5s capture");
            a.play(nullptr,0,false);
            ensure(a.playback.dwBufferLength==80000&&((short*)a.playback.lpData)[0]==1000,L"play data");
            a.playback.dwFlags|=WHDR_DONE;a.outputDone(sim::speaker,&a.playback);
            ensure(!a.active()&&a.clip.size()==40000,L"replay finish");
            a.play(nullptr,0,true);
            ensure(a.tone.size()==8000&&a.tone[0]==0&&a.tone.back()==0,L"tone");
            a.end();
            a.capture(nullptr,0,false);
            a.started=GetTickCount64()-15500;a.tick();
            ensure(!a.active()&&a.clip.size()==40000,L"meter cleanup");
            a.reset();
            ensure(a.clip.empty()&&!sim::captures&&!sim::playbacks&&!sim::headers,L"resource cleanup");
        }
        sim::deny=true;bool failed=false;
        try{a.capture(nullptr,0,true);}catch(...){failed=true;a.end();}
        ensure(failed&&!a.active(),L"input denied");
        puts("100 synthetic 5s records, playback, tone, timeout and cleanup passed. No real input or output.");
    }catch(...){return 1;}
}
