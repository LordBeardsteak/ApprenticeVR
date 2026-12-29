// Included by stereo.cpp. The saber in the hand and the lightning from the left hand, drawn by the mod itself inside the game's
// lit scene (before glow and screen effects), so they never depend on the game drawing its own weapon.
static void fxNewLevel();
struct FxV{float x,y,z,nx,ny,nz;DWORD c;float u,v,l;};
static struct { IDirect3DVertexShader9*vs; IDirect3DPixelShader9*metal,*core,*glow; bool tried,ok; } X;
static struct { bool saber,zap,mark; V3 mAt; float mH,mW; Pose hand; V3 zFrom,zTo; float ext; uint32_t seed; } FX;      // decided once per picture, same for both eyes
static const char*const FX_VS="float4 P[4]:register(c0);struct O{float4 p:POSITION;float3 w:TEXCOORD0;float3 n:TEXCOORD1;float3 t:TEXCOORD2;float4 c:COLOR0;};O main(float4 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float3 t:TEXCOORD0){O o;float4 w=float4(p.xyz,1);o.p=float4(dot(P[0],w),dot(P[1],w),dot(P[2],w),dot(P[3],w));o.w=p.xyz;o.n=n;o.c=c;o.t=t;return o;}";
static const char*const FX_METAL="float4 eye:register(c0);float4 tint:register(c1);float4 tip:register(c2);float4 main(float3 w:TEXCOORD0,float3 n:TEXCOORD1,float4 c:COLOR0):COLOR{n=normalize(n);float3 v=normalize(eye.xyz-w),l=normalize(float3(.35,.85,.3)),h=normalize(l+v);float d=saturate(dot(n,l)),s=pow(saturate(dot(n,h)),40),r=pow(1-saturate(dot(n,v)),3);float3 tp=tip.xyz-w;float g=saturate(dot(n,normalize(tp)))*.02/(dot(tp,tp)+.01);float3 o=c.rgb*(.22+.6*d)+(s*.55+r*.12)*(.3+c.rgb)+c.rgb*tint.rgb*g;return float4(o,1);}";
static const char*const FX_CORE="float4 eye:register(c0);float4 tint:register(c1);float4 main(float3 w:TEXCOORD0,float3 n:TEXCOORD1):COLOR{float f=saturate(dot(normalize(n),normalize(eye.xyz-w)));return float4(lerp(tint.rgb*1.3+.25,1.7,smoothstep(.15,.7,f)),1);}";
static const char*const FX_GLOW="float4 k:register(c1);float4 main(float3 t:TEXCOORD2,float4 c:COLOR0):COLOR{float y=min(t.y,0)+max(t.y-t.z,0);float d=sqrt(t.x*t.x+y*y)/k.w;float a=saturate(1-d);return float4(c.rgb*k.rgb*(a*a*.55+a*a*a*a*a*a*.9),1);}";
static void fxInit(DEV d){
 X.tried=true;typedef HRESULT(WINAPI*CO)(LPCSTR,UINT,const void*,void*,LPCSTR,LPCSTR,DWORD,IUnknown**,IUnknown**,void**);HMODULE m=GetModuleHandleA("d3dx9_41.dll");if(!m)m=LoadLibraryA("d3dx9_41.dll");CO co=m?(CO)GetProcAddress(m,"D3DXCompileShader"):nullptr;if(!co){logf("SABER drawing NOT ready: no shader compiler");return;}
 auto mk=[&](const char*s,const char*t)->DWORD*{IUnknown*b=nullptr,*e=nullptr;if(FAILED(co(s,(UINT)strlen(s),nullptr,nullptr,"main",t,0,&b,&e,nullptr))||!b){logf("SABER shader failed: %.200s",e?(*(const char*(STDMETHODCALLTYPE***)(void*))e)[3](e):"?");return nullptr;}return (*(DWORD*(STDMETHODCALLTYPE***)(void*))b)[3](b);};
 DWORD*a=mk(FX_VS,"vs_3_0"),*b=mk(FX_METAL,"ps_3_0"),*c=mk(FX_CORE,"ps_3_0"),*g=mk(FX_GLOW,"ps_3_0");
 X.ok=a&&b&&c&&g&&SUCCEEDED(O.CreateVertexShader(d,a,&X.vs))&&SUCCEEDED(O.CreatePixelShader(d,b,&X.metal))&&SUCCEEDED(O.CreatePixelShader(d,c,&X.core))&&SUCCEEDED(O.CreatePixelShader(d,g,&X.glow));logf("SABER drawing %s",X.ok?"READY":"NOT ready");}
