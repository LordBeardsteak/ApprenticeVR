// Included by stereo.cpp after blade.h. The two arms: rigged with 17 bones, drawn where the controllers are. Pictures only: nothing in the game ever
// looks at them. Model and textures come from tfuvr\hands\ (arms.bin, arms.dds, arms_n.dds, grain.png); without them there are no hands.
// arms.png in that folder is used instead of arms.dds when it is there, for repainting.
struct HBind{float p[3],n[3],t[4],uv[2];uint8_t b[4];float w[4],mat;}; struct HVert{V3 p,n;float t[4],uv[2],r[4],rn[3];};      // r = place on the resting arm + kind of surface
struct HPart{std::vector<HBind> v;std::vector<uint16_t> i;std::vector<HVert> o;};
static struct{bool tried=false,ok=false;int got=-1;int par[17];V3 at[17];V3 arm;Q4 pose[4][17];HPart part[2];IDirect3DVertexShader9*vs=nullptr;IDirect3DPixelShader9*ps=nullptr;IDirect3DTexture9*tex[3]={};} HDS[2]; static int g_hset=0;                      // 0 Starkiller, 1 Darth Vader
#define HD HDS[g_hset]
static struct{bool on[2]={};V3 o,x[2],y[2],z[2],at[2];float w[2][4]={{1,0,0,0},{1,0,0,0}};Q4 wrist[2];float second=0;Pose saber;bool hilt=false;} HP;      // 0 left, 1 right
static const char*const HVS="float4 P[4]:register(c0);struct O{float4 p:POSITION;float3 w:TEXCOORD0;float3 n:TEXCOORD1;float4 t:TEXCOORD2;float2 u:TEXCOORD3;float4 r:TEXCOORD4;float3 q:TEXCOORD5;};"
 "O main(float4 p:POSITION,float3 n:NORMAL,float4 t:TEXCOORD0,float2 u:TEXCOORD1,float4 r:TEXCOORD2,float3 q:TEXCOORD3){O o;float4 w=float4(p.xyz,1);o.p=float4(dot(P[0],w),dot(P[1],w),dot(P[2],w),dot(P[3],w));o.w=p.xyz;o.n=n;o.t=t;o.u=u;o.r=r;o.q=q;return o;}";
// skin, black cloth, brown cloth: one painted picture for the shapes, one repeating grain for what is too small to paint, and a mask for bare metal
static const char*const HPS="sampler2D C:register(s0);sampler2D N:register(s1);sampler2D G:register(s2);float4 eye:register(c0);float4 tint:register(c1);float4 a:register(c2);float4 b:register(c3);float4 k:register(c4);"
 "float4 main(float3 w:TEXCOORD0,float3 n:TEXCOORD1,float4 t:TEXCOORD2,float2 u:TEXCOORD3,float4 r:TEXCOORD4,float3 q:TEXCOORD5):COLOR{float3 c=tex2D(C,u).rgb;float4 e=tex2D(N,u);float mt=e.b;float3 m;m.xy=(e.ag*2-1)*1.2;m.z=sqrt(saturate(1-dot(m.xy,m.xy)))+.2;"
 "float3 sx=ddx(w),sy=ddy(w),v=normalize(eye.xyz-w),f=cross(sx,sy);f*=dot(f,v)<0?-1:1;n=normalize(n);t.xyz=normalize(t.xyz);n=normalize(t.xyz*m.x+cross(n,t.xyz)*t.w*m.y+n*m.z);n*=dot(n,f)<0?-1:1;"
 "float3 kd=saturate(1-abs(r.w-float3(0,1,2)));float fr=dot(kd,float3(45,30,30));float3 x=pow(abs(q),4);x/=x.x+x.y+x.z+1e-5;float3 g3=tex2D(G,r.zy*fr).rgb*x.x+tex2D(G,r.xz*fr).rgb*x.y+tex2D(G,r.xy*fr).rgb*x.z;float g=dot(g3,kd)-.55;g*=1-mt;"
 "float h=g*dot(kd,float3(.00010,.00028,.00034));float3 r1=cross(sy,n),r2=cross(n,sx);float d0=dot(sx,r1);n=normalize(abs(d0)*n*1.0001+1e-12*n-sign(d0)*(ddx(h)*r1+ddy(h)*r2));c*=1+g*dot(kd,float3(.22,k.y>.1?.25:.75,.6));"
 "float3 l=normalize(float3(.35,.85,.3)),hv=normalize(l+v);float nl=dot(n,l),d=lerp(saturate(nl),saturate((nl+.3)/1.3),kd.x);float pw=lerp(dot(kd,float3(22,k.z,9)),44,mt),sp=lerp(dot(kd,float3(.10,k.y,.03)),.75,mt),s=pow(saturate(dot(n,hv)),pw)*sp,rm=pow(1-saturate(dot(n,v)),4)*sp;"
 "float3 warm=lerp(1,float3(1.12,.95,.90),kd.x*saturate(1-abs(nl)*2.5)*.7);float3 o=c*(.2+.08*n.y+.55*d)*warm+(s+rm*.35)*(.15+c);"
 "float3 ab=b.xyz-a.xyz;float3 z=a.xyz+ab*saturate(dot(w-a.xyz,ab)/max(dot(ab,ab),1e-6))-w;float q2=dot(z,z);o=o*k.x+(c+.04+mt*.1)*tint.rgb*(saturate(dot(n,z)/sqrt(q2+1e-6)*.7+.3)*.022/(q2+.02));o+=mt*c*saturate((c.r-2.5*c.g)*3)*.9;return float4(o,1);}";
