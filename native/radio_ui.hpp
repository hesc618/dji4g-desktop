#pragma once
#include "window.hpp"

void App::updateAir(const State& next,bool reset){
    if(next.original!=bandPool){
        for(auto i=ctl.lower_bound(FirstBand);i!=ctl.end();){
            DestroyWindow(i->second);i=ctl.erase(i);
        }
        bandPool=next.original;
        int i=0;
        for(int b:bands(bandPool)){
            button(FirstBand+b,(L"B"+to_wstring(b)).c_str(),239+(i%11)*64,164+i/11*46,55,36);
            if(tab==Air)ShowWindow(ctl[FirstBand+b],SW_SHOWNA);
            ++i;
        }
    }
    if(next.mask!=s.mask||reset){
        selectedBands=next.mask;
        for(auto i=ctl.lower_bound(FirstBand);i!=ctl.end();++i)InvalidateRect(i->second,nullptr,FALSE);
    }
    auto old=sel(PickCell);
    Cell last;
    if(old>=0&&old<int(choices.size()))last=choices[old];
    choices=next.cells;items[PickCell].clear();
    int index=-1;
    for(int i=0;i<int(choices.size());i++){
        auto& cell=choices[i];add(PickCell,cell.label());
        if(cell.freq==last.freq&&cell.pci==last.pci)index=i;
    }
    if(!manualCell){
        index=choices.empty()?-1:0;
        if(index>=0){
            set(Freq,to_wstring(choices[0].freq));set(Pci,to_wstring(choices[0].pci));
        }
    }
    select(PickCell,index);
}
void App::extra(int id,int code){
    if(id==Compose||id==Reply){
        composing=id==Reply||!composing;
        if(id==Reply&&selectedMessage>=0&&selectedMessage<int(display.size()))set(Phone,display[selectedMessage].from);
        smsControls();redraw();
        if(composing)SetFocus(ctl[id==Reply?Body:Phone]);
        return;
    }
    if(id==OwnNumber){
        modal=true;MessageBoxW(window,s.phone.c_str(),L"SIM 自报的本机号码",MB_OK|MB_ICONINFORMATION);modal=false;return;
    }
    if(id==AutoBody){
        DWORD on=autoBody?0:1;
        autoBody=on!=0;RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"AutoBody",REG_DWORD,&on,sizeof on);
        controls();redraw();return;
    }
    if(id==PickCell&&code==CBN_SELCHANGE){
        int i=sel(PickCell);
        if(i>=0&&i<int(choices.size())){
            set(Freq,to_wstring(choices[i].freq));set(Pci,to_wstring(choices[i].pci));
            manualCell=true;
        }
        return;
    }
    if((id==Freq||id==Pci)&&code==EN_CHANGE&&GetFocus()==ctl[id]){
        manualCell=true;select(PickCell,-1);return;
    }
    if(id>=FirstBand||id==SelectAll||id==SelectNone){
        selectedBands=id==SelectAll?bandPool:id==SelectNone?"0":flipBand(selectedBands,id-FirstBand);
        for(auto i=ctl.lower_bound(FirstBand);i!=ctl.end();++i)InvalidateRect(i->second,nullptr,FALSE);
        redraw();return;
    }
    if(id==Watch){
        DWORD on=listening?0:1;
        listening=on!=0;
        RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"Listen",REG_DWORD,&on,sizeof on);
        SetEvent(kick.h);controls();return;
    }
    if(id==TestToast){notify(true);return;}
    if(id==Snapshot){
        auto path=backup(s);
        note=L"快照已保存  "+path;redraw();return;
    }
    if(id==CopyReport||id==CopyText){
        W text=s.report()+L"\r\n监听  "+watchLabel+L"   最近来信  "+lastSms;
        if(id==CopyText)text=get(Detail);
        auto bytes=(text.size()+1)*sizeof(wchar_t);
        auto h=GlobalAlloc(GMEM_MOVEABLE,bytes);ensure(h!=nullptr,L"内存不足");
        auto ptr=GlobalLock(h);
        if(!ptr){GlobalFree(h);throw W(L"复制失败");}
        memcpy(ptr,text.c_str(),bytes);GlobalUnlock(h);
        if(!OpenClipboard(window)){GlobalFree(h);throw W(L"剪贴板被占用");}
        bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,h);
        CloseClipboard();
        if(!ok){GlobalFree(h);throw W(L"复制失败");}
        note=id==CopyText?L"已复制短信正文":L"诊断信息已复制，包含小区和网络参数，不含短信内容";redraw();return;
    }
    Job j;W prompt;
    if(id==Reconnect){j.kind=Task::Reconnect;start(std::move(j));return;}
    if(id==RestoreMode){select(Mode,0);command(SetMode,0);return;}
    if(id==ApplyBands||id==ResetBands){
        j.kind=Task::Band;
        j.value=id==ResetBands?s.original:selectedBands;
        ensure(j.value!=s.mask,L"当前已是此频段组合");
        bandCommand(j.value);
        ensure(id==ResetBands||s.lock.action<=0,L"请先解除小区锁");
        prompt=(id==ResetBands?W(L"恢复首次读取的 LTE 频段"):W(L"限制 LTE 频段"))+L"\n"+bandText(j.value);
    }else if(id==LockFreq||id==LockCell||id==Unlock){
        j.kind=Task::CellLock;
        int action=id==Unlock?0:id==LockFreq?1:2;
        auto numberIn=[&](int ctlId,int maxValue){
            auto text=get(ctlId);return number(string(text.begin(),text.end()),maxValue);
        };
        j.target={action,numberIn(Freq,262143),action==2?numberIn(Pci,503):0};
        lockCommand(j.target);
        ensure(!action||s.mode==3,L"请先在网络设置中选择仅 4G");
        ensure(!s.lock.matches(j.target),L"锁定状态未改变");
        prompt=(action?L"锁定 "+j.target.label():L"解除 LTE 频点和小区锁定")+W(L"\n部分固件解除锁定后需要断电重连。");
    }else return;
    modal=true;
    int result=MessageBoxW(window,(prompt+L"\n\n将备份并写入配置，可能断网或无法注册。继续？").c_str(),
        L"DJI 4G",MB_OKCANCEL|MB_ICONWARNING);
    modal=false;if(result==IDOK)start(std::move(j));
}
