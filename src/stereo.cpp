// d3d9.dll proxy + stereo renderer.
// Every draw that lands on a screen-sized target is issued twice, into a left target and its right-eye twin, with the
// engine's camera registers corrected exactly for each eye. Both eyes therefore always show the same game moment.
#define CINTERFACE
#define COBJMACROS
#include "shared.h"
#include <d3d9.h>
#include <unordered_map>
#include <map>
#include <vector>
#include <algorithm>
#include <set>
#include <string>
#define EXP extern "C" __declspec(dllexport)
#define DEV IDirect3DDevice9*
typedef IDirect3DDevice9Vtbl VT;
static HMODULE g_real; static VT O;                       // original device methods
static const GUID kIID9Ex={0x02177241,0x69FC,0x400C,{0x8F,0xF1,0x93,0xA4,0x4D,0xF6,0x86,0x1D}};
static const GUID kTwin={0x7f1d2a90,0x5b1e,0x4c55,{0x9a,1,0x33,0x70,0x12,0xee,0x54,1}};
static bool g_ex=false,g_stereo=false; static UINT g_bbW,g_bbH; static IDirect3DSurface9 *g_bb,*g_bbR;
std::atomic<uint32_t> g_frame{0}; std::atomic<uint32_t> g_hudGone{0}; std::atomic<int> g_uiCount{0},g_partCount{0}; std::atomic<bool> g_newPlayer{false}; std::atomic<int> g_who{0},g_worldDraws{0}; std::atomic<bool> g_modeA{false}; std::atomic<int> g_flat{1}; float g_matchPct=0; V3 g_engineEye,g_engineFwd{0,0,1};
Base g_base; static std::mutex g_ringMx; static CamReq g_ring[32]; static int g_ringN=0;
void camPush(const CamReq&r){std::lock_guard<std::mutex> l(g_ringMx);g_ring[g_ringN++%32]=r;}
// ------------------------------------------------------------------------------------------------ shader facts
struct ShInfo { short w2l=-1,w2lN=0,l2wN=0,w2p=-1,l2p=-1,cam=-1,scr=-1,lp=-1,lpN=0,l2w=-1,mblur=-1,refl=-1,boneR=-1,boneN=0,sh=-1,shN=0; bool hasProj=false,bones=false,spark=false; };
static std::unordered_map<void*,ShInfo> g_vs,g_ps; static std::set<std::string> g_oddNames; static std::unordered_map<void*,std::string> g_nm; static int g_trace=0;
static ShInfo parseCtab(const DWORD*f,std::string*names){
 ShInfo s;const DWORD*t=f+1;
 for(int guard=0;guard<100000&&*t!=0xffff;guard++){
  if((*t&0xffff)==0xfffe){UINT n=(*t>>16)&0x7fff;
   if(n>7&&t[1]==0x42415443){const BYTE*b=(const BYTE*)(t+2);UINT sz=(n-1)*4;const DWORD*h=(const DWORD*)b;
    for(DWORD i=0;i<h[3]&&h[4]+20*(i+1)<=sz;i++){const BYTE*c=b+h[4]+20*i;DWORD nm=*(DWORD*)c;WORD rs=*(WORD*)(c+4),ri=*(WORD*)(c+6),rc=*(WORD*)(c+8);
     if(nm>=sz)continue;const char*q=(const char*)b+nm;if(names){*names+=q;*names+=' ';}
     if(rs==3&&!strcmp(q,"Reflection"))s.refl=ri;
     if(rs!=2)continue;
     if(!strcmp(q,"gWorldToProjection"))s.w2p=ri,s.hasProj=true;else if(!strcmp(q,"gLocalToProjection"))s.l2p=ri,s.hasProj=true;
     else if(!strcmp(q,"gCameraPos"))s.cam=ri;else if(!strcmp(q,"gLocalToWorld"))s.l2w=ri,s.l2wN=rc;else if(!strcmp(q,"gWorldToLocal"))s.w2l=ri,s.w2lN=rc;else if(!strcmp(q,"gBones"))s.bones=true,s.boneR=ri,s.boneN=rc;else if(!strcmp(q,"gAmountOfCurrentFrame"))s.mblur=ri;else if(!strcmp(q,"gScrSpcShadowMat"))s.scr=ri;else if(!strncmp(q,"gSHLightingCoefficient",22))s.sh=ri,s.shN=rc;else if(!strcmp(q,"gWorldToLightProj"))s.lp=ri,s.lpN=rc/4;}
    break;}
   t+=1+n;}
  else t+=1+((*t>>24)&15);}
 // The game's lightning calls its matrix "local to world", but it goes straight to the screen (four rows, nothing after it). Taken for what its name says,
 // it was drawn at the same spot in both eyes (build 34, picture 2739).
 if(!s.hasProj&&s.l2w>=0&&s.l2wN>=4){s.l2p=s.l2w;s.l2w=-1;s.l2wN=0;s.hasProj=s.spark=true;}
 return s;}
// ------------------------------------------------------------------------------------------------ mirrored state
static struct { bool sq; IDirect3DSurface9*rt[4],*rtR[4],*ds,*dsR; IDirect3DBaseTexture9*tex[20],*texR[20]; D3DVIEWPORT9 vp; RECT sc; ShInfo vs,ps; void*vsP,*psP; float vc[256][4],pc[224][4]; } S;
static struct { uint32_t draws,both,world,ui,mono,hud,badVP,noDS,stateBlk; } N,NL; static uint32_t g_match,g_miss;
template<class T> static T*twinOf(T*o){if(!o)return nullptr;T*t=nullptr;DWORD n=sizeof t;if(FAILED(o->lpVtbl->GetPrivateData(o,kTwin,&t,&n))||!t)return nullptr;t->lpVtbl->Release(t);return t;}
template<class T> static void setTwin(T*o,T*t){o->lpVtbl->SetPrivateData(o,kTwin,t,sizeof(IUnknown*),D3DSPD_IUNKNOWN);t->lpVtbl->Release(t);}
static bool screenLike(UINT w,UINT h){if(!g_bbW||w<64||h<32||w==h)return false;float a=(float)w/h,b=(float)g_bbW/g_bbH;return fabsf(a/b-1)<.03f;}
// ------------------------------------------------------------------------------------------------ eye maths
static bool g_replay; static void pump(int must); static ViewState g_lat; static Pose g_latRec; static ViewState g_latLocal;
static int g_curEye=0; static uint32_t g_reflAt=0; static bool noRefl(){return !cfg.reflect||g_frame-g_reflAt>60;} static IDirect3DTexture9*g_black; static bool g_haveMain=false; static V3 g_mainPos; static EngineCam g_mainCam; static Base g_useBase; static uint32_t g_mainFrame=~0u; static bool g_mainMatched=false;
static uint32_t g_vid=0; static bool g_extra=false,g_needView=true,g_sceneRt=false; static double g_frameAvg=33.3; static bool g_smoothOn=false;   // g_vid: one number per picture (direct or extra)
struct EyeC { float A=0,B=0; float key[16]; bool ok=false,ui=false; uint32_t frame=~0u; M4 C[2],Ci[2]; float vp[2][16]; V3 eye[2]; };
static EyeC g_cache[16],g_main; static int g_cacheN=0;
// The player moves in 30 steps a second. Pictures in between are placed on the straight line between the last two steps.
static struct { Base from,to; double t=0; bool any=false; } SM;
static float wrapA(float a){while(a>(float)M_PI)a-=2*(float)M_PI;while(a<-(float)M_PI)a+=2*(float)M_PI;return a;}
static Base smEval(double now){Base b=SM.to;float a=clampf((float)((now-SM.t)/clampf((float)g_frameAvg,8,60)),0,1);b.origin=SM.from.origin+(SM.to.origin-SM.from.origin)*a;b.yaw=SM.from.yaw+wrapA(SM.to.yaw-SM.from.yaw)*a;return b;}
static void smPush(const Base&n){double now=nowMs();Base cur=SM.any?smEval(now):n;bool jump=!g_smoothOn||!SM.any||fabsf(wrapA(n.yaw-SM.to.yaw))>.14f||len(n.origin-SM.to.origin)>.7f||n.scale!=SM.to.scale||n.hand!=SM.to.hand;SM.from=jump?n:cur;SM.to=n;SM.t=now;SM.any=true;}
static void pickBase(const EngineCam&c){
 // match the picture to the camera request that made it; fall back to riding on whatever camera the engine is using
 g_mainFrame=g_vid;g_mainPos=c.pos;g_mainCam=c;g_haveMain=true;g_mainMatched=false;g_engineEye=c.pos;g_engineFwd=c.f;
 {std::lock_guard<std::mutex> l(g_ringMx);float best=.15f;for(int i=0;i<32;i++){float d=len(g_ring[i].enginePos-c.pos);if(g_ring[i].id&&d<best){best=d;g_useBase=g_ring[i].base;g_mainMatched=true;}}}
 float hand=dot(cross(c.r,c.u),c.f)>0?1.f:-1.f;
 bool hold=!g_mainMatched&&g_holdView>0&&g_ringN>0;if(hold){std::lock_guard<std::mutex> l(g_ringMx);hold=len(g_ring[(g_ringN-1)%32].enginePos-c.pos)<16;}
 if(hold){g_holdView--;std::lock_guard<std::mutex> l(g_ringMx);g_useBase=g_ring[(g_ringN-1)%32].base;g_useBase.hand=hand;g_miss++;}  // a scene moved the camera, the player keeps his own eyes
 else if(!g_mainMatched){Base b;b.hand=hand;b.scale=1/cfg.worldScale;b.yaw=fabsf(c.f.y)<.98f?atan2f(c.f.x,c.f.z):g_useBase.yaw;b.origin=c.pos;b.origin=b.pos({cfg.camX,cfg.camY,cfg.camZ});g_useBase=b;g_base=b;g_miss++;}
 else{g_useBase.hand=hand;g_match++;}
 if(g_base.hand!=hand){g_base.hand=hand;}{static float last=0;if(hand!=last){last=hand;logf("WORLD is %s-handed",hand>0?"left":"right");}}
 g_modeA=g_mainMatched;smPush(g_useBase);g_useBase=smEval(nowMs());
#ifdef TEST_FX
 logf("PATH direct t %.1f x %.4f real %.4f",nowMs(),g_useBase.origin.x,c.pos.x);
#endif
}
static float g_vNeed[2],g_vHas[2]; static EyeC*eyesFor(const float*vp){
 for(auto&e:g_cache)if(e.frame==g_vid&&!memcmp(e.key,vp,64))return &e;
 EyeC&e=g_cache[g_cacheN++&15];memcpy(e.key,vp,64);e.frame=g_vid;e.ok=e.ui=false;
 EngineCam c=decodeVP(vp);
 if(S.sq){                                                                 // small square picture: the mirrored view that shiny floors use. Each eye needs its own, or the reflection sticks to the screen.
  if(!c.ok)return &e;V3 p;bool got=false;{std::lock_guard<std::mutex> l(g_ringMx);for(int i=0;i<32&&!got;i++){const CamReq&q=g_ring[(g_ringN-1-i+64)%32];if(q.id&&fabsf(q.enginePos.x-c.pos.x)<.03f&&fabsf(q.enginePos.z-c.pos.z)<.03f&&q.enginePos.y>c.pos.y+.02f){p=q.enginePos;got=true;}}}
  if(!got&&g_haveMain&&fabsf(g_mainPos.x-c.pos.x)<.6f&&fabsf(g_mainPos.z-c.pos.z)<.6f&&g_mainPos.y>c.pos.y+.02f){p={c.pos.x,g_mainPos.y,c.pos.z};got=true;}
  static int said=0;if(!got){if(said++<3)logf("REFLECTION view not recognised: camera (%.2f %.2f %.2f)",c.pos.x,c.pos.y,c.pos.z);return &e;}
  if(!g_extra&&g_mainFrame!=g_vid){EngineCam m=c;m.pos=p;m.r.y=-c.r.y;m.u={-c.u.x,c.u.y,-c.u.z};m.f.y=-c.f.y;if((dot(cross(m.r,m.u),m.f)>0?1.f:-1.f)!=g_useBase.hand)m.r=m.r*-1.f;pickBase(m);}
  const float h=(p.y+c.pos.y)*.5f;M4 V,Vi,E,M={{1,0,0,0},{0,-1,0,2*h},{0,0,1,0},{0,0,0,1}},EM;for(int i=0;i<4;i++)for(int j=0;j<4;j++)V[i][j]=vp[i*4+j];if(!inv4(V,Vi))return &e;
  V3 z{vp[8],vp[9],vp[10]};const bool plain=len(z)<1e-6f||fabsf(dot(norm(z),c.f))>.9995f;   // otherwise the depth row carries a clip plane at the floor: keep it
  g_reflAt=g_frame;static int once=0;if(once++<1)logf("REFLECTION view recognised: floor at %.2f, corrected for each eye%s",h,plain?"":" (with floor clip)");
  // the game may have flipped the picture left-right to keep its triangles facing the right way
  V3 mr=c.r;mr.y=-mr.y;V3 er=g_useBase.dir(rot(g_latLocal.head.q,{1,0,0}));const float flip=dot(mr,er)<0?-1.f:1.f;
  for(int k=0;k<2;k++){const Pose&q=g_latLocal.eye[k];V3 ep=g_useBase.pos(q.p);eyeVP(ep,g_useBase.dir(rot(q.q,{1,0,0})),g_useBase.dir(rot(q.q,{0,1,0})),g_useBase.dir(rot(q.q,{0,0,1})),g_lat.fov[k],c.A,c.B,E);mul4(E,M,EM);
   for(int j=0;j<4;j++){EM[0][j]*=flip;if(!plain)EM[2][j]=V[2][j];}V3 mu=c.u;mu.y=-mu.y;if(dot(mu,g_useBase.dir(rot(g_latLocal.head.q,{0,1,0})))<0)for(int j=0;j<4;j++)EM[1][j]*=-1;
   mul4(EM,Vi,e.C[k]);if(!inv4(e.C[k],e.Ci[k]))return &e;for(int i=0;i<16;i++)e.vp[k][i]=(float)EM[i/4][i%4];e.eye[k]={ep.x,2*h-ep.y,ep.z};}
  e.A=c.A;e.B=c.B;e.ok=true;return &e;}
 if(!c.ok){if(!g_replay)N.badVP++;static int k=0;if(k++<6)logf("CAMERA registers not a perspective view: [%.3f %.3f %.3f %.3f][%.3f %.3f %.3f %.3f][%.3f %.3f %.3f %.3f][%.3f %.3f %.3f %.3f]",vp[0],vp[1],vp[2],vp[3],vp[4],vp[5],vp[6],vp[7],vp[8],vp[9],vp[10],vp[11],vp[12],vp[13],vp[14],vp[15]);return &e;}
 // the game's 2D interface is drawn by a fixed camera on the z axis, far back, looking straight ahead: never treat it as the world
 if(fabsf(c.pos.x)<.05f&&fabsf(c.pos.y)<.05f&&fabsf(c.pos.z)>300&&fabsf(c.f.z)>.9999f&&fabsf(c.r.x)>.9999f){e.ui=true;return &e;}
 e.A=c.A;e.B=c.B;if(!g_extra&&g_mainFrame!=g_vid&&(!g_haveMain||len(c.pos-g_mainPos)<3.f||len(c.pos)>1.f))pickBase(c);
 V3 off=c.pos-g_mainPos;const bool turned=g_mainCam.ok&&!sameAxes(g_mainCam,c);if(turned&&!g_extra){static int n=0;if(n++<8)logf("AXES a piece drawn in its own turned axes, now placed for each eye (off %.2f %.2f %.2f)",off.x,off.y,off.z);}if(len(off)<.02f&&!turned)off={};                       // sky and similar passes keep their own origin
 M4 G,Gi;for(int i=0;i<4;i++)for(int j=0;j<4;j++)G[i][j]=vp[i*4+j];if(!inv4(G,Gi)){N.badVP++;return &e;}
 const EngineCam&c_=c;
#ifdef TEST_FX
 const bool seen=true;
#else
 const bool seen=g_mainMatched;
#endif
 if(!g_extra&&!turned&&len(off)==0&&seen){                                  // can the game's camera see everything both eyes see? If not, ask for a wider one
  float nx=0,ny=0;for(int k=0;k<2;k++)for(int c=0;c<4;c++){const Pose&p=g_latLocal.eye[k];const Fov&v=g_lat.fov[k];V3 d=g_useBase.dir(rot(p.q,norm(V3{c&1?v.r:v.l,c&2?v.u:v.d,1})));float z=dot(d,c_.f)>.05f?dot(d,c_.f):.05f;nx=fmaxf(nx,fabsf(dot(d,c_.r))/z);ny=fmaxf(ny,fabsf(dot(d,c_.u))/z);}
  g_vNeed[0]=nx;g_vNeed[1]=ny;g_vHas[0]=1/c_.sx;g_vHas[1]=1/c_.sy;float q=fmaxf(nx*c_.sx,ny*c_.sy)*1.12f;if(q>5)q=5;float m=g_fovMul;m=q>1?m*fminf(q,1.15f):m*(q<.93f?.995f:1);g_fovMul=clampf(m,1,2.2f);}
 for(int k=0;k<2;k++){const Pose&p=g_latLocal.eye[k];V3 at=g_useBase.pos(p.p),x=g_useBase.dir(rot(p.q,{1,0,0})),y=g_useBase.dir(rot(p.q,{0,1,0})),z=g_useBase.dir(rot(p.q,{0,0,1}));if(turned){at=intoPlace(g_mainCam,c,at);x=intoAxes(g_mainCam,c,x);y=intoAxes(g_mainCam,c,y);z=intoAxes(g_mainCam,c,z);}else at=at+off;e.eye[k]=at;M4 E;
  eyeVP(e.eye[k],x,y,z,g_lat.fov[k],c.A,c.B,E);
  mul4(E,Gi,e.C[k]);if(!inv4(e.C[k],e.Ci[k]))return &e;for(int i=0;i<16;i++)e.vp[k][i]=(float)E[i/4][i%4];}
 e.ok=true;if(len(off)==0&&!turned)g_main=e;return &e;}