struct Rgb{float r,g,b;}; static Rgb bladeRgb(){static const Rgb c[8]={{.12f,.35f,1},{.12f,1,.2f},{1,.06f,.05f},{.6f,.15f,1},{1,.75f,.1f},{1,.35f,.04f},{.75f,.85f,1},{.1f,.9f,.95f}};return c[g_who==1?2:(int)clampf(cfg.bladeColor,0,7)];}
static DWORD rgbd(float r,float g,float b){return D3DCOLOR_ARGB(255,(int)(clampf(r,0,1)*255),(int)(clampf(g,0,1)*255),(int)(clampf(b,0,1)*255));}
struct Axes{V3 o,x,y,z;V3 at(float a,float b,float c)const{return o+x*a+y*b+z*c;}V3 dir(float a,float b,float c)const{return x*a+y*b+z*c;}};
static Axes handAxes(){Axes a;const Base&b=g_useBase;a.o=b.pos(FX.hand.p);a.x=b.dir(rot(FX.hand.q,{1,0,0}));a.y=b.dir(rot(FX.hand.q,{0,1,0}));a.z=b.dir(rot(FX.hand.q,{0,0,1}));return a;}
static std::vector<FxV> g_fv;
static void put(V3 p,V3 n,DWORD c,float u=0,float v=0,float l=0){g_fv.push_back({p.x,p.y,p.z,n.x,n.y,n.z,c,u,v,l});}
// a turned part: rings of (z, radius, colour); hard edges, normals always point outwards
static void lathe(const Axes&a,const float(*r)[2],const DWORD*c,int n,float s,int sides=20){
 for(int i=0;i+1<n;i++){float z0=r[i][0]*s,r0=r[i][1]*s,z1=r[i+1][0]*s,r1=r[i+1][1]*s;if(z0==z1&&r0==r1)continue;float dz=z1-z0,dr=r1-r0,l=sqrtf(dz*dz+dr*dr),nz=-dr/l,nr=dz/l;
  for(int k=0;k<sides;k++){float A=6.2831853f*k/sides,B=6.2831853f*(k+1)/sides,ca=cosf(A),sa=sinf(A),cb=cosf(B),sb=sinf(B);V3 p[4]={a.at(ca*r0,sa*r0,z0),a.at(cb*r0,sb*r0,z0),a.at(ca*r1,sa*r1,z1),a.at(cb*r1,sb*r1,z1)},m[2]={a.dir(ca*nr,sa*nr,nz),a.dir(cb*nr,sb*nr,nz)};
   put(p[0],m[0],c[i]);put(p[1],m[1],c[i]);put(p[2],m[0],c[i]);put(p[2],m[0],c[i]);put(p[1],m[1],c[i]);put(p[3],m[1],c[i]);}}}
