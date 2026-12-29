// Headset thread: OpenXR session on its own D3D11 device. Talks to the active 32-bit runtime directly (no loader DLL).
#define XR_NO_PROTOTYPES
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include "shared.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <string>
#include <vector>
std::mutex g_viewMx; ViewState g_view; Pose g_recenter; Config cfg;
static std::atomic<bool> g_run{false},g_recReq{true}; static std::atomic<int> g_sw{0},g_sh{0}; static std::mutex g_subMx; static FrameOut g_sub; static bool g_subNew=false,g_subAny=false;
std::atomic<bool> g_shareFail{false}; std::atomic<float> g_periodMs{0}; std::mutex g_cpuMx; uint32_t*g_cpuPix[2];
static struct{float amp,sec;}g_hap[2]; static std::atomic<bool> g_tried{false}; bool vrTried(){return g_tried;} bool vrRunning(){return g_run;} void vrRecenter(){g_recReq=true;} void vrHaptic(int h,float a,float s){if(h<0||h>1)return;std::lock_guard<std::mutex> l(g_subMx);g_hap[h]={a,s};}
void vrSwapSize(int w,int h){g_sw=w;g_sh=h;}
void vrSubmit(const FrameOut&f){std::lock_guard<std::mutex> l(g_subMx);g_sub=f;g_subNew=g_subAny=true;}
static Pose loc(const Pose&c,const Pose&p){return {rot(conj(c.q),p.p-c.p),qnorm(conj(c.q)*p.q)};}
ViewState viewNow(){std::lock_guard<std::mutex> l(g_viewMx);ViewState v=g_view;Pose c=g_recenter;v.head=loc(c,v.head);for(int i=0;i<2;i++){v.eye[i]=loc(c,v.eye[i]);v.h.aim[i]=loc(c,v.h.aim[i]);v.h.grip[i]=loc(c,v.h.grip[i]);v.h.vel[i]=rot(conj(c.q),v.h.vel[i]);}return v;}
// ---- runtime negotiation (layout from the OpenXR loader specification)
struct NegLoader{int t;uint32_t v;size_t s;uint32_t minI,maxI;XrVersion minA,maxA;}; struct NegRuntime{int t;uint32_t v;size_t s;uint32_t iv;XrVersion av;PFN_xrGetInstanceProcAddr gipa;};
static PFN_xrGetInstanceProcAddr gipa; static XrInstance I=XR_NULL_HANDLE;
#define FNS(X) X(CreateInstance)X(GetInstanceProperties)X(GetSystem)X(GetSystemProperties)X(GetD3D11GraphicsRequirementsKHR)X(CreateSession)X(CreateReferenceSpace)X(PollEvent)X(BeginSession)X(EndSession)X(WaitFrame)X(BeginFrame)X(EndFrame)X(LocateViews)X(LocateSpace)X(EnumerateSwapchainFormats)X(CreateSwapchain)X(EnumerateSwapchainImages)X(AcquireSwapchainImage)X(WaitSwapchainImage)X(ReleaseSwapchainImage)X(DestroySwapchain)X(StringToPath)X(CreateActionSet)X(CreateAction)X(SuggestInteractionProfileBindings)X(AttachSessionActionSets)X(SyncActions)X(GetActionStateFloat)X(GetActionStateBoolean)X(GetActionStateVector2f)X(CreateActionSpace)X(ApplyHapticFeedback)X(EnumerateViewConfigurationViews)
#define X(n) static PFN_xr##n n##_;
FNS(X)
#undef X
static bool OK(XrResult r,const char*w){if(XR_FAILED(r))logf("XR %s failed %d",w,(int)r);return XR_SUCCEEDED(r);}
static bool loadRuntime(){
 std::string js;char b[1024]="";DWORD n=sizeof b;if(GetEnvironmentVariableA("XR_RUNTIME_JSON",b,sizeof b))js=b;
 else{HKEY k;if(RegOpenKeyExA(HKEY_LOCAL_MACHINE,"SOFTWARE\\Khronos\\OpenXR\\1",0,KEY_READ|KEY_WOW64_32KEY,&k)==0){if(RegQueryValueExA(k,"ActiveRuntime",0,0,(BYTE*)b,&n)==0)js=b;RegCloseKey(k);}}
 logf("XR 32-bit runtime manifest: %s",js.empty()?"NONE REGISTERED":js.c_str());if(js.empty())return false;
 FILE*f=fopen(js.c_str(),"rb");if(!f){logf("XR cannot open manifest");return false;}std::string t;while(size_t c=fread(b,1,sizeof b,f))t.append(b,c);fclose(f);
 size_t p=t.find("\"library_path\"");if(p==std::string::npos)return false;p=t.find('"',t.find(':',p))+1;std::string lib;for(;p<t.size()&&t[p]!='"';p++){if(t[p]=='\\'&&p+1<t.size())p++;lib+=t[p];}
 if(lib.find(':')==std::string::npos){if(lib.find_first_of("\\/")!=std::string::npos)lib=js.substr(0,js.find_last_of("\\/")+1)+lib;}
 HMODULE m=LoadLibraryExA(lib.c_str(),0,lib.find(':')!=std::string::npos?LOAD_WITH_ALTERED_SEARCH_PATH:0);if(!m){logf("XR runtime %s did not load, error %u",lib.c_str(),(unsigned)GetLastError());return false;}
 auto neg=(XrResult(XRAPI_PTR*)(const NegLoader*,NegRuntime*))GetProcAddress(m,"xrNegotiateLoaderRuntimeInterface");if(!neg){logf("XR runtime has no negotiate export");return false;}
 NegLoader L{1,1,sizeof(NegLoader),1,1,XR_MAKE_VERSION(1,0,0),XR_MAKE_VERSION(1,0x3ff,0xfff)};NegRuntime R{3,1,sizeof(NegRuntime),0,0,nullptr};if(!OK(neg(&L,&R),"negotiate")||!R.gipa)return false;gipa=R.gipa;logf("XR runtime loaded: %s",lib.c_str());return true;}