static void mulLeft(const M4 C,const float*m,float*o){for(int i=0;i<4;i++)for(int j=0;j<4;j++){double s=0;for(int k=0;k<4;k++)s+=C[i][k]*m[k*4+j];o[i*4+j]=(float)s;}}
static void mulRight(const float*m,const M4 C,float*o){for(int i=0;i<4;i++)for(int j=0;j<4;j++){double s=0;for(int k=0;k<4;k++)s+=m[i*4+k]*C[k][j];o[i*4+j]=(float)s;}}
#include "tilt.h"
#include "smooth.h"
static bool g_swDid=false; static V3 tiltLag(){return g_swDid?g_swLag:V3{0,0,0};}   // smooth.h draws it a little behind
static void setEye(DEV d,EyeC*e,int k){float m[16];g_curEye=k;if(S.ps.refl>=0&&g_black&&noRefl())O.SetTexture(d,S.ps.refl,(IDirect3DBaseTexture9*)g_black);
 if(S.ps.mblur>=0&&cfg.noBlur){float one[4]={1,1,1,1};O.SetPixelShaderConstantF(d,S.ps.mblur,one,1);}                        // motion blur: 100% current picture, nothing left over
 g_swDid=e&&e->ok&&!e->ui&&swPut(d);
 if(e&&e->ok){if(S.vs.w2p>=0){const bool t=!e->ui&&tilted(e->vp[k],k,m);O.SetVertexShaderConstantF(d,S.vs.w2p,t?m:e->vp[k],4);}
  if(S.vs.l2p>=0){mulLeft(e->C[k],S.vc[S.vs.l2p],m);O.SetVertexShaderConstantF(d,S.vs.l2p,m,4);}
  if(S.vs.cam>=0){float p[4]={e->eye[k].x,e->eye[k].y,e->eye[k].z,S.vc[S.vs.cam][3]};O.SetVertexShaderConstantF(d,S.vs.cam,p,1);}}
 if(g_main.ok&&g_main.frame==g_vid){
  if(S.ps.cam>=0){float p[4]={g_main.eye[k].x,g_main.eye[k].y,g_main.eye[k].z,S.pc[S.ps.cam][3]};O.SetPixelShaderConstantF(d,S.ps.cam,p,1);}
  if(S.ps.scr>=0){mulRight(S.pc[S.ps.scr],g_main.Ci[k],m);O.SetPixelShaderConstantF(d,S.ps.scr,m,4);}
  else if(S.ps.lp>=0)for(int i=0;i<S.ps.lpN;i++){mulRight(S.pc[S.ps.lp+4*i],g_main.Ci[k],m);O.SetPixelShaderConstantF(d,S.ps.lp+4*i,m,4);}}}
static void restoreConst(DEV d,EyeC*e){if(g_swDid){swBack(d);g_swDid=false;}if(S.ps.refl>=0&&S.ps.refl<16&&g_black&&noRefl()){auto t=S.tex[S.ps.refl];auto u=g_curEye?S.texR[S.ps.refl]:nullptr;O.SetTexture(d,S.ps.refl,u?u:t);}
 if(S.ps.mblur>=0)O.SetPixelShaderConstantF(d,S.ps.mblur,S.pc[S.ps.mblur],1);
 if(e&&e->ok){if(S.vs.w2p>=0)O.SetVertexShaderConstantF(d,S.vs.w2p,S.vc[S.vs.w2p],4);if(S.vs.l2p>=0)O.SetVertexShaderConstantF(d,S.vs.l2p,S.vc[S.vs.l2p],4);if(S.vs.cam>=0)O.SetVertexShaderConstantF(d,S.vs.cam,S.vc[S.vs.cam],1);}
 if(S.ps.cam>=0)O.SetPixelShaderConstantF(d,S.ps.cam,S.pc[S.ps.cam],1);if(S.ps.scr>=0)O.SetPixelShaderConstantF(d,S.ps.scr,S.pc[S.ps.scr],4);if(S.ps.lp>=0)O.SetPixelShaderConstantF(d,S.ps.lp,S.pc[S.ps.lp],4*S.ps.lpN);}
static void hudView(int k,D3DVIEWPORT9&v,RECT&r){
 const Fov&f=g_lat.fov[k];Pose h=g_lat.head,e=g_lat.eye[k];V3 c=rot(conj(e.q),h.p+rot(h.q,{0,0,cfg.hudDist})-e.p);
 float cx=(c.x/c.z-f.l)/(f.r-f.l),cy=(f.u-c.y/c.z)/(f.u-f.d),th=cfg.hudSize*.9f,sh=clampf(2*th/(f.u-f.d),.1f,1),sw=clampf(2*th*g_bbW/g_bbH/(f.r-f.l),.1f,1);
 float x0=clampf(cx-sw/2,0,1-sw),y0=clampf(cy-sh/2,0,1-sh);
 auto X=[&](float x){return x0*g_bbW+x*sw;};auto Y=[&](float y){return y0*g_bbH+y*sh;};
 D3DVIEWPORT9 o=S.vp;v=o;v.X=(DWORD)X((float)o.X);v.Y=(DWORD)Y((float)o.Y);v.Width=(DWORD)fmaxf(1,o.Width*sw);v.Height=(DWORD)fmaxf(1,o.Height*sh);
 r={(LONG)X((float)S.sc.left),(LONG)Y((float)S.sc.top),(LONG)X((float)S.sc.right),(LONG)Y((float)S.sc.bottom)};}
static uint32_t g_sceneN=0; static bool fullSize(IDirect3DSurface9*s){if(s==g_bb)return true;D3DSURFACE_DESC q;return s&&SUCCEEDED(IDirect3DSurface9_GetDesc(s,&q))&&q.Width==g_bbW&&q.Height==g_bbH;}
// ------------------------------------------------------------------------------------------------ fast stereo
// The left eye is drawn directly while everything is written down; when the pass ends it is replayed once for the right eye.
#include <vector>
#include <unordered_set>
static DEV g_dev; static DWORD g_rthread; static IDirect3DStateBlock9*g_sb;
struct VbB{IDirect3DVertexBuffer9*p=nullptr;UINT o=0,st=0;}; static VbB g_vbs[4]; static void*g_vb[4],*g_ib;
// One pass of the picture: everything needed to draw it again. All passes of a frame together can redraw the frame from a new head position.
struct Seg{int kind=0;bool mono=false;decltype(S) st;IDirect3DStateBlock9*sb=nullptr;std::vector<uint32_t> w;std::vector<IUnknown*> refs;std::unordered_set<void*> used;int draws=0;VbB vb[4];void*ib=nullptr;std::vector<std::pair<void*,IUnknown*>> sub;
 IDirect3DSurface9*a=nullptr,*b=nullptr;RECT ra,rb;bool hra=false,hrb=false;D3DTEXTUREFILTERTYPE f;D3DCOLOR c;}; // kind 0 draws, 1 copy, 2 fill, 3 our own saber and lightning
static std::vector<Seg*> g_free,FR; static bool g_frBad=false; static Seg*RS=nullptr;
static struct { bool on=false; std::vector<uint32_t>&w()const{return RS->w;} } R;
static struct { uint32_t seg,replayed,lockFlush,extra,hazard,texHaz,bad,inj; double cap,rep,wait,share,xms; } T; static double g_qf;
double nowMs(); static double msNow(){LARGE_INTEGER t;if(!g_qf){QueryPerformanceFrequency(&t);g_qf=1000./t.QuadPart;}QueryPerformanceCounter(&t);return t.QuadPart*g_qf;} double nowMs(){return msNow();}
enum{R_VSC,R_PSC,R_VSI,R_PSI,R_VSB,R_PSB,R_VS,R_PS,R_TEX,R_SS,R_RS,R_TSS,R_FVF,R_DECL,R_STR,R_FREQ,R_IB,R_VP,R_SC,R_XF,R_DP,R_DIP,R_DPU,R_DIPU,R_CLEAR,R_CLIP};
static void rw(uint32_t v){RS->w.push_back(v);} static void rb(const void*p,size_t n){size_t k=(n+3)/4,o=RS->w.size();RS->w.resize(o+k);memcpy(&RS->w[o],p,n);}
static void*keep(void*o){if(o&&R.on){((IUnknown*)o)->lpVtbl->AddRef((IUnknown*)o);RS->refs.push_back((IUnknown*)o);}return o;}
#define RO(op,...) if(R.on){uint32_t a_[]={(uint32_t)(op),__VA_ARGS__};RS->w.insert(RS->w.end(),a_,a_+sizeof a_/4);}
#define U32(x) ((uint32_t)(uintptr_t)(x))
static UINT primN(D3DPRIMITIVETYPE t,UINT n){return t==D3DPT_TRIANGLELIST?n*3:t==D3DPT_TRIANGLESTRIP||t==D3DPT_TRIANGLEFAN?n+2:t==D3DPT_LINELIST?n*2:t==D3DPT_LINESTRIP?n+1:n;}
static bool fast(){return cfg.fastStereo&&g_sb&&g_stereo&&g_lat.tracking&&S.rtR[0]&&!g_replay;}
static bool recMono(){return cfg.smooth&&g_smoothOn&&cfg.fastStereo&&g_sb&&g_stereo&&g_lat.tracking&&!S.rtR[0]&&!S.dsR&&!g_replay&&GetCurrentThreadId()==g_rthread;}
static Seg*segNew(DEV d){Seg*s;if(g_free.empty())s=new Seg;else{s=g_free.back();g_free.pop_back();}s->kind=0;s->mono=false;s->draws=0;s->hra=s->hrb=false;s->a=s->b=nullptr;return s;}
static void segFree(Seg*s){for(auto o:s->refs)o->lpVtbl->Release(o);s->refs.clear();s->w.clear();s->used.clear();s->sub.clear();s->draws=0;g_free.push_back(s);}
static void segRef(Seg*s,void*o){if(o){((IUnknown*)o)->lpVtbl->AddRef((IUnknown*)o);s->refs.push_back((IUnknown*)o);}}
static void frClear(){for(auto s:FR)segFree(s);FR.clear();g_frBad=false;}
static void segBegin(DEV d,bool mono=false){if(R.on)return;double t=msNow();Seg*s=segNew(d);if(!s->sb&&FAILED(O.CreateStateBlock(d,D3DSBT_ALL,&s->sb))){s->sb=nullptr;g_free.push_back(s);cfg.fastStereo=0;logf("STEREO out of state storage, slow drawing from here");return;}
 IDirect3DStateBlock9_Capture(s->sb);s->st=S;s->mono=mono;for(int i=0;i<4;i++){s->vb[i]=g_vbs[i];segRef(s,S.rt[i]);segRef(s,S.rtR[i]);}segRef(s,S.ds);segRef(s,S.dsR);s->ib=g_ib;RS=s;R.on=true;T.seg++;T.cap+=msNow()-t;}
