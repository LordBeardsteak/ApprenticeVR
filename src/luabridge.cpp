// Runs our script inside the game's own Lua 5.1. No code is patched and no code address is guessed: a few entries in the
// interpreter's read-only library table are redirected before the game registers them.
#include "luacore.h"
#include "shared.h"
#include <vector>
#include <string>
#include <map>
#include <set>
#ifndef VA_SHIFT
#define VA_SHIFT 0u                                                                // only the test build moves the addresses
#endif
struct Entry{uint32_t slot;const char*name;uint32_t fn;}; // VA of {name,function} pair in .rdata, checked before use
static const Entry E[]={{0xfa2bc8,"type",0x628aa0},{0xfa2bc0,"tostring",0x628fe0},{0xfa2bd0,"unpack",0x628e30},{0xfa2b90,"rawget",0x628940},{0xfa2b38,"error",0x628660},{0xfa2bb0,"setmetatable",0x628710},{0xfa2b50,"getmetatable",0x6286c0},{0xfa2bb8,"tonumber",0x628540},{0xfa2b20,"assert",0x628de0},{0xfa2b98,"rawset",0x628980},{0xfa2ba0,"select",0x628ec0},{0xfa2b70,"next",0x628ad0}};
static const int NE=sizeof E/sizeof*E;
static const uint32_t FN_LOADSTRING=0x628c10,FN_PCALL=0x628f40; static const Entry CHK[]={{0xfa2b68,"loadstring",FN_LOADSTRING},{0xfa2b78,"pcall",FN_PCALL}};
 static bool g_ok=false; static uint32_t g_calls=0,g_ticks=0,g_lastTickFrame=0; static DWORD g_thread=0; static bool g_multi=false;
static FakeStr*g_src=nullptr,*g_name=nullptr; static FILETIME g_mt; static bool g_inBoot=false; static DWORD g_nextTry=0,g_lastTickMs=0; static bool g_live=false;
Layout LY; const char*volatile g_luaStep="idle"; static bool g_off=false; static int g_checked=0;
static FakeStr*mkStr(const std::string&s){uint8_t*f=(uint8_t*)calloc(1,s.size()+64);f[4]=4;*(uint32_t*)(f+LY.slen)=(uint32_t)s.size();memcpy(f+LY.str,s.data(),s.size());return (FakeStr*)f;}
static bool loadSource(){char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\tfuvr.lua",g_dir);WIN32_FILE_ATTRIBUTE_DATA a;if(!GetFileAttributesExA(p,GetFileExInfoStandard,&a)){static bool w=false;if(!w)logf("LUA script missing: %s",p);w=true;return false;}
 if(g_src&&!CompareFileTime(&a.ftLastWriteTime,&g_mt))return false;FILE*f=fopen(p,"rb");if(!f)return false;std::string s;char b[4096];while(size_t n=fread(b,1,sizeof b,f))s.append(b,n);fclose(f);g_mt=a.ftLastWriteTime;g_src=mkStr(s);if(!g_name)g_name=mkStr("=tfuvr");logf("LUA script read, %u bytes",(unsigned)s.size());return true;}