static void boxAt(const Axes&a,V3 c,V3 h,DWORD col){for(int ax=0;ax<3;ax++)for(int s=-1;s<=1;s+=2){float n[3]={0,0,0};n[ax]=(float)s;int u=(ax+1)%3,v=(ax+2)%3;static const float q[6][2]={{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};const float*hh=&h.x,*cc=&c.x;for(auto&e:q){float p[3];p[ax]=cc[ax]+s*hh[ax];p[u]=cc[u]+e[0]*hh[u];p[v]=cc[v]+e[1]*hh[v];put(a.at(p[0],p[1],p[2]),a.dir(n[0],n[1],n[2]),col);}}}
static void ownHilt(const Axes&a,float s){
 const DWORD M=rgbd(.62f,.63f,.66f),K=rgbd(.05f,.05f,.055f),D=rgbd(.30f,.31f,.33f),G=rgbd(.55f,.40f,.18f);
 static float r[64][2];static DWORD c[64];int n=0;auto P=[&](float z,float rr,DWORD k){r[n][0]=z;r[n][1]=rr;c[n++]=k;};
 P(-.135f,0,M);P(-.135f,.014f,M);P(-.128f,.019f,M);P(-.110f,.019f,D);P(-.108f,.0165f,K);
 for(int i=0;i<6;i++){float z=-.106f+i*.022f;P(z,.0165f,K);P(z+.001f,.0195f,K);P(z+.014f,.0195f,K);P(z+.015f,.0165f,D);}
 P(.028f,.0165f,G);P(.030f,.0205f,G);P(.040f,.0205f,M);P(.042f,.0185f,M);P(.084f,.0185f,D);P(.086f,.015f,D);P(.098f,.015f,M);P(.101f,.021f,M);P(.122f,.0225f,M);P(.138f,.0205f,K);P(.138f,.0135f,K);P(.120f,.0125f,K);P(.120f,0,K);
 lathe(a,r,c,n,s);boxAt(a,{0,.0205f*s,.063f*s},{.007f*s,.0035f*s,.016f*s},K);boxAt(a,{0,.0245f*s,.068f*s},{.0035f*s,.0015f*s,.004f*s},rgbd(.8f,.08f,.05f));}
// a soft ribbon from a to b that always faces the eye, for glow and lightning
static void ribbon(V3 a,V3 b,V3 eye,float w,DWORD c){
 V3 v=norm((a+b)*.5f-eye),d=b-a,p=d-v*dot(d,v);float L=len(p);V3 u=L>1e-5f?p*(1/L):norm(cross(v,fabsf(v.y)<.9f?V3{0,1,0}:V3{1,0,0})),s=cross(u,v);V3 q[4]={a-u*w-s*w,a-u*w+s*w,b+u*w-s*w,b+u*w+s*w};float t[4][2]={{-w,-w},{w,-w},{-w,L+w},{w,L+w}};static const int o[6]={0,1,2,2,1,3};for(int i:o)put(q[i],v,c,t[i][0],t[i][1],L);}
static float rnd(uint32_t&s){s=s*1664525u+1013904223u;return (float)(s>>8)/8388608.f-1;}
static void bolt(V3 a,V3 b,V3 eye,float rough,float w,DWORD c,uint32_t&s,int depth){
 V3 d=b-a;float L=len(d);if(L<.02f)return;V3 f=d*(1/L),r=norm(cross(f,fabsf(f.y)<.9f?V3{0,1,0}:V3{1,0,0})),u=cross(r,f);int n=depth?6:16;V3 p=a;
 for(int i=1;i<=n;i++){float t=(float)i/n,e=rough*L*.11f*(i==n&&!depth?.25f:sqrtf(t*(1.15f-t)*2));V3 q=a+d*t+r*(rnd(s)*e)+u*(rnd(s)*e);ribbon(p,q,eye,w*(depth?.6f:1),c);if(!depth&&i>2&&i<n&&rnd(s)>.45f)bolt(q,q+f*(L*.12f)+r*(rnd(s)*L*.12f)+u*(rnd(s)*L*.12f),eye,1.4f,w,c,s,1);p=q;}}
static void fxHand(); static void hdDraw(DEV d,int k,DWORD zf); static void hdFree(); static void hdPick(const ViewState&v,const Pose&saber,bool holding,bool show,float dtMs);
static void fxDraw(DEV d,IDirect3DPixelShader9*ps){if(g_fv.empty())return;O.SetPixelShader(d,ps);for(size_t i=0;i<g_fv.size();i+=30000){size_t n=g_fv.size()-i;if(n>30000)n=30000;O.DrawPrimitiveUP(d,D3DPT_TRIANGLELIST,(UINT)n/3,&g_fv[i],sizeof(FxV));}g_fv.clear();}
// ---- the game's own weapon: learn which draws it is, hide them, and keep a copy of the hilt to draw in the hand
struct WKey{void*vb,*ib;UINT a,b,c;bool operator<(const WKey&o)const{return memcmp(this,&o,sizeof*this)<0;}};
struct WCand{WKey k;V3 p;}; struct WScore{int run=0,exact=0,hit=0,miss=0,mv=0;V3 lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f};bool known=false;};
static std::vector<WCand> g_wc,g_wp; static std::map<WKey,WScore> g_ws; static uint32_t g_wseq=0,g_whid=0,g_wlost=0; static V3 g_wlast; static bool g_wany=false;
struct WPart{WKey k;decltype(S) st;IDirect3DStateBlock9*sb=nullptr;D3DPRIMITIVETYPE t;INT base;UINT mn,nv,s,n;uint32_t frame=0;bool dead=false;}; static std::vector<WPart*> g_part; static M4 g_wInv; static uint32_t g_wInvF=~0u; static bool g_wNeg=false; static float g_wScale=1;
static void dropParts(){for(auto p:g_part){if(p->sb)IDirect3DStateBlock9_Release(p->sb);delete p;}g_part.clear();g_wInvF=~0u;}
static void fxForget(){g_ws.clear();g_wc.clear();g_wp.clear();dropParts();}
static void fxLost(){fxForget();hdFree();if(X.vs)IDirect3DVertexShader9_Release(X.vs);for(auto p:{X.metal,X.core,X.glow})if(p)IDirect3DPixelShader9_Release(p);memset(&X,0,sizeof X);}
static void rows(const float*w,M4 o){for(int i=0;i<12;i++)o[i/4][i%4]=w[i];o[3][0]=o[3][1]=o[3][2]=0;o[3][3]=1;}
// Parts recognised once are remembered in settings.ini, so the next start knows them on sight.
static std::vector<std::string> g_sig; static bool g_sigRead=false; static std::string wsig(const WKey&k){char t[48];snprintf(t,48,"%u.%u.%u",k.a,k.b,k.c);return t;}
static void wsigRead(){if(g_sigRead)return;g_sigRead=true;char p[MAX_PATH],o[512];snprintf(p,MAX_PATH,"%s\\settings.ini",g_dir);GetPrivateProfileStringA("weapon","parts","",o,512,p);for(char*q=strtok(o," ");q;q=strtok(nullptr," "))g_sig.push_back(q);}
static bool wsigHas(const WKey&k){wsigRead();if(g_sig.empty()||k.c<300)return false;std::string s=wsig(k);for(auto&x:g_sig)if(x==s)return true;return false;}
static void wsigAdd(const WKey&k){if(k.c<300||wsigHas(k)||g_sig.size()>=16)return;g_sig.push_back(wsig(k));std::string a;for(auto&x:g_sig)a+=x+" ";char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\settings.ini",g_dir);WritePrivateProfileStringA("weapon","parts",a.c_str(),p);}
static void weaponLearn(){g_partCount=(int)g_part.size();if(g_newPlayer.exchange(false)){fxNewLevel();g_ws.clear();g_wc.clear();g_wp.clear();dropParts();g_partCount=0;}   // once per frame: which draws moved exactly with the weapon?
#ifdef TEST_FX
 {static V3 last;static bool any=false;if(g_mainFrame==g_vid){if(any){g_saber.on=true;g_saber.weapon=last+V3{.3f,-.3f,1.f};g_saber.axis=2;g_saber.seq++;g_saber.frame=g_frame;}last=g_mainPos;any=true;}}
#endif
 SaberDraw s;{std::lock_guard<std::mutex> l(g_saberMx);s=g_saber;}
 if(g_frame-s.frame>60&&!g_ws.empty()&&g_wany){if(++g_wlost==9000){fxForget();g_wany=false;}}else g_wlost=0;
 if(s.seq!=g_wseq&&len(s.weapon)>.5f&&cfg.firstPerson){g_wany=true;float mv=len(s.weapon-g_wlast);
  // the game attaches the weapon after our script ran, so the place reported now belongs to the previous picture
  for(auto&c:g_wp){float q=len(c.p-s.weapon);WScore&w=g_ws[c.k];if(w.known)continue;if(q<.004f)w.exact++;if(q<.03f)w.run++;else w.run=0;if(q<.015f){w.hit++;if(mv>.02f)w.mv++;for(int i=0;i<3;i++){float v=(&c.p.x)[i];if(v<(&w.lo.x)[i])(&w.lo.x)[i]=v;if(v>(&w.hi.x)[i])(&w.hi.x)[i]=v;}}else if(q>.1f)w.miss++;
   if(w.exact>=5||(w.run>=6&&w.hit>=3)||(w.hit>=4&&w.miss*4<w.hit&&(w.mv>=4||len(w.hi-w.lo)>.15f))){w.known=true;wsigAdd(c.k);logf("SABER the game's own weapon part recognised (%u triangles, seen %d times)",c.k.c,w.hit);}}
  g_wlast=s.weapon;g_wseq=s.seq;if(g_ws.size()>400)g_ws.clear();}
 g_wp.swap(g_wc);g_wc.clear();}
static bool weaponDraw(DEV d,D3DPRIMITIVETYPE t,INT base,UINT mn,UINT nv,UINT s,UINT n){  // true = this is the game's own saber: do not draw it there
 if(!FX.saber||S.vs.l2w<0||S.vs.bones||!S.rtR[0]||g_replay)return false;const float*w=S.vc[S.vs.l2w];V3 q{w[3],w[7],w[11]};if(len(q-g_wlast)>2.f||len(q)<.5f)return false;
 WKey k;memset(&k,0,sizeof k);k.vb=g_vb[0];k.ib=g_ib;k.a=(UINT)base;k.b=s;k.c=n;auto i=g_ws.find(k);if((i==g_ws.end()||!i->second.known)&&len(q-g_wlast)<.4f&&wsigHas(k)){g_ws[k].known=true;i=g_ws.find(k);logf("SABER the game's own weapon part known from last time (%u triangles)",n);}if(i==g_ws.end()||!i->second.known){if(g_wc.size()<200)g_wc.push_back({k,q});return false;}
 g_whid++;if(cfg.gameHilt&&g_sceneRt&&S.psP&&S.vs.w2p>=0){const std::string&nm=g_nm[S.psP];                        // the lit surface pass of the hilt
  if(nm.find("Diffuse")!=std::string::npos){WPart*p=nullptr;for(auto e:g_part)if(!memcmp(&e->k,&k,sizeof k))p=e;if((!p&&g_part.size()<6)||(p&&!p->dead&&g_frame-p->frame>20)){
    if(g_wInvF!=g_frame){M4 a;rows(w,a);float sc=0;for(int c=0;c<3;c++){double l=sqrt(a[0][c]*a[0][c]+a[1][c]*a[1][c]+a[2][c]*a[2][c]);if(l<1e-6)return true;sc+=(float)l/3;for(int r=0;r<3;r++)a[r][c]/=l;}double det=a[0][0]*(a[1][1]*a[2][2]-a[1][2]*a[2][1])-a[0][1]*(a[1][0]*a[2][2]-a[1][2]*a[2][0])+a[0][2]*(a[1][0]*a[2][1]-a[1][1]*a[2][0]);if(!inv4(a,g_wInv))return true;g_wNeg=det<0;g_wScale=sc;g_wInvF=g_frame;}
    if(!p){p=new WPart;p->k=k;if(FAILED(O.CreateStateBlock(d,D3DSBT_ALL,&p->sb))){delete p;return true;}g_part.push_back(p);logf("SABER using the game's own hilt, part %u (%u triangles, scale %.3f%s) shader %s",(unsigned)g_part.size(),n,g_wScale,g_wNeg?", mirrored":"",nm.c_str());}
    IDirect3DStateBlock9_Capture(p->sb);p->st=S;p->t=t;p->base=base;p->mn=mn;p->nv=nv;p->s=s;p->n=n;p->frame=g_frame;}}}
 return true;}
static void partDraw(DEV d,WPart*p,int k,const Axes&a,int axis,bool flip,DWORD zf){
 V3 b=a.z*(flip?-1.f:1.f),x,y,z;if(axis==1){x=b;y=a.y;z=cross(x,y);}else if(axis==3){z=b;y=a.y;x=cross(y,z);}else{y=b;x=a.x;z=cross(x,y);}
 if(g_wNeg){if(axis==3)x=x*-1.f;else z=z*-1.f;}                                                 // same handedness as the game's own matrix: faces stay right side out
 M4 H={{x.x,y.x,z.x,a.o.x},{x.y,y.y,z.y,a.o.y},{x.z,y.z,z.z,a.o.z},{0,0,0,1}},L,R,T,Q,E,I;rows(p->st.vc[p->st.vs.l2w],L);for(int c=0;c<3;c++)L[c][3]=0;double sc=g_useBase.scale;mul4(g_wInv,L,R);for(int r=0;r<3;r++)R[r][3]=0;for(int r=0;r<3;r++)for(int c=0;c<3;c++)R[r][c]*=sc;mul4(H,R,T);
 IDirect3DStateBlock9_Apply(p->sb);const ShInfo&v=p->st.vs,&q=p->st.ps;float m[16];const EyeC&e=g_main;
 for(int i=0;i<16;i++){m[i]=(float)T[i/4][i%4];E[i/4][i%4]=e.vp[k][i];}O.SetVertexShaderConstantF(d,v.l2w,m,v.l2wN>0?v.l2wN:3);O.SetVertexShaderConstantF(d,v.w2p,e.vp[k],4);
 if(v.l2p>=0){mul4(E,T,Q);for(int i=0;i<16;i++)m[i]=(float)Q[i/4][i%4];O.SetVertexShaderConstantF(d,v.l2p,m,4);}
 if(v.w2l>=0&&inv4(T,I)){for(int i=0;i<16;i++)m[i]=(float)I[i/4][i%4];O.SetVertexShaderConstantF(d,v.w2l,m,v.w2lN>0?v.w2lN:3);}
 float c[4]={e.eye[k].x,e.eye[k].y,e.eye[k].z,1};if(v.cam>=0)O.SetVertexShaderConstantF(d,v.cam,c,1);if(q.cam>=0)O.SetPixelShaderConstantF(d,q.cam,c,1);
 if(q.scr>=0){mulRight(p->st.pc[q.scr],e.Ci[k],m);O.SetPixelShaderConstantF(d,q.scr,m,4);}
 if(k)for(int i=0;i<16;i++)if(p->st.texR[i])O.SetTexture(d,i,p->st.texR[i]);
 O.SetRenderState(d,D3DRS_ZENABLE,1);O.SetRenderState(d,D3DRS_ZWRITEENABLE,1);O.SetRenderState(d,D3DRS_ZFUNC,zf);O.SetRenderState(d,D3DRS_COLORWRITEENABLE,7);O.SetRenderState(d,D3DRS_STENCILENABLE,0);O.SetRenderState(d,D3DRS_ALPHABLENDENABLE,0);
 O.DrawIndexedPrimitive(d,p->t,p->base,p->mn,p->nv,p->s,p->n);}
static void fxStates(DEV d,DWORD zf,int k){
 for(int i=0;i<8;i++)O.SetTexture(d,i,nullptr);O.SetVertexShader(d,X.vs);O.SetFVF(d,D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE3(0));for(int i=0;i<4;i++)O.SetStreamSourceFreq(d,i,1);
 struct{D3DRENDERSTATETYPE s;DWORD v;}R_[]={{D3DRS_ZENABLE,1},{D3DRS_ZWRITEENABLE,1},{D3DRS_ZFUNC,zf},{D3DRS_COLORWRITEENABLE,7},{D3DRS_STENCILENABLE,0},{D3DRS_ALPHABLENDENABLE,0},{D3DRS_ALPHATESTENABLE,0},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_FILLMODE,D3DFILL_SOLID},{D3DRS_FOGENABLE,0},{D3DRS_SRGBWRITEENABLE,0},{D3DRS_CLIPPLANEENABLE,0},{D3DRS_DEPTHBIAS,0},{D3DRS_SLOPESCALEDEPTHBIAS,0},{D3DRS_SCISSORTESTENABLE,0},{D3DRS_SEPARATEALPHABLENDENABLE,0},{D3DRS_BLENDOP,D3DBLENDOP_ADD}};for(auto&r:R_)O.SetRenderState(d,r.s,r.v);
 O.SetVertexShaderConstantF(d,0,g_main.vp[k],4);}
