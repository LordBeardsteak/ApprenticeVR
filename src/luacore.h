#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stddef.h>
void logf(const char*fmt,...);
// The interpreter's value size and tag position are MEASURED from a live call, never assumed.
struct TV;                                                                             // opaque: use the helpers below
struct CI{TV*base,*func,*top;};
struct LS{void*next;uint8_t tt,marked,status,pad;TV*top,*base;void*G;CI*ci;const uint32_t*savedpc;TV*stack_last,*stack;CI*end_ci,*base_ci;};
typedef int(*CFn)(LS*);
struct Layout{int sz=0,tag=0,str=16,slen=12;bool ok=false,strOk=false;}; extern Layout LY;
static inline TV*at(TV*t,int i){return (TV*)((uint8_t*)t+(ptrdiff_t)i*LY.sz);}
static inline int cnt(TV*a,TV*b){return (int)(((uint8_t*)b-(uint8_t*)a)/LY.sz);}
static inline int&tagOf(TV*t){return *(int*)((uint8_t*)t+LY.tag);}
static inline float&numOf(TV*t){return *(float*)t;} static inline int&intOf(TV*t){return *(int*)t;} static inline void*&ptrOf(TV*t){return *(void**)t;}
static const float LUA_MAGIC=9091129.f;
struct FakeStr{void*next;uint8_t tt,marked,res,pad;uint32_t hash,len;char s[1];};     // read-only argument for loadstring; never enters Lua's heap
static inline bool saneState(LS*L){return L&&L->tt==8&&L->base&&L->top>=L->base&&(uint8_t*)L->top-(uint8_t*)L->base<65536&&L->ci&&L->ci->base==L->base&&L->stack<=L->base&&L->stack_last>L->top;}
static inline const char*tvStr(TV*t){return tagOf(t)==4?(const char*)ptrOf(t)+LY.str:nullptr;}
static inline void pushN(LS*L,float f){numOf(L->top)=f;tagOf(L->top)=3;L->top=at(L->top,1);}
static inline void pushB(LS*L,bool b){intOf(L->top)=b;tagOf(L->top)=1;L->top=at(L->top,1);}
// Called from inside one of our redirected functions: the slot below base holds the function being called, i.e. us.
static bool measure(LS*L,CFn self){
 if(!saneState(L))return false;uint8_t*f=(uint8_t*)L->ci->func,*b=(uint8_t*)L->base;int sz=(int)(b-f);if(sz<8||sz>64||(sz&3))return false;
 uint32_t*cl=*(uint32_t**)f;if(!cl||((uintptr_t)cl&3))return false;if(((uint8_t*)cl)[4]!=6)return false; // closure object header
 int fo=0;for(int i=4;i<12&&!fo;i++)if(cl[i]==(uint32_t)(uintptr_t)self)fo=i*4;if(!fo)return false;            // it must hold our own address
 int tag=0;for(int o=4;o<sz;o+=4)if(*(int*)(f+o)==6){tag=o;break;}if(!tag)return false;
 LY.sz=sz;LY.tag=tag;LY.ok=true;logf("LUA measured: value size %d, tag at +%d, function pointer at +%d%s",sz,tag,fo,sz==8&&tag==4&&fo==16?" (standard)":" (NOT standard)");return true;}
// Find where a string object keeps its length and text, using a real string argument.
static bool measureStr(LS*L){
 for(TV*a=L->base;a<L->top;a=at(a,1)){if(tagOf(a)!=4)continue;uint8_t*s=(uint8_t*)ptrOf(a);if(!s||s[4]!=4)continue;
  for(int lo=8;lo<=24;lo+=4)for(int so=lo+4;so<=lo+12;so+=4){uint32_t n=*(uint32_t*)(s+lo);if(n<3||n>200)continue;bool ok=true;for(uint32_t i=0;i<n&&ok;i++){uint8_t c=s[so+i];ok=c>=9&&c<127;}if(ok&&s[so+n]==0){LY.slen=lo;LY.str=so;LY.strOk=true;logf("LUA measured: string length at +%d, text at +%d, example \"%.40s\"%s",lo,so,(char*)s+so,lo==12&&so==16?" (standard)":" (NOT standard)");return true;}}}
 return false;}
extern const char*volatile g_luaStep; extern "C" int g_luaPop;                          // bytes the game's script functions remove from the stack themselves (measured)
__attribute__((noinline)) static int callGame(CFn f,LS*L,bool learn=true){                              // works for either convention and keeps every register
 int r,d;__asm__ volatile("movl %%esp,%%ebx\n\tsubl $16,%%esp\n\tandl $-16,%%esp\n\tmovl %%esp,%%esi\n\tpushl %3\n\tcall *%2\n\tmovl %%esp,%%edx\n\tsubl %%esi,%%edx\n\taddl $4,%%edx\n\tmovl %%ebx,%%esp":"=a"(r),"=&d"(d):"D"(f),"c"(L):"ebx","esi","memory","cc");
 if(learn&&g_luaPop!=d){logf("LUA measured: script functions remove %d bytes themselves%s",d,d==0?" (cdecl)":d==4?" (stdcall)":" (UNEXPECTED)");g_luaPop=d;}return r;}
// Compile and run a chunk on a live state. Returns 1 ok, 0 script error, -1 no room. result=truthiness of the first returned value.
static int runChunk(LS*L,void*src,void*name,CFn loadstr,CFn pcallf,char*err,size_t en,bool*result){
 if(cnt(L->top,L->stack_last)<12)return -1;
 ptrdiff_t top=(uint8_t*)L->top-(uint8_t*)L->stack,base=(uint8_t*)L->base-(uint8_t*)L->stack;TV*o=L->top;
 memset((void*)o,0,2*LY.sz);ptrOf(o)=src;tagOf(o)=4;ptrOf(at(o,1))=name;tagOf(at(o,1))=4;L->base=L->ci->base=o;L->top=at(o,2);
 g_luaStep="compile";int n=callGame(loadstr,L);int rc=0;TV*first=at(L->top,-n);*result=false;
 if(n==1&&tagOf(first)==6){L->base=L->ci->base=first;g_luaStep="run";int m=callGame(pcallf,L);g_luaStep="results";TV*r=at(L->top,-m);
  if(m>=1&&tagOf(r)==1&&intOf(r)){rc=1;TV*q=at(r,1);*result=m>1&&tagOf(q)!=0&&!(tagOf(q)==1&&!intOf(q));}
  else{const char*s=m>1?tvStr(at(r,1)):nullptr;snprintf(err,en,"%s",s?s:"unknown error");}}
 else{const char*s=n>1?tvStr(at(first,1)):nullptr;snprintf(err,en,"compile: %s",s?s:"unknown error");}
 L->base=L->ci->base=(TV*)((uint8_t*)L->stack+base);L->top=(TV*)((uint8_t*)L->stack+top);g_luaStep="idle";return rc;}
