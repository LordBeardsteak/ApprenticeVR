// The game's own targeting marks: its interface shader with one of two smoke pictures, placed in the world (found by the search in build 16).
static bool gameMark(){
 if(!cfg.ownMark||!FX.mark||g_replay||!g_sceneRt||!g_ab||S.vs.l2p<0||S.vs.l2w>=0||S.vs.bones||!S.tex[0]||!S.psP||g_flat)return false;static std::unordered_map<void*,bool> ps,tx;auto i=ps.find(S.psP);if(i==ps.end())i=ps.emplace(S.psP,g_nm[S.psP]=="AddColor BaseTexture MultiplyColor ").first;if(!i->second)return false;
 if(S.tex[0]->lpVtbl->GetType(S.tex[0])!=D3DRTYPE_TEXTURE)return false;D3DSURFACE_DESC z{};((IDirect3DTexture9*)S.tex[0])->lpVtbl->GetLevelDesc((IDirect3DTexture9*)S.tex[0],0,&z);
 return (z.Width==512&&z.Height==512&&z.Format==D3DFMT_DXT1)||(z.Width==256&&z.Height==256&&z.Format==D3DFMT_DXT5);}
// The player's own body is never drawn in first person, whatever the game says (a dash switches it back on). Its bone
// tables were recorded once (build 21).
static bool armDump(){
 if(g_who==1&&!g_replay&&!S.vs.bones&&S.vs.l2w>=0&&S.psP&&g_bodyHide&&g_frame-g_bodyHide<3){static std::set<void*> seen;const float*w=S.vc[S.vs.l2w];const float x=w[3]-g_feet.x,y=w[7]-g_feet.y,z=w[11]-g_feet.z;   // for the log: does anything of Vader, such as his cape, still show?
  if(x*x+z*z<.3f&&y>-.2f&&y<2.3f&&seen.size()<16&&seen.insert(S.psP).second)logf("CAPE? unhidden piece at the player %.2f %.2f %.2f: %.90s",x,y,z,g_nm[S.psP].c_str());}
 const uint32_t st=g_bodyHide.load();if(!st||g_frame-st>2||g_replay||!cfg.hideBody||!cfg.firstPerson||g_flat||!S.vs.bones||S.vs.l2w<0||S.vs.boneR<0)return false;const float*w=S.vc[S.vs.l2w];const V3 q{w[3],w[7],w[11]};
 static V3 pf;static uint32_t ff=0;static float step=0;if(ff!=g_frame){const float l=len(g_feet-pf);step=l<3?l:0;pf=g_feet;ff=g_frame;}
 const float dx=q.x-g_feet.x,dz=q.z-g_feet.z,h=sqrtf(dx*dx+dz*dz);
 if(h>.45f+1.6f*step||fabsf(q.y-g_feet.y)>.8f+step)return false;
 {static uint32_t next=0;static int n=0;if(S.ps.sh>=0&&S.ps.shN>0&&g_frame>next&&n<40){next=g_frame+300;n++;char t[400];int k=0;for(int i=0;i<S.ps.shN&&i<9;i++){const float*c=S.pc[(S.ps.sh+i)%224];k+=snprintf(t+k,sizeof t-k," (%.3f %.3f %.3f %.3f)",c[0],c[1],c[2],c[3]);}logf("LIGHT on the player, %d values:%s",S.ps.shN,t);}}   // for lighting the hands like the place they are in
 return true;}