static void flush(); static void newView(); static bool g_hudDraw=false;
template<class F> static HRESULT both(DEV d,F draw){
 if(g_needView)newView();if((++N.draws&63)==0)pump(-1);g_hudDraw=false;
 if(!g_stereo||!S.rtR[0]||!g_lat.tracking){N.mono++;return draw();}
 EyeC*e=nullptr;if(S.vs.hasProj){e=eyesFor(S.vc[S.vs.w2p>=0?S.vs.w2p:204]);if(e->ok)N.world++;if(e->ui)N.ui++;}
 bool anyR=false;for(auto t:S.texR)if(t)anyR=true;
 bool hud=S.vsP&&!S.vs.hasProj&&!anyR&&S.rt[0]==g_bb&&g_main.ok&&g_main.frame==g_vid&&!g_flat;
 if(!S.vsP&&S.rt[0]==g_bb&&!anyR&&!g_flat)hud=true;                       // fixed-function UI
 if(e&&e->ui&&!g_flat&&fullSize(S.rt[0]))hud=true;
 if(g_trace>0){g_trace--;D3DSURFACE_DESC q{},t{};IDirect3DSurface9_GetDesc(S.rt[0],&q);if(S.tex[0]&&S.tex[0]->lpVtbl->GetType(S.tex[0])==D3DRTYPE_TEXTURE)((IDirect3DTexture9*)S.tex[0])->lpVtbl->GetLevelDesc((IDirect3DTexture9*)S.tex[0],0,&t);DWORD ab=0,zf=0,cw=0;O.GetRenderState(d,D3DRS_ALPHABLENDENABLE,&ab);O.GetRenderState(d,D3DRS_ZFUNC,&zf);O.GetRenderState(d,D3DRS_COLORWRITEENABLE,&cw);char tx[160]="";int tn=0;for(int i=1;i<8;i++)if(S.tex[i]&&S.tex[i]->lpVtbl->GetType(S.tex[i])==D3DRTYPE_TEXTURE&&tn<130){D3DSURFACE_DESC z{};((IDirect3DTexture9*)S.tex[i])->lpVtbl->GetLevelDesc((IDirect3DTexture9*)S.tex[i],0,&z);tn+=snprintf(tx+tn,sizeof tx-tn," s%d:%ux%uf%X",i,z.Width,z.Height,(unsigned)z.Format);}logf("  DRAW %ux%u f%u%s | %s%s vp %ux%u+%u+%u blend%u z%u cw%X tex0 %ux%u f%u pool%u%s%s | vs %s| ps %s",q.Width,q.Height,(unsigned)q.Format,S.rt[0]==g_bb?" SCREEN":"",e?e->ui?"UI":e->ok?"WORLD":"badcam":"2D",hud?" hud":"",(unsigned)S.vp.Width,(unsigned)S.vp.Height,(unsigned)S.vp.X,(unsigned)S.vp.Y,(unsigned)ab,(unsigned)zf,(unsigned)cw,t.Width,t.Height,(unsigned)t.Format,(unsigned)t.Pool,S.texR[0]?" paired":"",tx,S.vsP?g_nm[S.vsP].c_str():"none ",S.psP?g_nm[S.psP].c_str():"none");if(S.vs.l2w>=0&&e&&e->ok){const float*w=S.vc[S.vs.l2w];V3 o=V3{w[3],w[7],w[11]}-g_saber.weapon;if(len(o)<1.5f)logf("     ^ near the saber: offset (%.2f %.2f %.2f)%s",o.x,o.y,o.z,S.vs.bones?" skinned":"");}}
 if(g_sceneRt&&e&&e->ok&&S.ds)g_sceneN++;N.both++;if(hud)N.hud++;if(S.ds&&!S.dsR)N.noDS++;
 D3DVIEWPORT9 v=S.vp;RECT r=S.sc;
 setEye(d,e,0);if(hud){hudView(0,v,r);O.SetViewport(d,&v);O.SetScissorRect(d,&r);}
 HRESULT hr=draw();g_hudDraw=hud;
 if(fast()){restoreConst(d,e);if(hud){O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);}return hr;}
 for(int i=0;i<4;i++)if(S.rtR[i])O.SetRenderTarget(d,i,S.rtR[i]);
 if(S.dsR)O.SetDepthStencilSurface(d,S.dsR);
 for(int i=0;i<20;i++)if(S.texR[i])O.SetTexture(d,i<16?i:D3DVERTEXTEXTURESAMPLER0+i-16,S.texR[i]);
 if(g_swDid)swBack(d);setEye(d,e,1);if(hud)hudView(1,v,r);O.SetViewport(d,&v);O.SetScissorRect(d,&r);
 draw();
 for(int i=0;i<4;i++)if(S.rtR[i])O.SetRenderTarget(d,i,S.rt[i]);
 if(S.dsR)O.SetDepthStencilSurface(d,S.ds);
 for(int i=0;i<20;i++)if(S.texR[i])O.SetTexture(d,i<16?i:D3DVERTEXTEXTURESAMPLER0+i-16,S.tex[i]);
 O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);restoreConst(d,e);return hr;}
// ------------------------------------------------------------------------------------------------ hooks
#define H(ret) static ret STDMETHODCALLTYPE
static void maybeInject(DEV d);
H(HRESULT) hSetVSC(DEV d,UINT s,const float*p,UINT n){if(p&&s<256)memcpy(S.vc[s],p,16*(s+n>256?256-s:n));if(R.on&&p){rw(R_VSC);rw(s);rw(n);rb(p,n*16);}return O.SetVertexShaderConstantF(d,s,p,n);}
H(HRESULT) hSetPSC(DEV d,UINT s,const float*p,UINT n){if(p&&s<224)memcpy(S.pc[s],p,16*(s+n>224?224-s:n));if(R.on&&p){rw(R_PSC);rw(s);rw(n);rb(p,n*16);}return O.SetPixelShaderConstantF(d,s,p,n);}
H(HRESULT) hVSI(DEV d,UINT s,const int*p,UINT n){if(R.on&&p){rw(R_VSI);rw(s);rw(n);rb(p,n*16);}return O.SetVertexShaderConstantI(d,s,p,n);}
H(HRESULT) hPSI(DEV d,UINT s,const int*p,UINT n){if(R.on&&p){rw(R_PSI);rw(s);rw(n);rb(p,n*16);}return O.SetPixelShaderConstantI(d,s,p,n);}
H(HRESULT) hVSB(DEV d,UINT s,const BOOL*p,UINT n){if(R.on&&p){rw(R_VSB);rw(s);rw(n);rb(p,n*4);}return O.SetVertexShaderConstantB(d,s,p,n);}
H(HRESULT) hPSB(DEV d,UINT s,const BOOL*p,UINT n){if(R.on&&p){rw(R_PSB);rw(s);rw(n);rb(p,n*4);}return O.SetPixelShaderConstantB(d,s,p,n);}
static void useVS(void*v){S.vsP=v;S.vs=ShInfo();if(v){auto i=g_vs.find(v);if(i!=g_vs.end())S.vs=i->second;}} static void usePS(void*v){S.psP=v;S.ps=ShInfo();if(v){auto i=g_ps.find(v);if(i!=g_ps.end())S.ps=i->second;}}
H(HRESULT) hSetVS(DEV d,IDirect3DVertexShader9*v){useVS(v);RO(R_VS,U32(keep(v)))return O.SetVertexShader(d,v);}
H(HRESULT) hSetPS(DEV d,IDirect3DPixelShader9*v){usePS(v);RO(R_PS,U32(keep(v)))return O.SetPixelShader(d,v);}
H(HRESULT) hSS(DEV d,DWORD i,D3DSAMPLERSTATETYPE t,DWORD v){RO(R_SS,U32(i),U32(t),U32(v))return O.SetSamplerState(d,i,t,v);}
static DWORD g_ab=0; H(HRESULT) hRS(DEV d,D3DRENDERSTATETYPE t,DWORD v){if(t==D3DRS_ALPHABLENDENABLE)g_ab=v;RO(R_RS,U32(t),U32(v))return O.SetRenderState(d,t,v);}
H(HRESULT) hTSS(DEV d,DWORD i,D3DTEXTURESTAGESTATETYPE t,DWORD v){RO(R_TSS,U32(i),U32(t),U32(v))return O.SetTextureStageState(d,i,t,v);}
H(HRESULT) hFVF(DEV d,DWORD v){RO(R_FVF,U32(v))return O.SetFVF(d,v);}
H(HRESULT) hDecl(DEV d,IDirect3DVertexDeclaration9*v){RO(R_DECL,U32(keep(v)))return O.SetVertexDeclaration(d,v);}
H(HRESULT) hStr(DEV d,UINT i,IDirect3DVertexBuffer9*v,UINT o,UINT st){if(i<4){g_vb[i]=v;g_vbs[i]={v,o,st};}RO(R_STR,U32(i),U32(keep(v)),U32(o),U32(st))return O.SetStreamSource(d,i,v,o,st);}
H(HRESULT) hFreq(DEV d,UINT i,UINT v){RO(R_FREQ,U32(i),U32(v))return O.SetStreamSourceFreq(d,i,v);}
H(HRESULT) hIdx(DEV d,IDirect3DIndexBuffer9*v){g_ib=v;RO(R_IB,U32(keep(v)))return O.SetIndices(d,v);}
H(HRESULT) hXf(DEV d,D3DTRANSFORMSTATETYPE t,const D3DMATRIX*m){if(R.on&&m){rw(R_XF);rw(t);rb(m,64);}return O.SetTransform(d,t,m);}
H(HRESULT) hClip(DEV d,DWORD i,const float*p){if(R.on&&p){rw(R_CLIP);rw(i);rb(p,16);}return O.SetClipPlane(d,i,p);}
H(HRESULT) hCreateVS(DEV d,const DWORD*f,IDirect3DVertexShader9**o){HRESULT r=O.CreateVertexShader(d,f,o);if(SUCCEEDED(r)&&o){std::string n;ShInfo s=parseCtab(f,&n);g_vs[*o]=s;g_nm[*o]=n.substr(0,110);if(s.spark){static int z=0;if(z++<2)logf("SHADER lightning: its matrix goes straight to the screen, corrected for each eye");}static int k=0;if(s.hasProj&&k++<4)logf("SHADER world c%d local c%d camera c%d (expected 204/196/208)",s.w2p,s.l2p,s.cam);if(!s.hasProj&&g_oddNames.size()<60&&g_oddNames.insert(n).second)logf("SHADER vs without engine camera: %s",n.c_str());}return r;}
H(HRESULT) hCreatePS(DEV d,const DWORD*f,IDirect3DPixelShader9**o){HRESULT r=O.CreatePixelShader(d,f,o);if(SUCCEEDED(r)&&o){std::string n;g_ps[*o]=parseCtab(f,&n);g_nm[*o]=n.substr(0,110);}return r;}
H(HRESULT) hSetRT(DEV d,DWORD i,IDirect3DSurface9*s){if(i<4&&S.rt[i]==s&&i)return O.SetRenderTarget(d,i,s);flush();if(!i&&S.rt[0]!=s)maybeInject(d);HRESULT r=O.SetRenderTarget(d,i,s);if(SUCCEEDED(r)&&i<4){if(!i&&S.rt[0]!=s){g_sceneN=0;D3DSURFACE_DESC q;S.sq=s&&s!=g_bb&&SUCCEEDED(IDirect3DSurface9_GetDesc(s,&q))&&q.Width==q.Height&&q.Width>=128;g_sceneRt=s&&s!=g_bb&&SUCCEEDED(IDirect3DSurface9_GetDesc(s,&q))&&q.Width==g_bbW&&q.Height==g_bbH&&q.Format!=D3DFMT_R32F;}S.rt[i]=s;S.rtR[i]=s==g_bb?g_bbR:twinOf(s);if(!i){O.GetViewport(d,&S.vp);O.GetScissorRect(d,&S.sc);}}return r;}
H(HRESULT) hSetDS(DEV d,IDirect3DSurface9*s){if(s!=S.ds){flush();maybeInject(d);}HRESULT r=O.SetDepthStencilSurface(d,s);if(SUCCEEDED(r)){S.ds=s;S.dsR=twinOf(s);}return r;}
H(HRESULT) hSetVP(DEV d,const D3DVIEWPORT9*v){HRESULT r=O.SetViewport(d,v);if(SUCCEEDED(r)&&v){S.vp=*v;if(R.on){rw(R_VP);rb(v,sizeof*v);}}return r;}
H(HRESULT) hSetSc(DEV d,const RECT*v){HRESULT r=O.SetScissorRect(d,v);if(SUCCEEDED(r)&&v){S.sc=*v;if(R.on){rw(R_SC);rb(v,sizeof*v);}}return r;}
H(HRESULT) hSetTex(DEV d,DWORD i,IDirect3DBaseTexture9*t){int k=i<16?(int)i:i>=D3DVERTEXTEXTURESAMPLER0&&i<=D3DVERTEXTEXTURESAMPLER3?16+(int)(i-D3DVERTEXTEXTURESAMPLER0):-1;if(k>=0){S.tex[k]=t;S.texR[k]=g_stereo?twinOf(t):nullptr;}RO(R_TEX,U32(i),U32(keep(t)))return O.SetTexture(d,i,t);}
static void noteDraw(bool buffers){RS->draws++;if(buffers){for(auto v:g_vb)if(v)RS->used.insert(v);if(g_ib)RS->used.insert(g_ib);}for(auto t:S.tex)if(t)RS->used.insert(t);}
#include "blade.h"
#include "hands.h"
#include "gripfx.h"
#include "armdump.h"
static bool hudGone(){                                                         // only when the game's own switch did nothing
 if(!g_hudGone||g_frame-g_hudGone>3||g_replay||g_flat||g_uiCount>=60||!g_stereo||!S.rtR[0]||!g_lat.tracking||!S.vs.hasProj||!S.vsP)return false;EyeC*e=eyesFor(S.vc[S.vs.w2p>=0?S.vs.w2p:204]);if(!e->ui||!fullSize(S.rt[0]))return false;N.ui++;return true;}
