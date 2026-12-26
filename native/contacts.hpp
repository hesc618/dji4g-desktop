#pragma once
#include "voice.hpp"
#include <wincrypt.h>
#include <sstream>
struct Person{W name,phone;};
inline W cleanNumber(W number){
    number.erase(remove_if(number.begin(),number.end(),[](auto c){return c==' '||c=='-'||c=='('||c==')';}),number.end());
    dialCommand(number);return number;
}
inline W matchKey(const W& n){
    return n.size()==14&&n.find(L"+861")==0?n.substr(3):n;
}
inline bool sameParty(const Call& expected,const Call& actual){
    if(expected.slot>=0&&actual.slot>=0&&expected.slot!=actual.slot)return false;
    return expected.inbound==actual.inbound&&(expected.number.empty()||actual.number.empty()||
        matchKey(expected.number)==matchKey(actual.number));
}
struct AddressBook{
    vector<Person> people,recent;
    W name(const W& number)const{
        auto key=matchKey(number);
        for(auto& p:people)if(matchKey(p.phone)==key)return p.name;
        return {};
    }
    void save(int index,W label,W number){
        number=cleanNumber(number);
        ensure(!label.empty()&&label.size()<=48&&label.find_first_of(L"\t\r\n")==W::npos,L"请填写联系人姓名（最多 48 字）");
        for(int i=0;i<int(people.size());i++)ensure(i==index||matchKey(people[i].phone)!=matchKey(number),L"该号码已有联系人");
        if(index<0){ensure(people.size()<2000,L"已达联系人上限");people.push_back({label,number});}
        else people.at(index)={label,number};
        sort(people.begin(),people.end(),[](auto& a,auto& b){return a.name<b.name;});
    }
    void remember(W info,W number){
        if(number.empty()||number.size()>24||number.find_first_not_of(L"+0123456789")!=W::npos)return;
        recent.insert(recent.begin(),{info,number});if(recent.size()>100)recent.pop_back();
    }
    W encode()const{
        W t=L"DJI4G1\n";
        for(auto& p:people)t+=L"P\t"+p.name+L"\t"+p.phone+L"\n";
        for(auto& p:recent)t+=L"R\t"+p.name+L"\t"+p.phone+L"\n";
        return t;
    }
    void decode(const W& text){
        wistringstream stream(text);W row;
        ensure(getline(stream,row)&&row==L"DJI4G1",L"通讯录格式错误");
        AddressBook b;
        while(getline(stream,row)){
            auto n=row.find(L'\t',2);
            ensure(n!=W::npos&&n>2&&row[1]=='\t'&&(row[0]=='P'||row[0]=='R')&&row.size()<=128,L"通讯录内容不完整");
            (row[0]=='P'?b.people:b.recent).push_back({row.substr(2,n-2),row.substr(n+1)});
        }
        *this=std::move(b);
    }
    struct Blob:DATA_BLOB{Blob():DATA_BLOB{}{}~Blob(){LocalFree(pbData);}};
    void write(const W& path)const{
        auto t=encode();DATA_BLOB src{DWORD(t.size()*2),(BYTE*)t.data()};Blob data;
        ensure(CryptProtectData(&src,L"DJI4G",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&data),L"通讯录加密失败");
        auto tmp=path+L".tmp";
        {Handle h;h.h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        DWORD n=0;ensure(h.h!=INVALID_HANDLE_VALUE&&WriteFile(h.h,data.pbData,data.cbData,&n,nullptr)&&n==data.cbData&&FlushFileBuffers(h.h),L"通讯录保存失败");}
        ensure(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING),L"通讯录替换失败");
    }
    void read(const W& path){
        Handle h;h.h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(h.h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_FILE_NOT_FOUND)return;
        DWORD size=GetFileSize(h.h,nullptr),n=0;
        ensure(size>0&&size<1048576,L"通讯录无法读取");
        vector<BYTE> mem(size);DATA_BLOB src{size,mem.data()};Blob data;
        ensure(ReadFile(h.h,mem.data(),size,&n,nullptr)&&n==size&&CryptUnprotectData(&src,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&data)&&data.cbData%2==0,L"通讯录解密失败，已保留原文件");
        decode(W((wchar_t*)data.pbData,data.cbData/2));
    }
};
