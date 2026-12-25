// Drive WinMM's callback state machine with local buffers only. No real endpoints.
#include "../native/voice.hpp"
#include <cstdio>
namespace sim{
    int captures=0,playbacks=0,headers=0,writes=0;
    bool deny=false;
    HWAVEIN mic=(HWAVEIN)42;
    HWAVEOUT speaker=(HWAVEOUT)43;
    MMRESULT openIn(HWAVEIN* h,int,WAVEFORMATEX* f,DWORD_PTR,DWORD_PTR,DWORD){
        ensure(!captures&&f->nSamplesPerSec==8000,L"input");
        if(deny)return MMSYSERR_ERROR;
        ++captures;*h=mic;return 0;
    }
    MMRESULT openOut(HWAVEOUT* h,int,WAVEFORMATEX* f,DWORD_PTR,DWORD_PTR,DWORD){
        ensure(!playbacks&&f->nChannels==1,L"output");++playbacks;*h=speaker;return 0;
    }
    MMRESULT prepare(HANDLE,WAVEHDR* p,UINT){
        ++headers;p->dwFlags=WHDR_PREPARED;return 0;
    }
    MMRESULT unprepare(HANDLE,WAVEHDR* p,UINT){--headers;p->dwFlags=0;return 0;}
    MMRESULT submit(HANDLE,WAVEHDR* p,UINT){
        ensure((p->dwFlags&WHDR_PREPARED)&&p->dwBufferLength>0,L"header");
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