#pragma once
#include "window.hpp"
W App::personLabel(const W& n,bool full)const{
    auto label=book.name(n);
    return label.empty()?n:full?label+L"  ·  "+n:label;
}
void App::peopleInit(){
    button(Directory,L"联系人",235,124,158,35);
    button(Recents,L"最近通话",402,124,159,35);
    control(Lookup,L"EDIT",L"",247,181,296,26,ES_AUTOHSCROLL);
    SendMessageW(ctl[Lookup],EM_SETCUEBANNER,0,(LPARAM)L"搜索姓名或号码");
    control(Persons,L"LISTBOX",L"",235,229,327,338,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL);
    control(PersonName,L"EDIT",L"",633,224,294,26,ES_AUTOHSCROLL);
    control(PersonPhone,L"EDIT",L"",633,312,294,26,ES_AUTOHSCROLL);
    SendMessageW(ctl[PersonName],EM_SETLIMITTEXT,48,0);
    SendMessageW(ctl[PersonPhone],EM_SETLIMITTEXT,32,0);
    button(NewPerson,L"＋ 新建",832,122,106);
    button(SavePerson,L"保存联系人",621,375,153);
    button(DeletePerson,L"删除联系人",785,375,153);
    button(ToDial,L"去拨号",621,448,153,40);
    button(ToSms,L"写短信",785,448,153,40);
    button(ForgetCalls,L"清空记录",785,375,153);
    button(FromDial,L"存联系人",394,543,160,34);
}
void App::peopleControls(){
    visible(People,true);visible(FromDial,tab==Voice&&!testOpen);
    for(int i=Directory;i<=ForgetCalls;i++)
        visible(i,tab==People&&(i!=ForgetCalls||recents)&&(i!=DeletePerson||!recents));
    visible(Persons,tab==People&&!rows.empty());
    enabled(DeletePerson,personIndex>=0&&bookOK);
    bool hasNumber=GetWindowTextLengthW(ctl.at(PersonPhone))>0;
    enabled(ToDial,hasNumber);enabled(ToSms,hasNumber&&!editingLocked);
    enabled(ForgetCalls,!book.recent.empty()&&bookOK);
    enabled(SavePerson,bookOK&&hasNumber&&GetWindowTextLengthW(ctl.at(PersonName))>0);
}
void App::listPeople(){
    rows.clear();
    auto h=ctl.at(Persons);
    auto lower=[](W s){for(auto& c:s)c=towlower(c);return s;};
    auto filter=lower(get(Lookup));
    auto& list=recents?book.recent:book.people;
    int selected=-1;
    W current=get(PersonPhone);
    bool showList=GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE;
    if(showList)SendMessageW(h,WM_SETREDRAW,FALSE,0);
    SendMessageW(h,LB_RESETCONTENT,0,0);
    for(int i=0;i<int(list.size());++i){
        auto& p=list[i];
        W text=recents?p.name+L"   "+personLabel(p.phone,true):p.name+L"     "+p.phone;
        if(lower(text).find(filter)==W::npos)continue;
        if(!recents&&matchKey(p.phone)==matchKey(current))selected=int(rows.size());
        rows.push_back(i);SendMessageW(h,LB_ADDSTRING,0,(LPARAM)text.c_str());
    }
    if(selected>=0)SendMessageW(h,LB_SETCURSEL,selected,0);
    if(showList)SendMessageW(h,WM_SETREDRAW,TRUE,0);
    InvalidateRect(h,nullptr,FALSE);peopleControls();redraw();
}
void App::openPerson(W number){
    personIndex=-1;
    for(int i=0;i<int(book.people.size());++i)if(matchKey(book.people[i].phone)==matchKey(number))personIndex=i;
    set(PersonName,book.name(number));set(PersonPhone,number);
    peopleControls();redraw();
}
void App::saveBook(AddressBook next){
    ensure(bookOK,L"通讯录读取失败，未覆盖文件");
    next.write(home()+L"\\Contacts.dat");book=std::move(next);
    if(initialized){listPeople();InvalidateRect(ctl[Messages],nullptr,FALSE);}
}
void App::peopleAction(int id,int code){
    if(id==FromDial||id==SaveSender||id==BookSms){
        if(id==SaveSender&&(selectedMessage<0||selectedMessage>=int(display.size())))return;
        W number=id==FromDial?(!currentCall.number.empty()?currentCall.number:get(CallNum)):
            id==BookSms?get(Phone):display[selectedMessage].from;
        page(People);peopleAction(Directory,0);openPerson(number);
        SetFocus(ctl[id==BookSms?Lookup:PersonName]);return;
    }
    if(tab!=People)return;
    if(id==PersonName||id==PersonPhone){
        if(code==EN_CHANGE)peopleControls();
        return;
    }
    if(id==Directory||id==Recents){
        recents=id==Recents;set(Lookup,L"");openPerson(L"");listPeople();
        for(int i:{Directory,Recents})InvalidateRect(ctl[i],nullptr,FALSE);
    }else if(id==Lookup&&code==EN_CHANGE){
        listPeople();
        if(personIndex>=0&&(recents||find(rows.begin(),rows.end(),personIndex)==rows.end()))openPerson(L"");
    }
    else if(id==Persons&&(code==LBN_SELCHANGE||code==LBN_DBLCLK)){
        auto n=SendMessageW(ctl[Persons],LB_GETCURSEL,0,0);
        if(n<0||size_t(n)>=rows.size())return;
        openPerson((recents?book.recent:book.people).at(rows[n]).phone);
        if(code==LBN_DBLCLK)peopleAction(ToDial,0);
    }else if(id==NewPerson){
        if(recents)peopleAction(Directory,0);
        set(Lookup,L"");openPerson(L"");SendMessageW(ctl[Persons],LB_SETCURSEL,-1,0);SetFocus(ctl[PersonName]);
    }else if(id==SavePerson){
        auto n=cleanNumber(get(PersonPhone));
        auto next=book;next.save(personIndex,get(PersonName),n);saveBook(std::move(next));
        if(!recents)set(Lookup,L"");
        openPerson(n);listPeople();note=L"联系人已保存到当前 Windows 账户";
    }else if(id==DeletePerson||id==ForgetCalls){
        if(id==DeletePerson&&personIndex<0)return;
        modal=true;auto r=MessageBoxW(window,id==DeletePerson?L"删除此联系人？":L"清空本机通话记录？",L"通讯录",MB_YESNO|MB_DEFBUTTON2);modal=false;
        if(r!=IDYES)return;
        auto next=book;if(id==DeletePerson)next.people.erase(next.people.begin()+personIndex);else next.recent.clear();
        saveBook(std::move(next));openPerson(L"");note=L"已更新通讯录";
    }else if(id==ToDial||id==ToSms){
        auto number=cleanNumber(get(PersonPhone));
        if(id==ToDial){page(Voice);set(CallNum,number);SetFocus(ctl[CallNum]);}
        else{
            if(!canRetarget(number))return;
            batch=false;marked.clear();composing=true;page(Sms);set(Phone,number);SetFocus(ctl[Body]);
        }
    }
    redraw();
}
void App::peoplePage(Canvas c){
    c.card(215,103,367,492);c.card(595,103,372,492);
    c.fill(235,174,326,40,white,8,faint);
    if(rows.empty()){
        bool searching=GetWindowTextLengthW(ctl.at(Lookup))>0;
        c.text(!bookOK?L"通讯录无法读取":searching?L"没有匹配的联系人或号码":recents?L"暂无通话记录":L"暂无联系人",235,328,324,33,16,ink,550,DT_CENTER);
        c.text(!bookOK?L"已保留原文件，请检查当前 Windows 账户":searching?L"试试姓名的一部分或号码末几位":
            recents?L"此处显示本应用记录的最近 100 次通话":L"在右侧填写姓名和号码，或从短信保存",235,365,324,32,12,muted,400,DT_CENTER);
    }
    c.text(personIndex>=0?L"编辑联系人":L"新联系人",620,123,193,34,17,ink,600);
    c.text(L"姓名",621,180,280,26,13,muted);c.fill(621,216,317,42,white,8,faint);
    c.text(L"电话号码",621,269,280,26,13,muted);c.fill(621,304,317,42,white,8,faint);
    c.fill(621,428,317,1,faint);
    c.text(L"保存在本机，使用当前 Windows 账户加密",621,518,317,23,12,muted);
    c.text(L"最近通话最多保留 100 条",621,545,317,23,12,muted);
}