static ID3D11Device*D; static ID3D11DeviceContext*C; static XrSession Ses; static XrSpace Loc,Vsp; static XrSystemId Sys;
static bool initXr(){
 if(!loadRuntime())return false;gipa(XR_NULL_HANDLE,"xrCreateInstance",(PFN_xrVoidFunction*)&CreateInstance_);if(!CreateInstance_)return false;
 const char*ex[]={"XR_KHR_D3D11_enable"};XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};strcpy(ci.applicationInfo.applicationName,"TFU VR");strcpy(ci.applicationInfo.engineName,"Ronin");ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);ci.enabledExtensionCount=1;ci.enabledExtensionNames=ex;
 if(!OK(CreateInstance_(&ci,&I),"createInstance"))return false;
#define X(n) if(!n##_)gipa(I,"xr" #n,(PFN_xrVoidFunction*)&n##_);if(!n##_){logf("XR missing xr" #n);return false;}
 FNS(X)
#undef X
 XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};GetInstanceProperties_(I,&ip);XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;if(!OK(GetSystem_(I,&si,&Sys),"getSystem (is the headset connected?)"))return false;
 XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};GetSystemProperties_(I,Sys,&sp);logf("XR runtime=%s system=%s",ip.runtimeName,sp.systemName);
 XrGraphicsRequirementsD3D11KHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};if(!OK(GetD3D11GraphicsRequirementsKHR_(I,Sys,&gr),"graphicsRequirements"))return false;
 HMODULE dx=LoadLibraryA("dxgi.dll"),d11=LoadLibraryA("d3d11.dll");if(!dx||!d11)return false;auto cf=(HRESULT(WINAPI*)(REFIID,void**))GetProcAddress(dx,"CreateDXGIFactory1");auto cd=(PFN_D3D11_CREATE_DEVICE)GetProcAddress(d11,"D3D11CreateDevice");
 IDXGIFactory1*fa=nullptr;if(FAILED(cf(__uuidof(IDXGIFactory1),(void**)&fa)))return false;IDXGIAdapter1*ad=nullptr,*use=nullptr;for(UINT i=0;fa->EnumAdapters1(i,&ad)==S_OK;i++){DXGI_ADAPTER_DESC1 q;ad->GetDesc1(&q);if(!memcmp(&q.AdapterLuid,&gr.adapterLuid,sizeof(LUID))){use=ad;logf("GPU %ls",q.Description);break;}ad->Release();}
 D3D_FEATURE_LEVEL fl[]={D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};HRESULT hr=cd(use,use?D3D_DRIVER_TYPE_UNKNOWN:D3D_DRIVER_TYPE_HARDWARE,0,D3D11_CREATE_DEVICE_BGRA_SUPPORT,fl,2,D3D11_SDK_VERSION,&D,0,&C);if(FAILED(hr)){logf("D3D11 device failed %08X",(unsigned)hr);return false;}
 XrGraphicsBindingD3D11KHR gb{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};gb.device=D;XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO,&gb};sc.systemId=Sys;if(!OK(CreateSession_(I,&sc,&Ses),"createSession"))return false;
 XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};rs.poseInReferenceSpace.orientation.w=1;rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;if(!OK(CreateReferenceSpace_(Ses,&rs,&Loc),"local space"))return false;rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;return OK(CreateReferenceSpace_(Ses,&rs,&Vsp),"view space");}
