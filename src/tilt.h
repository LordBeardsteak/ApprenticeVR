// A person held by the Force is moved by the game's own animation and ignores every turn (build 15 log). So the turn is made where nobody can
// undo it: everything that belongs to that person is drawn turned around the middle of the body. It fades out after letting go.
std::atomic<uint32_t> g_personFrame{0}; static float g_tm[3][3]={{1,0,0},{0,1,0},{0,0,1}}; static bool g_tiltOn=false,g_tiltHeld=false; static V3 g_tA[3],g_tX{1,0,0},g_tY{0,1,0},g_tC; static uint32_t g_tFrame=~0u; static int g_tLog=0; static V3 g_tPrev; static float g_tStep=0; static uint32_t g_tStepFr=0; static V3 tiltLag(); float g_heldMid=.95f;
static void tiltNow(float dt){                                               // once for every new view, so also between the game's steps
 const uint32_t pf=g_personFrame.load();const bool held=pf&&g_frame-pf<4&&cfg.gripTurn;const Q4&q=g_latLocal.h.aim[0].q;V3 n[3]={g_useBase.dir(rot(q,{1,0,0})),g_useBase.dir(rot(q,{0,1,0})),g_useBase.dir(rot(q,{0,0,1}))};for(V3&v:n)v=norm(v);
#ifdef TEST_FX
 static int wf=0;if(++wf>400){g_personFrame=g_frame.load();g_heldPos={99.f+0.f,1.05f,56.f};static int w=0;if(w++>5){V3 a=n[0],b=n[1];n[0]=a*.5f+b*.866f;n[1]=b*.5f-a*.866f;}}
#endif
 if(held&&!g_tiltHeld){for(int i=0;i<3;i++)g_tA[i]=n[i];g_tX={1,0,0};g_tY={0,1,0};g_tiltOn=true;g_tFrame=~0u;logf("TILT person held");}
 if(!held&&g_tiltHeld)logf("TILT let go");g_tiltHeld=held;if(!g_tiltOn)return;
 V3 wx{1,0,0},wy{0,1,0};if(held){auto turn=[&](V3 v){return n[0]*dot(v,g_tA[0])+n[1]*dot(v,g_tA[1])+n[2]*dot(v,g_tA[2]);};wx=turn(wx);wy=turn(wy);}
 const float k=1-expf(-dt/(held?45.f:120.f));V3 x=g_tX*(1-k)+wx*k,y=g_tY*(1-k)+wy*k;if(len(x)<.1f)x=wx;if(len(y)<.1f)y=wy;x=norm(x);y=y-x*dot(x,y);if(len(y)<.05f){x=wx;y=wy;}y=norm(y);g_tX=x;g_tY=y;V3 z=cross(x,y);
 if(!held&&x.x>.9999f&&y.y>.9999f)g_tiltOn=false;
 const V3 c[3]={x,y,z};for(int j=0;j<3;j++){g_tm[0][j]=c[j].x;g_tm[1][j]=c[j].y;g_tm[2][j]=c[j].z;}}
static bool tilted(const float*vp,int k,float*o){
 if(!g_tiltOn||S.vs.l2w<0)return false;const float*w=S.vc[S.vs.l2w];V3 at{w[3],w[7],w[11]};
 if(g_tStepFr!=g_frame){const V3 m=g_heldPos-g_tPrev;g_tPrev=g_heldPos;g_tStepFr=g_frame;const float l=len(m);g_tStep=l<1.5f?l:0;}            // how far it moves in a step
 const V3 d=at-g_heldPos;const float h=sqrtf(d.x*d.x+d.z*d.z);const bool in=S.vs.bones?h<.3f+1.6f*g_tStep&&fabsf(d.y)<1.3f:h<.9f&&d.y>.3f&&d.y<2.2f;
 if(S.vs.bones&&!g_replay&&k==0&&g_tiltHeld&&h<2&&g_tLog<24){g_tLog++;logf("TILT skinned draw %.2f m beside and %.2f m above the held place -> %s",h,d.y,in?"turned":"left alone");}
 if(!in)return false;if(S.vs.bones&&!g_replay&&k==0&&g_tFrame!=g_frame){g_tFrame=g_frame;g_tC=V3{at.x,at.y-(d.y>.5f?d.y:0)+g_heldMid,at.z};}
 if(g_tFrame==~0u)return false;const V3 lag=tiltLag();const float c[3]={g_tC.x+lag.x,g_tC.y+lag.y,g_tC.z+lag.z};float T[4][4]={};for(int i=0;i<3;i++){T[i][3]=c[i];for(int j=0;j<3;j++){T[i][j]=g_tm[i][j];T[i][3]-=g_tm[i][j]*c[j];}}T[3][3]=1;
 for(int i=0;i<4;i++)for(int j=0;j<4;j++){float s=0;for(int q=0;q<4;q++)s+=vp[i*4+q]*T[q][j];o[i*4+j]=s;}return true;}
