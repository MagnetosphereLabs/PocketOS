#pragma once
#include <stdint.h>
#include <string.h>
#include <algorithm>

namespace taskmeter {
constexpr unsigned MaxRows=32;
enum class Sort:uint8_t {Cpu,Stack,Files};
struct Row {char name[16]{}; uint64_t value=0;};
constexpr char AppsLabel[]="Additional apps";
static_assert(sizeof(AppsLabel)<=sizeof(Row::name),"Owner label must fit a complete row");
struct Table {
 Row rows[MaxRows];
 unsigned n=0;
 bool partial=false;
 void clear(){n=0;partial=false;}
 void add(const char* name,uint64_t value){
  if(n>=MaxRows){partial=true;return;}
  auto& r=rows[n++];
  size_t i=0;while(i+1<sizeof r.name&&name[i]){r.name[i]=name[i];i++;}
  r.name[i]=0;r.value=value;
 }
 void sort(){
  std::sort(rows,rows+n,[](const Row& a,const Row& b){
   return a.value!=b.value?a.value>b.value:strcmp(a.name,b.name)<0;
  });
 }
};

struct Sample {
 uintptr_t task;
 char name[16];
 uint32_t stack, hits[2];
};
struct Window {
 Sample tasks[MaxRows];
 unsigned n=0,total[2]{};
 bool partial=false;
 void reset(){n=total[0]=total[1]=0;partial=false;}
 void add(uintptr_t task,const char* name,uint32_t bytes,unsigned core){
  if(!task||!name)return;
  if(core<2)++total[core];
  unsigned i=0;
  for(;i<n;++i)if(tasks[i].task==task&&tasks[i].stack==bytes&&
      !strncmp(tasks[i].name,name,sizeof(tasks[i].name)-1))break;
  if(i==n){
   if(n==MaxRows){partial=true;return;}
   auto& r=tasks[n++];
   r.task=task;r.stack=bytes;r.hits[0]=r.hits[1]=0;
   size_t j=0;while(j+1<sizeof r.name&&name[j]){r.name[j]=name[j];j++;}
   r.name[j]=0;
  }
  if(core<2)++tasks[i].hits[core];
 }
 bool render(Sort mode,Table& out)const{
  out.clear();
  if(mode==Sort::Cpu&&(!total[0]||!total[1]))return false;
  out.partial=partial;
  for(unsigned i=0;i<n;i++){
   auto& a=tasks[i];
   if(mode==Sort::Stack){
    if(a.stack)out.add(a.name,a.stack);
   }else if(strncmp(a.name,"IDLE",4)){

    const double value=500.0*(double(a.hits[0])/total[0]+double(a.hits[1])/total[1]);
    out.add(a.name,uint64_t(value+0.5));
   }
  }
  out.sort();
  return true;
 }
};

bool start();
void stop();
bool next(Sort,Table&,bool due);
}