// ---- actions
enum{A_AIM,A_GRIP,A_TRIG,A_SQZ,A_STICK,A_CLK,A_A,A_B,A_X,A_Y,A_MENU,A_HAP,A_N}; static XrAction act[A_N]; static XrActionSet Set; static XrPath hp[2]; static XrSpace aimS[2],gripS[2];
static XrPath path(const char*s){XrPath p=0;StringToPath_(I,s,&p);return p;}
static bool initActions(){XrActionSetCreateInfo as{XR_TYPE_ACTION_SET_CREATE_INFO};strcpy(as.actionSetName,"tfu");strcpy(as.localizedActionSetName,"TFU VR");if(!OK(CreateActionSet_(I,&as,&Set),"actionSet"))return false;hp[0]=path("/user/hand/left");hp[1]=path("/user/hand/right");
 static const char*nm[A_N]={"aim","grip","trigger","squeeze","stick","stick_click","a","b","x","y","menu","haptic"};static const XrActionType ty[A_N]={XR_ACTION_TYPE_POSE_INPUT,XR_ACTION_TYPE_POSE_INPUT,XR_ACTION_TYPE_FLOAT_INPUT,XR_ACTION_TYPE_FLOAT_INPUT,XR_ACTION_TYPE_VECTOR2F_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_VIBRATION_OUTPUT};
 for(int i=0;i<A_N;i++){XrActionCreateInfo c{XR_TYPE_ACTION_CREATE_INFO};strcpy(c.actionName,nm[i]);strcpy(c.localizedActionName,nm[i]);c.actionType=ty[i];c.countSubactionPaths=2;c.subactionPaths=hp;if(!OK(CreateAction_(Set,&c,&act[i]),nm[i]))return false;}
 auto suggest=[&](const char*prof,std::vector<std::pair<int,const char*>> v){std::vector<XrActionSuggestedBinding> b;for(auto&x:v)b.push_back({act[x.first],path(x.second)});XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};s.interactionProfile=path(prof);s.countSuggestedBindings=(uint32_t)b.size();s.suggestedBindings=b.data();OK(SuggestInteractionProfileBindings_(I,&s),prof);};
