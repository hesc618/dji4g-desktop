#include "window.hpp"
#include "benchmark.hpp"
#include "../tests/SmsSimulation.hpp"
struct TestRadio{
    opt::Config current;
    int writes=0,fail=0;
    void commit(){if(++writes==fail)throw opt::Cancel{};}
    void mode(int n){if(current.mode!=n){current.mode=n;commit();}}
    void mask(string x){if(current.mask!=x){current.mask=x;commit();}}
    void lock(Lock v){if(!current.lock.matches(v)){v.status=0;current.lock=v;commit();}}
    opt::Config read(){return current;}
};
void checkClient(){
    AddressBook b;
    b.save(-1,L"示例",L"+123 456");
    ensure(b.name(L"+123456")==L"示例",L"lookup");
    bool blocked=false;try{b.save(-1,L"重复",L"+123456");}catch(const W&){blocked=true;}
    ensure(blocked,L"duplicate number");
    for(int i=0;i<110;i++)b.remember(L"已接",L"12345");
    ensure(b.recent.size()==100,L"recent cap");
    AddressBook copy;copy.decode(b.encode());ensure(copy.encode()==b.encode(),L"contacts codec");
    wchar_t tmp[MAX_PATH]{},path[MAX_PATH]{};
    ensure(GetTempPathW(MAX_PATH,tmp)&&GetTempFileNameW(tmp,L"d4g",0,path),L"temporary test file");
    b.write(path);copy={};copy.read(path);DeleteFileW(path);
    ensure(copy.encode()==b.encode(),L"DPAPI round trip");
    short samples[]={0,-32768,32767};
    ensure(AudioPipe::level((char*)samples,sizeof samples)==32768,L"meter peak");
    short quiet[]={1,-1,0};
    AudioPipe meter;
    for(int i=0;i<299;++i)meter.measure((char*)quiet,sizeof quiet);
    ensure(!meter.digitalSilence()&&meter.signal==0,L"do not retry during startup");
    meter.measure((char*)quiet,sizeof quiet);
    ensure(meter.digitalSilence(),L"ignore minus 90 dB dither");
    meter.measure((char*)samples,sizeof samples);
    ensure(!meter.digitalSilence()&&meter.maximum==32768&&meter.signal==1,L"detect non-silent caller");
    short clip[]={100,-100,-9000,9000};
    AudioPipe::amplify((char*)clip,sizeof clip,4);
    ensure(clip[0]==400&&clip[1]==-400&&clip[2]==-32768&&clip[3]==32767,L"software gain saturates");
    PcmFifo queue;
    short back[6]={1,2,3,4,5,6};
    queue.push(clip,4);
    ensure(queue.pop(back,6)==4&&back[0]==400&&back[3]==32767&&!back[4]&&!back[5],L"pad missing mic input for USB clock");
    for(int i=0;i<500;++i)queue.push(clip,4);
    ensure(queue.used==960&&queue.drops==1040&&queue.pop(back,4)==4&&back[1]==-400,L"bounded audio FIFO");
    queue.clear();ensure(!queue.used&&!queue.pop(back,4)&&!back[0],L"mute flushes pending speech");
    AudioProgress up{0,1000},down{0,1000};
    ensure(up.advancing(0,4999)&&down.advancing(49,4999),L"voice startup grace");
    ensure(!up.advancing(0,5000)&&down.advancing(50,5000),L"one-way stall");
    ensure(up.advancing(1,5020)&&!down.advancing(50,9000),L"silent frames are still progress");
    using namespace opt;
    vector<Aim> q;appendAim(q,{3});appendAim(q,{0,1300});appendAim(q,{0,1300,23});
    ensure(!appendAim(q,{3})&&unpackAims(packAims(q)).at(2).p==23,L"priority persistence");
    int loss=0;
    ensure(!lostService(loss,false)&&!lostService(loss,true)&&!lostService(loss,false)&&!lostService(loss,false)&&lostService(loss,false),L"loss debounce");
    Config orig{0,"14",{0,0,0,0}};TestRadio radio{orig};
    for(auto& a:q){prefer(radio,a,orig.mask);ensure(radio.current.mode==3,L"LTE required");}
    ensure(radio.current.mask=="14"&&radio.current.lock.matches({2,1300,23})&&restore(radio,orig),L"fallback + rollback");
}
void checkOptimizer(){
    using namespace opt;
    Config original{0,"42000001E20B0E18DF",{0,0,0,0}};
    for(auto aim:vector<Aim>{{3},{71},{0,1350},{0,1300,43}}){
        for(int stage=0;stage<=2;stage++){
            TestRadio r{original,0,stage};
            try{tune(r,aim);}catch(const Cancel&){}
            ensure(restore(r,original),L"rollback after change");
        }
    }
    TestRadio untouched{original};tune(untouched,{});
    ensure(!untouched.writes,L"current must not write");
    Config locked{3,"14",{2,1300,43,0}};
    auto snap=serialize(locked,19);
    ensure(decodeConfig(snap,19).matches(locked),L"saved config");
    bool bad=false;try{decodeConfig(snap,20);}catch(const W&){bad=true;}
    ensure(bad,L"wrong module");
    TestRadio r{locked};tune(r,{5});ensure(restore(r,locked),L"restore original cell");
    r.current.lock.status=1;ensure(!restore(r,locked),L"pending restart");
    vector<Cell> cells{{1300,43},{1300,120},{1300,43},{1350,43}};
    ensure(plan(1,cells,"").size()==2&&plan(2,cells,"").size()==3&&plan(3,cells,"14").size()==2,L"dedupe");
    auto v=parseSignal({"+QENG: \"servingcell\",\"NOCONN\",\"LTE\",\"FDD\",460,01,0,43,1300,3,0,0,0,-105,-12,-78,8"});
    ensure(v.valid()&&Aim{3}.accepts(v)&&!Aim{0,1350,43}.accepts(v),L"serving filter");
    deque<Signal> samples(10,v);samples[1].rsrp=-130;
    ensure(position(samples).power==-105,L"outlier");
    samples[1].f=1350;bad=false;try{position(samples);}catch(const W&){bad=true;}
    ensure(bad,L"mixed cells");
    vector<Result> rows={{{},v,{{6,3,25},{5,2,24},{10,9,35}}},{{},v,{{9,4,25}}},{{},v,{{99,99,10}},L"failed"}};
    rankRows(rows);
    ensure(rows[0].summary().down==9&&rows[1].summary().down==6&&!rows[2].ok(),L"ranking");
    bad=false;try{parseTransfer("10.0.0.1 200 100 0 1 2 3 4",L"10.0.0.2",100,false);}catch(const BadRun&){bad=true;}
    ensure(bad,L"other network");
}
#include <cstdio>
void logLine(W s){
    s+=L"\n";
    char utf[16384];
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),utf,sizeof utf,nullptr,nullptr);
    fwrite(utf,1,n,stdout);fflush(stdout);
}
int main(){
    try{
        checkOptimizer();checkSmsStore();checkClient();

        ensure(submit(L"+12345",L"你好")=="00010005912143F50008044F60597D",L"PDU");
        auto box=inbox({"+CMGL: 1,1,,10","000005912143F5000862215281020300044F60597D",
            "+CMGL: 2,0,,10","000005912143F500006221528102030005E8329BFD06",
            "+CMGL: 3,0,,26","004005912143F50000622152810203000B050003010201D065361B",
            "+CMGL: 4,1,,5","0005"});
        ensure(box.size()==4&&box[0].body==L"你好"&&box[1].body==L"hello"&&box[2].body==L"hell"&&box[2].fragment()&&box[3].invalid,L"SMS");
        ensure(!validAPN("x\rAT")&&!validAPN("ims")&&apnCmd({"1","IPV4V6","abc"},"abc.net")=="AT+CGDCONT=1,\"IPV4V6\",\"abc.net\"",L"APN");
        Message p1=decode("004005912143F50008622152810203000A0500030102014F60597D");
        Message p2=decode("004005912143F50008622152810203000A0500030102024E16754C");
        auto joined=assemble({p2,p1});
        ensure(joined.size()==1&&joined[0].body==L"你好世界"&&assemble({p1,p1,p2}).size()==1,L"multipart");
        checkSmsNotices();
        ensure(calls({"+CLCC: 1,1,0,1,0","+CLCC: 2,1,0,1,0"}).status==-1,L"ignore data sessions");
        ensure(calls({"+CLCC: 1,1,0,1,0","+CLCC: 3,1,4,0,0,\"12345\""}).ringing(),L"ring");
        ensure(dialCommand(L"+12345")=="ATD+12345;",L"dial format");
        Stream stream;
        for(string chunk:{"\r\n+CM","TI: \"ME\",17\r\nOK\r","\n+CMTI: \"ME\",19\r\n+CMTI: \"ME\",-1\r\n"})
            stream.feed(chunk.data(),chunk.size());
        ensure(stream.events==Lines{"ME,17","ME,19"},L"split +CMTI");
        SmsWatch w;
        ensure(!w.count("\"ME\",15,23")&&w.unique("ME,17",1000)&&!w.unique("ME,17",1010)&&!w.count("\"ME\",16,23")&&w.count("\"ME\",17,23"),L"SMS dedupe");
        w.erased({{"ME","17","FF"}});
        ensure(w.unique("ME,17",1020)&&!w.count("\"ME\",17,23"),L"immediate slot reuse");
        ensure(w.unique("SM,1",1030)&&w.count("\"ME\",19,23")==2,L"other SIM event does not mask a batch");
        Message hit;hit.parts={{"ME","18","AA"}};
        Message other;other.parts={{"ME","19","BB"}};
        Message old;old.parts={{"ME","02","CC"}};
        auto fresh=w.recent({hit,hit,other,old},2,1050);
        ensure(fresh.size()==2&&fresh.back().parts==other.parts&&!w.unique("ME,19",1060),L"fallback dedupe and limit");
        ensure(w.count("\"ME\",20,23")==1,L"fallback does not consume next event");
        auto mask=normalize("0x42000001e20b0e18df");
        ensure(hasBand(mask,71)&&hasBand(mask,66)&&hasBand(mask,3)&&!hasBand(mask,6)&&flipBand(flipBand(mask,71),71)==mask,L"band width");
        ensure(bandCommand("4")=="AT+QCFG=\"band\",0,4,0,1"&&flipBand("0",3)=="4",L"band syntax");
        ensure(lockCommand({2,1300,43})=="AT+QNWLOCK=\"common/lte\",2,1300,43"&&lockCommand({0})=="AT+QNWLOCK=\"common/lte\",0",L"lock syntax");
        ensure(parseLock("0,1300,43,1").matches({0})&&parseLock("2,1300,43,0").matches({2,1300,43}),L"lock parser");
        bool invalid=false;try{lockCommand({2,1300,504});}catch(const W&){invalid=true;}
        ensure(invalid,L"PCI range");
        ensure(calls({"+CLCC: 1,0,0,0,0"}).status==0&&calls({"+CLCC: 1,1,3,0,0"}).status==3,L"call states");
        invalid=false;try{dialCommand(L"123;AT");}catch(const W&){invalid=true;}
        ensure(invalid,L"dial validation");
        string ring="RING\r\n";stream.feed(ring.data(),ring.size());
        ensure(stream.callEvent,L"ring URC");
        logLine(L"Offline tests passed");return 0;
    }catch(const Rejected& e){logLine(e.text);}
    catch(const W& text){logLine(text);}
    catch(const exception& e){logLine(wide(e.what()));}
    return 1;
}