static bool hdRead(){
 char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\hands\\%s.bin",g_dir,g_hset?"vader":"arms");FILE*f=fopen(p,"rb");if(!f){logf("HANDS none: %s is not there",p);return false;}bool ok=false;uint32_t h[4];
 auto rd=[&](void*o,size_t n){return fread(o,1,n,f)==n;};
 do{if(!rd(h,16)||h[0]!=0x32484654||h[1]!=17||h[2]!=4||h[3]!=2)break;bool e=false;for(int b=0;b<17&&!e;b++){e=!rd(&HD.par[b],4)||!rd(&HD.at[b],12)||HD.par[b]>=b||(b&&HD.par[b]<0);}if(e||!rd(&HD.arm,12)||!rd(HD.pose,sizeof HD.pose))break;
  for(auto&q:HD.part){uint32_t c[2];if(!rd(c,8)||c[0]>65000||c[1]>200000||c[1]%3){e=true;break;}q.v.resize(c[0]);q.i.resize(c[1]);if(!rd(q.v.data(),c[0]*sizeof(HBind))||!rd(q.i.data(),c[1]*2)){e=true;break;}for(auto i:q.i)if(i>=c[0])e=true;for(auto&v:q.v)for(int j=0;j<4;j++)if(v.b[j]>16)e=true;q.o.resize(c[0]);}
  ok=!e;}while(false);
 fclose(f);if(!ok)logf("HANDS model file is damaged or from another version");return ok;}