// If anything goes wrong while our script is being started, come back here instead of taking the game down.
static void*g_jb[8]; static DWORD g_bootThread=0; static void*g_seh; static uint8_t g_snap[112];
#ifdef _WIN32
static void*fsGet(){void*p;__asm__("movl %%fs:0,%0":"=r"(p));return p;} static void fsSet(void*p){__asm__("movl %0,%%fs:0"::"r"(p));}
static uint16_t g_cw; static void fpSave(){__asm__("fnstcw %0":"=m"(g_cw));} static void fpBack(){__asm__("cld\n\tfninit\n\tfldcw %0"::"m"(g_cw));}
__attribute__((noreturn,noinline)) static void comeBack(){fsSet(g_seh);fpBack();__builtin_longjmp(g_jb,1);}
static void*g_cjb[8]; static volatile bool g_armed=false; static DWORD g_cthread=0,g_cesp=0; static void*g_cseh; char g_lastCall[48]="none";
__attribute__((noreturn,noinline)) static void comeBackCall(){fsSet(g_cseh);fpBack();__builtin_longjmp(g_cjb,1);}
const char*luaLastCall(){return g_lastCall;}
bool luaRescue(CONTEXT*c){
 if(g_armed&&GetCurrentThreadId()==g_cthread&&c->Esp<g_cesp){g_armed=false;c->Eip=(DWORD)(uintptr_t)comeBackCall;c->Esp=(c->Esp-256)&~15u;return true;}
 if(!g_inBoot||GetCurrentThreadId()!=g_bootThread)return false;logf("LUA start failed during '%s': the script is switched off, the game goes on without it",g_luaStep);c->Eip=(DWORD)(uintptr_t)comeBack;c->Esp=(c->Esp-256)&~15u;return true;}
#else
static void*fsGet(){return 0;} static void fpSave(){} static void*g_cjb[8]; static volatile bool g_armed=false; static DWORD g_cthread=0,g_cesp=0; static void*g_cseh; char g_lastCall[48]="none";
#endif
static int guarded(LS*L,void*src,void*name,char*err,size_t n,bool*res){
 g_bootThread=GetCurrentThreadId();g_seh=fsGet();fpSave();memcpy(g_snap,L,sizeof g_snap);LS*volatile keep=L;
 if(__builtin_setjmp(g_jb)){g_inBoot=false;g_off=true;LS*l=keep;LS*o=(LS*)g_snap;if(l->stack==o->stack&&l->base_ci==o->base_ci)memcpy(l,g_snap,sizeof g_snap);return -2;}
 g_inBoot=true;int rc=runChunk(L,src,name,(CFn)(FN_LOADSTRING+VA_SHIFT),(CFn)(FN_PCALL+VA_SHIFT),err,n,res);g_inBoot=false;return rc;}
