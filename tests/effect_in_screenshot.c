#include <windows.h>
#include <stdio.h>
static void lg0(void);
static float cur[25];
static BOOL CALLBACK e(HWND h,LPARAM l){RECT r;GetWindowRect(h,&r);if(r.right-r.left==8){WNDCLASSA c={0};c.lpfnWndProc=DefWindowProcA;c.lpszClassName="Cov";c.hbrBackground=(HBRUSH)GetStockObject(DKGRAY_BRUSH);RegisterClassA(&c);HWND k=CreateWindowExA(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,"Cov","",WS_POPUP,r.left,r.top,9,9,0,0,0,0);ShowWindow(k,SW_SHOWNOACTIVATE);UpdateWindow(k);lg0();}return TRUE;} 
static void lg(const char*t,float v){FILE*f=fopen("Z:\\tmp\\mag.log","a");fprintf(f,"%s %.2f\n",t,v);fclose(f);}
static void lg0(void){lg("probe dimmed",0);}
__declspec(dllexport) BOOL WINAPI MagInitialize(void){for(int i=0;i<25;i++)cur[i]=i%6==0;lg("init",0);return TRUE;}
__declspec(dllexport) BOOL WINAPI MagUninitialize(void){lg("done",0);return TRUE;}
__declspec(dllexport) BOOL WINAPI MagSetFullscreenColorEffect(float*m){memcpy(cur,m,sizeof cur);lg("set",m[0]);if(m[0]<1)EnumThreadWindows(GetCurrentThreadId(),e,0);return TRUE;}
__declspec(dllexport) BOOL WINAPI MagGetFullscreenColorEffect(float*m){static int n;if(++n==12){for(int i=0;i<25;i++)cur[i]=i%6==0;lg("dropped by windows",0);}memcpy(m,cur,sizeof cur);return TRUE;}