#define LR(a,p) {a,"/user/hand/left" p},{a,"/user/hand/right" p}
 suggest("/interaction_profiles/oculus/touch_controller",{LR(A_AIM,"/input/aim/pose"),LR(A_GRIP,"/input/grip/pose"),LR(A_TRIG,"/input/trigger/value"),LR(A_SQZ,"/input/squeeze/value"),LR(A_STICK,"/input/thumbstick"),LR(A_CLK,"/input/thumbstick/click"),{A_A,"/user/hand/right/input/a/click"},{A_B,"/user/hand/right/input/b/click"},{A_X,"/user/hand/left/input/x/click"},{A_Y,"/user/hand/left/input/y/click"},{A_MENU,"/user/hand/left/input/menu/click"},LR(A_HAP,"/output/haptic")});
 suggest("/interaction_profiles/valve/index_controller",{LR(A_AIM,"/input/aim/pose"),LR(A_GRIP,"/input/grip/pose"),LR(A_TRIG,"/input/trigger/value"),LR(A_SQZ,"/input/squeeze/value"),LR(A_STICK,"/input/thumbstick"),LR(A_CLK,"/input/thumbstick/click"),{A_A,"/user/hand/right/input/a/click"},{A_B,"/user/hand/right/input/b/click"},{A_X,"/user/hand/left/input/a/click"},{A_Y,"/user/hand/left/input/b/click"},LR(A_HAP,"/output/haptic")});
 XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};at.countActionSets=1;at.actionSets=&Set;if(!OK(AttachSessionActionSets_(Ses,&at),"attach"))return false;
 for(int i=0;i<2;i++){XrActionSpaceCreateInfo s{XR_TYPE_ACTION_SPACE_CREATE_INFO};s.poseInActionSpace.orientation.w=1;s.subactionPath=hp[i];s.action=act[A_AIM];CreateActionSpace_(Ses,&s,&aimS[i]);s.action=act[A_GRIP];CreateActionSpace_(Ses,&s,&gripS[i]);}return true;}
static float gf(int a,int h){XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};g.action=act[a];g.subactionPath=hp[h];XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT};GetActionStateFloat_(Ses,&g,&s);return s.isActive?s.currentState:0;}
static bool gb(int a,int h){XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};g.action=act[a];g.subactionPath=hp[h];XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN};GetActionStateBoolean_(Ses,&g,&s);return s.isActive&&s.currentState;}
static Pose cv(const XrPosef&p){return {{p.position.x,p.position.y,-p.position.z},qnorm({-p.orientation.x,-p.orientation.y,p.orientation.z,p.orientation.w})};}
static XrPosef uncv(const Pose&p){XrPosef o;o.position={p.p.x,p.p.y,-p.p.z};o.orientation={-p.q.x,-p.q.y,p.q.z,p.q.w};return o;}
static Hands readHands(XrTime t){Hands h;XrActiveActionSet a{Set,XR_NULL_PATH};XrActionsSyncInfo s{XR_TYPE_ACTIONS_SYNC_INFO};s.countActiveActionSets=1;s.activeActionSets=&a;SyncActions_(Ses,&s);
 for(int i=0;i<2;i++){XrSpaceVelocity v{XR_TYPE_SPACE_VELOCITY};XrSpaceLocation l{XR_TYPE_SPACE_LOCATION,&v};const auto need=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
  if(XR_SUCCEEDED(LocateSpace_(gripS[i],Loc,t,&l))&&(l.locationFlags&need)==need){h.grip[i]=cv(l.pose);h.valid[i]=true;if(v.velocityFlags&XR_SPACE_VELOCITY_LINEAR_VALID_BIT)h.vel[i]={v.linearVelocity.x,v.linearVelocity.y,-v.linearVelocity.z};}
  XrSpaceLocation m{XR_TYPE_SPACE_LOCATION};if(XR_SUCCEEDED(LocateSpace_(aimS[i],Loc,t,&m))&&(m.locationFlags&need)==need)h.aim[i]=cv(m.pose);
  h.trig[i]=gf(A_TRIG,i);h.sqz[i]=gf(A_SQZ,i);h.clk[i]=gb(A_CLK,i);XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};g.action=act[A_STICK];g.subactionPath=hp[i];XrActionStateVector2f q{XR_TYPE_ACTION_STATE_VECTOR2F};GetActionStateVector2f_(Ses,&g,&q);if(q.isActive){h.sx[i]=q.currentState.x;h.sy[i]=q.currentState.y;}
  float am=0,se=0;{std::lock_guard<std::mutex> k(g_subMx);am=g_hap[i].amp;se=g_hap[i].sec;g_hap[i].amp=0;}if(am>0){XrHapticVibration vb{XR_TYPE_HAPTIC_VIBRATION};vb.amplitude=am;vb.duration=(XrDuration)(se*1e9);vb.frequency=XR_FREQUENCY_UNSPECIFIED;XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO};hi.action=act[A_HAP];hi.subactionPath=hp[i];ApplyHapticFeedback_(Ses,&hi,(XrHapticBaseHeader*)&vb);}}
 h.a=gb(A_A,1);h.b=gb(A_B,1);h.x=gb(A_X,0);h.y=gb(A_Y,0);h.menu=gb(A_MENU,0);return h;}