static void dumpState(LS*L,const char*why){static int n=0;if(n++>=3)return;uint32_t*w=(uint32_t*)L;logf("LUA %s: L %08X %08X %08X %08X %08X %08X %08X %08X %08X",why,w[0],w[1],w[2],w[3],w[4],w[5],w[6],w[7],w[8]);if(!saneState(L))return;uint32_t*f=(uint32_t*)L->ci->func;logf("LUA slots from func: %08X %08X %08X %08X | %08X %08X %08X %08X | %08X %08X",f[0],f[1],f[2],f[3],f[4],f[5],f[6],f[7],f[8],f[9]);uint32_t*c=(uint32_t*)f[0];if(c&&!((uintptr_t)c&3))logf("LUA function object: %08X %08X %08X %08X %08X",c[0],c[1],c[2],c[3],c[4]);}
static void tryBoot(LS*L,CFn self){
 if(g_off||g_inBoot)return;
 if(!LY.ok){if(!measure(L,self)){static int n=0;if(n++==50)dumpState(L,"layout not recognised");return;}dumpState(L,"layout");}
 if(!LY.strOk){static int n=0;if(!measureStr(L)){if(n++==20000)dumpState(L,"no string seen");return;}}
 DWORD now=GetTickCount();static uint32_t asked=0;const bool due=(LONG)(now-g_nextTry)>=0;if((!due&&(!g_live||g_calls-asked<16))||!vrRunning()||g_calls<200)return;const bool stale=g_live&&g_frame-g_lastTickFrame>=3&&now-g_lastTickMs>150;static DWORD look=0;if(g_live&&!stale&&(LONG)(now-look)<0)return;asked=g_calls;   // the scripts of a new world load in one burst of calls and then may stay silent for long: ask within the burst
 g_nextTry=now+(g_live?25:1000);if(!saneState(L))return;
 char err[512]="";bool res=false;
 if(g_checked<2){static void*nm=mkStr("=check");static void*ch[2]={mkStr("return true"),mkStr("local a,b=0.5,0.25 local t={x=a+b} return t.x==0.75 and string.len('abc')==3")};
  while(g_checked<2){int rc=guarded(L,ch[g_checked],nm,err,sizeof err,&res);if(rc==-1)return;static int tries=0;if(rc==0&&tries++<30){if(tries==1)logf("LUA check %d not ready yet: %s",g_checked+1,err);return;}if(rc!=1||!res){logf("LUA check %d failed (%d) %s: script stays off",g_checked+1,rc,err);g_off=true;return;}g_checked++;logf("LUA check %d of 2 passed",g_checked);}}
 bool changed=false;if((LONG)(now-look)>=0){look=now+1000;changed=loadSource();}if(!g_src)return;if(!changed&&g_live&&!stale)return;
 // The game throws its script world away and builds a new one at a respawn, a load and after its options page. Ask, cheaply and often, whether a world
 // without our script is ready; until build 32 this was asked once a second and only after 90 pictures, and one respawn went 19 seconds without it.
 if(!changed){static void*nm=mkStr("=probe"),*ch=mkStr("local r=rawget(getfenv(0),'ronin') if not r or not r.OnUpdate or rawget(r.OnUpdate,'tfuvr') then return false end local G=getfenv(0) if rawget(G,'player') and rawget(G,'audio') and rawget(G,'edl') and rawget(G,'ui') then return true end local n=(rawget(r,'tfuvr_wait') or 0)+1 rawset(r,'tfuvr_wait',n) return n>40");
  g_nextTry=now+(g_live?25:200);if(guarded(L,ch,nm,err,sizeof err,&res)!=1||!res)return;res=false;g_nextTry=now+(g_live?100:1000);}
 if(g_live&&stale)logf("LUA the game made a new script world: %u ms and %u pictures without the mod",(unsigned)(now-g_lastTickMs),(unsigned)(g_frame-g_lastTickFrame));
 int rc=guarded(L,g_src,g_name,err,sizeof err,&res);
 static std::string last;if(rc==1){static bool said=false;if(!res&&!said){said=true;logf("LUA script ready, waiting for the game's own scripts to load");}if(res&&!g_live)logf("LUA script RUNNING in the game");g_live=res;if(res){g_lastTickFrame=g_frame;g_lastTickMs=now;}last.clear();}else if(rc==-1){static int n=0;if(n++<3)logf("LUA stack busy, trying again");}else if(rc==0&&last!=err){last=err;logf("LUA start error: %s",err);}}
// ---------------------------------------------------------------- calls from the script
SaberDraw g_saber; ZapDraw g_zap; MarkDraw g_mark; std::atomic<uint32_t> g_bodyHide{0},g_armSeen{0}; std::atomic<int> g_armGot{0}; V3 g_feet; std::mutex g_saberMx; static SaberSim g_sim; static std::mutex g_simMx; static double g_simT=0;
Pose saberNow(const ViewState&v,bool&live){std::lock_guard<std::mutex> l(g_simMx);double t=nowMs();float dt=g_simT?(float)((t-g_simT)*.001):0;g_simT=t;const Hands&h=v.h;
 bool two=g_twoHand&&h.valid[0];if(h.valid[1])g_sim.step(SaberSim::target(h.grip[1],h.grip[0],two,cfg),two,dt,cfg);live=g_sim.live&&h.valid[1];return g_sim.s;}
