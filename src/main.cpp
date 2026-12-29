// Loader glue: log, settings file, controller emulation, in-headset menu.
#include "shared.h"
#include "steer.h"
#include <vector>
#include <stdarg.h>
#include <time.h>
char g_dir[MAX_PATH]; static FILE*g_log; static CRITICAL_SECTION g_cs;
void logf(const char*fmt,...){if(!g_log)return;EnterCriticalSection(&g_cs);SYSTEMTIME t;GetLocalTime(&t);fprintf(g_log,"%02d:%02d:%02d.%03d ",t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);va_list a;va_start(a,fmt);vfprintf(g_log,fmt,a);va_end(a);fputc('\n',g_log);fflush(g_log);LeaveCriticalSection(&g_cs);}
bool luaRescue(CONTEXT*c); bool luaName(uint32_t,char*,int); const char*luaLastCall();
static void where(DWORD a,char*o,int n){HMODULE m=0;char nm[MAX_PATH]="?";GetModuleHandleExA(6,(LPCSTR)(uintptr_t)a,&m);if(m)GetModuleFileNameA(m,nm,MAX_PATH);char*b=strrchr(nm,'\\');int k=snprintf(o,n,"%s+%X",m?(b?b+1:nm):"no module",(unsigned)(a-(DWORD)(uintptr_t)m));if(m==GetModuleHandleA(0)&&k>0&&k<n)luaName(a,o+k,n-k);}
static LONG CALLBACK onCrash(EXCEPTION_POINTERS*e){static int n=0;DWORD c=e->ExceptionRecord->ExceptionCode;if(c!=0xC0000005&&c!=0xC000001D&&c!=0xC0000094&&c!=0xC00000FD&&c!=0xC0000096)return EXCEPTION_CONTINUE_SEARCH;CONTEXT*x=e->ContextRecord;
 if(n++<6){char w[MAX_PATH+160];logf("last script call: %s",luaLastCall());where(x->Eip,w,sizeof w);logf("EXCEPTION %08X at %s %s %08X | eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X",(unsigned)c,w,e->ExceptionRecord->NumberParameters>1?(e->ExceptionRecord->ExceptionInformation[0]==8?"executing":e->ExceptionRecord->ExceptionInformation[0]?"writing":"reading"):"",(unsigned)(e->ExceptionRecord->NumberParameters>1?e->ExceptionRecord->ExceptionInformation[1]:0),x->Eax,x->Ebx,x->Ecx,x->Edx,x->Esi,x->Edi,x->Ebp,x->Esp);
  int k=0;DWORD*s=(DWORD*)(uintptr_t)(x->Esp&~3u);for(int i=0;i<400&&k<14;i++){if(IsBadReadPtr(s+i,4))break;DWORD v=s[i];MEMORY_BASIC_INFORMATION q;if(v<0x401000||!VirtualQuery((void*)(uintptr_t)v,&q,sizeof q)||q.Type!=MEM_IMAGE||!(q.Protect&0xF0))continue;where(v,w,sizeof w);logf("   trail %s",w);k++;}}
 if(luaRescue(x))return EXCEPTION_CONTINUE_EXECUTION;return EXCEPTION_CONTINUE_SEARCH;}