struct Swap{XrSwapchain s=XR_NULL_HANDLE;std::vector<XrSwapchainImageD3D11KHR> im;int w=0,h=0;};
static int64_t g_fmt=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
static bool mk(Swap&s,int w,int h){if(s.s&&s.w==w&&s.h==h)return true;if(s.s)DestroySwapchain_(s.s);s=Swap();XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};c.usageFlags=XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT|XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;c.format=g_fmt;c.sampleCount=1;c.width=w;c.height=h;c.faceCount=c.arraySize=c.mipCount=1;if(!OK(CreateSwapchain_(Ses,&c,&s.s),"swapchain"))return false;uint32_t n=0;EnumerateSwapchainImages_(s.s,0,&n,0);s.im.resize(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});EnumerateSwapchainImages_(s.s,n,&n,(XrSwapchainImageBaseHeader*)s.im.data());s.w=w;s.h=h;return true;}
template<class F> static void fill(Swap&s,F f){uint32_t i=0;if(XR_FAILED(AcquireSwapchainImage_(s.s,0,&i)))return;XrSwapchainImageWaitInfo w{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};w.timeout=XR_INFINITE_DURATION;WaitSwapchainImage_(s.s,&w);f(s.im[i].texture);ReleaseSwapchainImage_(s.s,0);}
static ID3D11Texture2D*opened(HANDLE h){static struct{HANDLE h;ID3D11Texture2D*t;}c[8];static int n=0;for(auto&x:c)if(x.h==h&&x.t)return x.t;ID3D11Texture2D*t=nullptr;HRESULT r=D->OpenSharedResource(h,__uuidof(ID3D11Texture2D),(void**)&t);if(FAILED(r)){static int k=0;if(k++<5)logf("SHARE open failed %08X: using the slower copy path",(unsigned)r);g_shareFail=true;return nullptr;}auto&x=c[n++&7];if(x.t)x.t->Release();x={h,t};return t;}
static DWORD WINAPI thread(void*){
 uint32_t n=0;std::vector<int64_t> fm;EnumerateSwapchainFormats_(Ses,0,&n,0);fm.resize(n);EnumerateSwapchainFormats_(Ses,n,&n,fm.data());bool ok=false;for(auto f:fm)if(f==g_fmt)ok=true;if(!ok){g_fmt=DXGI_FORMAT_B8G8R8A8_UNORM;logf("XR no BGRA sRGB swapchain, using UNORM");}
 XrViewConfigurationView vc[2]={{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};EnumerateViewConfigurationViews_(I,Sys,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&n,vc);logf("XR suggested eye size %ux%u",vc[0].recommendedImageRectWidth,vc[0].recommendedImageRectHeight);
 Swap eye[2],menu;const int MW=1440,MH=1080;std::vector<uint32_t> px(MW*MH);bool run=false,have=false,haveMenu=false;FrameOut cur{};int menuT=0;Pose quadBase;bool wasFlat=false;uint32_t frames=0;float logT=0;XrTime recT=0;Pose menuAt;float menuAway=0;
 for(;;){XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};while(PollEvent_(I,&ev)==XR_SUCCESS){if(ev.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){auto s=((XrEventDataSessionStateChanged*)&ev)->state;logf("XR session state %d",(int)s);if(s==XR_SESSION_STATE_READY){XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};b.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;run=OK(BeginSession_(Ses,&b),"beginSession");}else if(s==XR_SESSION_STATE_STOPPING){run=false;EndSession_(Ses);}else if(s==XR_SESSION_STATE_LOSS_PENDING||s==XR_SESSION_STATE_EXITING){logf("XR session over");g_run=false;return 0;}}
   else if(ev.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)recT=((XrEventDataReferenceSpaceChangePending*)&ev)->changeTime|1;ev={XR_TYPE_EVENT_DATA_BUFFER};}
  stuckWatch();if(!run){Sleep(20);continue;}
  XrFrameState fs{XR_TYPE_FRAME_STATE};XrFrameWaitInfo fw{XR_TYPE_FRAME_WAIT_INFO};if(!OK(WaitFrame_(Ses,&fw,&fs),"waitFrame")){Sleep(50);continue;}g_periodMs=fs.predictedDisplayPeriod*1e-6f;XrFrameBeginInfo fb{XR_TYPE_FRAME_BEGIN_INFO};BeginFrame_(Ses,&fb);
  XrTime ahead=fs.predictedDisplayTime+(XrTime)fs.predictedDisplayPeriod;XrView vw[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};XrViewState vs{XR_TYPE_VIEW_STATE};XrViewLocateInfo vl{XR_TYPE_VIEW_LOCATE_INFO};vl.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;vl.displayTime=ahead;vl.space=Loc;
  bool tr=XR_SUCCEEDED(LocateViews_(Ses,&vl,&vs,2,&n,vw))&&(vs.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT)&&(vs.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT);
  if(tr){ViewState v;for(int i=0;i<2;i++){v.eye[i]=cv(vw[i].pose);v.fov[i]={tanf(vw[i].fov.angleLeft),tanf(vw[i].fov.angleRight),tanf(vw[i].fov.angleUp),tanf(vw[i].fov.angleDown)};}
   XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};if(XR_SUCCEEDED(LocateSpace_(Vsp,Loc,ahead,&hl)))v.head=cv(hl.pose);else{v.head=v.eye[0];v.head.p=(v.eye[0].p+v.eye[1].p)*.5f;}
   v.h=readHands(ahead);v.tracking=true;v.seq=++frames;std::lock_guard<std::mutex> l(g_viewMx);g_view=v;
   if(recT&&ahead>=recT){recT=0;menuT=0;g_recReq=true;}   // the headset's own recentring: only once it has really happened, else the old place is taken
   if(g_recReq.exchange(false)){V3 f=rot(v.head.q,{0,0,1});g_recenter.p=v.head.p;g_recenter.q=axisAngle({0,1,0},atan2f(f.x,f.z));wasFlat=false;logf("RECENTER head=(%.2f %.2f %.2f) eye gap=%.4f",v.head.p.x,v.head.p.y,v.head.p.z,len(v.eye[1].p-v.eye[0].p));}}
  FrameOut nf;bool nw=false;{std::lock_guard<std::mutex> l(g_subMx);if(g_subNew){nf=g_sub;nw=true;g_subNew=false;}}
  if(nw&&nf.w>0){bool good=true;for(int e=0;e<2;e++){if(nf.cpu){if(!mk(eye[e],nf.w,nf.h)){good=false;break;}std::lock_guard<std::mutex> k(g_cpuMx);fill(eye[e],[&](ID3D11Texture2D*o){C->UpdateSubresource(o,0,nullptr,g_cpuPix[e],nf.w*4,0);});continue;}
    ID3D11Texture2D*t=opened(nf.tex[e]);if(!t||!mk(eye[e],nf.w,nf.h)){good=false;break;}fill(eye[e],[&](ID3D11Texture2D*o){C->CopyResource(o,t);});}
   static int pics=0;if(good&&pics++==0)logf("XR first picture delivered to the headset (%s)",nf.cpu?"copy path":"shared");if(good){cur=nf;have=true;}}
  const XrCompositionLayerBaseHeader*ly[3];uint32_t nl=0;XrCompositionLayerProjectionView pv[2];XrCompositionLayerProjection pl{XR_TYPE_COMPOSITION_LAYER_PROJECTION};XrCompositionLayerQuad fq{XR_TYPE_COMPOSITION_LAYER_QUAD},mq{XR_TYPE_COMPOSITION_LAYER_QUAD};Pose rc;{std::lock_guard<std::mutex> l(g_viewMx);rc=g_recenter;}
  if(have&&cur.flat){if(!wasFlat){quadBase=rc;wasFlat=true;}fq.space=Loc;fq.eyeVisibility=XR_EYE_VISIBILITY_BOTH;fq.subImage.swapchain=eye[0].s;fq.subImage.imageRect.extent={cur.w,cur.h};Pose p{quadBase.p+rot(quadBase.q,{0,0,2.6f}),quadBase.q};fq.pose=uncv(p);fq.size={3.2f,3.2f*cur.h/cur.w};ly[nl++]=(XrCompositionLayerBaseHeader*)&fq;}
  else if(have){wasFlat=false;for(int e=0;e<2;e++){pv[e]={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};pv[e].pose=uncv(cur.eye[e]);pv[e].fov={atanf(cur.fov[e].l),atanf(cur.fov[e].r),atanf(cur.fov[e].u),atanf(cur.fov[e].d)};pv[e].subImage.swapchain=eye[e].s;pv[e].subImage.imageRect.extent={cur.w,cur.h};}pl.space=Loc;pl.viewCount=2;pl.views=pv;ly[nl++]=(XrCompositionLayerBaseHeader*)&pl;}
  if(g_menuOpen){Pose hd;{std::lock_guard<std::mutex> l(g_viewMx);hd=g_view.head;}   // the menu opens where the player looks, and comes along when he turns away from it
   {const V3 f=rot(hd.q,{0,0,1}),to=norm(menuAt.p+rot(menuAt.q,{0,0,1.1f})-hd.p);menuAway=dot(f,to)<.45f||len(menuAt.p-hd.p)>1.2f?menuAway+fs.predictedDisplayPeriod*1e-9f:0;if(menuT==0||menuAway>.8f){menuAway=0;menuAt.p=hd.p;menuAt.q=axisAngle({0,1,0},atan2f(f.x,f.z));logf("MENU shown in front of the head at (%.2f %.2f %.2f), looking %.0f deg",hd.p.x,hd.p.y,hd.p.z,atan2f(f.x,f.z)*57.3f);}}
   if((menuT++%4)==0&&mk(menu,MW,MH)&&menuDraw(px.data(),MW,MH)){fill(menu,[&](ID3D11Texture2D*o){C->UpdateSubresource(o,0,nullptr,px.data(),MW*4,0);});haveMenu=true;}
   if(haveMenu){mq.space=Loc;mq.eyeVisibility=XR_EYE_VISIBILITY_BOTH;mq.subImage.swapchain=menu.s;mq.subImage.imageRect.extent={MW,MH};Pose p{menuAt.p+rot(menuAt.q,{-.32f,-.08f,1.15f}),qnorm(menuAt.q*axisAngle({0,1,0},-.27f))};mq.pose=uncv(p);mq.size={.98f,.98f*MH/MW};ly[nl++]=(XrCompositionLayerBaseHeader*)&mq;}}
  else menuT=0;
  XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};fe.displayTime=fs.predictedDisplayTime;fe.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;fe.layerCount=fs.shouldRender?nl:0;fe.layers=ly;XrResult r=EndFrame_(Ses,&fe);static int bad=0;if(XR_FAILED(r)&&bad++<10)logf("XR endFrame %d",(int)r);
  logT+=fs.predictedDisplayPeriod*1e-9f;if(logT>10){logT=0;logf("XR headset frames=%u period=%.1fms layers=%u hands=%d%d",frames,fs.predictedDisplayPeriod*1e-6,nl,g_view.h.valid[0],g_view.h.valid[1]);}}
}
void vrStart(){static bool once=false;if(once)return;once=true;cfgLoad();if(!initXr()||!initActions()){logf("VR OFF: the game runs flat");g_tried=true;return;}g_run=true;g_tried=true;CloseHandle(CreateThread(0,0,thread,0,0,0));}
