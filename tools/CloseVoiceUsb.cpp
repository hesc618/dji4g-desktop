// Optional local maintenance. Never invoked by the app or by automated tests.
#include "../native/voice.hpp"
#include <cstdio>
int main(int argc,char** argv){
    try{
        if(argc!=2 || string(argv[1])!="--close-adb-and-reboot"){
            puts("Exit DJI4G, use a backup network, then run with --close-adb-and-reboot to disable the module's ADB interface.");return 2;
        }
        At at;
        auto net=linkInfo();
        ensure(net.index&&!net.primary()&&net.v4&&calls(at.ask("AT+CLCC")).status<0,L"Need backup IPv4 network and no active calls");
        ensure(at.firmware=="QDC507GLEFM21"&&at.qcfg("usbnet")=="3"&&
            at.qcfg("usbcfg")=="0x2CA3,0x4006,1,1,1,1,1,1,1",L"Unsupported firmware or USB layout");
        const string target="0x2CA3,0x4006,1,1,1,1,1,0,1";
        at.ask("AT+QCFG=\"usbcfg\","+target);
        ensure(at.qcfg("usbcfg")==target,L"Verify USB configuration before restarting");
        puts("USB configuration verified. Restarting module.");
        at.ask("AT+CFUN=1,1",8000);return 0;
    }catch(const W& e){wprintf(L"%ls\n",e.c_str());}
    catch(...){puts("Module unavailable or rejected command. Check the USB state.");}
    return 1;
}