// Called by the headset thread, which goes on when the game stops. After 4 seconds without a new picture it writes down where the game stands, a few times
// over, so a freeze or a start that never gets going can be explained from the log.
#include <tlhelp32.h>
DWORD g_mainThread=0; std::atomic<DWORD> g_drawThread{0}; std::atomic<const char*> g_stage{"before the first picture"};
static void leftovers(){HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return;PROCESSENTRY32 p;p.dwSize=sizeof p;int n=0;for(BOOL ok=Process32First(s,&p);ok;ok=Process32Next(s,&p))if(!_stricmp(p.szExeFile,"SWTFU.exe")&&p.th32ProcessID!=GetCurrentProcessId()){n++;logf("LEFTOVER another SWTFU.exe is still running (number %u, %u threads)",(unsigned)p.th32ProcessID,(unsigned)p.cntThreads);}CloseHandle(s);if(!n)logf("LEFTOVER none: this is the only copy of the game");}
static void spot(const char*who,DWORD id){
 if(!id||id==GetCurrentThreadId())return;HANDLE t=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,id);if(!t){logf("STUCK %s: thread gone",who);return;}
 static DWORD st[600];int n=0;CONTEXT c;memset(&c,0,sizeof c);c.ContextFlags=CONTEXT_CONTROL;bool ok=false;if(SuspendThread(t)!=(DWORD)-1){ok=GetThreadContext(t,&c);MEMORY_BASIC_INFORMATION q;if(ok&&VirtualQuery((void*)(uintptr_t)c.Esp,&q,sizeof q)&&q.State==MEM_COMMIT){size_t left=((BYTE*)q.BaseAddress+q.RegionSize-(BYTE*)(uintptr_t)c.Esp)/4;n=(int)(left<600?left:600);memcpy(st,(void*)(uintptr_t)c.Esp,n*4);}ResumeThread(t);}   // nothing but copying while it is held
 FILETIME a,b,k,u;double cpu=0;if(GetThreadTimes(t,&a,&b,&k,&u))cpu=((((ULONGLONG)k.dwHighDateTime<<32)+k.dwLowDateTime)+(((ULONGLONG)u.dwHighDateTime<<32)+u.dwLowDateTime))/1e7;CloseHandle(t);if(!ok)return;
 char w[MAX_PATH+160],l[900];int o=0;where(c.Eip,w,sizeof w);o=snprintf(l,sizeof l,"%s",w);int m=0;for(int i=0;i<n&&m<12&&o<780;i++){MEMORY_BASIC_INFORMATION q;if(st[i]<0x401000||!VirtualQuery((void*)(uintptr_t)st[i],&q,sizeof q)||q.Type!=MEM_IMAGE||!(q.Protect&0xF0))continue;where(st[i],w,120);o+=snprintf(l+o,sizeof l-o," < %s",w);m++;}
 logf("STUCK %s (%.1f s of work so far): %s",who,cpu,l);}
void stuckWatch(){static uint32_t f=~0u;static double t0=0,next=4000;static int total=0;static bool told=false;const double t=nowMs();const uint32_t n=g_frame;
 if(n!=f||!t0){if(told)logf("STUCK over: the game draws again after %.1f s",(t-t0)*.001);told=false;f=n;t0=t;next=4000;return;}
 if(t-t0<next||total>=24)return;next*=2;total++;told=true;logf("STUCK no new picture for %.0f s, last known step: %s",(t-t0)*.001,g_stage.load());if(total==1)leftovers();spot("game",g_mainThread);if(g_drawThread!=g_mainThread)spot("drawing",g_drawThread);}
void logSessionFacts(){static bool d=false;if(d)return;d=true;BYTE*b=(BYTE*)GetModuleHandleA(0);auto nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);bool ok=nt->FileHeader.TimeDateStamp==1266018963&&nt->OptionalHeader.SizeOfImage==0x36A0000;logf("EXE stamp=%u size=%X -> %s",(unsigned)nt->FileHeader.TimeDateStamp,(unsigned)nt->OptionalHeader.SizeOfImage,ok?"KNOWN VERSION":"UNKNOWN VERSION");inputInstall();}
// ---------------------------------------------------------------- settings
struct Item{const char*key,*label;float*f;int*b;float def,lo,hi,step;int grp;int cmd;};
static std::vector<Item>&items(){static std::vector<Item> v;if(v.empty()){v.push_back({"@recenter","Recenter view",0,0,0,0,0,0,-1,1});v.push_back({"@charge","Put it where my left hand is",0,0,0,0,0,0,-1,3});
#define X(k,l,d) v.push_back({#k,l,0,&cfg.k,(float)d,0,1,1,-1,0});
 TOGGLES(X)
#undef X
#define X(k,l,d,a,b,s,g) v.push_back({#k,l,&cfg.k,0,d,a,b,s,g,0});
 SETTINGS(X)
#undef X
 v.push_back({"@reset","Reset all settings",0,0,0,0,0,0,7,2});}return v;}
