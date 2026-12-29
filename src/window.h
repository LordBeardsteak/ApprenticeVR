// Included by stereo.cpp. Keeps the game's window whole on the screen: no frame, no moving, no resizing. What hangs over the edge of the screen can be
// missing from the picture, and resizing froze the game (build 30). Everything here runs on the window's own thread; the game never hears of it.
static HWND g_win=nullptr; static WNDPROC g_winOld=nullptr; static bool g_winUni=false,g_winSet=false,g_winBusy=false; static RECT g_winWant; static UINT g_winMsg=0;
static void winFix(){
 if(IsIconic(g_win)||!g_bbW)return;MONITORINFO m;m.cbSize=sizeof m;if(!GetMonitorInfoA(MonitorFromWindow(g_win,MONITOR_DEFAULTTONEAREST),&m))return;
 const int W=m.rcMonitor.right-m.rcMonitor.left,H=m.rcMonitor.bottom-m.rcMonitor.top;const float k=fminf(1.f,fminf((float)W/g_bbW,(float)H/g_bbH));const int w=(int)(g_bbW*k+.5f),h=(int)(g_bbH*k+.5f),x=m.rcMonitor.left+(W-w)/2,y=m.rcMonitor.top+(H-h)/2;
 g_winWant={x,y,x+w,y+h};RECT r;GetWindowRect(g_win,&r);const LONG s=GetWindowLongA(g_win,GWL_STYLE),e=GetWindowLongA(g_win,GWL_EXSTYLE),S1=(s&~(WS_CAPTION|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU|WS_MAXIMIZE))|(LONG)WS_POPUP,E1=e&~(WS_EX_CLIENTEDGE|WS_EX_WINDOWEDGE|WS_EX_DLGMODALFRAME|WS_EX_STATICEDGE);
 if(g_winSet&&EqualRect(&r,&g_winWant)&&s==S1&&e==E1)return;static int n=0;if(n++<12)logf("WINDOW was %ld,%ld to %ld,%ld on a screen of %dx%d, now %d,%d to %d,%d for a picture of %ux%u",r.left,r.top,r.right,r.bottom,W,H,x,y,x+w,y+h,g_bbW,g_bbH);
 g_winBusy=true;g_winSet=true;if(s!=S1)SetWindowLongA(g_win,GWL_STYLE,S1);if(e!=E1)SetWindowLongA(g_win,GWL_EXSTYLE,E1);SetWindowPos(g_win,nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);g_winBusy=false;}
static LRESULT CALLBACK winProc(HWND h,UINT m,WPARAM w,LPARAM l){
 WNDPROC old=g_winOld;auto pass=[&]{return g_winUni?CallWindowProcW(old,h,m,w,l):CallWindowProcA(old,h,m,w,l);};
 if(m==g_winMsg){if(cfg.lockWin)winFix();return 0;}
 if(cfg.lockWin&&(g_winSet||g_winBusy))switch(m){
  case WM_WINDOWPOSCHANGING:{auto p=(WINDOWPOS*)l;if(!IsIconic(h)&&p->x>-30000){if(!(p->flags&SWP_NOSIZE)){p->cx=g_winWant.right-g_winWant.left;p->cy=g_winWant.bottom-g_winWant.top;}if(!(p->flags&SWP_NOMOVE)){p->x=g_winWant.left;p->y=g_winWant.top;}}return 0;}
  case WM_WINDOWPOSCHANGED:case WM_SIZE:case WM_MOVE:case WM_SIZING:case WM_MOVING:case WM_ENTERSIZEMOVE:case WM_EXITSIZEMOVE:return 0;
  case WM_SYSCOMMAND:{const UINT c=(UINT)w&0xfff0;if(c==SC_SIZE||c==SC_MOVE||c==SC_MAXIMIZE||c==SC_MINIMIZE)return 0;break;}
  case WM_NCHITTEST:return HTCLIENT;
  case WM_DISPLAYCHANGE:PostMessageA(h,g_winMsg,0,0);break;}
 return pass();}
static void winHold(HWND w){                                                  // called whenever the game sets up its picture, and now and then
 if(!w||!vrRunning()||!cfg.lockWin)return;
 if(g_win!=w){if(g_win||GetAncestor(w,GA_ROOT)!=w){static bool said=false;if(!said)logf("WINDOW left alone: not a window of its own");said=true;return;}
  g_winMsg=RegisterWindowMessageA("tfuvr window");g_winUni=IsWindowUnicode(w);g_win=w;g_winOld=(WNDPROC)(LONG_PTR)(g_winUni?GetWindowLongPtrW(w,GWLP_WNDPROC):GetWindowLongPtrA(w,GWLP_WNDPROC));if(g_winUni)SetWindowLongPtrW(w,GWLP_WNDPROC,(LONG_PTR)winProc);else SetWindowLongPtrA(w,GWLP_WNDPROC,(LONG_PTR)winProc);}
 PostMessageA(w,g_winMsg,0,0);}
