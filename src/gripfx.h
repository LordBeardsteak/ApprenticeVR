// Included by stereo.cpp. The glow, bubble and waves that the game draws around things held with the force.
// The game has no switch for them, so they are recognised: see-through draws that only ever appear while gripping.
static std::set<std::pair<void*,void*>> g_fxSeen,g_fxGrip; static uint32_t g_fxHid=0,g_fxLast=0; static bool g_fxAny=false;
static bool gripFx(){                                                       // true = do not draw this
 if(g_replay||cfg.gripFx||!g_sceneRt||!g_ab||S.vs.bones||S.vs.spark||!S.vs.hasProj||!S.tex[0]||!g_lat.tracking||g_flat)return false;
 if(g_force&4){g_fxLast=g_frame;g_fxAny=true;}const bool grip=g_fxAny&&g_frame-g_fxLast<75;                                  // the last wisps fade for a while after letting go
 std::pair<void*,void*> k{S.tex[0],S.psP};if(!grip){if(g_fxSeen.size()<20000)g_fxSeen.insert(k);return false;}
 if(g_fxGrip.count(k)){g_fxHid++;return true;}if(g_fxSeen.count(k))return false;
 if(S.vs.l2w>=0){const float*w=S.vc[S.vs.l2w];V3 q{w[3],w[7],w[11]};const bool known=len(q)>.01f,held=g_frame-g_heldFrame<75;
  if(known&&!(held&&len(q-g_heldPos)<3.f))return false;                      // a lit thing somewhere else, such as a window that just came into view
 }
 g_fxGrip.insert(k);g_fxHid++;static int n=0;if(n++<40){D3DSURFACE_DESC z{};if(S.tex[0]->lpVtbl->GetType(S.tex[0])==D3DRTYPE_TEXTURE)((IDirect3DTexture9*)S.tex[0])->lpVtbl->GetLevelDesc((IDirect3DTexture9*)S.tex[0],0,&z);logf("GRIPFX hidden: %ux%u ps %.90s",z.Width,z.Height,S.psP?g_nm[S.psP].c_str():"");}
 return true;}
static void fxNewLevel(){g_fxSeen.clear();g_fxGrip.clear();g_fxAny=false;}
// The same for the force push: its glow on hand and body, and the ball that flies off. Hidden is what is see-through, shows up only around a push, and is
// near the player or in the direction of the push. A thing that is also seen at other times belongs to the game and stays.
static std::set<std::pair<void*,void*>> g_pxSeen,g_pxPush,g_pxKept; static uint32_t g_pxLast=0,g_pxZap=0; static V3 g_pxDir{0,0,1};
static bool pushFx(){
 if(g_replay||cfg.pushFx||!g_sceneRt||!g_ab||S.vs.bones||S.vs.spark||!S.vs.hasProj||!S.tex[0]||!g_lat.tracking||g_flat)return false;
 const int f=g_force;if(f&1){g_pxLast=g_frame;if(g_latLocal.h.valid[0])g_pxDir=g_useBase.dir(rot(g_latLocal.h.aim[0].q,{0,0,1}));}if(f&6)g_pxZap=g_frame;
 const uint32_t age=g_pxLast?g_frame-g_pxLast:100000;const std::pair<void*,void*> k{S.tex[0],S.psP};
 if(age>=90){if(age>150){g_pxPush.erase(k);if((!g_pxZap||g_frame-g_pxZap>90)&&g_pxSeen.size()<20000)g_pxSeen.insert(k);}return false;}
 bool known=false,near_=false;if(S.vs.l2w>=0){const float*w=S.vc[S.vs.l2w];const V3 q{w[3],w[7],w[11]};known=len(q)>.01f;const V3 d=q-(g_feet+V3{0,1.1f,0});const float l=len(d);near_=l<1.6f;if(known&&!near_&&dot(d,g_pxDir)<.8f*l)return false;}
 const bool other=g_pxSeen.count(k)>0;static int n=0;auto say=[&](const char*what){if(n++<50){D3DSURFACE_DESC z{};if(S.tex[0]->lpVtbl->GetType(S.tex[0])==D3DRTYPE_TEXTURE)((IDirect3DTexture9*)S.tex[0])->lpVtbl->GetLevelDesc((IDirect3DTexture9*)S.tex[0],0,&z);logf("PUSHFX %s: %ux%u %s ps %.80s",what,z.Width,z.Height,known?near_?"on the player":"ahead":"place unknown",S.psP?g_nm[S.psP].c_str():"");}};
 if(other&&!(known&&near_)){if(g_pxKept.insert(k).second)say("left, also seen elsewhere");return false;}
 if(g_pxPush.insert(k).second)say("hidden");return true;}