void cfgLoad(){static bool once=false;if(once)return;once=true;char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\settings.ini",g_dir);for(auto&i:items()){if(i.cmd)continue;char d[32],o[64];snprintf(d,32,"%g",i.def);GetPrivateProfileStringA("tfuvr",i.key,d,o,64,p);float v=clampf((float)atof(o),i.lo,i.hi);if(i.f)*i.f=v;else *i.b=v>.5f;}logf("SETTINGS loaded %s",p);}
void cfgSave(){char p[MAX_PATH],o[64];snprintf(p,MAX_PATH,"%s\\settings.ini",g_dir);for(auto&i:items()){if(i.cmd)continue;snprintf(o,64,"%g",i.f?*i.f:(float)*i.b);WritePrivateProfileStringA("tfuvr",i.key,o,p);}}
float cfgGet(const char*k){for(auto&i:items())if(!i.cmd&&!strcmp(i.key,k))return i.f?*i.f:(float)*i.b;return 0;}
// ---------------------------------------------------------------- menu
std::atomic<bool> g_menuOpen{false}; static std::mutex g_menuMx;
#include "menu.h"
// ---------------------------------------------------------------- controller emulation
struct XPad{DWORD pk;WORD b;BYTE lt,rt;SHORT lx,ly,rx,ry;}; typedef DWORD(WINAPI*FGet)(DWORD,XPad*);typedef DWORD(WINAPI*FSet)(DWORD,WORD*);typedef DWORD(WINAPI*FCap)(DWORD,DWORD,BYTE*);
static FGet oGet;static FSet oSet;static FCap oCap;static std::mutex g_padMx;static PadOut g_pad;static uint32_t g_getN=0,g_capSeen=0; std::atomic<int> g_force{0}; std::atomic<bool> g_bladeOn{true}; std::atomic<uint32_t> g_guardFrame{0}; std::atomic<bool> g_twoHand{false}; std::atomic<uint32_t> g_heldFrame{0}; V3 g_heldPos; std::atomic<int> g_holdView{0}; std::atomic<float> g_fovMul{1}; std::atomic<float> g_turn{0};
static DWORD WINAPI hGet(DWORD i,XPad*s){if(g_getN++==0)logf("INPUT the game reads XInput");DWORD r=oGet?oGet(i,s):1167;if(i||!s)return r;if(!vrRunning()){if(r&&!vrTried()){memset(s,0,16);return 0;}return r;}static DWORD pk=1;PadOut p;{std::lock_guard<std::mutex> l(g_padMx);p=g_pad;}XPad z{};if(r==0)z=*s;z.pk=++pk;z.b|=p.btn;if(p.lt)z.lt=p.lt;if(p.rt)z.rt=p.rt;if(p.lx||p.ly)z.lx=p.lx,z.ly=p.ly;if(p.rx||p.ry)z.rx=p.rx,z.ry=p.ry;*s=z;return 0;}
static DWORD WINAPI hSet(DWORD i,WORD*v){if(i==0&&vrRunning()&&v){float a=(v[0]>v[1]?v[0]:v[1])/65535.f;if(a>.05f){vrHaptic(0,a*.6f,.05f);vrHaptic(1,a*.6f,.05f);}return 0;}return oSet?oSet(i,v):1167;}
static DWORD WINAPI hCap(DWORD i,DWORD f,BYTE*c){g_capSeen++;DWORD r=oCap?oCap(i,f,c):1167;if(r&&i==0&&(vrRunning()||!vrTried())&&c){memset(c,0,20);c[0]=1;c[1]=1;*(WORD*)(c+4)=0xF3FF;c[6]=c[7]=255;memset(c+8,255,12);return 0;}return r;}
// ---------------------------------------------------------------- the launcher's settings, answered for VR without changing them
typedef char*(*FStr)(const char*,char*,unsigned,const char*,bool);typedef double(*FNum)(const char*,double,bool);typedef bool(*FAct)();static FStr oStr;static FNum oNum;static FAct oAct;
static void vrPicture(int&w,int&h){static int H=0;if(!H){cfgLoad();H=((int)cfg.picHeight)&~7;}h=H;w=(H*16/9)&~7;}
static char*hStr(const char*n,char*o,unsigned z,const char*d,bool b){char*r=oStr(n,o,z,d,b);const char*was=o&&z?o:"?";static int k=0;bool ov=n&&!strcmp(n,"IsKBAndMouse")&&o&&z>5;if(k++<80)logf("CONFIG %s = %s%s",n?n:"?",was,ov?" -> FALSE (controller mode for VR)":"");if(ov)strcpy(o,"FALSE");return r;}
static double hNum(const char*n,double d,bool b){double r=oNum(n,d,b),v=r;int w,h;if(n){vrPicture(w,h);if(!strcmp(n,"VideoWidth"))v=w;else if(!strcmp(n,"VideoHeight"))v=h;else if(!strcmp(n,"VideoWindowed"))v=1;}static int k=0;if(k++<80)logf("CONFIG %s = %g%s",n?n:"?",r,v!=r?" -> changed for VR":"");if(v!=r)logf("CONFIG %s now %g",n,v);return v;}
static bool hAct(){return true;}                                             // keep running when Virtual Desktop has the focus
static int iat(const char*dll,const char*fn,int ord,void*h,void**o){BYTE*b=(BYTE*)GetModuleHandleA(0);auto nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);auto&dd=nt->OptionalHeader.DataDirectory[1];if(!dd.VirtualAddress)return 0;
 for(auto d=(IMAGE_IMPORT_DESCRIPTOR*)(b+dd.VirtualAddress);d->Name;d++){if(_stricmp((char*)b+d->Name,dll)||!d->OriginalFirstThunk)continue;auto nm=(DWORD*)(b+d->OriginalFirstThunk);auto at=(void**)(b+d->FirstThunk);for(;*nm;nm++,at++){bool hit=*nm&0x80000000?(ord&&(int)(*nm&0xffff)==ord):(fn&&!strcmp((char*)b+*nm+2,fn));if(!hit)continue;if(*at==h)return 2;*o=*at;DWORD p;VirtualProtect(at,4,PAGE_READWRITE,&p);*at=h;VirtualProtect(at,4,p,&p);return 1;}}return 0;}
