#pragma once
#include "ContactQR.h"
#include "Files.h"
#include "Storage.h"
#include "SharedJobs.h"
#include "Calendar.h"
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <strings.h>
#include <new>
#include <atomic>
#include "UserFiles.h"

namespace contactbook {
constexpr int maxEntries=96,perKind=12;
template<size_t N> struct Line { char label[17],value[N]; };
struct Contact {
 char name[57],nick[33];
 Line<37> phones[perKind];
 Line<97> mail[perKind];
 char birthday[11],address[161],note[257];
};
template<class T> inline void clear(T& data){memset(&data,0,sizeof data);}
inline void copy(char* to,size_t n,const char* from){
 const size_t used=std::min(n-1,strlen(from));
 memmove(to,from,used);memset(to+used,0,n-used);
}
inline bool dateOK(const char* s){
 if(!*s)return true;
 if(strlen(s)!=10||s[4]!='-'||s[7]!='-')return false;
 int y=calendar::decimal(s,4),m=calendar::decimal(s+5,2),d=calendar::decimal(s+8,2);
 return y>0&&d>0&&d<=calendar::monthDays(y,m);
}
template<size_t N> inline bool safe(const char (&s)[N]){
 for(size_t i=0;i<N;++i){
  if(!s[i])return true;
  if(s[i]<32||s[i]>126)return false;
 }
 return false;
}
template<class T> inline int count(const T& list){
 int i=0;while(i<perKind&&*list[i].value)i++;
 return i;
}
template<class T> inline bool validList(const T& list){
 bool tail=false;
 for(auto& line:list){
  if(!safe(line.label)||!safe(line.value))return false;
  if(!*line.value)tail=true;
  if(tail&&(*line.label||*line.value))return false;
 }
 return true;
}
inline bool valid(const Contact& c){
 return safe(c.name)&&*c.name&&safe(c.nick)&&safe(c.birthday)&&dateOK(c.birthday)
     &&safe(c.address)&&safe(c.note)&&validList(c.phones)&&validList(c.mail);
}

enum Field { FullName, Nick, Birth, Address, Private, Phone, Email=Phone+perKind,
             Save=Email+perKind, Remove, Export, AddPhone, AddEmail, ShowQR };
struct FieldRef {
 const char* label;
 char* value;
 int len;
 char* custom;
 bool pair() const {return custom!=nullptr;}
};
template<size_t N> inline FieldRef plain(const char* title,char (&str)[N]){
 return {title,str,int(N),nullptr};
}
template<size_t N> inline FieldRef pairRef(const char* title,Line<N>& item){
 return {title,item.value,int(N),item.label};
}
inline FieldRef field(Contact& c,int key){
 if(key>=Phone&&key<Email)return pairRef("Phone",c.phones[key-Phone]);
 if(key>=Email&&key<Save)return pairRef("Email",c.mail[key-Email]);
 switch(key){
 case FullName:return plain("Name",c.name);
 case Nick:return plain("Nickname",c.nick);
 case Birth:return plain("Birthday",c.birthday);
 case Address:return plain("Address",c.address);
 case Private:return plain("Notes",c.note);
 default:return {"",nullptr,0,nullptr};
 }
}
struct VCard {
 char bytes[cardqr::limit+1];
 int length=0,column=0;
 void push(char c){
  if(length<cardqr::limit)bytes[length]=c;
  ++length;
 }
 void write(const char* s,bool escape=false){
  for(;*s;++s){
   if(column==75){push('\r');push('\n');push(' ');column=1;}
   if(escape&&(*s==';'||*s==','||*s=='\\')){push('\\');++column;}
   push(*s);++column;
  }
 }
 void line(const char* prop,const char* value,const char* end=""){
  write(prop);write(value,true);write(end);
  push('\r');push('\n');column=0;
 }
 template<class T> void number(const T& item,bool email,int i){

  const auto label=item.label;
  const char* kind=!strcasecmp(label,"Work")?"WORK":
                   !strcasecmp(label,"Home")?"HOME":
                   !email&&(!strcasecmp(label,"Cell")||!strcasecmp(label,"Mobile"))?"CELL":nullptr;
  const bool custom=*label&&!kind;
  char group[12];
  if(custom){snprintf(group,sizeof group,"item%d.",i);write(group);}
  write(email?"EMAIL":"TEL");
  if(kind){write(";TYPE=");write(kind);}
  line(":",item.value);
  if(custom){write(group);line("X-ABLabel:",label);}
 }
 bool pack(const Contact& c,uint32_t mask){
  length=column=0;
  auto has=[mask](int k){return mask&(1u<<k);};
  line("BEGIN:","VCARD");line("VERSION:","3.0");

  int bytesUsed=0;
  for(auto p=c.name;*p;p++)bytesUsed+=1+int(*p==';'||*p==','||*p=='\\');
  line("N:;",bytesUsed>100?"":c.name,";;;");line("FN:",c.name);
  if(has(Nick)&&*c.nick)line("NICKNAME:",c.nick);
  for(int i=0;i<perKind;i++)if(has(Phone+i)&&*c.phones[i].value)number(c.phones[i],false,i+1);
  for(int i=0;i<perKind;i++)if(has(Email+i)&&*c.mail[i].value)number(c.mail[i],true,perKind+i+1);
  if(has(Birth)&&*c.birthday)line("BDAY:",c.birthday);
  if(has(Address)&&*c.address)line("ADR:;;",c.address,";;;;");
  if(has(Private)&&*c.note)line("NOTE:",c.note);
  line("END:","VCARD");
  bytes[std::min(length,cardqr::limit)]='\0';return length<=cardqr::limit;
 }
};
static_assert(Save<32,"One field selection per bit");
struct Entry {
 uint32_t revision;
 uint8_t slot;
 bool sd,alternate;
 char title[21];
};
struct Book {
 Contact person;
 Entry entries[maxEntries];
 uint8_t size,selected;
 bool loaded,existing,warning;
 void order(int i){
  Entry e=entries[i];
  memmove(entries+i,entries+i+1,(size-1-i)*sizeof e);
  int j=0;
  while(j<size-1&&strcasecmp(entries[j].title,e.title)<0)++j;
  memmove(entries+j+1,entries+j,(size-1-j)*sizeof e);
  entries[j]=e;selected=j;
 }
};
enum Work { Scan,Load,Commit,Erase };
enum Result { OK,IO,Changed,Full,Offline,Invalid };
}
#include "ContactStore.h"