#define SEG if(armDump()||gameMark()||hudGone())return D3D_OK;if(gripFx()||pushFx())return D3D_OK;if(g_needView)newView();if(fast())segBegin(d);else if(recMono())segBegin(d,true);
H(HRESULT) hDP(DEV d,D3DPRIMITIVETYPE t,UINT s,UINT n){SEG {UINT q[4]={(UINT)(uintptr_t)g_vb[0],g_vbs[0].o,s,n};swNote(swHash(q,16,7));}  HRESULT r=both(d,[&]{return O.DrawPrimitive(d,t,s,n);});if(R.on){RO(R_DP,U32(g_hudDraw),U32(t),U32(s),U32(n))noteDraw(true);}return r;}
H(HRESULT) hDIP(DEV d,D3DPRIMITIVETYPE t,INT b,UINT m,UINT nv,UINT s,UINT n){if(weaponDraw(d,t,b,m,nv,s,n))return D3D_OK;SEG {UINT q[8]={(UINT)(uintptr_t)g_vb[0],g_vbs[0].o,(UINT)(uintptr_t)g_ib,(UINT)b,m,nv,s,n};swNote(swHash(q,32,9));}  HRESULT r=both(d,[&]{return O.DrawIndexedPrimitive(d,t,b,m,nv,s,n);});if(R.on){RO(R_DIP,U32(g_hudDraw),U32(t),U32(b),U32(m),U32(nv),U32(s),U32(n))noteDraw(true);}return r;}
H(HRESULT) hDPU(DEV d,D3DPRIMITIVETYPE t,UINT n,const void*v,UINT st){SEG {UINT q[4]={(UINT)t,n,st,0};swNote(swHash(q,16,11));} HRESULT r=both(d,[&]{return O.DrawPrimitiveUP(d,t,n,v,st);});g_vb[0]=0;g_vbs[0]={};if(R.on){size_t z=(size_t)primN(t,n)*st;RO(R_DPU,U32(g_hudDraw),U32(t),U32(n),U32(st),U32(z))rb(v,z);noteDraw(false);}return r;}
H(HRESULT) hDIPU(DEV d,D3DPRIMITIVETYPE t,UINT m,UINT nv,UINT n,const void*i,D3DFORMAT f,const void*v,UINT st){SEG HRESULT r=both(d,[&]{return O.DrawIndexedPrimitiveUP(d,t,m,nv,n,i,f,v,st);});g_vb[0]=0;g_vbs[0]={};g_ib=0;if(R.on){size_t z=(size_t)(m+nv)*st,y=(size_t)primN(t,n)*(f==D3DFMT_INDEX32?4:2);RO(R_DIPU,U32(g_hudDraw),U32(t),U32(m),U32(nv),U32(n),U32(f),U32(st),U32(y),U32(z))rb(i,y);rb(v,z);noteDraw(false);}return r;}
static void*swapped(Seg*s,void*b){for(auto&x:s->sub)if(x.first==b)return x.second;return b;}
static void runSeg(DEV d,Seg*s,int k){                                       // draw one recorded pass for eye k; the caller puts the game's state back
  S=s->st;for(int i=0;i<4;i++){auto t=k&&S.rtR[i]?S.rtR[i]:S.rt[i];if(t||i)O.SetRenderTarget(d,i,t);}O.SetDepthStencilSurface(d,k&&S.dsR?S.dsR:S.ds);if(s->sb)IDirect3DStateBlock9_Apply(s->sb);
  if(k)for(int i=0;i<20;i++)if(S.texR[i])O.SetTexture(d,i<16?i:D3DVERTEXTEXTURESAMPLER0+i-16,S.texR[i]);
  if(!s->sub.empty()){for(int i=0;i<4;i++)if(s->vb[i].p){void*q=swapped(s,s->vb[i].p);if(q!=s->vb[i].p)O.SetStreamSource(d,i,(IDirect3DVertexBuffer9*)q,s->vb[i].o,s->vb[i].st);}if(s->ib){void*q=swapped(s,s->ib);if(q!=s->ib)O.SetIndices(d,(IDirect3DIndexBuffer9*)q);}}
  const uint32_t*w=s->w.data(),*end=w+s->w.size();
  auto eye=[&](bool hud,auto draw){if(s->mono){draw();return;}EyeC*e=nullptr;if(S.vs.hasProj)e=eyesFor(S.vc[S.vs.w2p>=0?S.vs.w2p:204]);setEye(d,e,k);if(hud){D3DVIEWPORT9 v;RECT r;hudView(k,v,r);O.SetViewport(d,&v);O.SetScissorRect(d,&r);}draw();restoreConst(d,e);if(hud){O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);}};
#define P(x) ((decltype(x))0)
  while(w<end){uint32_t op=*w++;switch(op){
   case R_VSC:memcpy(S.vc[w[0]<256?w[0]:0],w+2,16*(w[0]+w[1]>256?(w[0]<256?256-w[0]:0):w[1]));O.SetVertexShaderConstantF(d,w[0],(const float*)(w+2),w[1]);w+=2+w[1]*4;break;
   case R_PSC:memcpy(S.pc[w[0]<224?w[0]:0],w+2,16*(w[0]+w[1]>224?(w[0]<224?224-w[0]:0):w[1]));O.SetPixelShaderConstantF(d,w[0],(const float*)(w+2),w[1]);w+=2+w[1]*4;break;
   case R_VSI:O.SetVertexShaderConstantI(d,w[0],(const int*)(w+2),w[1]);w+=2+w[1]*4;break; case R_PSI:O.SetPixelShaderConstantI(d,w[0],(const int*)(w+2),w[1]);w+=2+w[1]*4;break;
   case R_VSB:O.SetVertexShaderConstantB(d,w[0],(const BOOL*)(w+2),w[1]);w+=2+w[1];break; case R_PSB:O.SetPixelShaderConstantB(d,w[0],(const BOOL*)(w+2),w[1]);w+=2+w[1];break;
   case R_VS:useVS((void*)(uintptr_t)w[0]);O.SetVertexShader(d,(IDirect3DVertexShader9*)(uintptr_t)w[0]);w++;break; case R_PS:usePS((void*)(uintptr_t)w[0]);O.SetPixelShader(d,(IDirect3DPixelShader9*)(uintptr_t)w[0]);w++;break;
   case R_TEX:{auto t=(IDirect3DBaseTexture9*)(uintptr_t)w[1],u=k?twinOf(t):nullptr;if(w[0]<16)S.tex[w[0]]=t;O.SetTexture(d,w[0],u?u:t);w+=2;break;}
   case R_SS:O.SetSamplerState(d,w[0],(D3DSAMPLERSTATETYPE)w[1],w[2]);w+=3;break; case R_RS:O.SetRenderState(d,(D3DRENDERSTATETYPE)w[0],w[1]);w+=2;break; case R_TSS:O.SetTextureStageState(d,w[0],(D3DTEXTURESTAGESTATETYPE)w[1],w[2]);w+=3;break;
   case R_FVF:O.SetFVF(d,w[0]);w++;break; case R_DECL:O.SetVertexDeclaration(d,(IDirect3DVertexDeclaration9*)(uintptr_t)w[0]);w++;break; case R_STR:O.SetStreamSource(d,w[0],(IDirect3DVertexBuffer9*)swapped(s,(void*)(uintptr_t)w[1]),w[2],w[3]);w+=4;break; case R_FREQ:O.SetStreamSourceFreq(d,w[0],w[1]);w+=2;break; case R_IB:O.SetIndices(d,(IDirect3DIndexBuffer9*)swapped(s,(void*)(uintptr_t)w[0]));w++;break;
   case R_VP:memcpy(&S.vp,w,sizeof S.vp);O.SetViewport(d,&S.vp);w+=sizeof S.vp/4;break; case R_SC:memcpy(&S.sc,w,sizeof S.sc);O.SetScissorRect(d,&S.sc);w+=sizeof S.sc/4;break;
   case R_XF:O.SetTransform(d,(D3DTRANSFORMSTATETYPE)w[0],(const D3DMATRIX*)(w+1));w+=17;break; case R_CLIP:O.SetClipPlane(d,w[0],(const float*)(w+1));w+=5;break;
   case R_DP:eye(w[0],[&]{O.DrawPrimitive(d,(D3DPRIMITIVETYPE)w[1],w[2],w[3]);});w+=4;break;
   case R_DIP:eye(w[0],[&]{O.DrawIndexedPrimitive(d,(D3DPRIMITIVETYPE)w[1],(INT)w[2],w[3],w[4],w[5],w[6]);});w+=7;break;
   case R_DPU:eye(w[0],[&]{O.DrawPrimitiveUP(d,(D3DPRIMITIVETYPE)w[1],w[2],w+5,w[3]);});w+=5+(w[4]+3)/4;break;
   case R_DIPU:{const uint32_t*ix=w+9,*vx=ix+(w[7]+3)/4;eye(w[0],[&]{O.DrawIndexedPrimitiveUP(d,(D3DPRIMITIVETYPE)w[1],w[2],w[3],w[4],ix,(D3DFORMAT)w[5],vx,w[6]);});w=vx+(w[8]+3)/4;break;}
   case R_CLEAR:{DWORD n=w[0];float z;memcpy(&z,w+3,4);O.Clear(d,n,n?(const D3DRECT*)(w+5):nullptr,w[1],w[2],z,w[4]);w+=5+n*4;break;}
   default:logf("REPLAY bad entry %u",op);w=end;}}
#undef P
}
static void giveBack(DEV d,const decltype(S)&was){S=was;for(int i=0;i<4;i++)if(S.rt[i]||i)O.SetRenderTarget(d,i,S.rt[i]);O.SetDepthStencilSurface(d,S.ds);O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);}
static void flush(){
 if(!R.on)return;R.on=false;DEV d=g_dev;Seg*s=RS;RS=nullptr;
 if(!s->mono&&(s->draws||!s->w.empty())){double t0=msNow();g_replay=true;static decltype(S) was;was=S;T.replayed+=s->draws;runSeg(d,s,1);giveBack(d,was);
  for(int i=0;i<20;i++)if(S.texR[i])O.SetTexture(d,i<16?i:D3DVERTEXTEXTURESAMPLER0+i-16,S.tex[i]);g_replay=false;T.rep+=msNow()-t0;}
 if(g_smoothOn&&cfg.smooth&&(s->draws||!s->w.empty())&&FR.size()<120)FR.push_back(s);else{if(FR.size()>=120)g_frBad=true;segFree(s);}}
// Our saber and lightning go in when the lit scene is finished and the game is about to use it for something else.
static IDirect3DStateBlock9*g_fxSb,*g_endSb;
static void fxRun(DEV d){                                                    // both eyes, into the targets in S
 if(!X.tried)fxInit(d);if(!X.ok)return;if(!g_fxSb&&FAILED(O.CreateStateBlock(d,D3DSBT_ALL,&g_fxSb))){g_fxSb=nullptr;return;}bool gr=g_replay;g_replay=true;IDirect3DStateBlock9_Capture(g_fxSb);
 for(int k=0;k<2;k++){O.SetRenderTarget(d,0,k?S.rtR[0]:S.rt[0]);for(int i=1;i<4;i++)O.SetRenderTarget(d,i,nullptr);O.SetDepthStencilSurface(d,k&&S.dsR?S.dsR:S.ds);fxEye(d,k);}
 for(int i=0;i<4;i++)if(S.rt[i]||i)O.SetRenderTarget(d,i,S.rt[i]);O.SetDepthStencilSurface(d,S.ds);IDirect3DStateBlock9_Apply(g_fxSb);O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);g_replay=gr;}
static uint32_t g_injF=~0u;
static void maybeInject(DEV d){
 if(g_replay||g_injF==g_frame||g_sceneN<20||!g_sceneRt||!S.rtR[0]||!S.ds||!g_main.ok||g_main.frame!=g_vid||!g_lat.tracking||!(FX.saber||FX.zap||FX.mark||HP.on[0]||HP.on[1]))return;g_injF=g_frame;T.inj++;fxRun(d);
 if(g_smoothOn&&cfg.smooth){Seg*s=segNew(d);s->kind=3;s->st=S;for(int i=0;i<4;i++){segRef(s,S.rt[i]);segRef(s,S.rtR[i]);}segRef(s,S.ds);segRef(s,S.dsR);FR.push_back(s);}}
// A buffer that recorded passes still need is about to be refilled: keep a copy of what they saw.
struct Clone{IUnknown*b;UINT n;bool ib;D3DFORMAT f;uint32_t frame;}; static std::vector<Clone> g_cl;
static HRESULT(STDMETHODCALLTYPE*oVBL)(IDirect3DVertexBuffer9*,UINT,UINT,void**,DWORD); static HRESULT(STDMETHODCALLTYPE*oIBL)(IDirect3DIndexBuffer9*,UINT,UINT,void**,DWORD);
static void preserve(void*o,int type){
 bool need=false;for(auto s:FR)if(s->used.count(o)&&swapped(s,o)==o){need=true;break;}if(!need)return;if(type==2){T.texHaz++;return;}T.hazard++;
 UINT n;DWORD u;D3DFORMAT f=D3DFMT_UNKNOWN;if(type==0){D3DVERTEXBUFFER_DESC q;IDirect3DVertexBuffer9_GetDesc((IDirect3DVertexBuffer9*)o,&q);n=q.Size;u=q.Usage;}else{D3DINDEXBUFFER_DESC q;IDirect3DIndexBuffer9_GetDesc((IDirect3DIndexBuffer9*)o,&q);n=q.Size;u=q.Usage;f=q.Format;}
 if(n>4u<<20){g_frBad=true;return;}Clone*c=nullptr;for(auto&x:g_cl)if(x.frame!=g_frame&&x.ib==(type==1)&&x.n>=n&&x.n<=n*2&&(type==0||x.f==f)){c=&x;break;}
 if(!c){IUnknown*b=nullptr;HRESULT r=type==0?O.CreateVertexBuffer(g_dev,n,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,(IDirect3DVertexBuffer9**)&b,nullptr):O.CreateIndexBuffer(g_dev,n,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,f,D3DPOOL_DEFAULT,(IDirect3DIndexBuffer9**)&b,nullptr);if(FAILED(r)||g_cl.size()>200){g_frBad=true;if(b)b->lpVtbl->Release(b);return;}g_cl.push_back({b,n,type==1,f,0});c=&g_cl.back();}
 c->frame=g_frame;void*a=nullptr,*b=nullptr;DWORD rf=u&D3DUSAGE_DYNAMIC?D3DLOCK_NOOVERWRITE:D3DLOCK_READONLY;bool ok=type==0?SUCCEEDED(oVBL((IDirect3DVertexBuffer9*)o,0,0,&a,rf)):SUCCEEDED(oIBL((IDirect3DIndexBuffer9*)o,0,0,&a,rf));
 bool ok2=type==0?SUCCEEDED(oVBL((IDirect3DVertexBuffer9*)c->b,0,0,&b,D3DLOCK_DISCARD)):SUCCEEDED(oIBL((IDirect3DIndexBuffer9*)c->b,0,0,&b,D3DLOCK_DISCARD));if(ok&&ok2&&a&&b)memcpy(b,a,n);else g_frBad=true;
 if(ok)type==0?IDirect3DVertexBuffer9_Unlock((IDirect3DVertexBuffer9*)o):IDirect3DIndexBuffer9_Unlock((IDirect3DIndexBuffer9*)o);if(ok2)type==0?IDirect3DVertexBuffer9_Unlock((IDirect3DVertexBuffer9*)c->b):IDirect3DIndexBuffer9_Unlock((IDirect3DIndexBuffer9*)c->b);
 for(auto s:FR)if(s->used.count(o)&&swapped(s,o)==o)s->sub.push_back({o,c->b});}