int iatHook(const char*dll,const char*fn,void*h,void**o){return iat(dll,fn,0,h,o);}
void inputStats(char*o,int n){static uint32_t g=0;snprintf(o,n,"pad reads=%u caps=%u",(unsigned)(g_getN-g),(unsigned)g_capSeen);g=g_getN;}
// Opening logos: the video is opened as usual and moved straight to its last frames, so the game sees it end by itself.
struct BinkTop{DWORD w,h,frames,frame;}; typedef BinkTop*(WINAPI*FBOpen)(const char*,DWORD);typedef void(WINAPI*FBGoto)(BinkTop*,DWORD,int); static FBOpen oBOpen;
static BinkTop*WINAPI hBOpen(const char*n,DWORD f){
 BinkTop*b=oBOpen(n,f);bool file=(f&0x00800000)!=0;char s[160]="";DWORD sz=0;if(file)sz=GetFileSize((HANDLE)n,nullptr);else if(n&&!(f&0x04000000)&&!IsBadStringPtrA(n,150))snprintf(s,sizeof s,"%.150s",n);
 char l[160];int i=0;for(;s[i];i++)l[i]=(char)tolower((unsigned char)s[i]);l[i]=0;bool logo=strstr(l,"aspyr")||strstr(l,"theway")||strstr(l,"goldguy")||sz==6417900||sz==2873212||(sz>20900000&&sz<21010000);
 static FBGoto go=nullptr;if(!go)go=(FBGoto)GetProcAddress(GetModuleHandleA("binkw32.dll"),"_BinkGoto@12");bool did=false;if(b&&logo&&cfg.skipIntro&&go&&b->frames>4&&b->frames<100000&&b->frame<=1){go(b,b->frames-1,0);did=true;}
 static int k=0;if(k++<60)logf("VIDEO %s%s%u flags %X frames %u%s",s,file?"file of size ":" ",(unsigned)sz,(unsigned)f,b?(unsigned)b->frames:0,!b?" -> did not open":did?" -> opening logo, skipped":"");return b;}
void inputInstall(){static int pass=0;{int v=iat("binkw32.dll","_BinkOpen@8",0,(void*)hBOpen,(void**)&oBOpen);static int was=-1;if(v!=was){was=v;logf("HOOK video player (1=placed 2=still there 0=missing): %d",v);}}pass++;int r[6];r[0]=iat("XINPUT1_3.dll","XInputGetState",2,(void*)hGet,(void**)&oGet);r[1]=iat("XINPUT1_3.dll","XInputSetState",3,(void*)hSet,(void**)&oSet);r[2]=iat("XINPUT1_3.dll","XInputGetCapabilities",4,(void*)hCap,(void**)&oCap);
 r[3]=iat("AWL_Release.dll","?GetConfigString@Win@Aspyr@@YAPADPBDPADI0_N@Z",0,(void*)hStr,(void**)&oStr);r[4]=iat("AWL_Release.dll","?GetConfigNumber@Win@Aspyr@@YANPBDN_N@Z",0,(void*)hNum,(void**)&oNum);r[5]=iat("AWL_Release.dll","?IsActive@Win@Aspyr@@YA_NXZ",0,(void*)hAct,(void**)&oAct);
 logf("HOOK pass %d (1=placed 2=still there 0=missing): pad %d%d%d config %d%d active %d",pass,r[0],r[1],r[2],r[3],r[4],r[5]);}
