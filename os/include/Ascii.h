#pragma once
#include <cstdint>

// Closest ASCII for text drawn with the ASCII-only fonts.
namespace ascii {
inline constexpr char letters[]= // U+00A0 to U+0233
 " ?????????a\"?????+?????" "-??o\"????AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
 "aaaaaaaceeeeiiiidnooooo/ouuuuytyAaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGg"
 "GgGgHhHhIiIiIiIiIiIiJjKk?LlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSs"
 "SsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs????????????????????????????????"
 "Oo?????????????Uu???????????????????DDdLLlNNnAaIiOoUuUuUuUuUu?Aa"
 "Aa????GgKkOoOo??jDDdGg??NnAa????AaAaEeEeIiIiOoOoRrRrUuUuSsTt??Hh"
 "??????AaEeOoOoOoOoYy";
inline constexpr char marks[]= // U+2010 to U+2043
 "------??" "''''\"\"\"???" "--??.?  ????? ??" "'\"?????\"\"????????" "-";
static_assert(sizeof letters==0x234-0xa0+1&&sizeof marks==0x2044-0x2010+1);

// Combining marks, zero-width characters and emoji modifiers
inline bool hidden(uint32_t c){
 return c==0xad||(c>=0x300&&c<0x370)||(c>=0x200b&&c<0x2010)||(c>=0x202a&&c<0x202f)||
  c==0x2060||(c>=0x20d0&&c<0x2100)||(c>=0xfe00&&c<0xfe10)||c==0xfeff||(c>=0x1f3fb&&c<0x1f400);
}
// Code point from 128 up; 0 draws nothing
inline __attribute__((noinline)) char closest(uint32_t c){
 if(hidden(c))return 0;
 if(c>=0xa0&&c<0x234)return letters[c-0xa0];
 if(c>=0x2000&&c<0x200b)return ' ';
 if(c>=0x2010&&c<0x2044)return marks[c-0x2010];
 if(c>=0x2500&&c<0x2580)return '-';
 switch(c){
  case 0x2190:return '<';case 0x2191:return '^';case 0x2192:return '>';case 0x2193:return 'v';
  case 0x2194:case 0x2212:case 0x25aa:case 0x25cf:case 0x25e6:return '-';
  case 0x2713:case 0x2714:case 0x2726:return '*';
 }
 return '?';
}
inline __attribute__((noinline)) char decode(const char*& s,const char* end){
 const uint8_t lead=*s++;
 if(lead<0xc0)return 0;
 int more=lead<0xe0?1:lead<0xf0?2:3;
 uint32_t c=lead&(0x3f>>more);
 for(;more&&s!=end&&(uint8_t(*s)&0xc0)==0x80;--more)c=(c<<6)|(uint8_t(*s++)&0x3f);
 return more||lead>=0xf8||c<128?'?':closest(c);
}
// Steps over one character, which must not be the terminator
inline char next(const char*& s,const char* end=nullptr){
 const uint8_t c=*s;
 if(c>=128)return decode(s,end);
 ++s;return c>=32&&c<127?char(c):'?';
}
inline char first(const char* s){return *s?next(s):0;}
}