static void fxEye(DEV d,int k){                                              // render targets of this eye are already set
 fxHand();const float B=g_main.B;const DWORD zf=B>0?D3DCMP_GREATEREQUAL:D3DCMP_LESSEQUAL;const V3 eye=g_main.eye[k];const float s=g_useBase.scale;Rgb c=bladeRgb();Axes a=handAxes();
 if(FX.saber){
  SaberDraw w;{std::lock_guard<std::mutex> l(g_saberMx);w=g_saber;}bool game=false;if(cfg.gameHilt)for(auto p:g_part)if(!p->dead){partDraw(d,p,k,a,w.axis,w.flip,zf);game=true;}
  fxStates(d,zf,k);V3 b0=a.o+a.z*(cfg.bladeBase*s),b1=b0+a.z*(fmaxf(.05f,cfg.sabLength-cfg.bladeBase)*FX.ext*s);float ce[4]={eye.x,eye.y,eye.z,1},ct[4]={c.r,c.g,c.b,1},cp[4]={b0.x,b0.y,b0.z,1};O.SetPixelShaderConstantF(d,0,ce,1);O.SetPixelShaderConstantF(d,1,ct,1);O.SetPixelShaderConstantF(d,2,cp,1);
  if(!game){ownHilt(a,s);fxDraw(d,X.metal);}
  if(FX.ext>.01f){float L=len(b1-b0)/s;Axes q=a;q.o=b0;float r[7][2]={{-.02f,.0115f},{0,.0125f},{L-.05f,.0115f},{L-.02f,.0095f},{L-.006f,.0055f},{L,.001f},{L,0}};DWORD co[7]={};lathe(q,r,co,7,s,14);fxDraw(d,X.core);
  if(cfg.bladeGlow>0){O.SetRenderState(d,D3DRS_ZWRITEENABLE,0);O.SetRenderState(d,D3DRS_ALPHABLENDENABLE,1);O.SetRenderState(d,D3DRS_SRCBLEND,D3DBLEND_ONE);O.SetRenderState(d,D3DRS_DESTBLEND,D3DBLEND_ONE);float g=cfg.bladeGlow,W=.085f*s,gk[4]={c.r*g,c.g*g,c.b*g,W};O.SetPixelShaderConstantF(d,1,gk,1);ribbon(b0,b1,eye,W,0xffffffff);fxDraw(d,X.glow);}}}
 hdDraw(d,k,zf);
 if(FX.mark){                                                                // four soft corners around the target, always facing the eye
  fxStates(d,D3DCMP_ALWAYS,k);O.SetRenderState(d,D3DRS_ZWRITEENABLE,0);O.SetRenderState(d,D3DRS_ALPHABLENDENABLE,1);O.SetRenderState(d,D3DRS_SRCBLEND,D3DBLEND_ONE);O.SetRenderState(d,D3DRS_DESTBLEND,D3DBLEND_ONE);
  const float D=len(FX.mAt-eye),W=.008f*D+.006f;V3 v=norm(FX.mAt-eye),r=norm(cross(v,V3{0,1,0})),u=cross(r,v);float gk[4]={.7f,1.5f,2.4f,W};O.SetPixelShaderConstantF(d,1,gk,1);const float h=FX.mH+.05f,w=FX.mW+.05f,l=fminf(.35f*fminf(h,w)+.03f,.3f);
  for(int x=-1;x<=1;x+=2)for(int y=-1;y<=1;y+=2){const V3 c=FX.mAt+r*(w*x)+u*(h*y);ribbon(c,c-r*(l*x),eye,W,0xffffffff);ribbon(c,c-u*(l*y),eye,W,0xffffffff);}fxDraw(d,X.glow);}
 if(FX.zap){fxStates(d,zf,k);O.SetRenderState(d,D3DRS_ZWRITEENABLE,0);O.SetRenderState(d,D3DRS_ALPHABLENDENABLE,1);O.SetRenderState(d,D3DRS_SRCBLEND,D3DBLEND_ONE);O.SetRenderState(d,D3DRS_DESTBLEND,D3DBLEND_ONE);O.SetRenderState(d,D3DRS_COLORWRITEENABLE,7);
  float W=.022f*s,gk[4]={.45f,.6f,1.25f,W};O.SetPixelShaderConstantF(d,1,gk,1);uint32_t sd=FX.seed;for(int i=0;i<4;i++)bolt(FX.zFrom,FX.zTo+V3{rnd(sd)*.2f,rnd(sd)*.4f,rnd(sd)*.2f},eye,i?.75f:.4f,W,0xffffffff,sd,0);fxDraw(d,X.glow);}}