static void hdFree1(){if(HD.vs)IDirect3DVertexShader9_Release(HD.vs);if(HD.ps)IDirect3DPixelShader9_Release(HD.ps);for(auto&t:HD.tex){if(t)IDirect3DTexture9_Release(t);t=nullptr;}HD.vs=nullptr;HD.ps=nullptr;HD.tried=HD.ok=false;}
static void hdFree(){const int s=g_hset;for(g_hset=0;g_hset<2;g_hset++)hdFree1();g_hset=s;}
static void hdInit(DEV d){
 HD.tried=true;if(HD.got<0){static_assert(sizeof(HBind)==72&&sizeof(HVert)==76,"file layout");HD.got=hdRead();}if(!HD.got)return;
 HMODULE m=GetModuleHandleA("d3dx9_41.dll");typedef HRESULT(WINAPI*CO)(LPCSTR,UINT,const void*,void*,LPCSTR,LPCSTR,DWORD,IUnknown**,IUnknown**,void**);typedef HRESULT(WINAPI*TX)(DEV,const void*,UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,void*,IDirect3DTexture9**);
 CO co=m?(CO)GetProcAddress(m,"D3DXCompileShader"):nullptr;TX tx=m?(TX)GetProcAddress(m,"D3DXCreateTextureFromFileInMemoryEx"):nullptr;if(!co||!tx){logf("HANDS not ready: no d3dx");return;}
 auto mk=[&](const char*s,const char*t)->DWORD*{IUnknown*b=nullptr,*e=nullptr;if(FAILED(co(s,(UINT)strlen(s),nullptr,nullptr,"main",t,0,&b,&e,nullptr))||!b){logf("HANDS shader failed: %.200s",e?(*(const char*(STDMETHODCALLTYPE***)(void*))e)[3](e):"?");return nullptr;}return (*(DWORD*(STDMETHODCALLTYPE***)(void*))b)[3](b);};
 DWORD*a=mk(HVS,"vs_3_0"),*b=mk(HPS,"ps_3_0");if(!a||!b||FAILED(O.CreateVertexShader(d,a,&HD.vs))||FAILED(O.CreatePixelShader(d,b,&HD.ps)))return;
 static const char*const NA[2][3][2]={{{"arms.png","arms.dds"},{"arms_n.dds",nullptr},{"grain.png",nullptr}},{{"vader.png","vader.dds"},{"vader_n.dds",nullptr},{"vader_grain.png",nullptr}}};auto&N_=NA[g_hset];bool ok=true;for(int i=0;i<3;i++){std::string s;const char*used="?";for(const char*n:N_[i]){if(!n||!s.empty())continue;used=n;char p[MAX_PATH];snprintf(p,MAX_PATH,"%s\\hands\\%s",g_dir,n);FILE*f=fopen(p,"rb");if(f){char q[65536];while(size_t n_=fread(q,1,sizeof q,f))s.append(q,n_);fclose(f);}}
  const bool own=!i&&(!strcmp(used,"arms.png")||!strcmp(used,"vader.png"));if(own)logf("HANDS your own %s is used",used);
  HRESULT r=s.empty()?E_FAIL:tx(d,s.data(),(UINT)s.size(),0,0,0,0,i==2?D3DFMT_A8R8G8B8:own?D3DFMT_DXT1:D3DFMT_UNKNOWN,D3DPOOL_DEFAULT,(DWORD)-1,(DWORD)-1,0,nullptr,nullptr,&HD.tex[i]);if(FAILED(r)){logf("HANDS picture %s not loaded (%08X)",used,(unsigned)r);ok=false;}}
 HD.ok=ok;logf("HANDS of %s %s: %u + %u triangles",g_hset?"Darth Vader":"Starkiller",ok?"READY":"NOT ready",(unsigned)HD.part[0].i.size()/3,(unsigned)HD.part[1].i.size()/3);}
