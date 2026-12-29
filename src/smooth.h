// The game moves its world 30 times a second. Everything that has its own place (people, crates, ships) is drawn a little of the way from its last
// place to its present one, a bit further in every extra picture. The game itself is not touched. Which draw was which one a step ago goes by its
// geometry and, of several alike, by the nearest.
struct SwInst{float w[16];int b;}; struct SwMove{float w[16];int b;};
static std::unordered_map<uint64_t,std::vector<SwInst>> g_swA,g_swB,*g_swCur=&g_swA,*g_swPrev=&g_swB; static std::vector<float> g_swBA,g_swBB,*g_swBc=&g_swBA,*g_swBp=&g_swBB,g_swMb;
static std::unordered_map<uint64_t,SwMove> g_swMv; static uint32_t g_swFr=0; static float g_swK=1; static V3 g_swLag; static int g_swMoved=0,g_swSeen=0;
static uint64_t swHash(const void*p,size_t n,uint64_t h){const uint32_t*q=(const uint32_t*)p;for(size_t i=0;i<n/4;i++){h=(h^q[i])*1099511628211ull;h^=h>>29;}return h;}
static bool swOn(){return cfg.smoothWorld&&cfg.smooth&&g_smoothOn&&!g_flat;}
static int swBones(){return S.vs.boneR>=0&&S.vs.boneN>0&&S.vs.boneR+S.vs.boneN<=256?S.vs.boneN*4:0;}
static uint64_t swKey(){uint64_t h=swHash(S.vc[S.vs.l2w],12*4,1469598103934665603ull);if(int n=swBones())h=swHash(S.vc[S.vs.boneR],n*4,h);return h;}
static void swNote(uint64_t geo){                                            // the game draws something: where was it a step ago?
 if(g_replay||S.vs.l2w<0||S.vs.w2p<0||!swOn())return;
 if(g_swFr!=g_frame){const bool next=g_frame-g_swFr==1;g_swFr=g_frame;std::swap(g_swCur,g_swPrev);std::swap(g_swBc,g_swBp);g_swCur->clear();g_swBc->clear();g_swMv.clear();g_swMb.clear();if(!next){g_swPrev->clear();g_swBp->clear();}}
 geo=swHash(&S.vsP,sizeof(void*),geo);const float*w=S.vc[S.vs.l2w];const int nb=swBones();SwInst c;memcpy(c.w,w,48);c.b=-1;if(nb){c.b=(int)g_swBc->size();const float*b=S.vc[S.vs.boneR];g_swBc->insert(g_swBc->end(),b,b+nb);}
 (*g_swCur)[geo].push_back(c);g_swSeen++;auto i=g_swPrev->find(geo);if(i==g_swPrev->end())return;
 const SwInst*best=nullptr;float bd=1.44f;for(auto&q:i->second){float x=q.w[3]-w[3],y=q.w[7]-w[7],z=q.w[11]-w[11],d=x*x+y*y+z*z;if(d<bd){bd=d;best=&q;}}if(!best)return;
 bool same=!memcmp(best->w,c.w,48)&&(!nb||!memcmp(&(*g_swBp)[best->b],S.vc[S.vs.boneR],nb*4));if(same)return;
 for(int a=0;a<3;a++){float d=0,l=0,m=0;for(int r=0;r<3;r++){d+=w[r*4+a]*best->w[r*4+a];l+=w[r*4+a]*w[r*4+a];m+=best->w[r*4+a]*best->w[r*4+a];}if(d<.7f*sqrtf(l*m))return;}      // turned too far for a straight blend
 SwMove v;memcpy(v.w,best->w,48);v.b=-1;if(nb){v.b=(int)g_swMb.size();g_swMb.insert(g_swMb.end(),&(*g_swBp)[best->b],&(*g_swBp)[best->b]+nb);}g_swMv[swKey()]=v;g_swMoved++;}
static bool swPut(DEV d){                                                    // before a draw: hand over the in-between place
 if(g_swMv.empty()||S.vs.l2w<0||S.vs.w2p<0||g_swFr!=g_frame||g_swK>=.999f)return false;auto i=g_swMv.find(swKey());if(i==g_swMv.end())return false;const float k=g_swK;float m[16];const float*w=S.vc[S.vs.l2w];for(int a=0;a<12;a++)m[a]=i->second.w[a]+(w[a]-i->second.w[a])*k;
 g_swLag={m[3]-w[3],m[7]-w[7],m[11]-w[11]};O.SetVertexShaderConstantF(d,S.vs.l2w,m,3);if(int n=swBones()){static float b[1024];const float*p=&g_swMb[i->second.b],*c=S.vc[S.vs.boneR];for(int a=0;a<n;a++)b[a]=p[a]+(c[a]-p[a])*k;O.SetVertexShaderConstantF(d,S.vs.boneR,b,n/4);}return true;}
static void swBack(DEV d){O.SetVertexShaderConstantF(d,S.vs.l2w,S.vc[S.vs.l2w],3);if(int n=swBones())O.SetVertexShaderConstantF(d,S.vs.boneR,S.vc[S.vs.boneR],n/4);}
