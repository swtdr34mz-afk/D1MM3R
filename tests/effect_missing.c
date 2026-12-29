#include <windows.h>
#include <stdio.h>
static float cur[25]; 
static void lg(const char*t,float v){FILE*f=fopen("Z:\\tmp\\mag.log","a");fprintf(f,"%s %.2f\n",t,v);fclose(f);}
__declspec(dllexport) BOOL WINAPI MagInitialize(void){for(int i=0;i<25;i++)cur[i]=i%6==0;lg("init",0);return FALSE;}
__declspec(dllexport) BOOL WINAPI MagUninitialize(void){lg("done",0);return TRUE;}
__declspec(dllexport) BOOL WINAPI MagSetFullscreenColorEffect(float*m){memcpy(cur,m,sizeof cur);lg("set",m[0]);return TRUE;}
__declspec(dllexport) BOOL WINAPI MagGetFullscreenColorEffect(float*m){static int n;if(++n==12){for(int i=0;i<25;i++)cur[i]=i%6==0;lg("dropped by windows",0);}memcpy(m,cur,sizeof cur);return TRUE;}