#include "steer.h"
static Steer g_steer; static std::mutex g_steerMx; static Base g_hand;static float headYaw(const Pose&h){V3 r=rot(h.q,{1,0,0});return atan2f(-r.z,r.x);}   // from the sideways axis: also right when looking straight down
float steerStick(float a,float&out){ViewState v=viewNow();std::lock_guard<std::mutex> l(g_steerMx);return g_steer.stick(a,wrapPi(g_hand.yaw+g_hand.hand*headYaw(v.head)),g_hand.hand,out);}
void steerIdle(){std::lock_guard<std::mutex> l(g_steerMx);g_steer.idle();}
static Pose g_sp; static bool g_spLive=false; static float g_yaw=0; static bool g_yawSet=false; static uint32_t g_reqId=0; static float g_dt=.033f; static int g_glance=0; float cfgGet(const char*);
static void pv(LS*L,V3 v){pushN(L,v.x);pushN(L,v.y);pushN(L,v.z);}
static V3 av(LS*L,int i){return {numOf(at(L->base,i)),numOf(at(L->base,i+1)),numOf(at(L->base,i+2))};}
static ViewState g_vs; std::atomic<bool> g_canCharge{true}; QtePad g_qte; std::mutex g_qteMx; std::atomic<int> g_qteOn{0}; std::atomic<uint32_t> g_qteAt{0};
// ---- one protected call into the game: vr(20, name, f, ...) == f(...). A fault inside f is contained, named, and f is not used again.
static std::set<std::string> g_bad; static std::map<uint32_t,std::string> g_fnMap;
static int safeCall(LS*L){
 TV*f=at(L->base,3);const char*nm=tvStr(at(L->base,2));if(cnt(L->base,L->top)<4||!nm||tagOf(f)!=6)return 0;uint8_t*cl=(uint8_t*)ptrOf(f);if(!cl[6])return 0;if(!g_bad.empty()&&g_bad.count(nm))return 0;
 snprintf(g_lastCall,sizeof g_lastCall,"%s",nm);static ptrdiff_t fo,bo,to,co;static uint8_t snap[112];static LS*keep;static uint8_t*st;
 st=(uint8_t*)L->stack;fo=(uint8_t*)L->ci->func-st;bo=(uint8_t*)L->base-st;to=(uint8_t*)L->top-st;co=(uint8_t*)L->ci-(uint8_t*)L->base_ci;memcpy(snap,L,sizeof snap);keep=L;g_cthread=GetCurrentThreadId();g_cseh=fsGet();fpSave();
 if(__builtin_setjmp(g_cjb)){LS*l=keep;if(l->stack==((LS*)snap)->stack&&l->base_ci==((LS*)snap)->base_ci)memcpy(l,snap,sizeof snap);uint8_t*k=(uint8_t*)l->stack;l->ci=(CI*)((uint8_t*)l->base_ci+co);l->ci->func=(TV*)(k+fo);l->base=l->ci->base=(TV*)(k+bo);l->top=(TV*)(k+to);g_bad.insert(g_lastCall);logf("CONTAINED a crash inside %s: that function is now switched off, the game goes on",g_lastCall);return 0;}
 g_cesp=(DWORD)(uintptr_t)__builtin_frame_address(0);g_armed=true;
 ptrdiff_t myfo=fo,mybo=bo;L->ci->func=f;L->base=L->ci->base=at(f,1);int r=callGame(*(CFn*)(cl+16),L,false);g_armed=false;
 uint8_t*k=(uint8_t*)L->stack;L->ci->func=(TV*)(k+myfo);L->base=L->ci->base=(TV*)(k+mybo);return r;}
