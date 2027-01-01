#pragma once
#include <cstdint>

namespace displaytext {
inline bool continuation(unsigned char c){return (c&0xc0)==0x80;}

inline uint32_t decode(const char*& p,const char* end=nullptr){
 const unsigned char lead=*p++;
 if(lead<128)return lead;
 if(lead<0xc2||lead>0xf4)return '?';
 const int tail=lead<0xe0?1:lead<0xf0?2:3;
 uint32_t value=lead&(0x3f>>tail);
 for(int i=0;i<tail;++i){
  if(p==end||!continuation(*p))return '?';
  value=(value<<6)|(*p++&63);
 }
 if((tail==2&&value<0x800)||(tail==3&&value<0x10000)||
    (value>=0xd800&&value<=0xdfff)||value>0x10ffff)return '?';
 return value;
}

inline char ascii(uint32_t c){
 if(c<128)return c>=32&&c<127?char(c):'?';
 if(c>=0xc0&&c<=0x17f){
  static constexpr char latin[]=
   "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
   "aaaaaaaceeeeiiiidnooooo/ouuuuyty"
   "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGg"
   "GgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
   "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSs"
   "SsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
  static_assert(sizeof latin==193);
  return latin[c-0xc0];
 }
 if(c>=0x1a0&&c<=0x233){
  static constexpr char extended[]=
   "Oo?????????????Uu???????????????"
   "?????????????AaIiOoUuUuUuUuUu?Aa"
   "Aa????GgKkOoOo??j???Gg??NnAa????"
   "AaAaEeEeIiIiOoOoRrRrUuUuSsTt??Hh"
   "??????AaEeOoOoOoOoYy";
  static_assert(sizeof extended==149);
  return extended[c-0x1a0];
 }
 if(c>=0x1e00&&c<=0x1ef9){
  static constexpr char accents[]=
   "AaBbBbBbCcDdDdDdDdDdEeEeEeEeEeFf"
   "GgHhHhHhHhHhIiIiKkKkKkLlLlLlLlMm"
   "MmMmNnNnNnNnOoOoOoOoPpPpRrRrRrRr"
   "SsSsSsSsSsTtTtTtTtUuUuUuUuUuVvVv"
   "WwWwWwWwWwXxXxYyZzZzZzhtwy????S?"
   "AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEe"
   "EeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOo"
   "OoOoUuUuUuUuUuUuUuYyYyYyYy";
  static_assert(sizeof accents==251);
  return accents[c-0x1e00];
 }
 if(c>=0xff01&&c<=0xff5e)return char(c-0xfee0);
 if((c>=0x300&&c<=0x36f)||c==0xfe0e||c==0xfe0f)return 0;
 if(c==0xa0||c==0x202f||(c>=0x2000&&c<=0x200a))return ' ';
 if((c>=0x2010&&c<=0x2015)||c==0x2212)return '-';
 if((c>=0x2018&&c<=0x201b)||c==0x2032||c==0x2bc)return '\'';
 if((c>=0x201c&&c<=0x201f)||c==0x2033||c==0xab||c==0xbb)return '"';
 if(c==0x2022||c==0xb7)return '*';
 if(c==0xa1)return '!';
 return '?';
}

inline char next(const char*& p){return ascii(decode(p));}
inline char initial(const char* text){
 while(*text){
  const char c=next(text);
  if(c)return c>='a'&&c<='z'?char(c-'a'+'A'):c;
 }
 return 0;
}
}