static void beforeLock(void*o,DWORD f,int type){if(g_replay||GetCurrentThreadId()!=g_rthread||(f&(D3DLOCK_NOOVERWRITE|D3DLOCK_READONLY)))return;if(R.on&&RS->used.count(o)){T.lockFlush++;flush();}if(!FR.empty())preserve(o,type);}
static uint32_t g_lockFail=0; static void lockRes(const char*k,HRESULT r,DWORD f){if(FAILED(r)&&g_lockFail++<12)logf("LOCK %s failed %08X flags %X",k,(unsigned)r,(unsigned)f);}
H(HRESULT) hVBL(IDirect3DVertexBuffer9*b,UINT o,UINT n,void**p,DWORD f){beforeLock(b,f,0);HRESULT r=oVBL(b,o,n,p,f);lockRes("vertex buffer",r,f);return r;}
H(HRESULT) hIBL(IDirect3DIndexBuffer9*b,UINT o,UINT n,void**p,DWORD f){beforeLock(b,f,1);HRESULT r=oIBL(b,o,n,p,f);lockRes("index buffer",r,f);return r;}
static HRESULT(STDMETHODCALLTYPE*oTXL)(IDirect3DTexture9*,UINT,D3DLOCKED_RECT*,const RECT*,DWORD);H(HRESULT) hTXL(IDirect3DTexture9*b,UINT l,D3DLOCKED_RECT*p,const RECT*r,DWORD f){beforeLock(b,f,2);HRESULT h=oTXL(b,l,p,r,f);lockRes("texture",h,f);return h;}
static void patch(void**slot,void*h);
template<class T1,class F1> static void hookLock(T1*o,F1&orig,void**slot,void*h){if(o&&!orig){orig=(F1)*slot;patch(slot,h);}}
H(HRESULT) hClear(DEV d,DWORD n,const D3DRECT*rc,DWORD f,D3DCOLOR c,float z,DWORD st){
 bool mo=recMono();if((fast()&&(S.dsR||!S.ds||!(f&(D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL))))||mo){segBegin(d,mo);if(!R.on)return O.Clear(d,n,rc,f,c,z,st);uint32_t zb;memcpy(&zb,&z,4);if(!rc)n=0;RO(R_CLEAR,U32(n),U32(f),U32(c),zb,U32(st))if(n)rb(rc,n*16);return O.Clear(d,n,rc,f,c,z,st);}
 flush();g_frBad=true;HRESULT r=O.Clear(d,n,rc,f,c,z,st);if(!g_stereo||(!S.rtR[0]&&!S.dsR))return r;
 if(!S.rtR[0])f&=~D3DCLEAR_TARGET;if(!S.dsR)f&=~(D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL);if(!f)return r;
 for(int i=0;i<4;i++)if(S.rtR[i])O.SetRenderTarget(d,i,S.rtR[i]);if(S.dsR)O.SetDepthStencilSurface(d,S.dsR);
 O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);O.Clear(d,n,rc,f,c,z,st);
 for(int i=0;i<4;i++)if(S.rtR[i])O.SetRenderTarget(d,i,S.rt[i]);if(S.dsR)O.SetDepthStencilSurface(d,S.ds);O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);return r;}
static IDirect3DSurface9*tw(IDirect3DSurface9*s){return s==g_bb?g_bbR:twinOf(s);}
static void copyEyes(DEV d,Seg*s){O.StretchRect(d,s->a,s->hra?&s->ra:nullptr,s->b,s->hrb?&s->rb:nullptr,s->f);if(auto y=tw(s->b)){auto x=tw(s->a);O.StretchRect(d,x?x:s->a,s->hra?&s->ra:nullptr,y,s->hrb?&s->rb:nullptr,s->f);}}
H(HRESULT) hStretch(DEV d,IDirect3DSurface9*a,const RECT*ra,IDirect3DSurface9*b,const RECT*rb,D3DTEXTUREFILTERTYPE f){flush();if(a==S.rt[0])maybeInject(d);HRESULT r=O.StretchRect(d,a,ra,b,rb,f);if(g_stereo){auto y=tw(b);if(y){auto x=tw(a);O.StretchRect(d,x?x:a,ra,y,rb,f);}}
 if(g_smoothOn&&cfg.smooth&&!g_replay&&GetCurrentThreadId()==g_rthread&&SUCCEEDED(r)){Seg*s=segNew(d);s->kind=1;s->a=a;s->b=b;if(ra)s->ra=*ra,s->hra=true;if(rb)s->rb=*rb,s->hrb=true;s->f=f;segRef(s,a);segRef(s,b);FR.push_back(s);}return r;}
H(HRESULT) hFill(DEV d,IDirect3DSurface9*s,const RECT*rc,D3DCOLOR c){flush();HRESULT r=O.ColorFill(d,s,rc,c);if(g_stereo)if(auto t=tw(s))O.ColorFill(d,t,rc,c);
 if(g_smoothOn&&cfg.smooth&&!g_replay&&GetCurrentThreadId()==g_rthread&&SUCCEEDED(r)){Seg*q=segNew(d);q->kind=2;q->a=s;if(rc)q->ra=*rc,q->hra=true;q->c=c;segRef(q,s);FR.push_back(q);}return r;}
H(HRESULT) hEnd(DEV d){flush();return O.EndScene(d);}
H(HRESULT) hGRTD(DEV d,IDirect3DSurface9*a,IDirect3DSurface9*b){flush();return O.GetRenderTargetData(d,a,b);}
H(HRESULT) hUpS(DEV d,IDirect3DSurface9*a,const RECT*r,IDirect3DSurface9*b,const POINT*p){flush();return O.UpdateSurface(d,a,r,b,p);}
H(HRESULT) hUpT(DEV d,IDirect3DBaseTexture9*a,IDirect3DBaseTexture9*b){if(GetCurrentThreadId()==g_rthread)flush();return O.UpdateTexture(d,a,b);}
H(HRESULT) hSBlock(DEV d,D3DSTATEBLOCKTYPE t,IDirect3DStateBlock9**o){N.stateBlk++;return O.CreateStateBlock(d,t,o);}
// D3D9Ex has no managed pool: try the runtime's managed-ex pool first, then dynamic, then plain default.
static int g_poolMode=-1; static bool g_poolOk[3]={true,true,true}; static uint32_t g_poolN[3],g_poolFail;
template<class F> static HRESULT pooled(D3DPOOL p,DWORD u,F make){
 if(!g_ex||p!=D3DPOOL_MANAGED)return make(p,u);
 static const D3DPOOL P[3]={(D3DPOOL)6,D3DPOOL_DEFAULT,D3DPOOL_DEFAULT};DWORD U[3]={u,(u|D3DUSAGE_DYNAMIC)&~(DWORD)D3DUSAGE_AUTOGENMIPMAP,u};HRESULT r=E_FAIL;
 for(int i=0;i<3;i++){if(!g_poolOk[i])continue;r=make(P[i],U[i]);if(SUCCEEDED(r)){if(g_poolMode<0){g_poolMode=i;logf("POOL managed resources handled by method %d",i);}g_poolN[i]++;return r;}}
 if(g_poolFail++<20)logf("POOL creation failed hr=%08X usage=%X",(unsigned)r,(unsigned)u);return r;}
H(HRESULT) hTex(DEV d,UINT w,UINT h,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DTexture9**o,HANDLE*sh){
 HRESULT r=pooled(p,u,[&](D3DPOOL q,DWORD v){return O.CreateTexture(d,w,h,l,v,f,q,o,sh);});
 if(SUCCEEDED(r)&&o&&*o)hookLock(*o,oTXL,(void**)&(*o)->lpVtbl->LockRect,(void*)hTXL);
 if(SUCCEEDED(r)&&(u&(D3DUSAGE_RENDERTARGET|D3DUSAGE_DEPTHSTENCIL))){bool s=g_stereo&&(screenLike(w,h)||(w==h&&w>=128&&f==D3DFMT_A16B16G16R16F));logf("TARGET tex %ux%u lv%u use=%X fmt=%u %s",w,h,l,(unsigned)u,(unsigned)f,s?"PAIRED":"mono");
  if(s){IDirect3DTexture9*t=nullptr;if(SUCCEEDED(O.CreateTexture(d,w,h,l,u,f,p,&t,nullptr))){IDirect3DTexture9*a=*o;DWORD lv=IDirect3DTexture9_GetLevelCount(a);
    for(DWORD i=0;i<lv;i++){IDirect3DSurface9*x=nullptr,*y=nullptr;IDirect3DTexture9_GetSurfaceLevel(a,i,&x);IDirect3DTexture9_GetSurfaceLevel(t,i,&y);if(x&&y){setTwin(x,y);}else if(y)IDirect3DSurface9_Release(y);if(x)IDirect3DSurface9_Release(x);}
    setTwin((IDirect3DBaseTexture9*)a,(IDirect3DBaseTexture9*)t);}else logf("TARGET twin failed");}}
 return r;}
H(HRESULT) hVol(DEV d,UINT w,UINT h,UINT z,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DVolumeTexture9**o,HANDLE*s){return pooled(p,u,[&](D3DPOOL q,DWORD v){return O.CreateVolumeTexture(d,w,h,z,l,v,f,q,o,s);});}
H(HRESULT) hCube(DEV d,UINT e,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DCubeTexture9**o,HANDLE*s){return pooled(p,u,[&](D3DPOOL q,DWORD v){return O.CreateCubeTexture(d,e,l,v,f,q,o,s);});}
H(HRESULT) hVB(DEV d,UINT n,DWORD u,DWORD f,D3DPOOL p,IDirect3DVertexBuffer9**o,HANDLE*s){return pooled(p,u,[&](D3DPOOL q,DWORD v){return O.CreateVertexBuffer(d,n,v,f,q,o,s);})+(o&&*o?(hookLock(*o,oVBL,(void**)&(*o)->lpVtbl->Lock,(void*)hVBL),0):0);}
H(HRESULT) hIB(DEV d,UINT n,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DIndexBuffer9**o,HANDLE*s){return pooled(p,u,[&](D3DPOOL q,DWORD v){return O.CreateIndexBuffer(d,n,v,f,q,o,s);})+(o&&*o?(hookLock(*o,oIBL,(void**)&(*o)->lpVtbl->Lock,(void*)hIBL),0):0);}
H(HRESULT) hRTS(DEV d,UINT w,UINT h,D3DFORMAT f,D3DMULTISAMPLE_TYPE m,DWORD q,BOOL lk,IDirect3DSurface9**o,HANDLE*s){HRESULT r=O.CreateRenderTarget(d,w,h,f,m,q,lk,o,s);if(SUCCEEDED(r)){bool p=g_stereo&&screenLike(w,h);logf("TARGET rt %ux%u fmt=%u ms=%u %s",w,h,(unsigned)f,(unsigned)m,p?"PAIRED":"mono");IDirect3DSurface9*t=nullptr;if(p&&SUCCEEDED(O.CreateRenderTarget(d,w,h,f,m,q,lk,&t,nullptr)))setTwin(*o,t);}return r;}
H(HRESULT) hDSS(DEV d,UINT w,UINT h,D3DFORMAT f,D3DMULTISAMPLE_TYPE m,DWORD q,BOOL dc,IDirect3DSurface9**o,HANDLE*s){HRESULT r=O.CreateDepthStencilSurface(d,w,h,f,m,q,dc,o,s);if(SUCCEEDED(r)){bool p=g_stereo&&(screenLike(w,h)||(w==h&&w>=128&&w<=1024));logf("TARGET ds %ux%u fmt=%u ms=%u %s",w,h,(unsigned)f,(unsigned)m,p?"PAIRED":"mono");IDirect3DSurface9*t=nullptr;if(p&&SUCCEEDED(O.CreateDepthStencilSurface(d,w,h,f,m,q,dc,&t,nullptr)))setTwin(*o,t);}return r;}
// ------------------------------------------------------------------------------------------------ frame hand-over
static int g_slot=0; static struct { IDirect3DTexture9*t[2]; IDirect3DSurface9*s[2]; HANDLE h[2]; IDirect3DQuery9*q; bool busy; FrameOut f; } g_sh[3];
static void pump(int must){                                                 // pass finished pictures on, oldest first; only wait for slot 'must'
 for(int k=0;k<3;k++){int i=(g_slot+k)%3;auto&s=g_sh[i];if(!s.busy)continue;DWORD t0=GetTickCount();HRESULT r;while((r=IDirect3DQuery9_GetData(s.q,nullptr,0,D3DGETDATA_FLUSH))==S_FALSE&&i==must&&GetTickCount()-t0<60)Sleep(0);if(r==S_FALSE&&i!=must)return;s.busy=false;vrSubmit(s.f);}} static bool g_shBad=false; static uint32_t g_worldFrames=0;