static float hYaw(const Pose&h){V3 r=rot(h.q,{1,0,0});return atan2f(-r.z,r.x);}
// Once per picture: where each hand is, which shape its fingers want, and how the wrist bends towards a guessed elbow.
static void hdPick(const ViewState&v,const Pose&saber,bool holding,bool show,float dtMs){
 static Steady hst[2];const float dt=clampf(dtMs*.001f,0,.1f),D=(float)M_PI/180;int f=g_force;if(g_who==1&&(f&2))f=(f&~2)|4;HP.hilt=holding;const bool two=g_twoHand&&holding&&v.h.valid[0];HP.second=clampf(HP.second+(two?dt:-dt)*8,0,1);
 for(int h=0;h<2;h++){HP.on[h]=show&&v.h.valid[h];if(!HP.on[h]){hst[h].any=false;continue;}const Pose g=hst[h].step(v.h.grip[h],dt,cfg.handSmooth);V3 x=rot(g.q,{1,0,0}),y=rot(g.q,{0,1,0}),z=rot(g.q,{0,0,1}),at=g.p;
  if(!h){Q4 t=axisAngle({1,0,0},cfg.handPitch*D);at=at+x*cfg.handX+y*cfg.handY+z*cfg.handZ;y=rot(g.q,rot(t,{0,1,0}));z=rot(g.q,rot(t,{0,0,1}));}
  const float s=h?(holding?1.f:0.f):HP.second;if(s>0){                      // on the hilt: along the saber, turned around it the way the controller is held
   const V3 bz=rot(saber.q,{0,0,1});const V3 hz=dot(bz,z)<0?bz*-1.f:bz;V3 hx=x-hz*dot(x,hz);if(len(hx)<.2f)hx=y-hz*dot(y,hz);hx=norm(hx);float along=h?cfg.handSlide:clampf(dot(g.p-saber.p,bz),-.24f,.24f);if(!h&&fabsf(along)<.085f)along=along<0?-.085f:.085f;
   at=at*(1-s)+(saber.p+bz*along)*s;z=norm(z*(1-s)+hz*s);x=x*(1-s)+hx*s;x=norm(x-z*dot(x,z));y=cross(z,x);}
  HP.x[h]=x;HP.y[h]=y;HP.z[h]=z;HP.at[h]=at;
  float w[4]={1,0,0,0};auto want=[&](float a,float b,float c,float e){w[0]=a;w[1]=b;w[2]=c;w[3]=e;};
  if(h){if(holding)want(0,1,0,0);}else if(two)want(0,1,0,0);else if(f&4)want(0,.1f,0,.9f);else if(f&2)want(0,0,.35f,.65f);else if((f&8)&&!(f&16))want(0,0,.2f,.8f);else if(f&1)want(0,0,1,0);else{const float c=clampf(v.h.trig[0]*.8f,0,.8f);want(1-c,c,0,0);}
  const float k=1-expf(-dt/.05f);for(int i=0;i<4;i++)HP.w[h][i]+=(w[i]-HP.w[h][i])*k;
  // forearm: shoulder from the head, elbow below and outside, moved by the sliders, with a limit on how far the wrist bends
  const float a=hYaw(v.head),sd=h?1.f:-1.f;const V3 F{sinf(a),0,cosf(a)},Rr{cosf(a),0,-sinf(a)};const V3 sh=v.head.p+Rr*(.19f*sd)+V3{0,-.23f,0}-F*.06f;V3 q=at-sh;float L=clampf(len(q),.12f,.55f);q=norm(q);const float U=.29f,W=.27f,c=(U*U+L*L-W*W)/(2*L);V3 hint=V3{0,-1,0}+Rr*(.45f*sd)-F*.25f;hint=norm(hint-q*dot(hint,q));
  const V3 el=sh+q*c+hint*sqrtf(fmaxf(0,U*U-c*c))+Rr*(cfg.elbowOut*sd)+V3{0,cfg.elbowUp,0}+F*cfg.elbowFwd;const V3 e=norm(el-at);const V3 lc=norm(V3{dot(e,x)*sd,dot(e,y),dot(e,z)});const V3 ax=cross(HD.arm,lc);const float sn=len(ax),cs=dot(HD.arm,lc);float an=atan2f(sn,cs);const float lim=fmaxf(.01f,cfg.wristBend*D);
  if(an>lim)an=lim*clampf((float)(M_PI-an)/(float)(M_PI-lim)*1.4f,0,1);Q4 t=sn>1e-4f?axisAngle(ax,an):Q4{};HP.wrist[h]=slerp(HP.wrist[h],t,1-expf(-dt/.08f));}}
static void hdSkin(int h){                                                    // bones, then every point; the left hand is the right one mirrored
 const Base&b=g_useBase;const float m=h?1.f:-1.f,s=b.scale*cfg.handSize*(g_hset?cfg.vaderHand:1);const V3 X=b.dir(HP.x[h])*m,Y=b.dir(HP.y[h]),Z=b.dir(HP.z[h]),o=b.pos(HP.at[h]);const float hand=dot(cross(X,Y),Z)<0?-1.f:1.f;
 Q4 R_[17];V3 P[17];float M[17][9];R_[0]={};P[0]=HD.at[0];R_[1]=HP.wrist[h];P[1]=HD.at[1];
 for(int i=2;i<17;i++){Q4 q{0,0,0,0};const Q4&r=HD.pose[1][i];for(int p=0;p<4;p++){Q4 a=HD.pose[p][i];const float w=HP.w[h][p]*(a.x*r.x+a.y*r.y+a.z*r.z+a.w*r.w<0?-1.f:1.f);q.x+=a.x*w;q.y+=a.y*w;q.z+=a.z*w;q.w+=a.w*w;}q=qnorm(q);const int p=HD.par[i];P[i]=P[p]+rot(R_[p],HD.at[i]-HD.at[p]);R_[i]=R_[p]*q;}
 for(int i=0;i<17;i++){const V3 a=rot(R_[i],{1,0,0}),c=rot(R_[i],{0,1,0}),e=rot(R_[i],{0,0,1});const float t[9]={a.x,c.x,e.x,a.y,c.y,e.y,a.z,c.z,e.z};memcpy(M[i],t,sizeof t);P[i]=P[i]-V3{t[0]*HD.at[i].x+t[1]*HD.at[i].y+t[2]*HD.at[i].z,t[3]*HD.at[i].x+t[4]*HD.at[i].y+t[5]*HD.at[i].z,t[6]*HD.at[i].x+t[7]*HD.at[i].y+t[8]*HD.at[i].z};}
 {HPart&q=HD.part[h];auto&out=q.o;for(size_t i=0;i<q.v.size();i++){const HBind&v=q.v[i];float t[9]={};V3 c;for(int j=0;j<4;j++){const float w=v.w[j];if(w<=0)continue;const float*g=M[v.b[j]];for(int l=0;l<9;l++)t[l]+=g[l]*w;c=c+P[v.b[j]]*w;}
   auto mul=[&](const float*a){return V3{t[0]*a[0]+t[1]*a[1]+t[2]*a[2],t[3]*a[0]+t[4]*a[1]+t[5]*a[2],t[6]*a[0]+t[7]*a[1]+t[8]*a[2]};};const V3 p=mul(v.p)+c,n=mul(v.n),g=mul(v.t);
   HVert&r=out[i];r.p=o+(X*p.x+Y*p.y+Z*p.z)*s;r.n=X*n.x+Y*n.y+Z*n.z;const V3 e=X*g.x+Y*g.y+Z*g.z;r.t[0]=e.x;r.t[1]=e.y;r.t[2]=e.z;r.t[3]=v.t[3]*hand;r.uv[0]=v.uv[0];r.uv[1]=v.uv[1];memcpy(r.r,v.p,12);r.r[3]=v.mat;memcpy(r.rn,v.n,12);}}}
