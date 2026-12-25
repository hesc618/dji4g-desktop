#pragma once
#include "window.hpp"
W App::personLabel(const W& n,bool full)const{
    auto label=book.name(n);
    return label.empty()?n:full?label+L"  ·  "+n:label;
}
void App::peopleInit(){
    button(People,L"通讯录",14,476,157,42);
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
    enabled(DeletePerson,personIndex>=0&&bookOK);
    enabled(ForgetCalls,!book.recent.empty()&&bookOK);
    enabled(SavePerson,bookOK);
}
void App::listPeople(){
    rows.clear();
    auto h=ctl.at(Persons);
    SendMessageW(h,LB_RESETCONTENT,0,0);
    auto lower=[](W s){for(auto& c:s)c=towlower(c);return s;};
    auto filter=lower(get(Lookup));
    auto& list=recents?book.recent:book.people;
    for(int i=0;i<int(list.size());++i){
        auto& p=list[i];
        W text=recents?p.name+L"   "+personLabel(p.phone,true):p.name+L"     "+p.phone;
        if(lower(text).find(filter)==W::npos)continue;
        rows.push_back(i);SendMessageW(h,LB_ADDSTRING,0,(LPARAM)text.c_str());
    }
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
        W number=id==FromDial?get(CallNum):id==BookSms?get(Phone):display.at(selectedMessage).from;
        page(People);peopleAction(Directory,0);openPerson(number);
        SetFocus(ctl[id==BookSms?Lookup:PersonName]);return;
    }
    if(tab!=People)return;
    if(id==Directory||id==Recents){
        recents=id==Recents;set(Lookup,L"");openPerson(L"");listPeople();
        for(int i:{Directory,Recents})InvalidateRect(ctl[i],nullptr,FALSE);
    }else if(id==Lookup&&code==EN_CHANGE)listPeople();
    else if(id==Persons&&(code==LBN_SELCHANGE||code==LBN_DBLCLK)){
        auto n=SendMessageW(ctl[Persons],LB_GETCURSEL,0,0);
        if(n<0||size_t(n)>=rows.size())return;
        openPerson((recents?book.recent:book.people).at(rows[n]).phone);
        if(code==LBN_DBLCLK)peopleAction(ToDial,0);
    }else if(id==NewPerson){
        openPerson(L"");SendMessageW(ctl[Persons],LB_SETCURSEL,-1,0);SetFocus(ctl[PersonName]);
    }else if(id==SavePerson){
        auto n=cleanNumber(get(PersonPhone));
        auto next=book;next.save(personIndex,get(PersonName),n);saveBook(std::move(next));
        openPerson(n);note=L"联系人已保存到当前 Windows 账户";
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
            if(!get(Body).empty()&&get(Phone)!=number){
                modal=true;int r=MessageBoxW(window,L"将现有草稿的收件人改为所选联系人？",L"短信草稿",MB_OKCANCEL);modal=false;if(r!=IDOK)return;
            }
            batch=false;marked.clear();composing=true;page(Sms);set(Phone,number);SetFocus(ctl[Body]);
        }
    }
    redraw();
}
void App::peoplePage(Canvas c){
    c.card(215,103,367,492);c.card(595,103,372,492);
    c.fill(235,174,326,40,white,8,faint);
    if(rows.empty())c.text(recents?L"暂无通话记录":L"尚无匹配项",235,555,320,31,13,muted);
    c.text(personIndex>=0?L"编辑联系人":L"新联系人",620,123,193,34,17,ink,600);
    c.text(L"姓名",621,180,280,26,13,muted);c.fill(621,216,317,42,white,8,faint);
    c.text(L"电话号码",621,269,280,26,13,muted);c.fill(621,304,317,42,white,8,faint);
    c.fill(621,428,317,1,faint);
    c.text(L"保存在本机，使用当前 Windows 账户加密",621,518,317,23,12,muted);
    c.text(L"最近通话最多保留 100 条",621,545,317,23,12,muted);
}