bool luaName(uint32_t a,char*o,int n){auto i=g_fnMap.upper_bound(a);if(i==g_fnMap.begin())return false;--i;if(a-i->first>0x1800)return false;snprintf(o,n," (after start of script function %s +%X)",i->second.c_str(),(unsigned)(a-i->first));return true;}
static int api(LS*L){
 int n=cnt(L->base,L->top);TV*a=L->base;int op=(int)numOf(at(a,1));if(op==20)return safeCall(L);auto num=[&](int i){return i<n&&tagOf(at(a,i))==3?numOf(at(a,i)):0.f;};TV*t0=L->top;
 switch(op){
 case 1:{const char*s=n>2?tvStr(at(a,2)):nullptr;if(s)logf("GAME %.900s",s);break;}
 case 2:{ // tick(dt, feet)
  g_ticks++;g_lastTickFrame=g_frame;g_lastTickMs=GetTickCount();DWORD th=GetCurrentThreadId();if(!g_thread)g_thread=th;else if(th!=g_thread&&!g_multi){g_multi=true;logf("LUA tick moved to another thread");}
  float dt=clampf(num(2),0,.1f);V3 feet=av(L,3);g_feet=feet;g_dt=dt;g_vs=viewNow();bool A=g_modeA;if(!g_yawSet){g_yaw=atan2f(g_engineFwd.x,g_engineFwd.z);g_yawSet=true;}
  const bool keep=num(6)>.5f;   // while the player plays, only he turns his view: not a scene, a blast or a fall that takes the game's camera away for a moment
  if(keep&&!A&&cfg.firstPerson){static uint32_t n=0,f=0;if(n<40&&g_frame-f>30){n++;logf("VIEW the game's camera went its own way (it looks %.0f deg elsewhere), the player keeps his own",wrapPi(g_base.yaw-g_yaw)*57.3f);}f=g_frame;}
  float y0=g_yaw;if(A||keep)g_yaw+=g_turn.exchange(0)*g_base.hand*(float)M_PI/180;else{g_turn=0;g_yaw=g_base.yaw;}
  g_hand.yaw=g_yaw;g_hand.scale=1/cfg.worldScale;g_hand.hand=g_base.hand;g_hand.origin=feet+V3{0,cfg.eyeHeight+(g_who==1?cfg.vaderTall:0),0};g_hand.origin=g_hand.pos({cfg.camX,cfg.camY,cfg.camZ});
  bool two=g_twoHand&&g_vs.h.valid[0];g_sp=saberNow(g_vs,g_spLive);
  if(g_spLive){const V3 b=rot(g_sp.q,{0,0,1}),f0=rot(g_vs.head.q,{0,0,1}),f=norm(V3{f0.x,0,f0.z}),m=g_sp.p+b*.55f-g_vs.head.p;const float a=dot(b,f),z=dot(m,f),side=len(m-f*z-V3{0,m.y,0});static int hold=0;static bool was=false;if(two!=was){was=two;hold=0;}   // blade held across the body, still, in front
   const bool in=two?true:fabsf(a)<(hold>3?.8f:.68f)&&z>.1f&&z<1.f&&side<(hold>3?.6f:.45f)&&m.y>-.75f&&m.y<.35f&&len(g_vs.h.vel[1])<(hold>3?2.f:1.2f);   // both hands on the hilt: the widest guard there is, however the blade is held or moved
   hold=in?hold+1:0;if(two||hold>3)g_guardFrame=g_frame.load();}
(void)dt;
  pushB(L,g_vs.tracking);pushN(L,(float)(int)g_force);pushB(L,A);pushB(L,g_menuOpen);pushB(L,two);pushB(L,g_flat!=0);pushB(L,fabsf(g_yaw-y0)>.15f);pushN(L,g_yaw-y0);break;}
 case 3:{ // camera request -> eye, look-at point, vertical fov wide enough for both lenses
  Base b=g_hand;V3 h=g_vs.head.p;if(!cfg.firstPerson)b.origin=b.pos({0,.35f,-2.4f});V3 e=b.pos(h),f=b.dir(rot(g_vs.head.q,{0,0,1}));
  if(cfg.firstPerson){std::lock_guard<std::mutex> l(g_steerMx);g_steer.view=wrapPi(b.yaw+b.hand*headYaw(g_vs.head));g_steer.hand=b.hand;V3 c=g_steer.camera();if(len(V3{c.x-e.x,0,c.z-e.z})<3.f){e.x=c.x;e.z=c.z;}}   // behind the character, see steer.h
  camPush({e,b,++g_reqId});
  // The game only draws its hilt when its camera sees the hip. Right after a level starts, let that camera glance down for a few steps so the hilt model can be picked up; the picture itself keeps the player's own view.
  bool glance=false;{std::lock_guard<std::mutex> l(g_saberMx);glance=cfg.gameHilt&&cfg.firstPerson&&!g_flat&&g_glance>0&&g_partCount==0&&g_saber.on&&len(g_saber.weapon)>.5f;}if(glance){int k=g_glance--;glance=k>228||(k<=150&&k>138)||(k>0&&k<=12);if(k==240||k==150||k==12)logf("SABER glancing at the hip for the game's hilt");if(glance){float y=headYaw(g_vs.head);f=b.dir(norm(V3{sinf(y)*.55f,-.83f,cosf(y)*.55f}));}}
  float m=0;for(auto&v:g_vs.fov)m=fmaxf(m,fmaxf(v.u,-v.d));pv(L,e);pv(L,e+f*10);pushN(L,glance?125:clampf(2*atanf(m*1.12f*g_fovMul)*180/(float)M_PI,60,140));break;}
 case 4:{int k=num(2)>.5f;const Pose&p=k?g_vs.h.grip[1]:g_vs.h.grip[0];Q4 q=(k?g_vs.h.aim[1]:g_vs.h.aim[0]).q;pushB(L,g_vs.h.valid[k]);pv(L,g_hand.pos(p.p));pv(L,g_hand.dir(rot(q,{0,0,1})));pv(L,g_hand.dir(rot(q,{0,1,0})));pv(L,g_hand.dir(g_vs.h.vel[k])*g_hand.scale);break;}
 case 5:{const Pose&s=g_sp;pushB(L,g_spLive);pv(L,g_hand.pos(s.p));pv(L,g_hand.dir(rot(s.q,{1,0,0})));pv(L,g_hand.dir(rot(s.q,{0,1,0})));pv(L,g_hand.dir(rot(s.q,{0,0,1})));pushN(L,cfg.sabLength*g_hand.scale);break;}
 case 6:{const char*s=n>2?tvStr(at(a,2)):nullptr;pushN(L,s?cfgGet(s):0);break;}
 case 7:vrHaptic((int)num(2),num(3),num(4));break;
 case 9:{std::lock_guard<std::mutex> l(g_saberMx);SaberDraw&w=g_saber;w.on=num(2)>.5f;w.weapon=av(L,3);w.axis=(int)num(6);w.flip=num(7)>.5f;w.frame=g_frame;w.seq++;break;} // saber in the hand; the game's own one is at this place
 case 25:{const V3 f=rot(g_vs.head.q,{0,0,1}),fl=norm(V3{f.x,0,f.z}),r{fl.z,0,-fl.x};pv(L,g_hand.dir(f));static V3 kept;const V3 now=g_vs.head.p+r*-.17f+V3{0,-.24f,0};const float m=num(2);if(m>1.5f)kept=now;pv(L,g_hand.pos(m>.5f?kept:now));break;}   // 2: remember this shoulder, 1: the remembered one, so looking around does not move what is held   // where the eyes look, and the left shoulder
 case 26:{std::lock_guard<std::mutex> l(g_saberMx);g_mark.at=av(L,2);g_mark.h=num(5);g_mark.w=num(6);g_mark.frame=g_frame;break;}
 case 28:pushB(L,g_bladeOn.load());break;   // is the blade switched on
 case 27:if(num(2)>.5f)g_bodyHide=g_frame.load();pushN(L,(float)g_frame.load());pushB(L,g_armSeen&&g_frame-g_armSeen<3);pushN(L,(float)g_armGot.load());break;   // the body stays unseen; was it drawn just now, how much of it is known
 case 30:pushN(L,(float)g_uiCount.load());break;   // how many pieces of the game's interface were in the last picture
 case 31:g_hudGone=g_frame.load();break;           // leave the interface out of the picture
 case 32:{static V3 at;static float play=0;if(num(2)>.5f){at=av(L,3);play=num(6);}else{pv(L,at);pushN(L,play);}break;}   // where and how long the player has been playing: outlives a reload of the game's scripts
 case 10:{std::lock_guard<std::mutex> l(g_saberMx);g_zap.on=num(2)>.5f;g_zap.to=av(L,3);g_zap.frame=g_frame;break;}
 case 11:{std::lock_guard<std::mutex> l(g_steerMx);Steer&q=g_steer;float body=atan2f(num(6),num(7));bool turn=q.see(num(2),av(L,3),body);const float D=57.3f; // -> turn the body?, wanted direction
  static float t=0,ls=0;static int fine=0,burst=0;if(q.on){t+=num(2);ls+=num(2);if(ls>25){ls=0;fine=0;}bool odd=q.held>.5f&&q.calm>.35f&&q.speed>3&&fabsf(wrapPi(q.vel-q.want))>.35f;if(odd&&burst<=0&&fine>=60)burst=30;   // 60 steps every 25 s, and whenever it goes wrong
   if(q.speed>.3f&&(fine<60||burst>0)){fine++;burst--;logf("STEP wanted %.0f went %.0f body %.0f stick %.0f given %.0f camera %.0f line %.0f speed %.1f%s%s",q.want*D,q.vel*D,body*D,q.th*D,q.used*D,q.view*D,q.nC>2?q.line(q.last,q.C[1])*D:0,q.speed,q.braking?" STOPPING":turn?" turned":"",odd?" ODD":"");}}
  if(t>4&&q.n>15){t=0;logf("WALK off course %.1f deg on average, worst %.0f (%d steps) | stops to turn %d",q.sum/q.n*D,q.worst*D,q.n,q.brakes);q.sum=q.worst=0;q.n=0;}
  pushB(L,turn);pushN(L,sinf(q.want));pushN(L,cosf(q.want));break;}
 case 12:{float y=g_vs.h.sy[0];float t=g_vs.h.trig[0];pushN(L,y>.25f&&y>fabsf(g_vs.h.sx[0])*.7f?y:0);pushN(L,t>.1f?(t-.1f)/.9f:0);g_heldPos=av(L,2);g_heldFrame=g_frame.load();if(num(5)>.5)g_personFrame=g_frame.load();{const float y=num(6);g_heldMid=y>.2f&&y<2.5f?y:.95f;}break;}
 case 15:g_holdView=(int)num(2);break;
 case 21:g_armed=false;break;
 case 22:{const char*s=n>3?tvStr(at(a,2)):nullptr;TV*f=at(a,3);if(s&&tagOf(f)==6&&((uint8_t*)ptrOf(f))[6])g_fnMap[*(uint32_t*)((uint8_t*)ptrOf(f)+16)]=s;break;}
 case 23:pushB(L,n>2&&tagOf(at(a,2))==6&&((uint8_t*)ptrOf(at(a,2)))[6]!=0);break;
 case 24:{char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\logs\\game_functions.txt",g_dir);FILE*o=fopen(p,"w");if(o){for(auto&k:g_fnMap)fprintf(o,"%08X %s\n",k.first,k.second.c_str());fclose(o);}logf("LUA %u game functions listed",(unsigned)g_fnMap.size());break;}
 case 33:g_yaw=num(2);g_yawSet=true;break;   // after a scene with its own camera: look where the player stands facing
 case 35:pushN(L,(float)g_worldDraws.load());break;   // how many pieces of the world were in the last picture
 case 34:g_who=(int)num(2);break;
 case 36:{std::lock_guard<std::mutex> l(g_qteMx);g_qte.btn=(int)num(2);g_qte.lx=num(3);g_qte.grip=num(4)>.5f;g_qte.at=GetTickCount();pushB(L,GetTickCount()-g_qte.his<700);break;}   // a button prompt answered by the mod
 case 39:g_canCharge=num(2)>.5f;break;
 case 38:{std::lock_guard<std::mutex> l(g_qteMx);g_qte.rx=num(2);g_qte.ry=num(3);g_qte.lesson=GetTickCount();break;}   // the training room: the hand moves what the sticks should
 case 37:g_qteOn=(int)num(2);g_qteAt=GetTickCount();break;   // a prompt is running: 1 buttons, 2 both sticks
 case 8:if(num(3)<.5f)g_yaw=num(2);g_yawSet=true;g_glance=240;g_newPlayer=true;break;
 }
 return cnt(t0,L->top);}
extern "C" { int g_luaPop=-1; __attribute__((used)) CFn g_luaOrig[12]; int luaHook(LS*L,int i); }
static CFn thunk(int i);
int luaHook(LS*L,int i){                                                            // -1 = pass the call on to the game
 if(i==0&&LY.ok&&g_luaPop>=0&&L->base<L->top&&tagOf(L->base)==3&&numOf(L->base)==LUA_MAGIC&&cnt(L->base,L->top)>1)return api(L);
 g_calls++;tryBoot(L,thunk(i));return -1;}
#ifdef _WIN32
#define US "_"
#else
#define US ""
#endif
template<int I> __attribute__((naked)) static int hook(LS*){__asm__("pushl %0\n\tpushl 8(%%esp)\n\tcall " US "luaHook\n\taddl $8,%%esp\n\tcmpl $-1,%%eax\n\tje 1f\n\tcmpl $4," US "g_luaPop\n\tje 2f\n\tret\n2:\tret $4\n1:\tjmp *(" US "g_luaOrig+%c1)"::"i"(I),"i"(I*4));}
static const CFn TH[NE]={hook<0>,hook<1>,hook<2>,hook<3>,hook<4>,hook<5>,hook<6>,hook<7>,hook<8>,hook<9>,hook<10>,hook<11>};static CFn thunk(int i){return TH[i];}
void luaInstall(){
 BYTE*b=VA_SHIFT?(BYTE*)(0x400000+VA_SHIFT):(BYTE*)GetModuleHandleA(0);auto nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);if((uintptr_t)b!=0x400000+VA_SHIFT||nt->FileHeader.TimeDateStamp!=1266018963||nt->OptionalHeader.SizeOfImage!=0x36A0000){logf("HOOK Lua NOT AVAILABLE: different game version");return;}
 auto good=[&](const Entry&e){uint32_t*s=(uint32_t*)(e.slot+VA_SHIFT);return s[1]==e.fn+VA_SHIFT&&s[0]>0xf34000+VA_SHIFT&&s[0]<0x10d4000+VA_SHIFT&&!strcmp((char*)s[0],e.name);};
 for(auto&e:CHK)if(!good(e)){logf("HOOK Lua NOT AVAILABLE: %s entry differs",e.name);return;}
 int k=0;for(int i=0;i<NE;i++){if(!good(E[i])){logf("HOOK Lua %s entry differs",E[i].name);continue;}uint32_t*s=(uint32_t*)(E[i].slot+VA_SHIFT);g_luaOrig[i]=(CFn)s[1];DWORD o;VirtualProtect(s,8,PAGE_READWRITE,&o);s[1]=(uint32_t)TH[i];VirtualProtect(s,8,o,&o);k++;}
 g_ok=k==NE;logf("HOOK Lua library entries %s (%d of %d)",g_ok?"READY":"PARTIAL",k,NE);}
void luaStats(char*o,int n){static uint32_t c=0,t=0;snprintf(o,n,"lua calls=%u ticks=%u %s force=%d",g_calls-c,g_ticks-t,g_off?"OFF":g_live?"RUNNING":"waiting",(int)g_force);c=g_calls;t=g_ticks;}