static void hdDraw(DEV d,int k,DWORD zf){
 if(!HP.on[0]&&!HP.on[1])return;g_hset=g_who==1;if(!HD.tried)hdInit(d);if(!HD.ok&&g_hset){g_hset=0;if(!HD.tried)hdInit(d);}if(!HD.ok)return;if(!k)for(int h=0;h<2;h++)if(HP.on[h])hdSkin(h);
 fxStates(d,zf,k);O.SetVertexShader(d,HD.vs);O.SetPixelShader(d,HD.ps);O.SetFVF(d,D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_TEX4|D3DFVF_TEXCOORDSIZE4(0)|D3DFVF_TEXCOORDSIZE2(1)|D3DFVF_TEXCOORDSIZE4(2)|D3DFVF_TEXCOORDSIZE3(3));
 for(int i=0;i<3;i++){O.SetTexture(d,i,(IDirect3DBaseTexture9*)HD.tex[i]);struct{D3DSAMPLERSTATETYPE s;DWORD v;}q[]={{D3DSAMP_MAXANISOTROPY,12},{D3DSAMP_MINFILTER,D3DTEXF_ANISOTROPIC},{D3DSAMP_MAGFILTER,D3DTEXF_LINEAR},{D3DSAMP_MIPFILTER,D3DTEXF_LINEAR},{D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP},{D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP},{D3DSAMP_SRGBTEXTURE,0},{D3DSAMP_MIPMAPLODBIAS,0},{D3DSAMP_MAXMIPLEVEL,0}};for(auto&e:q)O.SetSamplerState(d,i,e.s,e.v);}
 const V3 eye=g_main.eye[k];const Rgb c=bladeRgb();const Axes a=handAxes();const float s=g_useBase.scale,lit=FX.saber?FX.ext*fminf(cfg.bladeGlow,1.5f):0;const V3 b0=a.o+a.z*(cfg.bladeBase*s),b1=b0+a.z*(fmaxf(.05f,cfg.sabLength-cfg.bladeBase)*s);
 const float q[4][4]={{eye.x,eye.y,eye.z,1},{c.r*lit,c.g*lit,c.b*lit,1},{b0.x,b0.y,b0.z,1},{b1.x,b1.y,b1.z,1}};O.SetPixelShaderConstantF(d,0,&q[0][0],4);
 const float m[4]={cfg.handLight*1.5f,g_hset?.55f:.03f,g_hset?16.f:9.f,0};O.SetPixelShaderConstantF(d,4,m,1);
 for(int h=0;h<2;h++)if(HP.on[h]){HPart&p=HD.part[h];O.DrawIndexedPrimitiveUP(d,D3DPT_TRIANGLELIST,0,(UINT)p.o.size(),(UINT)p.i.size()/3,p.i.data(),D3DFMT_INDEX16,p.o.data(),sizeof(HVert));}
 for(int i=0;i<3;i++)O.SetTexture(d,i,nullptr);}