static void dropBB(){flush();if(g_black){IDirect3DTexture9_Release(g_black);g_black=nullptr;}frClear();for(auto q:g_free){if(q->sb)IDirect3DStateBlock9_Release(q->sb);delete q;}g_free.clear();for(auto&c:g_cl)c.b->lpVtbl->Release(c.b);g_cl.clear();if(g_fxSb)IDirect3DStateBlock9_Release(g_fxSb);if(g_endSb)IDirect3DStateBlock9_Release(g_endSb);g_fxSb=g_endSb=nullptr;fxLost();if(g_sb)IDirect3DStateBlock9_Release(g_sb);g_sb=nullptr;for(auto&s:g_sh){for(int e=0;e<2;e++){if(s.s[e])IDirect3DSurface9_Release(s.s[e]);if(s.t[e])IDirect3DTexture9_Release(s.t[e]);}if(s.q)IDirect3DQuery9_Release(s.q);memset((void*)&s,0,sizeof s);}if(g_bbR)IDirect3DSurface9_Release(g_bbR);if(g_bb)IDirect3DSurface9_Release(g_bb);g_bb=g_bbR=nullptr;}
static void texStats();
static void takeBB(DEV d){dropBB();{static bool tp=false;if(!tp){tp=true;if(HMODULE m=LoadLibraryA("winmm.dll"))if(auto f=(UINT(WINAPI*)(UINT))GetProcAddress(m,"timeBeginPeriod"))f(1);}}g_dev=d;g_rthread=GetCurrentThreadId();g_drawThread=g_rthread;if(g_stereo&&FAILED(O.CreateStateBlock(d,D3DSBT_ALL,&g_sb))){g_sb=nullptr;logf("STEREO fast drawing not available");}if(FAILED(O.GetBackBuffer(d,0,0,D3DBACKBUFFER_TYPE_MONO,&g_bb)))return;D3DSURFACE_DESC q;IDirect3DSurface9_GetDesc(g_bb,&q);g_bbW=q.Width;g_bbH=q.Height;
 if(g_stereo&&FAILED(O.CreateRenderTarget(d,q.Width,q.Height,q.Format,q.MultiSampleType,q.MultiSampleQuality,FALSE,&g_bbR,nullptr)))logf("STEREO back buffer twin failed");
 memset(S.rt,0,sizeof S.rt);memset(S.rtR,0,sizeof S.rtR);memset(S.tex,0,sizeof S.tex);memset(S.texR,0,sizeof S.texR);S.rt[0]=g_bb;S.rtR[0]=g_bbR;IDirect3DSurface9*ds=nullptr;O.GetDepthStencilSurface(d,&ds);S.ds=ds;S.dsR=nullptr;
 if(ds){IDirect3DSurface9*t=twinOf(ds);D3DSURFACE_DESC z;IDirect3DSurface9_GetDesc(ds,&z);if(!t&&g_stereo&&screenLike(z.Width,z.Height)&&SUCCEEDED(O.CreateDepthStencilSurface(d,z.Width,z.Height,z.Format,z.MultiSampleType,z.MultiSampleQuality,FALSE,&t,nullptr)))setTwin(ds,t);S.dsR=twinOf(ds);IDirect3DSurface9_Release(ds);}
 if(g_stereo&&SUCCEEDED(O.CreateTexture(d,4,4,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&g_black,nullptr))){IDirect3DSurface9*b=nullptr;IDirect3DTexture9_GetSurfaceLevel(g_black,0,&b);if(b){O.ColorFill(d,b,nullptr,0xff000000);IDirect3DSurface9_Release(b);}}
 O.GetViewport(d,&S.vp);O.GetScissorRect(d,&S.sc);vrSwapSize(g_bbW,g_bbH);logf("SCREEN %ux%u fmt=%u ms=%u stereo=%d",g_bbW,g_bbH,(unsigned)q.Format,(unsigned)q.MultiSampleType,g_stereo);}
static void savePics(uint32_t n){static int cnt=0;if(cnt++>40)return;typedef HRESULT(WINAPI*F)(LPCSTR,int,IDirect3DSurface9*,const PALETTEENTRY*,const RECT*);static F f=(F)GetProcAddress(GetModuleHandleA("d3dx9_41.dll"),"D3DXSaveSurfaceToFileA");if(!f)return;
 char p[MAX_PATH];for(int e=0;e<2;e++){snprintf(p,sizeof p,"%s\\pictures\\frame%06u_%s.jpg",g_dir,n,e?"R":"L");IDirect3DSurface9*s=e?g_bbR:g_bb;if(s)f(p,1,s,nullptr,nullptr);}logf("PICTURE saved frame %u",n);}
static float bright(DEV d,IDirect3DSurface9*s){                               // average light level of a finished picture, 0..255
 static IDirect3DSurface9*rt,*sys;if(!rt&&(FAILED(O.CreateRenderTarget(d,32,18,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&rt,nullptr))||FAILED(O.CreateOffscreenPlainSurface(d,32,18,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&sys,nullptr))))return -1;
 D3DLOCKED_RECT r;if(!s||!sys||FAILED(O.StretchRect(d,s,nullptr,rt,nullptr,D3DTEXF_LINEAR))||FAILED(O.GetRenderTargetData(d,rt,sys))||FAILED(IDirect3DSurface9_LockRect(sys,&r,nullptr,D3DLOCK_READONLY)))return -1;
 float t=0;for(int y=0;y<18;y++)for(int x=0;x<32;x++){DWORD c=((DWORD*)((BYTE*)r.pBits+y*r.Pitch))[x];t+=((c&255)+(c>>8&255)+(c>>16&255))/3.f;}IDirect3DSurface9_UnlockRect(sys);return t/(32*18);}
static IDirect3DSurface9*g_sys;static UINT g_sysW,g_sysH;
static void cpuFrame(DEV d,bool flat){                                        // read both pictures back and hand over plain pixels
 if(g_sys&&(g_sysW!=g_bbW||g_sysH!=g_bbH)){IDirect3DSurface9_Release(g_sys);g_sys=nullptr;}
 D3DSURFACE_DESC q;IDirect3DSurface9_GetDesc(g_bb,&q);if(!g_sys){if(q.MultiSampleType||FAILED(O.CreateOffscreenPlainSurface(d,g_bbW,g_bbH,q.Format,D3DPOOL_SYSTEMMEM,&g_sys,nullptr)))return;g_sysW=g_bbW;g_sysH=g_bbH;std::lock_guard<std::mutex> l(g_cpuMx);for(auto&p:g_cpuPix){free(p);p=(uint32_t*)calloc(g_bbW*g_bbH,4);}}
 for(int e=0;e<2;e++){if(FAILED(O.GetRenderTargetData(d,e&&!flat?g_bbR:g_bb,g_sys)))return;D3DLOCKED_RECT r;if(FAILED(IDirect3DSurface9_LockRect(g_sys,&r,nullptr,D3DLOCK_READONLY)))return;{std::lock_guard<std::mutex> l(g_cpuMx);for(UINT y=0;y<g_bbH;y++)memcpy(g_cpuPix[e]+y*g_bbW,(BYTE*)r.pBits+y*r.Pitch,g_bbW*4);}IDirect3DSurface9_UnlockRect(g_sys);}
 FrameOut f{};f.cpu=true;f.w=g_bbW;f.h=g_bbH;f.flat=flat;for(int e=0;e<2;e++){f.eye[e]=g_lat.eye[e];f.fov[e]=g_lat.fov[e];}vrSubmit(f);}
static double g_budget=20,g_work=0,g_directT=0;
static void handOver(DEV d,bool flat){
 if(g_shareFail)g_shBad=true;
 if(g_stereo&&g_lat.tracking&&g_bb&&g_bbR&&g_shBad)cpuFrame(d,flat);
 else if(g_stereo&&g_lat.tracking&&g_bb&&g_bbR){
  g_stage="waiting for the graphics card";double tw=msNow();pump(g_slot);g_stage="handing over to the headset";T.wait+=msNow()-tw;tw=msNow();
  auto&s=g_sh[g_slot];for(int e=0;e<2;e++)if(!s.t[e]){HRESULT r=O.CreateTexture(d,g_bbW,g_bbH,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&s.t[e],&s.h[e]);if(FAILED(r)){logf("SHARE texture failed %08X",(unsigned)r);g_shBad=true;break;}IDirect3DTexture9_GetSurfaceLevel(s.t[e],0,&s.s[e]);}
  if(!g_shBad){if(!s.q)O.CreateQuery(d,D3DQUERYTYPE_EVENT,&s.q);
  O.StretchRect(d,g_bb,nullptr,s.s[0],nullptr,D3DTEXF_NONE);O.StretchRect(d,flat?g_bb:g_bbR,nullptr,s.s[1],nullptr,D3DTEXF_NONE);
  FrameOut f{};f.w=g_bbW;f.h=g_bbH;f.flat=flat;f.slot=g_slot;for(int e=0;e<2;e++){f.tex[e]=s.h[e];f.eye[e]=g_lat.eye[e];f.fov[e]=g_lat.fov[e];}s.f=f;if(s.q){IDirect3DQuery9_Issue(s.q,D3DISSUE_END);s.busy=true;IDirect3DQuery9_GetData(s.q,nullptr,0,D3DGETDATA_FLUSH);}else vrSubmit(f);g_slot=(g_slot+1)%3;}T.share+=msNow()-tw;
  }
}
static void frameEnd(DEV d){if(g_needView)newView();
 flush();
 static LARGE_INTEGER last,fq;LARGE_INTEGER now;if(!fq.QuadPart)QueryPerformanceFrequency(&fq);QueryPerformanceCounter(&now);float dt=last.QuadPart?(float)((double)(now.QuadPart-last.QuadPart)/fq.QuadPart):.033f;last=now;
 bool flat=N.world<20;g_flat=flat;if(!flat)g_worldFrames++;
 if(g_stereo&&g_lat.tracking&&g_bbR&&!flat&&(g_worldFrames==300||g_worldFrames%1800==0)&&g_worldFrames<=36000)savePics(g_frame);
 handOver(d,flat);g_directT=msNow();
 if(g_trace>0){g_trace=0;logf("TRACE end");}
 static float acc=0;static uint32_t fr=0,last3=0,inMode=0;static int traces=0,mode=-1;acc+=dt;fr++;int now3=flat?(N.ui>=5?1:0):2;if(now3!=mode){mode=now3;inMode=0;logf("MODE %s (draws %u world %u ui %u)",mode==2?"GAMEPLAY 3D":mode==1?"MENU on screen":"video or loading",N.draws,N.world,N.ui);}
 if(++inMode==(mode==2?90u:45u)&&traces<6&&mode>0){traces++;g_trace=400;logf("TRACE of one %s frame:",mode==2?"gameplay":"menu");if(g_bb&&g_bbR&&g_stereo)savePics(g_frame);}(void)last3;
 if(acc>=5){char l[256],k[96];luaStats(l,sizeof l);inputStats(k,sizeof k);uint32_t t=g_match+g_miss;g_matchPct=t?100.f*g_match/t:0;logf("F%u %.0f fps %s draws=%u both=%u world=%u ui=%u hud=%u mono=%u badVP=%u noDS=%u sb=%u light L%.1f R%.1f | cam followed %.0f%% eng=(%.2f %.2f %.2f) | %s | %s",(unsigned)g_frame,fr/acc,mode==2?"3D":mode?"MENU":"FLAT",N.draws,N.both,N.world,N.ui,N.hud,N.mono,N.badVP,N.noDS,N.stateBlk,g_bb?bright(d,g_bb):-1,g_bbR?bright(d,g_bbR):-1,g_matchPct,g_engineEye.x,g_engineEye.y,g_engineEye.z,l,k);logf("VIEW eyes need %.2f x %.2f, the game's camera covers %.2f x %.2f, widened %.2f",g_vNeed[0],g_vNeed[1],g_vHas[0],g_vHas[1],(float)g_fovMul);logf("SMOOTH %s: %.0f extra pictures/s, %.1f ms each, may use %.0f ms, game step %.1f ms (own work+sleep %.1f), passes kept %u, refilled buffers %u textures %u, skipped %u | SABER %s, put into %u of %u pictures, parts of the game's own: %u known %u hidden",g_smoothOn?"on":"off",T.extra/acc,T.extra?T.xms/T.extra:0,g_budget,g_frameAvg,g_work,(unsigned)FR.size(),T.hazard,T.texHaz,T.bad,FX.saber?"in hand":"not shown",T.inj,(unsigned)fr,(unsigned)g_part.size(),g_whid);g_whid=0;logf("TIME per frame: passes %.0f, replayed draws %.0f, capture %.2f ms, replay %.2f ms, gpu wait %.2f ms, hand-over %.2f ms, lock flushes %.1f",(double)T.seg/fr,(double)T.replayed/fr,T.cap/fr,T.rep/fr,T.wait/fr,T.share/fr,(double)T.lockFlush/fr);memset(&T,0,sizeof T);texStats();g_match=g_miss=0;acc=0;fr=0;}
 if(vrRunning()){static DWORD t0=0;DWORD t=GetTickCount();if(t-t0<11&&t>=t0)Sleep(11-(t-t0));t0=GetTickCount();}      // no vsync any more: stop intros racing at thousands of frames a second
 weaponLearn();NL=N;g_uiCount=(int)N.ui;g_worldDraws=(int)N.world;memset(&N,0,sizeof N);inputUpdate(dt);}
static void newView(){                                                       // the newest head and hand positions for the next picture
 g_needView=false;g_vid++;static double last=0;double t=msNow();float dt=(float)clampf((float)(t-last),0,100);last=t;
 {std::lock_guard<std::mutex> k(g_viewMx);g_lat=g_view;g_latRec=g_recenter;}
 g_latLocal=viewNow();for(int e=0;e<2;e++){Pose&p=g_latLocal.eye[e];p.p=rot(conj(g_latRec.q),g_lat.eye[e].p-g_latRec.p);p.q=qnorm(conj(g_latRec.q)*g_lat.eye[e].q);}
 tiltNow(dt);fxPick(g_latLocal,dt);if(g_extra&&SM.any)g_useBase=smEval(t);}