static void fxPick(const ViewState&v,float dtMs){                            // called once for every picture, direct or extra
 bool live=false;Pose p=saberNow(v,live);SaberDraw s;ZapDraw z;{std::lock_guard<std::mutex> l(g_saberMx);s=g_saber;z=g_zap;const MarkDraw&m=g_mark;FX.mark=cfg.ownMark&&m.frame&&g_frame-m.frame<4&&!g_flat;FX.mAt=m.at;FX.mH=m.h;FX.mW=m.w;}
 static Steady hs;p=hs.step(p,dtMs*.001f,cfg.handSmooth);FX.hand=p;FX.saber=live&&s.on&&g_frame-s.frame<8&&cfg.firstPerson&&!g_flat;FX.ext=FX.saber?clampf(FX.ext+(g_bladeOn?dtMs:-dtMs)/250,0,1):0;FX.zap=z.on&&g_frame-z.frame<8&&v.h.valid[0]&&!g_flat;{static V3 a,b,sh;static uint32_t zf=0;static double t0=0;const double t=nowMs();if(z.frame!=zf){const bool jump=len(z.to-b)>1.5f||z.frame-zf>3;a=jump?z.to:sh;b=z.to;zf=z.frame;t0=t;}sh=a+(b-a)*clampf((float)((t-t0)/clampf((float)g_frameAvg,8,60)),0,1);FX.zTo=sh;}FX.seed=(uint32_t)(nowMs()/45)*7919u+13;
 bool show=cfg.hands&&s.on&&g_frame-s.frame<8&&cfg.firstPerson&&!g_flat;
#ifdef TEST_FX
 g_who=getenv("VADER")?1:0; FX.saber=FX.zap=true;FX.mark=true;FX.mAt=g_useBase.pos({1.2f,0,4});FX.mH=.9f;FX.mW=.35f;FX.zTo=g_useBase.pos({-.6f,-.1f,4});FX.ext=getenv("BOFF")?0:1;FX.hand={{.1f,-.2f,.55f},lookDir({-.35f,.8f,.45f},{0,0,1})};
 show=true;if(getenv("PUSH")){FX.zap=FX.mark=false;g_feet=g_mainPos-V3{0,1.7f,0};g_force=g_frame%250>=200&&g_frame%250<215?1:0;}if(getenv("HANDS")){FX.zap=FX.mark=false;FX.hand={{.12f,-.22f,.45f},lookDir({-.2f,.75f,.6f},{0,0,1})};ViewState&w=const_cast<ViewState&>(v);w.h.grip[1]={FX.hand.p,FX.hand.q};w.h.grip[0]={{-.16f,-.2f,.5f},axisAngle({1,0,0},-1.9f)};w.h.valid[0]=w.h.valid[1]=true;if(getenv("CLOSE")){float ry=(float)atof(getenv("CLOSE"));FX.hand={{.12f,-.10f,.30f},axisAngle({0,1,0},ry)*axisAngle({1,0,0},-1.2f)};w.h.grip[1]={FX.hand.p,FX.hand.q};w.h.grip[0]={{-.10f,-.08f,.27f},axisAngle({0,1,0},-ry)*axisAngle({1,0,0},-1.2f)};}int m=atoi(getenv("HANDS"));g_force=m;}
#endif
 hdPick(v,FX.hand,FX.saber,show,dtMs);
}