void inputUpdate(float dt){
 static bool chord=false,snapped=false,wasOpen=false;static float pushT=0,cool=0,clkT[2]={};ViewState v=viewNow();const Hands&h=v.h;PadOut p;if(!v.tracking)return;
 // The VR menu: both sticks clicked, together or shortly one after the other, or the menu button held. A short press of the menu button is the game's pause.
 static double clkAt[2]={-1e9,-1e9},bladeAt=-1e9;static bool wasClk[2]={},menuUsed=false;static float menuT=0,pauseT=0;const double now=nowMs();bool want=false;pauseT-=dt;
 {bool edge=false;for(int i=0;i<2;i++){if(h.clk[i]&&!wasClk[i]){clkAt[i]=now;edge=true;}wasClk[i]=h.clk[i];}
  if((h.clk[0]&&h.clk[1])||(edge&&fabs(clkAt[0]-clkAt[1])<450)){if(!chord){chord=want=true;if(now-bladeAt<700)g_bladeOn=!g_bladeOn;}}else if(!h.clk[0]&&!h.clk[1]&&now-(clkAt[0]>clkAt[1]?clkAt[0]:clkAt[1])>450)chord=false;
  if(h.menu){menuT+=dt;if(menuT>.5f&&!menuUsed)menuUsed=want=true;}else{if(menuT>0&&!menuUsed&&!g_menuOpen)pauseT=.12f;menuT=0;menuUsed=false;}
  if(want){g_menuOpen=!g_menuOpen;if(!g_menuOpen)cfgSave();logf("MENU %s by %s",g_menuOpen?"open":"closed",h.menu?"the menu button":"the sticks");}}
 if(g_menuOpen){menuInput(h,dt);wasOpen=true;g_force=0;std::lock_guard<std::mutex> l(g_padMx);g_pad=PadOut();return;}
 if(wasOpen){if(h.a||h.b)return;wasOpen=false;}
 auto ax=[](float x){return (SHORT)(clampf(x,-1,1)*32767);};float sx=h.sx[0],sy=h.sy[0],mag=sqrtf(sx*sx+sy*sy);const bool uiMenu=g_uiCount>=60;
 if(g_frame-g_heldFrame<4&&sy>0){if(sy>fabsf(sx)*.7f)sx=0;sy=0;mag=fabsf(sx);}      // holding an object: forward moves the object, not the player
 if(g_modeA&&!g_flat&&!uiMenu&&cfg.firstPerson&&mag>.2f){float to=0,pass=steerStick(atan2f(sx,sy),to);mag=fminf(mag,1)*pass;sx=mag*sinf(to);sy=mag*cosf(to);}else steerIdle();p.lx=ax(sx);p.ly=ax(sy);
 const int qon=GetTickCount()-g_qteAt<200?g_qteOn.load():0;
 if(qon==2)snapped=true;else if(g_modeA&&!g_flat&&!uiMenu){if(cfg.snapTurn>0){if(fabsf(h.sx[1])>.6f){if(!snapped){snapped=true;g_turn=g_turn+(h.sx[1]>0?1:-1)*cfg.snapTurn;}}else if(fabsf(h.sx[1])<.3f)snapped=false;}else if(fabsf(h.sx[1])>.15f)g_turn=g_turn+h.sx[1]*140*dt;}else{p.rx=ax(h.sx[1]);p.ry=ax(h.sy[1]);}
 cool-=dt;pushT-=dt;V3 f=rot(h.aim[0].q,{0,0,1});// left grip: on the hilt = second hand on the saber, anywhere else = force grip. Decided when it is pressed.
 static bool sq=false,two=false,grab=false;bool sqn=!uiMenu&&h.valid[0]&&h.sqz[0]>(sq?.35f:.6f);if(sqn&&!sq){two=h.valid[1]&&len(h.grip[0].p-h.grip[1].p)<.24f&&!g_flat;grab=!two;if(two)vrHaptic(0,.4f,.04f);}if(!sqn)two=grab=false;sq=sqn;g_twoHand=two;
 // The push gesture: the open hand goes straight out, away from the body. Lifting the hand, the swing up from the hip, reaching for the grip button and the
 // follow-through of a throw are none.
 // Where the controller points says nothing here: with the palm out it points up (every push in the logs).
 static float ran=0,sinceGrab=9;sinceGrab=grab?0:sinceGrab+dt;bool shove=false,launch=false;{const V3 w=h.vel[0],to=h.grip[0].p-v.head.p,hr=rot(v.head.q,{1,0,0}),R=norm(V3{hr.x,0,hr.z}),F{-R.z,0,R.x};
  const float fs=sqrtf(w.x*w.x+w.z*w.z),tl=sqrtf(to.x*to.x+to.z*to.z),ahead=dot(w,F);const bool out=h.valid[0]&&fabsf(w.y)<.6f*fs&&ahead>.5f*fs&&to.y>-.65f;
  ran=out&&fs>cfg.pushSpeed*.5f?ran+fs*dt:0;launch=ran>.08f&&fs>cfg.pushSpeed*.8f;
  shove=ran>.1f&&fs>cfg.pushSpeed&&w.x*to.x+w.z*to.z>.3f*fs*tl&&h.sqz[0]<.2f&&sinceGrab>.4f;
  static float said=0;said-=dt;static int n=0;if(!out&&said<=0&&n<60&&h.valid[0]&&!grab&&len(w)>cfg.pushSpeed*1.2f){said=1;n++;logf("GESTURE not a push: up %.1f, ahead %.1f, level %.1f m/s, grip button %.1f, controller points up %.2f",w.y,ahead,fs,h.sqz[0],f.y);}}
 // Left hand drawn back beside the left shoulder: the push charges, and pushing out lets it go.
 static bool drawn=false;static float drawT=0,held=0,away=0,loose=0,buzz=0;loose-=dt;
 {const V3 a=atShoulder(v);const float e=spot(a),l=len(h.vel[0]);const bool can=cfg.drawPush&&g_canCharge&&h.valid[0]&&!g_flat&&!uiMenu&&!grab&&!two&&!h.y&&!h.x;
  if(!drawn){drawT=can&&loose<=0&&cool<=0&&e<1&&l<.9f?drawT+dt:0;if(drawT>.25f){drawn=true;held=away=buzz=drawT=0;vrHaptic(0,.4f,.05f);logf("CHARGE started, hand %.2f left, %.2f down, %.2f behind (spot %.2f %.2f %.2f size %.2f)",a.x,a.y,a.z,cfg.chargeX,cfg.chargeY,cfg.chargeZ,cfg.chargeSize);}}
  else{held+=dt;away=e<1.3f?0:away+dt;buzz-=dt;if(buzz<=0&&held<1.6f){buzz=.1f;vrHaptic(0,.08f+.25f*held/1.6f,.06f);}
   if(can&&launch){ran=0;drawn=false;loose=.1f;cool=.7f;vrHaptic(0,1,.12f);logf("CHARGE let go after %.1f s, push %.1f m/s",held,l);}else if(!can||away>1.5f){drawn=false;cool=.4f;logf("CHARGE dropped after %.1f s without a push",held);}}}
 if(h.valid[0]&&!g_flat&&!drawn&&loose<=0&&!grab&&!two&&!h.y&&cool<=0&&shove){ran=0;pushT=.15f;cool=.7f;vrHaptic(0,.7f,.08f);logf("GESTURE push %.1f m/s, up %.1f",len(h.vel[0]),h.vel[0].y);}
 bool push=h.x||pushT>0||drawn||loose>0;if((g_flat||uiMenu)&&(h.x||h.b))p.btn|=0x2000;int fb=(push?1:0)|(h.y?2:0)|(grab?4:0)|(drawn?8:0)|(loose>0?16:0);g_force=fb;
 if(g_flat){if(h.sy[0]>.6f)p.btn|=1;if(h.sy[0]<-.6f)p.btn|=2;if(h.sx[0]<-.6f)p.btn|=4;if(h.sx[0]>.6f)p.btn|=8;}
 if(uiMenu||g_flat){if(h.sqz[0]>.5f)p.btn|=0x0100;if(h.sqz[1]>.5f)p.btn|=0x0200;}   // pages of the game's menus: left and right grip
 if(h.a)p.btn|=0x1000;if(push)p.btn|=0x2000;if(h.y)p.btn|=0x8000;if(!g_flat&&!uiMenu){if(h.trig[1]>.5f)p.btn|=0x0100;if(h.b)p.btn|=0x4000;}else if(h.trig[1]>.5f)p.btn|=0x4000;   // right trigger dashes; B is the X button, for on-screen prompts
 if(pauseT>0)p.btn|=0x0010;
 // Right stick: a short click switches the blade on or off, holding it is the game's lock-on.
 if(!h.clk[1]&&clkT[1]>0&&clkT[1]<.3f&&!chord&&!uiMenu&&!g_flat){g_bladeOn=!g_bladeOn;bladeAt=now;vrHaptic(1,g_bladeOn?.7f:.4f,.12f);logf("BLADE switched %s",g_bladeOn?"on":"off");}
 for(int i=0;i<2;i++)clkT[i]=h.clk[i]&&!chord?clkT[i]+dt:0;{static bool was=false;static uint32_t n=0;const bool g=cfg.guard&&g_bladeOn&&!g_flat&&!uiMenu&&g_guardFrame&&g_frame-g_guardFrame<4&&!fb&&!h.a&&!h.b&&h.trig[1]<.3f&&h.sx[0]*h.sx[0]+h.sy[0]*h.sy[0]<.04f;if(g)p.lt=255;if(g!=was&&n++<60)logf("GUARD %s",g?"up: the game blocks":"down");was=g;}   // standing still only: the game does not let the player walk while it blocks
  if(clkT[0]>.12f)p.lt=255;if(clkT[1]>=(g_flat||uiMenu?.12f:.3f))p.btn|=0x0200;
 // Grip pressed in the very moment the raised-blade block lets go is another move to the game (7 of 38 grips worked, against 41 of 46 otherwise): let go first, then grip.
 {static float off=9;static bool on=false;off=p.lt?0:off+dt;if(!grab)on=false;else if(!on&&(off>=.12f||clkT[0]>.12f)){on=true;}if(on)p.rt=255;}
 // A button prompt is running. By hand: nothing of the mod's own gets in between. Answered by the mod: only its answer reaches the game.
 {std::lock_guard<std::mutex> l(g_qteMx);if(grab&&GetTickCount()-g_qte.lesson<150){p.lx=ax(h.sx[0]);p.ly=ax(h.sy[0]);p.rx=ax(g_qte.rx);p.ry=ax(g_qte.ry);}}   // the grip lessons of the training room
 {const uint32_t tick=GetTickCount();if(qon){p.lt=clkT[0]>.12f?255:0;if(qon==2){p.lx=ax(h.sx[0]);p.ly=ax(h.sy[0]);p.rx=ax(h.sx[1]);p.ry=ax(h.sy[1]);}std::lock_guard<std::mutex> l(g_qteMx);
   if(tick-g_qte.at<150&&(h.a||h.b||h.x||h.y))g_qte.his=tick;   // the player's own buttons go first
   if(tick-g_qte.at<150&&tick-g_qte.his>=700){PadOut o;o.btn=(WORD)(g_qte.btn|(p.btn&0x0010));o.lx=ax(g_qte.lx);o.rt=g_qte.grip?255:0;p=o;}}}
 std::lock_guard<std::mutex> l(g_padMx);g_pad=p;}
