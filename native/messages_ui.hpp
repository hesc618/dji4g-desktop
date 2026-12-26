#pragma once
#include "window.hpp"
bool App::canRetarget(const W& number){
    W old=get(Phone);
    if(get(Body).empty()||old.empty()||matchKey(old)==matchKey(number))return true;
    modal=true;
    int answer=MessageBoxW(window,(L"保留草稿正文，并把收件人改为 "+number+L"？").c_str(),L"短信草稿",MB_OKCANCEL|MB_DEFBUTTON2);
    modal=false;
    return answer==IDOK;
}
bool App::allMarked()const{
    return !marked.empty()&&size_t(count_if(display.begin(),display.end(),[](auto& m){return !m.parts.empty();}))==marked.size();
}
void App::toggleMark(int index){
    if(!batch||index<0||index>=int(display.size())||editingLocked)return;
    auto& parts=display[index].parts;
    if(parts.empty()){note=L"此消息缺少可核实的存储信息，请重新加载";redraw();return;}
    auto at=find(marked.begin(),marked.end(),parts);
    if(at==marked.end())marked.push_back(parts);else marked.erase(at);
    smsControls();InvalidateRect(ctl[Messages],nullptr,FALSE);redraw();
}
// LBN_SELCHANGE is also raised by keyboard navigation. Only an explicit
// click or Space should change the set of messages to be deleted.
LRESULT CALLBACK App::inboxKeys(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    auto& a=*reinterpret_cast<App*>(data);
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,inboxKeys,id);
    if(a.batch){
        if(msg==WM_KEYDOWN&&w==VK_SPACE){
            if(!(l&(1L<<30)))a.toggleMark(int(SendMessageW(h,LB_GETCURSEL,0,0)));
            return 0;
        }
        if(msg==WM_CHAR&&(w==' '||w==1))return 0;
        if(msg==WM_KEYDOWN&&w=='A'&&(GetKeyState(VK_CONTROL)&0x8000)){
            if(!a.allMarked()&&!a.editingLocked)a.command(MarkAll,0);return 0;
        }
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
            auto hit=SendMessageW(h,LB_ITEMFROMPOINT,0,l);
            int i=LOWORD(hit);RECT r{};
            if(!HIWORD(hit)&&SendMessageW(h,LB_GETITEMRECT,i,(LPARAM)&r)!=LB_ERR&&
               PtInRect(&r,{short(LOWORD(l)),short(HIWORD(l))})){
                SetFocus(h);a.chooseMessage(i);a.toggleMark(i);
            }
            return 0;
        }
    }
    return DefSubclassProc(h,msg,w,l);
}
void App::loadInbox(){
    if(tab!=Sms||quitting)return;
    if(busy||modal){inboxQueued=true;return;}
    inboxQueued=false;
    if(s.ready&&s.format==L"PDU"){
        Job j;j.kind=(showAll&&autoBody)?Task::AllSms:Task::ReadOnlySms;start(std::move(j));
    }
}
void App::smsControls(){
    bool on=tab==Sms;
    bool read=on&&!composing&&selectedMessage>=0&&selectedMessage<int(display.size());
    for(int id:{Detail,RemoveSms})visible(id,read);
    visible(MessageStore,on);
    visible(Batch,on&&!composing);visible(MarkAll,on&&batch&&!composing);
    visible(SaveSender,read&&!batch);visible(BookSms,on&&composing);
    visible(Reply,read&&!batch);visible(CopyText,read&&!batch);
    set(Batch,batch?L"完成":L"多选");
    set(MarkAll,allMarked()?L"取消全选":L"全选");
    set(RemoveSms,batch?L"删除 ("+to_wstring(marked.size())+L")":L"删除");
    enabled(Batch,!display.empty()&&(!busy||quietRefresh));enabled(MarkAll,!busy||quietRefresh);
    enabled(Compose,!batch);
    enabled(MessageStore,!busy||quietRefresh);
    enabled(RemoveSms,read&&(!busy||quietRefresh)&&(batch?!marked.empty():!display[selectedMessage].parts.empty()));
    for(int id:{Phone,Body,Send})visible(id,on&&composing);
    for(int id:{Compose,OwnNumber})visible(id,on);
    visible(Messages,on&&!display.empty());
    set(Compose,composing?L"返回收件箱":L"＋ 写短信");
    set(OwnNumber,s.phone.size()>=8?L"本机  "+s.phone.substr(0,s.phone.size()-8)+L"••••"+s.phone.substr(s.phone.size()-4):L"本机号码");
    enabled(OwnNumber,!s.phone.empty());
    enabled(Clear,!sms.empty()&&!editingLocked);
}
void App::chooseMessage(int index){
    selectedMessage=index;
    SendMessageW(ctl[Messages],LB_SETCURSEL,index,0);
    if(index>=0&&index<int(display.size())){
        auto body=display[index].body;
        W normalized;
        for(auto ch:body){
            if(ch=='\n'&&!normalized.empty()&&normalized.back()!='\r')normalized+=L'\r';
            normalized+=ch;
        }
        set(Detail,normalized);
    }else set(Detail,L"");
    smsControls();redraw();
}
void App::paintRow(const DRAWITEMSTRUCT& d){
    if(d.itemID>=display.size())return;
    auto& m=display[d.itemID];
    bool active=(d.itemState&ODS_SELECTED)!=0;
    W brief=m.body;
    for(auto& ch:brief)if(ch=='\n'||ch=='\r'||ch=='\t')ch=' ';
    int old=SaveDC(d.hDC);
    SetViewportOrgEx(d.hDC,d.rcItem.left,d.rcItem.top,nullptr);
    Canvas c{d.hDC};
    int w=MulDiv(d.rcItem.right-d.rcItem.left,96,dpi);
    c.fill(0,0,w,65,white);
    if(active)c.fill(3,2,w-7,61,RGB(224,246,241),10);
    if(batch&&!m.parts.empty()){bool on=checked(int(d.itemID));c.fill(7,22,19,19,on?accent:white,5,on?accent:muted);if(on)c.text(L"✓",7,21,19,20,14,white,500,DT_CENTER);}
    else if(m.unread)c.fill(8,18,7,7,accent,4);
    c.text(personLabel(m.from),batch?34:20,7,w-(batch?128:114),24,14,active?accent:ink,600);
    c.text(m.time.size()>=16?m.time.substr(5,11):L"",w-105,8,94,23,11,muted,400,DT_RIGHT);
    c.text(brief,batch?34:20,32,w-(batch?48:34),22,12,muted);
    RestoreDC(d.hDC,old);
}
void App::paintSms(Canvas c){
    c.card(215,103,315,492);
    c.card(545,103,422,492);

    c.text(loaded||!display.empty()?to_wstring(display.size())+L" 条消息":L"尚未加载",415,118,94,28,13,accent,500,DT_RIGHT);
    c.fill(234,536,275,1,faint);
    if(!batch)c.text(messageStore()=="ME"?s.storage:capacity,234,547,103,30,13,muted);
    if(display.empty()){
        c.fill(346,301,54,54,RGB(231,245,244),27);
        c.text(L"✉",346,301,54,54,26,accent,500,DT_CENTER);
        c.text(loaded?L"没有匹配的短信":busy?L"正在加载…":L"选择上方范围加载",230,370,285,28,15,ink,550,DT_CENTER);
        c.text(L"读取全部可能改变未读状态",230,401,285,22,12,muted,400,DT_CENTER);
    }
    c.fill(573,174,366,1,faint);
    if(composing){
        c.text(L"收件人",577,184,287,28,13,muted);
        c.fill(575,217,365,50,white,9,faint);
        c.text(L"短信正文",577,285,195,26,13,muted);
        int count=GetWindowTextLengthW(ctl[Body]);
        c.text(to_wstring(count)+L" / 70",805,285,132,26,13,count>70?RGB(193,68,30):accent,500,DT_RIGHT);
        c.fill(575,318,365,158,white,9,faint);
        c.text(L"单条 UCS-2   ·   可能收取短信费",577,527,214,36,12,muted);
    }else if(selectedMessage>=0&&selectedMessage<int(display.size())){
        auto& m=display[selectedMessage];
        c.text(personLabel(m.from,true),576,187,batch?358:250,32,17,ink,650);
        if(batch)c.text(L"已选 "+to_wstring(marked.size())+L" 条 · 点击消息切换勾选",577,526,239,38,13,accent);
        W status=m.partial()?L"    ·    已收 "+to_wstring(m.received)+L" / "+to_wstring(m.total)+L" 段":
            m.received>1?L"    ·    已合并 "+to_wstring(m.total)+L" 段":L"";
        c.text(m.time+status,577,218,355,23,12,m.partial()?accent:muted);
        c.fill(575,504,364,1,faint);
    }else{
        c.fill(710,269,90,90,RGB(222,244,238),45);
        c.bars(745,302,accent);
        c.text(watchLabel,565,375,382,34,18,ink,600,DT_CENTER);
        c.text(L"新短信通过 Windows 通知提醒",565,412,382,30,14,muted,400,DT_CENTER);
        c.text(L"点击「本机」查看号码，点击右上角写短信",565,461,382,27,12,muted,400,DT_CENTER);
    }
}
void App::removeSms(){
    if((busy&&!quietRefresh)||modal||selectedMessage<0||selectedMessage>=int(display.size()))return;
    vector<SmsSlot> parts;
    auto selection=batch?marked:vector<vector<SmsSlot>>{display[selectedMessage].parts};
    for(auto& group:selection){
        ensure(!group.empty(),L"请刷新收件箱");
        parts.insert(parts.end(),group.begin(),group.end());
    }
    if(parts.empty())return;
    const auto epoch=deviceEpoch.load();
    auto verify=[&](){
        ensure(epoch==deviceEpoch.load()&&all_of(selection.begin(),selection.end(),[&](const auto& group){
            return any_of(display.begin(),display.end(),[&](const Message& m){return m.parts==group;});
        }),L"所选短信已变化，请重新确认分段后再删除");
    };
    W box=messageStore()=="SM"?L"SIM 卡":L"模块";
    int choice=popup(RemoveSms,{L"仅从当前列表移除",L"从"+box+L"永久删除…"});
    if(choice==0||choice==1)verify();
    if(choice==0){
        sms.erase(remove_if(sms.begin(),sms.end(),[&](auto& m){return containsSlot(parts,m);}),sms.end());
        marked.clear();batch=false;updateSms();note=L"仅从列表移除，重新加载可恢复";redraw();
    }
    if(choice!=1)return;
    ensure(s.ready&&all_of(parts.begin(),parts.end(),[&](const SmsSlot& part){
        return part.store==messageStore()&&any_of(sms.begin(),sms.end(),[&](const Message& m){
            return !m.parts.empty()&&m.parts.front()==part;
        });
    }),L"收件箱已变化，请重新选择要删除的短信");
    W text=L"从"+box+L"永久删除 "+to_wstring(selection.size())+L" 条短信？\n共 "+
        to_wstring(parts.size())+L" 个存储片段，删除后无法撤销。";
    modal=true;
    int answer=MessageBoxW(window,text.c_str(),L"删除短信",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2);
    modal=false;
    if(answer==IDYES){verify();Job j;j.kind=Task::DeleteSms;j.erase=std::move(parts);start(std::move(j));}
}