static void fxHand(){Base&b=g_useBase;FX.zFrom=b.pos(g_latLocal.h.grip[0].p)+b.dir(rot(g_latLocal.h.aim[0].q,{0,0,1}))*(.08f*b.scale);}
// ------------------------------------------------------------------------------------------------ extra pictures between two game steps
static void redraw(DEV d){                                                   // the whole recorded frame again, both eyes, from the current view
 g_replay=true;static decltype(S) was;was=S;if(!g_endSb&&FAILED(O.CreateStateBlock(d,D3DSBT_ALL,&g_endSb))){g_endSb=nullptr;g_replay=false;return;}IDirect3DStateBlock9_Capture(g_endSb);
 if(SUCCEEDED(O.BeginScene(d))){for(auto s:FR){if(s->kind==1)copyEyes(d,s);else if(s->kind==2){O.ColorFill(d,s->a,s->hra?&s->ra:nullptr,s->c);if(auto t=tw(s->a))O.ColorFill(d,t,s->hra?&s->ra:nullptr,s->c);}else if(s->kind==3){S=s->st;if(g_main.ok&&g_main.frame==g_vid)fxRun(d);}else{runSeg(d,s,0);if(!s->mono)runSeg(d,s,1);}}O.EndScene(d);}
 giveBack(d,was);IDirect3DStateBlock9_Apply(g_endSb);O.SetViewport(d,&S.vp);O.SetScissorRect(d,&S.sc);g_replay=false;}
static bool thumb(DEV d,IDirect3DSurface9*s,std::vector<uint8_t>&o){
 static IDirect3DSurface9*sys;IDirect3DSurface9*rt=nullptr;if(FAILED(O.CreateRenderTarget(d,64,36,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&rt,nullptr)))return false;if(!sys)O.CreateOffscreenPlainSurface(d,64,36,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&sys,nullptr);
 bool ok=false;D3DLOCKED_RECT r;if(sys&&SUCCEEDED(O.StretchRect(d,s,nullptr,rt,nullptr,D3DTEXF_LINEAR))&&SUCCEEDED(O.GetRenderTargetData(d,rt,sys))&&SUCCEEDED(IDirect3DSurface9_LockRect(sys,&r,nullptr,D3DLOCK_READONLY))){o.resize(64*36*4);for(int y=0;y<36;y++)memcpy(&o[y*256],(BYTE*)r.pBits+y*r.Pitch,256);IDirect3DSurface9_UnlockRect(sys);ok=true;}IDirect3DSurface9_Release(rt);return ok;}
static bool g_recheck=false; static const double g_ivBest=33.4; static int g_smFail=0; static double g_lastEntry=0,g_exit=0,g_cost=2; static int g_hold=0;
static void selfCheck(DEV d){                                                // redraw from the same place: the picture must come out the same
 std::vector<uint8_t> a[2],b[2];if(!thumb(d,g_bb,a[0])||!thumb(d,g_bbR,a[1]))return;g_vid++;g_extra=true;redraw(d);g_extra=false;if(!thumb(d,g_bb,b[0])||!thumb(d,g_bbR,b[1]))return;
 float m[2]={0,0};int off=0;for(int e=0;e<2;e++){for(size_t i=0;i<a[e].size();i++)if((i&3)!=3){int q=abs(a[e][i]-b[e][i]);m[e]+=q;if(q>24)off++;}m[e]/=64*36*3;}bool bad=m[0]>3||m[1]>3;logf("SMOOTH self-check: redrawn picture differs by L %.2f R %.2f of 255, %d of 13824 values far off -> %s",m[0],m[1],off,bad?"NOT the same":"good");if(!bad)g_smFail=0;if(bad)g_recheck=true;if(bad&&++g_smFail>=3)logf("SMOOTH switched off: redrawn pictures are not right");}
static void extras(DEV d,double entry){
 double iv=entry-g_lastEntry;g_lastEntry=entry;if(iv>5&&iv<100)g_frameAvg+=(iv-g_frameAvg)*.1;g_work+=((entry-g_exit)-g_work)*.1;const double P=g_periodMs;
 const bool can=cfg.smooth&&cfg.fastStereo&&g_stereo&&g_bbR&&g_sb&&g_lat.tracking&&g_smFail<3&&P>4,want=can&&!g_flat&&g_worldFrames>30&&g_frameAvg>P*1.5;
 bool was=g_smoothOn;g_smoothOn=want;if(was!=want)logf("SMOOTH movement %s (game step %.1f ms, headset picture %.1f ms)",want?"ON":"off",g_frameAvg,P);
 if(!want||!was||FR.empty()||g_frBad||g_flat||!g_main.ok){if(want&&was)T.bad++;return;}
 static uint32_t nx=0;if(g_worldFrames>=nx){static int c=0;nx=g_worldFrames+(c++<3?200:3000);g_recheck=false;selfCheck(d);if(g_recheck)nx=g_worldFrames+2;}
 // use only time the game would have slept away: if its steps get longer, take less
 static float ov=0,rise=.5f;if(iv<100){if(iv>g_ivBest*1.06+.8)ov++;else ov=fmaxf(0,ov-.25f);}rise=fminf(.5f,rise*1.003f);if(ov>=2){ov=0;g_budget-=4;g_hold=15;rise=fmaxf(.01f,rise*.75f);if(g_budget<0)g_budget=0;}else if(g_hold>0)g_hold--;else if(g_budget<27)g_budget+=rise;
#ifdef TEST_FX
 g_budget=70;
#endif
 const double gap=P<g_frameAvg/3?P:g_frameAvg/3;for(int i=1;i<=3;i++){double at=g_directT+i*gap;if(at-entry>g_budget)break;double go=at-g_cost;for(;;){pump(-1);double r=go-msNow();if(r<=0)break;Sleep(r>2.5?1:0);}
  double t0=msNow();g_swK=fminf(1.f,(float)((i+1)*gap/g_frameAvg));g_extra=true;newView();redraw(d);if(cfg.smooth)handOver(d,false);g_extra=false;double c=msNow()-t0;g_cost+=(c-g_cost)*.1;T.extra++;T.xms+=c;
#ifdef TEST_FX
  logf("PATH extra t %.1f x %.4f",msNow(),g_useBase.origin.x);if(g_worldFrames%60==40)savePics(g_frame*10+i);
#endif
 }}
#include "window.h"
H(HRESULT) hPresent(DEV d,const RECT*a,const RECT*b,HWND h,const RGNDATA*r){double t=msNow();g_drawThread=GetCurrentThreadId();g_stage="finishing the picture";frameEnd(d);g_stage="extra pictures";extras(d,t);{const double P=g_periodMs,av=g_frameAvg>1?g_frameAvg:33.3;g_swK=(float)fmin(1.,(P<av/3?P:av/3)/av);static uint32_t n=0;if(++n%300==0){logf("SMOOTH world: %d of %d draws were moving",g_swMoved,g_swSeen);g_swMoved=g_swSeen=0;}}frClear();g_frame++;if(g_win&&!(g_frame%90))winHold(g_win);g_needView=true;g_stage="showing it in the window";HRESULT q=O.Present(d,a,b,h,r);g_exit=msNow();g_stage="the game's own work";return q;}
static void fixPP(D3DPRESENT_PARAMETERS*p){logf("PRESENT asked %ux%u fmt=%u windowed=%d interval=%X ms=%u",p->BackBufferWidth,p->BackBufferHeight,(unsigned)p->BackBufferFormat,p->Windowed,p->PresentationInterval,(unsigned)p->MultiSampleType);if(vrRunning()){p->Windowed=TRUE;p->FullScreen_RefreshRateInHz=0;p->PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;}}
H(HRESULT) hReset(DEV d,D3DPRESENT_PARAMETERS*p){dropBB();fixPP(p);HRESULT r=O.Reset(d,p);logf("RESET hr=%08X",(unsigned)r);if(SUCCEEDED(r)){takeBB(d);winHold(g_win);}return r;}
static void patch(void**slot,void*h){DWORD o;VirtualProtect(slot,4,PAGE_READWRITE,&o);*slot=h;VirtualProtect(slot,4,o,&o);}
static void hookDevice(DEV d){VT*v=(VT*)d->lpVtbl;static bool done=false;if(done)return;done=true;O=*v;
#define P(n,h) patch((void**)&v->n,(void*)h);
 P(SetVertexShaderConstantF,hSetVSC)P(SetPixelShaderConstantF,hSetPSC)P(SetVertexShader,hSetVS)P(SetPixelShader,hSetPS)P(CreateVertexShader,hCreateVS)P(CreatePixelShader,hCreatePS)
 P(SetRenderTarget,hSetRT)P(SetDepthStencilSurface,hSetDS)P(SetViewport,hSetVP)P(SetScissorRect,hSetSc)P(SetTexture,hSetTex)P(DrawPrimitive,hDP)P(DrawIndexedPrimitive,hDIP)P(DrawPrimitiveUP,hDPU)P(DrawIndexedPrimitiveUP,hDIPU)
 P(SetVertexShaderConstantI,hVSI)P(SetPixelShaderConstantI,hPSI)P(SetVertexShaderConstantB,hVSB)P(SetPixelShaderConstantB,hPSB)P(SetSamplerState,hSS)P(SetRenderState,hRS)P(SetTextureStageState,hTSS)P(SetFVF,hFVF)P(SetVertexDeclaration,hDecl)P(SetStreamSource,hStr)P(SetStreamSourceFreq,hFreq)P(SetIndices,hIdx)P(SetTransform,hXf)P(SetClipPlane,hClip)P(EndScene,hEnd)P(GetRenderTargetData,hGRTD)P(UpdateSurface,hUpS)P(UpdateTexture,hUpT)
 P(Clear,hClear)P(StretchRect,hStretch)P(ColorFill,hFill)P(CreateStateBlock,hSBlock)P(CreateTexture,hTex)P(CreateVolumeTexture,hVol)P(CreateCubeTexture,hCube)P(CreateVertexBuffer,hVB)P(CreateIndexBuffer,hIB)P(CreateRenderTarget,hRTS)P(CreateDepthStencilSurface,hDSS)P(Present,hPresent)P(Reset,hReset)
 logf("HOOK device methods READY (46)");}
static void poolSelfTest(DEV d);
static HRESULT(STDMETHODCALLTYPE*oCreateDevice)(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice9**);
H(HRESULT) hCreateDevice(IDirect3D9*s,UINT a,D3DDEVTYPE t,HWND w,DWORD f,D3DPRESENT_PARAMETERS*p,IDirect3DDevice9**o){
 vrStart();fixPP(p);HRESULT r=E_FAIL;IDirect3D9Ex*x=nullptr;
 if(vrRunning()&&SUCCEEDED(IDirect3D9_QueryInterface(s,kIID9Ex,(void**)&x))&&x){IDirect3DDevice9Ex*e=nullptr;r=IDirect3D9Ex_CreateDeviceEx(x,a,t,w,f,p,nullptr,&e);logf("DEVICE Ex hr=%08X flags=%X",(unsigned)r,(unsigned)f);if(SUCCEEDED(r)){*o=(IDirect3DDevice9*)e;g_ex=g_stereo=true;}IDirect3D9Ex_Release(x);}
 if(FAILED(r)){r=oCreateDevice(s,a,t,w,f,p,o);logf("DEVICE plain (no VR) hr=%08X",(unsigned)r);}
 if(SUCCEEDED(r)){hookDevice(*o);if(g_ex)poolSelfTest(*o);takeBB(*o);winHold(w?w:p->hDeviceWindow);}return r;}
// Draw with a texture and a vertex buffer from each memory method and read the pixels back. Only methods that really draw are used.
int iatHook(const char*,const char*,void*,void**);
typedef HRESULT(WINAPI*XTex)(DEV,LPCVOID,UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,PALETTEENTRY*,IDirect3DTexture9**);typedef HRESULT(WINAPI*XCube)(DEV,LPCVOID,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,PALETTEENTRY*,IDirect3DCubeTexture9**);
typedef HRESULT(WINAPI*XVol)(DEV,LPCVOID,UINT,UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,PALETTEENTRY*,IDirect3DVolumeTexture9**);typedef HRESULT(WINAPI*XVolC)(DEV,UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DVolumeTexture9**);
static XTex oXTex;static XCube oXCube;static XVol oXVol;static XVolC oXVolC; static int g_xOrder[3]={2,1,0}; static uint32_t g_xOk[3],g_xBad;  // 0 managed-ex, 1 dynamic, 2 default
static const char*const XN[3]={"managed-ex","dynamic","default"};
template<class F> static HRESULT xpool(const char*what,D3DPOOL p,DWORD u,F make){
 if(!g_ex||p!=D3DPOOL_MANAGED)return make(p,u);HRESULT r=E_FAIL,first=S_OK;for(int k=0;k<3;k++){int m=g_xOrder[k];if(m<0)continue;r=make(m==0?D3DPOOL_MANAGED:D3DPOOL_DEFAULT,m==1?u|D3DUSAGE_DYNAMIC:u);if(SUCCEEDED(r)){g_xOk[m]++;return r;}if(first==S_OK)first=r;}
 if(g_xBad++<12)logf("TEXTURE %s could not be loaded: %08X",what,(unsigned)first);return r;}