BOOL WINAPI DllMain(HINSTANCE m,DWORD r,LPVOID){if(r==DLL_PROCESS_ATTACH){DisableThreadLibraryCalls(m);InitializeCriticalSection(&g_cs);g_mainThread=GetCurrentThreadId();char e[MAX_PATH];GetModuleFileNameA(0,e,MAX_PATH);char*s=strrchr(e,'\\');bool game=s&&!_stricmp(s+1,"SWTFU.exe");if(!game)return TRUE;*s=0;snprintf(g_dir,MAX_PATH,"%s\\tfuvr",e);CreateDirectoryA(g_dir,0);char p[MAX_PATH+40];snprintf(p,sizeof p,"%s\\logs",g_dir);CreateDirectoryA(p,0);snprintf(p,sizeof p,"%s\\pictures",g_dir);CreateDirectoryA(p,0);SYSTEMTIME t;GetLocalTime(&t);snprintf(p,sizeof p,"%s\\logs\\build%02d_%04d%02d%02d_%02d%02d%02d.log",g_dir,TFUVR_BUILD,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);g_log=fopen(p,"w");logf("TFU VR build %d, version " TFUVR_VERSION,TFUVR_BUILD);AddVectoredExceptionHandler(0,onCrash);leftovers();luaInstall();inputInstall();}return TRUE;}