static HRESULT WINAPI hXTex(DEV d,LPCVOID a,UINT n,UINT w,UINT h,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,DWORD f1,DWORD f2,D3DCOLOR c,void*i,PALETTEENTRY*e,IDirect3DTexture9**o){static int k=0;if(k++<8)logf("TEXTURE load %u bytes ask %dx%d mips %d usage %X fmt %u pool %u",n,(int)w,(int)h,(int)l,(unsigned)u,(unsigned)f,(unsigned)p);HRESULT r=xpool("image",p,u,[&](D3DPOOL q,DWORD v){return oXTex(d,a,n,w,h,l,v,f,q,f1,f2,c,i,e,o);});if(SUCCEEDED(r)&&o&&*o)hookLock(*o,oTXL,(void**)&(*o)->lpVtbl->LockRect,(void*)hTXL);return r;}
static HRESULT WINAPI hXCube(DEV d,LPCVOID a,UINT n,UINT s,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,DWORD f1,DWORD f2,D3DCOLOR c,void*i,PALETTEENTRY*e,IDirect3DCubeTexture9**o){return xpool("cube",p,u,[&](D3DPOOL q,DWORD v){return oXCube(d,a,n,s,l,v,f,q,f1,f2,c,i,e,o);});}
static HRESULT WINAPI hXVol(DEV d,LPCVOID a,UINT n,UINT w,UINT h,UINT z,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,DWORD f1,DWORD f2,D3DCOLOR c,void*i,PALETTEENTRY*e,IDirect3DVolumeTexture9**o){return xpool("volume",p,u,[&](D3DPOOL q,DWORD v){return oXVol(d,a,n,w,h,z,l,v,f,q,f1,f2,c,i,e,o);});}
static HRESULT WINAPI hXVolC(DEV d,UINT w,UINT h,UINT z,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DVolumeTexture9**o){if(g_ex&&p==D3DPOOL_MANAGED){HRESULT r=oXVolC(d,w,h,z,l,u|D3DUSAGE_DYNAMIC,f,D3DPOOL_DEFAULT,o);if(SUCCEEDED(r))return r;}return oXVolC(d,w,h,z,l,u,f,p,o);}
void texInstall(){int r[4];r[0]=iatHook("d3dx9_41.dll","D3DXCreateTextureFromFileInMemoryEx",(void*)hXTex,(void**)&oXTex);r[1]=iatHook("d3dx9_41.dll","D3DXCreateCubeTextureFromFileInMemoryEx",(void*)hXCube,(void**)&oXCube);r[2]=iatHook("d3dx9_41.dll","D3DXCreateVolumeTextureFromFileInMemoryEx",(void*)hXVol,(void**)&oXVol);r[3]=iatHook("d3dx9_41.dll","D3DXCreateVolumeTexture",(void*)hXVolC,(void**)&oXVolC);logf("HOOK texture library (1=placed 2=still there 0=missing): %d%d%d%d",r[0],r[1],r[2],r[3]);}
static void texStats(){static uint32_t l=~0u;uint32_t t=g_xOk[0]+g_xOk[1]+g_xOk[2]+g_xBad;if(t!=l)logf("TEXTURE loads: default %u, dynamic %u, managed-ex %u, failed %u | direct: managed-ex %u dynamic %u default %u failed %u | lock failures %u",g_xOk[2],g_xOk[1],g_xOk[0],g_xBad,g_poolN[0],g_poolN[1],g_poolN[2],g_poolFail,g_lockFail);l=t;}
static UINT makeDds(BYTE*o,bool dxt){memset(o,0,1024);DWORD*h=(DWORD*)o;h[0]=0x20534444;h[1]=124;h[2]=0x1|0x2|0x4|0x1000|0x20000;h[3]=16;h[4]=16;h[7]=5;h[19]=32;h[27]=0x1000|0x400000|8;BYTE*p=o+128;
 if(dxt){h[20]=4;h[21]=0x31545844;h[2]|=0x80000;h[5]=128;for(int m=0,s=16;m<5;m++,s/=2){int b=s>4?s/4:1;for(int i=0;i<b*b;i++){WORD c[4]={0x07E0,0x07E0,0,0};memcpy(p,c,8);p+=8;}}}
 else{h[20]=0x41;h[22]=32;h[23]=0xff0000;h[24]=0xff00;h[25]=0xff;h[26]=0xff000000;h[2]|=8;h[5]=64;DWORD c=0xff00ff00;for(int m=0,s=16;m<5;m++,s/=2)for(int i=0;i<(s?s*s:1);i++){memcpy(p,&c,4);p+=4;}}
 return (UINT)(p-o);}
static void poolSelfTest(DEV d){
 IDirect3DSurface9*rt=nullptr,*sys=nullptr,*ds=nullptr;if(FAILED(O.CreateRenderTarget(d,8,8,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&rt,nullptr))||FAILED(O.CreateOffscreenPlainSurface(d,8,8,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&sys,nullptr))){logf("POOL self test could not run");return;}
 O.GetDepthStencilSurface(d,&ds);IDirect3DStateBlock9*sb=nullptr;O.CreateStateBlock(d,D3DSBT_ALL,&sb);
 static const D3DPOOL P[3]={(D3DPOOL)6,D3DPOOL_DEFAULT,D3DPOOL_DEFAULT};static const DWORD U[3]={0,D3DUSAGE_DYNAMIC,0};const char*nm[3]={"managed-ex","dynamic","default"};
 struct V{float x,y,z,w,u,v;}q[4]={{-.5f,-.5f,0,1,0,0},{7.5f,-.5f,0,1,1,0},{-.5f,7.5f,0,1,0,1},{7.5f,7.5f,0,1,1,1}};
 auto look=[&]{DWORD c=0;D3DLOCKED_RECT r;if(SUCCEEDED(O.GetRenderTargetData(d,rt,sys))&&SUCCEEDED(IDirect3DSurface9_LockRect(sys,&r,nullptr,D3DLOCK_READONLY))){c=((DWORD*)((BYTE*)r.pBits+4*r.Pitch))[4]&0xffffff;IDirect3DSurface9_UnlockRect(sys);}return c;};
 bool any=false;for(int i=0;i<3;i++){DWORD got[2]={0,0};HRESULT h1,h2,h3=0;IDirect3DTexture9*t=nullptr;IDirect3DVertexBuffer9*b=nullptr;D3DLOCKED_RECT r;void*p;
  O.BeginScene(d);O.SetRenderTarget(d,0,rt);O.SetDepthStencilSurface(d,nullptr);O.SetVertexShader(d,nullptr);O.SetPixelShader(d,nullptr);O.SetRenderState(d,D3DRS_ZENABLE,0);O.SetRenderState(d,D3DRS_CULLMODE,D3DCULL_NONE);O.SetRenderState(d,D3DRS_ALPHABLENDENABLE,0);O.SetTextureStageState(d,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);O.SetTextureStageState(d,0,D3DTSS_COLORARG1,D3DTA_TEXTURE);O.SetFVF(d,D3DFVF_XYZRHW|D3DFVF_TEX1);
  h1=O.CreateTexture(d,16,16,1,U[i],D3DFMT_A8R8G8B8,P[i],&t,nullptr);if(SUCCEEDED(h1)&&SUCCEEDED(h3=IDirect3DTexture9_LockRect(t,0,&r,nullptr,0))){for(int y=0;y<16;y++)for(int x=0;x<16;x++)((DWORD*)((BYTE*)r.pBits+y*r.Pitch))[x]=0xff30c060;IDirect3DTexture9_UnlockRect(t,0);O.Clear(d,0,nullptr,D3DCLEAR_TARGET,0,1,0);O.SetTexture(d,0,(IDirect3DBaseTexture9*)t);O.DrawPrimitiveUP(d,D3DPT_TRIANGLESTRIP,2,q,sizeof(V));got[0]=look();
   h2=O.CreateVertexBuffer(d,sizeof q,U[i],0,P[i],&b,nullptr);if(SUCCEEDED(h2)&&SUCCEEDED(IDirect3DVertexBuffer9_Lock(b,0,0,&p,0))){memcpy(p,q,sizeof q);IDirect3DVertexBuffer9_Unlock(b);O.Clear(d,0,nullptr,D3DCLEAR_TARGET,0,1,0);O.SetStreamSource(d,0,b,0,sizeof(V));O.DrawPrimitive(d,D3DPT_TRIANGLESTRIP,0,2);got[1]=look();O.SetStreamSource(d,0,nullptr,0,0);}}
  O.SetTexture(d,0,nullptr);O.EndScene(d);bool ok=got[0]==0x30c060&&got[1]==0x30c060;g_poolOk[i]=ok;any|=ok;logf("POOL self test %-10s create=%08X lock=%08X texture=%06X buffer=%06X -> %s",nm[i],(unsigned)h1,(unsigned)h3,(unsigned)got[0],(unsigned)got[1],ok?"DRAWS":"does not draw");if(t)IDirect3DTexture9_Release(t);if(b)IDirect3DVertexBuffer9_Release(b);}
 XTex mk=(XTex)GetProcAddress(GetModuleHandleA("d3dx9_41.dll"),"D3DXCreateTextureFromFileInMemoryEx");if(mk){static BYTE dds[2][4096];UINT n[2]={makeDds(dds[0],true),makeDds(dds[1],false)};int good[3]={0,0,0};
  for(int m=0;m<3;m++){DWORD got[2]={0,0};HRESULT h[2]={0,0};for(int k=0;k<2;k++){IDirect3DTexture9*t=nullptr;h[k]=mk(d,dds[k],n[k],(UINT)-1,(UINT)-1,(UINT)-1,m==1?D3DUSAGE_DYNAMIC:0,D3DFMT_UNKNOWN,m==0?D3DPOOL_MANAGED:D3DPOOL_DEFAULT,(DWORD)-1,(DWORD)-1,0,nullptr,nullptr,&t);if(FAILED(h[k])||!t)continue;
    O.BeginScene(d);O.SetRenderTarget(d,0,rt);O.SetDepthStencilSurface(d,nullptr);O.SetVertexShader(d,nullptr);O.SetPixelShader(d,nullptr);O.SetRenderState(d,D3DRS_ZENABLE,0);O.SetRenderState(d,D3DRS_CULLMODE,D3DCULL_NONE);O.SetTextureStageState(d,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);O.SetTextureStageState(d,0,D3DTSS_COLORARG1,D3DTA_TEXTURE);O.SetSamplerState(d,0,D3DSAMP_MIPFILTER,D3DTEXF_POINT);O.SetFVF(d,D3DFVF_XYZRHW|D3DFVF_TEX1);O.Clear(d,0,nullptr,D3DCLEAR_TARGET,0xffff0000,1,0);O.SetTexture(d,0,(IDirect3DBaseTexture9*)t);O.DrawPrimitiveUP(d,D3DPT_TRIANGLESTRIP,2,q,sizeof(V));got[k]=look();O.SetTexture(d,0,nullptr);O.EndScene(d);IDirect3DTexture9_Release(t);}
   auto grn=[](DWORD c){return (c>>8&255)>230&&(c&255)<30&&(c>>16&255)<30;};good[m]=grn(got[0])&&grn(got[1]);logf("POOL library test %-10s compressed %08X %06X, plain %08X %06X -> %s",XN[m],(unsigned)h[0],(unsigned)got[0],(unsigned)h[1],(unsigned)got[1],good[m]?"DRAWS":"does not draw");}
  static const int pref[3]={2,0,1};int k=0;for(int i=0;i<3;i++)if(good[pref[i]])g_xOrder[k++]=pref[i];if(k)for(;k<3;k++)g_xOrder[k]=-1;}
 if(!any)g_poolOk[0]=g_poolOk[1]=g_poolOk[2]=true;if(sb){IDirect3DStateBlock9_Apply(sb);IDirect3DStateBlock9_Release(sb);}
 IDirect3DSurface9*bb=nullptr;O.GetBackBuffer(d,0,0,D3DBACKBUFFER_TYPE_MONO,&bb);O.SetRenderTarget(d,0,bb);if(bb)IDirect3DSurface9_Release(bb);O.SetDepthStencilSurface(d,ds);if(ds)IDirect3DSurface9_Release(ds);IDirect3DSurface9_Release(rt);IDirect3DSurface9_Release(sys);}
static UINT(STDMETHODCALLTYPE*oModeN)(IDirect3D9*,UINT,D3DFORMAT);static HRESULT(STDMETHODCALLTYPE*oMode)(IDirect3D9*,UINT,D3DFORMAT,UINT,D3DDISPLAYMODE*);
H(UINT) hModeN(IDirect3D9*s,UINT a,D3DFORMAT f){UINT n=oModeN(s,a,f);return n?n+1:0;}
H(HRESULT) hMode(IDirect3D9*s,UINT a,D3DFORMAT f,UINT i,D3DDISPLAYMODE*m){UINT n=oModeN(s,a,f);if(i==n&&n&&m){HRESULT r=oMode(s,a,f,n-1,m);int h=((int)cfg.picHeight)&~7;cfgLoad();h=((int)cfg.picHeight)&~7;m->Width=(h*16/9)&~7;m->Height=h;return r;}return oMode(s,a,f,i,m);}
void logSessionFacts(); void texInstall();
static bool real(){if(g_real)return true;char p[MAX_PATH];GetSystemDirectoryA(p,MAX_PATH);strcat(p,"\\d3d9.dll");g_real=LoadLibraryA(p);return g_real!=nullptr;}
EXP IDirect3D9*WINAPI Direct3DCreate9(UINT v){if(!real())return nullptr;logSessionFacts();texInstall();IDirect3D9*d=nullptr;IDirect3D9Ex*x=nullptr;auto ce=(HRESULT(WINAPI*)(UINT,IDirect3D9Ex**))GetProcAddress(g_real,"Direct3DCreate9Ex");
 if(ce&&SUCCEEDED(ce(v,&x)))d=(IDirect3D9*)x;else d=((IDirect3D9*(WINAPI*)(UINT))GetProcAddress(g_real,"Direct3DCreate9"))(v);
 if(d&&!oCreateDevice){oCreateDevice=d->lpVtbl->CreateDevice;patch((void**)&d->lpVtbl->CreateDevice,(void*)hCreateDevice);oModeN=d->lpVtbl->GetAdapterModeCount;oMode=d->lpVtbl->EnumAdapterModes;patch((void**)&d->lpVtbl->GetAdapterModeCount,(void*)hModeN);patch((void**)&d->lpVtbl->EnumAdapterModes,(void*)hMode);logf("HOOK CreateDevice READY ex=%d",x!=nullptr);}return d;}
EXP HRESULT WINAPI Direct3DCreate9Ex(UINT v,IDirect3D9Ex**o){if(!real())return E_FAIL;auto f=(HRESULT(WINAPI*)(UINT,IDirect3D9Ex**))GetProcAddress(g_real,"Direct3DCreate9Ex");return f?f(v,o):E_FAIL;}
EXP int WINAPI D3DPERF_BeginEvent(D3DCOLOR,LPCWSTR){return 0;} EXP int WINAPI D3DPERF_EndEvent(){return 0;} EXP void WINAPI D3DPERF_SetMarker(D3DCOLOR,LPCWSTR){} EXP void WINAPI D3DPERF_SetRegion(D3DCOLOR,LPCWSTR){} EXP BOOL WINAPI D3DPERF_QueryRepeatFrame(){return FALSE;} EXP void WINAPI D3DPERF_SetOptions(DWORD){} EXP DWORD WINAPI D3DPERF_GetStatus(){return 0;}
