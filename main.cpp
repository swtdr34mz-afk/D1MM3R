// D1MM3R - screen dimmer that stays out of screenshots and recordings
#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <objidl.h>
#include <algorithm>
using std::min; using std::max;
#include <gdiplus.h>
#include "mouse.h"
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
using namespace Gdiplus;

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif
static const wchar_t* APP = L"D1MM3R";
static const int MINB = 10;
enum { WM_TRAY = WM_APP+1, WM_DROPZ, WM_HWREADY, WM_HWSTEP, ID_TOGGLE = 100, ID_OPEN, ID_EXIT, ID_LEVEL = 200, HK_UP = 1, HK_DOWN, HK_TOGGLE };

struct Screen { std::wstring dev; RECT rc{}; HMONITOR mon = nullptr; bool on = true; int val = 60; HWND ov = nullptr; bool hidden = false;
    WORD base[3][256]{}; bool haveBase = false, noGamma = false; double gam = 100; int tint = 0, lowest = 0; ULONGLONG gamT = 0; };
static std::vector<Screen> S;
static HINSTANCE hI; static HWND hMain; static HICON icoBig, icoSmall;
static bool power = true, optTray = false, optBright = true, optCloseTray = false, optTaskbar = true, optKeys = false, optAuto = false, optSmooth = true, optMouse = false, optHw = false;
static int warm = 0;         // 0 = normal colours, 100 = candle light
static int tab = 0, drag = -2, editIdx = -2, sel = 0; static std::wstring editBuf;
static int hotId = -1; static float Z = 1; static UINT msgTaskbar, msgShow; static bool tracking = false;
static std::wstring ini;
// column index: -1 = all screens, 0.. = screen

static bool hasAll() { return S.size() > 1; }
static int cols() { return (int)S.size() + (hasAll() ? 1 : 0); }
static const float TOP = 32;             // height of the title bar
static float W() { return std::max(272.f, 20.f + cols()*84.f); }
static float H() { return 298.f; }
static float colW() { return (W()-28-(cols()-1)*8)/cols(); }
static int colOf(int i) { return hasAll() ? i-1 : i; }
static float colX(int i) { return 14.f + i*(colW()+8); }
static int allVal() { int s = 0; for (auto& a : S) s += a.val; return S.empty() ? 100 : (int)std::lround((double)s/S.size()); }
static int getVal(int c) { return c < 0 ? allVal() : S[c].val; }

// ---------- settings ----------
static int rd(const wchar_t* sec, const wchar_t* k, int d) { return GetPrivateProfileIntW(sec, k, d, ini.c_str()); }
static void wr(const wchar_t* sec, const wchar_t* k, int v) { WritePrivateProfileStringW(sec, k, std::to_wstring(v).c_str(), ini.c_str()); }
static void savePos() {
    if (!hMain || IsIconic(hMain)) return;
    RECT r; GetWindowRect(hMain, &r); wr(L"app", L"x", r.left); wr(L"app", L"y", r.top);
}
static void save() {
    wr(L"app", L"power", power); wr(L"app", L"tray", optTray); wr(L"app", L"bright", optBright);
    wr(L"app", L"closetray", optCloseTray); wr(L"app", L"taskbar", optTaskbar); wr(L"app", L"keys", optKeys); wr(L"app", L"smooth", optSmooth); wr(L"app", L"mouse", optMouse); wr(L"app", L"hw", optHw); wr(L"app", L"warm", warm);
    for (auto& s : S) { wr(s.dev.c_str(), L"on", s.on); wr(s.dev.c_str(), L"val", s.val); }
}
static const wchar_t* RUNKEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static bool autoGet() { return RegGetValueW(HKEY_CURRENT_USER, RUNKEY, APP, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS; }
static void autoSet(bool on) {
    HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, KEY_SET_VALUE, &k)) return;
    if (on) { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
        std::wstring v = L"\"" + std::wstring(p) + L"\" /tray";
        RegSetValueExW(k, APP, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size()+1)*2));
    } else RegDeleteValueW(k, APP);
    RegCloseKey(k);
}

// ---------- whole-picture dimming ----------
// Windows darkens the finished picture itself, so no window can slip in front of it (no flashes).
// The overlays only add what single screens need on top of the brightest one, or do it all if this is not available.
struct FxM { float m[5][5]; };
static BOOL (WINAPI *magInit)(); static BOOL (WINAPI *magDone)(); static BOOL (WINAPI *magSet)(FxM*); static BOOL (WINAPI *magGet)(FxM*);
static int fxState = 0;      // 0 not tried, 1 works, -1 not available, -2 would show up in screenshots
static int fxNow = 100;      // brightness the effect gives at the moment
static FxM fxMat(int v) { FxM f{}; for (int i = 0; i < 5; i++) f.m[i][i] = i < 3 ? v/100.f : 1.f; return f; }
static COLORREF probe(HWND w) {
    for (int i = 0; i < 4; i++) DwmFlush();
    POINT p{4,4}; ClientToScreen(w,&p); HDC d = GetDC(nullptr); HDC m = CreateCompatibleDC(d); HBITMAP b = CreateCompatibleBitmap(d,1,1); HGDIOBJ o = SelectObject(m,b);
    BitBlt(m,0,0,1,1,d,p.x,p.y,SRCCOPY|CAPTUREBLT); COLORREF c = GetPixel(m,0,0); SelectObject(m,o); DeleteObject(b); DeleteDC(m); ReleaseDC(nullptr,d); return c;
}
static void fxLog(int,int);
static void fxStart() {
    fxState = -1; HMODULE l = LoadLibraryExW(L"Magnification.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32); if (!l) return;
    magInit = (BOOL(WINAPI*)())(void*)GetProcAddress(l,"MagInitialize"); magDone = (BOOL(WINAPI*)())(void*)GetProcAddress(l,"MagUninitialize");
    magSet = (BOOL(WINAPI*)(FxM*))(void*)GetProcAddress(l,"MagSetFullscreenColorEffect"); magGet = (BOOL(WINAPI*)(FxM*))(void*)GetProcAddress(l,"MagGetFullscreenColorEffect");
    if (!magInit || !magDone || !magSet || !magGet || !magInit()) return;
    // take a tiny screenshot of a white dot with the effect on: it has to stay white
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0);
    HWND w = CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"D1MM3R.Probe",L"",WS_POPUP,wa.right-8,wa.bottom-8,8,8,nullptr,nullptr,hI,nullptr);
    ShowWindow(w,SW_SHOWNOACTIVATE); UpdateWindow(w);
    int plain = 0; for (int i = 0; i < 12 && plain < 100; i++) { if (i) Sleep(25); plain = GetGValue(probe(w)); }
    FxM f = fxMat(50); bool set = magSet(&f); Sleep(80); int with = GetGValue(probe(w));
    DestroyWindow(w);
    if (!set || plain < 100 || with < plain*9/10) {   /* not measurable counts as "no": the overlays are the safe way */ f = fxMat(100); magSet(&f); magDone(); fxState = set ? -2 : -1; fxLog(plain,with); return; }
    fxState = 1; fxNow = 50; fxLog(plain,with);
}
static void fxLog(int a, int b) { wchar_t p[MAX_PATH]; if (GetEnvironmentVariableW(L"D1MM3R_LOG",p,MAX_PATH)) { FILE* f = _wfopen(p,L"a"); if (f) { fprintf(f,"probe %d -> %d state %d\n",a,b,fxState); fclose(f); } } }
static void fxApply(int v) { if (fxState != 1 || fxNow == v) return; FxM f = fxMat(v); if (magSet(&f)) fxNow = v; }
static void fxKeep() {       // Windows drops the effect now and then (sleep, lock screen, driver restart)
    if (fxState != 1 || fxNow == 100) return; FxM f; if (magGet(&f) && f.m[0][0] > 0.995f && f.m[1][1] > 0.995f && f.m[0][1] == 0) { f = fxMat(fxNow); magSet(&f); }
}

// ---------- dimming in the graphics card (gamma table) ----------
// Sits behind everything, right before the picture goes to the monitor: no window can get in front of it and no screenshot sees it.
// Windows only allows about half the brightness this way; the rest is added by the overlays.
static std::wstring dirPath;
static void logLine(const std::string& t) {
    FILE* f = _wfopen((dirPath+L"\\log.txt").c_str(),L"a"); if (!f) return; SYSTEMTIME n; GetLocalTime(&n);
    fprintf(f,"%02d.%02d. %02d:%02d:%02d  %s\n",n.wDay,n.wMonth,n.wHour,n.wMinute,n.wSecond,t.c_str()); fclose(f);
}
#ifdef FAKE_GAMMA
static WORD fake[3][256]; static bool fakeInit = false; static int fakeSets = 0;
static BOOL gGet(HDC, void* p) { if (!fakeInit) { for (auto& c : fake) for (int i = 0; i < 256; i++) c[i] = (WORD)(i*257); fakeInit = true; } if (fakeSets == 4) { fakeSets++; for (auto& c : fake) for (int i = 0; i < 256; i++) c[i] = (WORD)(i*257); logLine("TEST: someone reset the table"); } memcpy(p,fake,sizeof fake); return TRUE; }
static BOOL gSet(HDC, void* p) { fakeInit = true; WORD* w = (WORD*)p; bool no = w[255] < 32700 || w[511] < 32700 || w[767] < 32700; logLine("TEST: " + std::to_string(GetTickCount64()) + " set " + std::to_string(w[255]*1000/65535) + "/" + std::to_string(w[511]*100/65535) + "/" + std::to_string(w[767]*100/65535) + (no ? " refused" : "")); if (no) return FALSE; fakeSets++; memcpy(fake,p,sizeof fake); return TRUE; }
#else
static BOOL gGet(HDC d, void* p) { return GetDeviceGammaRamp(d,p); }
static BOOL gSet(HDC d, void* p) { return SetDeviceGammaRamp(d,p); }
#endif
static std::wstring rampFile(const Screen& s) { std::wstring n = s.dev; for (auto& c : n) if (!iswalnum(c)) c = L'_'; return dirPath + L"\\farben" + n + L".bin"; }
static bool hdrOn(const std::wstring& dev) {      // with HDR Windows ignores the gamma table
    UINT32 np = 0, nm = 0; if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&np,&nm)) return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> P(np); std::vector<DISPLAYCONFIG_MODE_INFO> M(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&np,P.data(),&nm,M.data(),nullptr)) return false;
    for (UINT32 i = 0; i < np; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME n{}; n.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; n.header.size = sizeof n; n.header.adapterId = P[i].sourceInfo.adapterId; n.header.id = P[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&n.header) || dev != n.viewGdiDeviceName) continue;
        struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; UINT32 value; UINT32 enc; UINT32 bits; } a{}; a.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)9; a.header.size = sizeof a; a.header.adapterId = P[i].targetInfo.adapterId; a.header.id = P[i].targetInfo.id;
        if (!DisplayConfigGetDeviceInfo(&a.header) && (a.value & 2)) return true;
    }
    return false;
}
// warm light takes away blue and some green; no channel may go below what Windows allows (s.lowest)
static unsigned chan(const Screen& s, int c) { double f = s.gam*(c == 1 ? 1-0.24*s.tint/100 : c == 2 ? 1-0.50*s.tint/100 : 1.0)*10; return (unsigned)std::lround(std::max(f,s.lowest*10.0)); }   // per mille
static bool rampPut(Screen& s) {
    WORD t[3][256], b[3][256]; for (int c = 0; c < 3; c++) for (int i = 0, f = chan(s,c); i < 256; i++) t[c][i] = (WORD)((unsigned)s.base[c][i]*f/1000);
    HDC d = CreateDCW(L"DISPLAY",s.dev.c_str(),nullptr,nullptr); if (!d) return false;
    bool ok = gSet(d,t) && gGet(d,b); for (int c = 0; c < 3; c++) ok = ok && std::abs((int)b[c][255]-(int)t[c][255]) < 1400; DeleteDC(d); return ok;
}
static bool gamActive(const Screen& s) { return s.gam < 100 || s.tint > 0; }
static void gamReset(Screen& s) { s.gam = 100; s.tint = 0; int l = s.lowest; s.lowest = 0; rampPut(s); s.lowest = l; }
static void gamApply(Screen& s, double v, int w) {
    if (s.noGamma) return;
    if (!s.haveBase) {
        if (v >= 100 && !w) return;
        if (hdrOn(s.dev)) { s.noGamma = true; logLine("graphics card: HDR is on, not possible"); return; }
        FILE* f = _wfopen(rampFile(s).c_str(),L"rb");      // left over: D1MM3R was killed last time, the file holds the real colours
        if (f) { s.haveBase = fread(s.base,1,sizeof s.base,f) == sizeof s.base; fclose(f); }
        if (!s.haveBase) {
            HDC d = CreateDCW(L"DISPLAY",s.dev.c_str(),nullptr,nullptr); s.haveBase = d && gGet(d,s.base) && s.base[1][255] > 20000; if (d) DeleteDC(d);
            if (!s.haveBase) { s.noGamma = true; logLine("graphics card: colour table not readable"); return; }
            f = _wfopen(rampFile(s).c_str(),L"wb"); if (f) { fwrite(s.base,1,sizeof s.base,f); fclose(f); }
        }
    }
    if (std::abs(std::max(v,(double)s.lowest)-s.gam) < (v >= 100 ? 0.001 : 0.2) && w == s.tint) return;
    bool was = gamActive(s); if (v >= 100 && !w) { gamReset(s); return; }
    for (s.tint = w, s.gam = std::max(v,(double)s.lowest); !rampPut(s); s.gam = std::max(v,(double)s.lowest)) {       // refused: as dark as Windows allows
        s.lowest = s.lowest < 40 ? 40 : s.lowest+2;
        if (s.lowest > 100) { s.lowest = 0; gamReset(s); s.noGamma = true; logLine("graphics card: refused"); return; }
    }
    if (!was) logLine("graphics card: works, " + std::to_string(std::lround(s.gam)) + " % (wanted " + std::to_string(std::lround(v)) + " %), warm " + std::to_string(w) + ", limit " + std::to_string(s.lowest));
}
static void gamKeep() {      // another program or Windows itself has reset the table
    for (auto& s : S) if (!s.noGamma && s.haveBase && gamActive(s) && GetTickCount64()-s.gamT > 2000) {
        WORD b[3][256]; HDC d = CreateDCW(L"DISPLAY",s.dev.c_str(),nullptr,nullptr); if (!d) continue;
        bool same = !gGet(d,b); if (!same) { same = true; for (int c = 0; c < 3; c++) same = same && std::abs((int)b[c][255]-(int)((unsigned)s.base[c][255]*chan(s,c)/1000)) < 1400; } DeleteDC(d);
        if (!same) { s.gamT = GetTickCount64(); rampPut(s); }
    }
}
static void gamOff() { for (auto& s : S) if (s.haveBase) { if (gamActive(s)) gamReset(s); s.haveBase = false; DeleteFileW(rampFile(s).c_str()); } }
static LONG WINAPI onCrash(EXCEPTION_POINTERS*) { gamOff(); return EXCEPTION_CONTINUE_SEARCH; }

// ---------- the light in the monitor itself (DDC/CI) ----------
// Every command takes about 50 ms and some monitors take much longer to answer, so all of it runs in its own thread.
// The monitor keeps its brightness when D1MM3R is gone: the original value is in the settings file (hw0) for as long as it is changed.
static std::wstring monId(const std::wstring& dev);
struct Hw { std::wstring dev, id; HMONITOR mon = nullptr; HANDLE h = nullptr; int mn = 0, b0 = 0, want = -1, now = -1, st = 0, fails = 0, ref = 0; double mid = 0, shown = 0; bool proven = false, was = false; ULONGLONG t = 0; };   // st: 0 asking, 1 works, -1 does not
static std::vector<Hw> hw; static std::vector<HANDLE> hwOld; static SRWLOCK hwLock = SRWLOCK_INIT; static HANDLE hwEv, hwThread; static bool hwStop = false; static ULONGLONG hwChg = 0;
#ifdef FAKE_HW
static bool hwOpen(Hw& x) { x.h = (HANDLE)(x.dev.back() == L'b' ? 2 : 1); Sleep(150); return true; }
static bool hwGet(HANDLE h, DWORD& a, DWORD& c, DWORD& b) { Sleep(50); if (h == (HANDLE)2 && _wgetenv(L"HWONE")) return false; a = 0; b = 100; c = rd(L"fake",h == (HANDLE)2 ? L"m2" : L"m1",80); return true; }
static bool hwSet(HANDLE h, int v) { Sleep(50); wr(L"fake",h == (HANDLE)2 ? L"m2" : L"m1",v); logLine("TEST: " + std::to_string(GetTickCount64()) + " monitor " + std::to_string((int)(INT_PTR)h) + " = " + std::to_string(v)); return true; }
static void hwClose(HANDLE) {}
#else
static bool hwOpen(Hw& x) { DWORD n = 0; if (!GetNumberOfPhysicalMonitorsFromHMONITOR(x.mon,&n) || !n) return false; std::vector<PHYSICAL_MONITOR> p(n); if (!GetPhysicalMonitorsFromHMONITOR(x.mon,n,p.data())) return false; x.h = p[0].hPhysicalMonitor; for (DWORD i = 1; i < n; i++) DestroyPhysicalMonitor(p[i].hPhysicalMonitor); return true; }
static bool hwGet(HANDLE h, DWORD& a, DWORD& c, DWORD& b) { for (int i = 0; i < 3; i++) { if (GetMonitorBrightness(h,&a,&c,&b)) return true; Sleep(80); } return false; }
static bool hwSet(HANDLE h, int v) { return SetMonitorBrightness(h,(DWORD)v); }
static void hwClose(HANDLE h) { DestroyPhysicalMonitor(h); }
#endif
static DWORD WINAPI hwMain(void*) {
    for (;;) {
        AcquireSRWLockExclusive(&hwLock); std::vector<HANDLE> old; old.swap(hwOld); Hw x; int job = 0;
        for (auto& e : hw) if (e.st == 0 && !hwStop) { x = e; job = 1; break; }
        // Down: the graphics card has already done it, so wait until the fader rests and then follow in steps too small to see. Up: only the monitor can do it, so go at once.
        bool later = false; if (!job) for (auto& e : hw) if (e.st == 1 && e.want >= 0 && e.want != e.now) {
            if (e.want < e.now && !hwStop && (GetTickCount64()-hwChg < 500 || GetTickCount64()-e.t < 120)) { later = true; continue; }
            if (!job || e.t < x.t) { x = e; job = 2; } }      // the one that has waited longest, so both monitors move together
        bool stop = hwStop; ReleaseSRWLockExclusive(&hwLock);
        for (HANDLE h : old) hwClose(h);
        if (!job) { if (stop) return 0; WaitForSingleObject(hwEv,later ? 15 : INFINITE); continue; }
        DWORD a = 0, c = 0, b = 0;
        if (job == 1) {
            bool ok = hwOpen(x) && hwGet(x.h,a,c,b) && b > a; int left = rd(x.id.c_str(),L"hw0",-1);
            if (ok) { x.mn = a; x.now = x.ref = c; x.b0 = left > (int)a && left <= (int)b ? left : (int)c; ok = x.b0 > x.mn; }
            x.st = ok ? 1 : -1; x.was = false; logLine("monitor light: " + std::string(ok ? "works, now " : "not possible, ") + std::to_string(c) + " of " + std::to_string(b) + (left >= 0 ? ", original " + std::to_string(left) : ""));
        } else {
            if (x.now == x.b0 && x.want != x.b0) {      // changed at the monitor's own buttons in the meantime?
                if (GetTickCount64()-x.t > 2000 && hwGet(x.h,a,c,b) && (int)c > x.mn && (int)c != x.b0) { x.b0 = x.now = c; x.want = -1; }
                else wr(x.id.c_str(),L"hw0",x.b0);
            }
            if (x.want >= 0) {
                int range = x.b0-x.mn, dn = std::max(1,(int)std::lround(range*0.0125)), up = std::max(2,(int)std::lround(range*0.04)), to = stop ? x.want : std::clamp(x.want,x.now-dn,x.now+up);
                static ULONGLONG sum = 0, worst = 0; static int num = 0, bad = 0; ULONGLONG t0 = GetTickCount64(); bool done = hwSet(x.h,to); t0 = GetTickCount64()-t0; num++; sum += t0; worst = std::max(worst,t0); if (!done) bad++;
                if (done) { x.now = to; x.fails = 0; } else if (++x.fails >= 5) { x.st = -1; logLine("monitor light: monitor no longer answers"); }
                x.t = GetTickCount64();
                if (num >= 100) { logLine("monitor light: 100 steps, " + std::to_string(sum/num) + " ms each, longest " + std::to_string(worst) + " ms, failed " + std::to_string(bad)); num = bad = 0; sum = worst = 0; }
                if (!x.proven && !stop && x.st == 1 && !x.fails && std::abs(x.now-x.ref) > 5) {      // some monitors say yes and do nothing
                    Sleep(150); if (hwGet(x.h,a,c,b) && std::abs((int)c-x.now) > std::abs(x.now-x.ref)/2) { hwSet(x.h,x.b0); x.st = -1; logLine("monitor light: monitor ignores it"); } x.proven = true; }
                if (x.now == x.b0 || x.st < 0) WritePrivateProfileStringW(x.id.c_str(),L"hw0",nullptr,ini.c_str());
                if (x.fails) Sleep(120);
            }
        }
        AcquireSRWLockExclusive(&hwLock); bool found = false; int st = 0, b0 = 0;
        for (auto& e : hw) if (e.mon == x.mon && e.dev == x.dev && (job == 1 || e.h == x.h)) { found = true; st = e.st; b0 = e.b0; int w = e.want; double m = e.mid, z = e.shown; e = x; e.want = w; if (job == 1) m = z = x.now; e.mid = m; e.shown = z; }
        if (!found && x.h && job == 1) hwOld.push_back(x.h);
        ReleaseSRWLockExclusive(&hwLock); if (found && job == 2 && hMain && !stop) PostMessageW(hMain,WM_HWSTEP,0,0);
        if (found && (job == 1 || st != x.st || b0 != x.b0) && hMain) PostMessageW(hMain,WM_HWREADY,0,0);
    }
}
static int hwState(const Screen& s) { AcquireSRWLockShared(&hwLock); int r = -2; for (auto& e : hw) if (e.dev == s.dev) r = e.st == 0 && e.was ? 1 : e.st; ReleaseSRWLockShared(&hwLock); return r; }
static bool hwOk(const Screen& s) { return optHw && hwState(s) == 1; }
static void hwList(bool fresh) {        // which monitors are there; asks them when the option is on or one was left dark last time
    bool need = optHw; for (auto& s : S) if (rd(monId(s.dev).c_str(),L"hw0",-1) >= 0) need = true;
    AcquireSRWLockExclusive(&hwLock);
    std::vector<std::wstring> was; for (auto& e : hw) if (e.st == 1 || e.was) was.push_back(e.id);      // screens came back: do not darken twice while asking again
    if (fresh) { for (auto& e : hw) if (e.h) hwOld.push_back(e.h); hw.clear(); }
    if (need && hw.empty()) for (auto& s : S) { Hw x; x.dev = s.dev; x.id = monId(s.dev); x.mon = s.mon; x.was = std::find(was.begin(),was.end(),x.id) != was.end(); hw.push_back(x); }
    bool any = !hw.empty(); ReleaseSRWLockExclusive(&hwLock);
    if (any && !hwThread) { hwEv = CreateEventW(nullptr,FALSE,FALSE,nullptr); hwThread = CreateThread(nullptr,0,hwMain,nullptr,0,nullptr); }
    if (hwEv) SetEvent(hwEv);
}
static void hwQuit() {
    if (!hwThread) return;
    AcquireSRWLockExclusive(&hwLock); for (auto& e : hw) e.want = e.b0; hwStop = true; ReleaseSRWLockExclusive(&hwLock); SetEvent(hwEv);
    WaitForSingleObject(hwThread,3500); hwThread = nullptr;
}

static int wanted(const Screen& s) { return power && s.on ? s.val : 100; }
// What the picture still has to do on top of what the monitor has done so far. The monitor covers 100 to 50 %:
// half the picture value is about a fifth of the light, and that is roughly how far a monitor goes down.
// A monitor shows a new value a moment after it got it. "shown" follows behind (hwTick), so the picture never gets brighter
// before the monitor has got darker: a little too dark for a moment is invisible, a little too bright is a flash.
static double soft(const Screen& s) {
    int v = wanted(s); Hw x; x.st = -1; AcquireSRWLockShared(&hwLock); for (auto& e : hw) if (e.dev == s.dev) x = e; ReleaseSRWLockShared(&hwLock);
    if (x.st == 0 && x.was && optHw) return v >= 50 ? 100 : v*2;
    if (x.st != 1 || (!optHw && x.shown == x.b0)) return v;
    if (optHw && x.shown == x.want) return v >= 50 ? 100 : v*2;
    double light = 0.22+0.78*(x.shown-x.mn)/(x.b0-x.mn); return std::clamp(100*std::pow(std::pow(v/100.0,2.2)/light,1/2.2),1.0,100.0);
}
static bool hwTick() {      // true as long as something is still moving
    static ULONGLONG last = 0; ULONGLONG t = GetTickCount64(); double k = 1-std::exp(-(t-last > 100 ? 15.0 : (double)(t-last))/170); last = t; bool busy = false;
    AcquireSRWLockExclusive(&hwLock);
    for (auto& e : hw) if (e.st == 1) { e.mid += (e.now-e.mid)*k; e.shown += (e.mid-e.shown)*k; if (std::abs(e.now-e.shown) < 0.05 && std::abs(e.now-e.mid) < 0.05) e.mid = e.shown = e.now; if (e.shown != e.now || (e.want >= 0 && e.now != e.want)) busy = true; }
    ReleaseSRWLockExclusive(&hwLock); return busy;
}
static void hwUpdate() {
    AcquireSRWLockExclusive(&hwLock);
    for (auto& e : hw) for (auto& s : S) if (s.dev == e.dev && e.st == 1) {
        double l = std::pow((optHw ? wanted(s) : 100)/100.0,2.2), k = std::clamp((l-0.22)/(1-0.22),0.0,1.0); int n = e.mn+(int)std::lround(k*(e.b0-e.mn)); if (n != e.want) { e.want = n; hwChg = GetTickCount64(); if (hMain) PostMessageW(hMain,WM_HWSTEP,0,0); } }
    ReleaseSRWLockExclusive(&hwLock); if (hwEv) SetEvent(hwEv);
}
static void fxUpdate() {
    hwUpdate();
    bool all = true; double top = MINB;
    for (auto& s : S) { gamApply(s,optSmooth ? soft(s) : 100,power && s.on ? warm : 0); if (s.noGamma) all = false; top = std::max(top,soft(s)); }
    if (all) { fxApply(100); return; }
    if (optSmooth && fxState == 0 && top < 100) { fxStart(); logLine("Windows effect: state " + std::to_string(fxState)); }
    bool none = true; for (auto& s : S) if (!s.noGamma) none = false;
    fxApply(optSmooth && none ? (int)std::lround(top) : 100);
}
static bool canWarm() { for (auto& s : S) if (!s.noGamma) return true; return false; }
static bool hwOn() { for (auto& s : S) if (hwOk(s) && wanted(s) < 100) return true; return false; }
static bool gamOn() { for (auto& s : S) if (gamActive(s)) return true; return false; }
static bool fxOn() { return optSmooth && (gamOn() || (fxState == 1 && fxNow < 100)); }

// ---------- overlays ----------
static LRESULT CALLBACK ovProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_CLOSE) return 0;
    return DefWindowProcW(h, m, w, l);
}
static HWND makeOverlay(const RECT& r) {
    HWND h = CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        L"D1MM3R.Overlay", L"", WS_POPUP, r.left, r.top, r.right-r.left, r.bottom-r.top, nullptr, nullptr, hI, nullptr);
    SetPropW(h, L"NonRudeHWND", (HANDLE)TRUE);          // do not count as a full-screen app
    SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
    return h;
}
static void applyOne(Screen& s) {
    double rest = (100.0*soft(s)/(s.gam < 100 ? s.gam : fxState == 1 ? fxNow : 100)); bool show = rest < 99;
    if (!show) { if (IsWindowVisible(s.ov)) ShowWindow(s.ov, SW_HIDE); return; }
    SetLayeredWindowAttributes(s.ov, 0, (BYTE)std::lround(255.0*(100-rest)/100), LWA_ALPHA);
    if (!s.hidden) s.hidden = SetWindowDisplayAffinity(s.ov, WDA_EXCLUDEFROMCAPTURE);
    if (!IsWindowVisible(s.ov)) {
        SetWindowPos(s.ov, HWND_TOPMOST, s.rc.left, s.rc.top, s.rc.right-s.rc.left, s.rc.bottom-s.rc.top, SWP_NOACTIVATE|SWP_SHOWWINDOW);
        if (!s.hidden) s.hidden = SetWindowDisplayAffinity(s.ov, WDA_EXCLUDEFROMCAPTURE);
    }
}
static bool mainOnTop() { return optBright && hMain && IsWindowVisible(hMain) && !IsIconic(hMain) && GetForegroundWindow() == hMain; }
static void raise() {
    static ULONGLONG t0 = 0; static int n = 0; ULONGLONG t = GetTickCount64(); if (t-t0 > 1000) { t0 = t; n = 0; } if (++n > 150) return;   // never fight endlessly
    const UINT f = SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
    for (auto& s : S) if (IsWindowVisible(s.ov)) SetWindowPos(s.ov, HWND_TOPMOST, 0,0,0,0, f);
    if (mainOnTop()) SetWindowPos(hMain, HWND_TOPMOST, 0,0,0,0, f);
}
static void checkZ() {
    int need = 0; for (auto& s : S) if (IsWindowVisible(s.ov)) need++;
    if (!need) return;
    int guard = 0; bool mainSeen = !mainOnTop();   // our own window has to be above the overlays while active
    for (HWND h = GetTopWindow(nullptr); h && need && guard < 2000; h = GetWindow(h, GW_HWNDNEXT), guard++) {
        bool own = false; for (auto& s : S) if (s.ov == h) own = true;
        if (own) { if (IsWindowVisible(h)) { if (!mainSeen) { raise(); return; } need--; } continue; }
        if (h == hMain && !mainSeen) { mainSeen = true; continue; }
        if (!IsWindowVisible(h)) continue;
        RECT r; if (!GetWindowRect(h, &r) || r.right <= r.left || r.bottom <= r.top) continue;
        BOOL cl = FALSE; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cl, sizeof cl); if (cl) continue;
        raise(); return;
    }
}
static int burst = 0;
static void CALLBACK winEvent(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG, DWORD, DWORD) {
    if (ev == EVENT_OBJECT_SHOW && (obj != OBJID_WINDOW || !h || GetAncestor(h, GA_PARENT) != GetDesktopWindow())) return;
    if (ev == EVENT_OBJECT_REORDER && h != GetDesktopWindow()) return;
    checkZ(); burst = 15; SetTimer(hMain,4,10,nullptr);   // menus often move to the front a moment after they appear
}
static BOOL CALLBACK monCb(HMONITOR m, HDC, LPRECT, LPARAM p) {
    MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(m, &mi)) return TRUE;
    Screen s; s.dev = mi.szDevice; s.rc = mi.rcMonitor; s.mon = m;
    s.on = rd(s.dev.c_str(), L"on", 1); s.val = std::clamp(rd(s.dev.c_str(), L"val", 60), MINB, 100);
    ((std::vector<Screen>*)p)->push_back(s); return TRUE;
}
static void calEnd(bool); static bool mouseUpdate(); static bool calOpen();
static void enumScreens() {
    if (calOpen()) calEnd(false);
    if (!S.empty()) save();
    gamOff();
    for (auto& s : S) DestroyWindow(s.ov);
    S.clear(); EnumDisplayMonitors(nullptr, nullptr, monCb, (LPARAM)&S);
#ifdef FAKE_SPLIT      // test: one big screen counts as two, the lower one is narrower and further right
    S.resize(1); S.push_back(S[0]); S[0].rc = {0,0,1280,720}; S[1].rc = {300,720,1280,1440}; S[1].dev += L"b";
#endif
    std::sort(S.begin(), S.end(), [](const Screen& a, const Screen& b) {
        return a.dev.size() != b.dev.size() ? a.dev.size() < b.dev.size() : a.dev < b.dev; });
    hwList(true); fxUpdate(); for (auto& s : S) { s.ov = makeOverlay(s.rc); applyOne(s); }
    sel = 0; editIdx = drag = -2; mouseUpdate();
}

// ---------- mouse between two screens ----------
// The hook has its own thread: Windows waits for it on every mouse move, and the main thread is sometimes busy.
static SRWLOCK mapLock = SRWLOCK_INIT; static MouseMap mapNow; static HANDLE hookThread; static DWORD hookId;
static LRESULT CALLBACK mouseHook(int n, WPARAM w, LPARAM l) {
    static bool busy = false; auto* e = (MSLLHOOKSTRUCT*)l;
    if (n == HC_ACTION && w == WM_MOUSEMOVE && !busy && !(e->flags & LLMHF_INJECTED)) {
        AcquireSRWLockShared(&mapLock); MouseMap m = mapNow; ReleaseSRWLockShared(&mapLock); POINT c, o;
        if (GetCursorPos(&c) && mouseMap(m,c,e->pt,o)) {
            RECT k; GetClipCursor(&k); int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
            if (k.left <= vx && k.top <= vy && k.right >= vx+GetSystemMetrics(SM_CXVIRTUALSCREEN) && k.bottom >= vy+GetSystemMetrics(SM_CYVIRTUALSCREEN)) {   // otherwise a game holds the mouse
                busy = true; SetCursorPos(o.x,o.y); POINT q;
                if (GetCursorPos(&q) && (q.x != o.x || q.y != o.y)) SetCursorPos(o.x,o.y);   // the first try can miss between screens with different scaling
                busy = false; return 1;
            }
        }
    }
    return CallNextHookEx(nullptr,n,w,l);
}
static DWORD WINAPI hookMain(void* ev) {
    MSG m; PeekMessageW(&m,nullptr,WM_USER,WM_USER,PM_NOREMOVE); SetEvent((HANDLE)ev); SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_TIME_CRITICAL);
    HHOOK h = SetWindowsHookExW(WH_MOUSE_LL,mouseHook,hI,0); if (!h) logLine("mouse: hook refused");
    while (GetMessageW(&m,nullptr,0,0) > 0) {} if (h) UnhookWindowsHookEx(h); return 0;
}
static std::wstring monId(const std::wstring& dev) { DISPLAY_DEVICEW d{}; d.cb = sizeof d; std::wstring n = EnumDisplayDevicesW(dev.c_str(),0,&d,0) && d.DeviceID[0] ? d.DeviceID : dev; for (auto& c : n) if (c == L'[' || c == L']') c = L'_'; return n; }
static bool pairUp(int& a, int& b, bool& vert, std::wstring& sec) {      // a = upper or left screen
    if (S.size() != 2) return false; bool sw; if (!mouseOrder(S[0].rc,S[1].rc,vert,sw)) return false;
    a = sw; b = !sw; sec = (vert ? L"mouse v " : L"mouse h ") + monId(S[a].dev) + L" " + monId(S[b].dev); return true;
}
static HWND calWin[2]; static bool calOpen() { return calWin[0]; }
static bool mouseUpdate() {      // false: these two screens have not been measured yet
    int a, b; std::wstring sec; MouseMap m; bool have = false;
    if (pairUp(a,b,m.vert,sec)) { int k = rd(sec.c_str(),L"k",0); if (k > 0) { have = true; m.k = k/100000.0; m.a0 = (rd(sec.c_str(),L"a0",0)-1000000)/100000.0; m.A = S[a].rc; m.B = S[b].rc; } }
    m.ok = have && optMouse && !calWin[0]; AcquireSRWLockExclusive(&mapLock); mapNow = m; ReleaseSRWLockExclusive(&mapLock);
    if (m.ok && !hookThread) { HANDLE e = CreateEventW(nullptr,TRUE,FALSE,nullptr); hookThread = CreateThread(nullptr,0,hookMain,e,0,&hookId); if (hookThread) WaitForSingleObject(e,2000); CloseHandle(e); }
    if (!m.ok && hookThread) { PostThreadMessageW(hookId,WM_QUIT,0,0); WaitForSingleObject(hookThread,2000); CloseHandle(hookThread); hookThread = nullptr; }
    return have;
}
// measuring: a line on one screen, the user clicks on the other screen where that line would go on
static int calStep, calMark, calPos; static double calP[2];
static int mmWide(const Screen& s, bool vert) { HDC d = CreateDCW(L"DISPLAY",s.dev.c_str(),nullptr,nullptr); if (!d) return 0; int v = GetDeviceCaps(d,vert ? HORZSIZE : VERTSIZE); DeleteDC(d); return v; }
static void calEnd(bool ok) {
    int a, b; bool vert; std::wstring sec; double a0, k;
    if (ok && pairUp(a,b,vert,sec) && mouseFit(calMark == b,calP[0],calP[1],a0,k)) { wr(sec.c_str(),L"k",(int)std::lround(k*100000)); wr(sec.c_str(),L"a0",(int)std::lround(a0*100000)+1000000); }
    HWND w[2] = {calWin[0],calWin[1]}; calWin[0] = calWin[1] = nullptr; for (HWND x : w) if (x) DestroyWindow(x);
    if (!mouseUpdate()) optMouse = false;
    wr(L"app",L"mouse",optMouse); if (hMain) { InvalidateRect(hMain,nullptr,FALSE); if (w[0] && IsWindowVisible(hMain)) SetForegroundWindow(hMain); }
}
static void calPaint(HWND h, HDC dc);
static LRESULT CALLBACK calProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int i = h == calWin[1]; bool mark = i == calMark; int a, b; bool vert = true; std::wstring sec;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h,&ps); calPaint(h,dc); EndPaint(h,&ps); return 0; }
    case WM_MOUSEMOVE: if (!mark && pairUp(a,b,vert,sec)) { int p = vert ? GET_X_LPARAM(l) : GET_Y_LPARAM(l); if (p != calPos) { int q = calPos; calPos = p; RECT r; GetClientRect(h,&r);
        for (int z : {q,p}) { RECT s = vert ? RECT{z-6,0,z+6,r.bottom} : RECT{0,z-6,r.right,z+6}; InvalidateRect(h,&s,FALSE); } } } return 0;
    case WM_LBUTTONDOWN: if (!mark && pairUp(a,b,vert,sec)) { RECT r; GetClientRect(h,&r); calP[calStep] = vert ? (GET_X_LPARAM(l)+0.5)/r.right : (GET_Y_LPARAM(l)+0.5)/r.bottom;
        if (calStep == 1 && calP[1]-calP[0] < 0.05) calStep = 0;       // clicked in the wrong place: start again
        else if (++calStep == 2) { calEnd(true); return 0; }
        for (HWND x : calWin) InvalidateRect(x,nullptr,FALSE); } return 0;
    case WM_RBUTTONUP: calEnd(false); return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) calEnd(false); return 0;
    case WM_CLOSE: calEnd(false); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
static void calStart() {
    int a, b; bool vert; std::wstring sec; if (calWin[0] || !pairUp(a,b,vert,sec)) return;
    int ma = mmWide(S[a],vert), mb = mmWide(S[b],vert); calMark = ma > 0 && mb > 0 && ma < mb ? a : b;      // line on the smaller screen, so that it always has a counterpart
    calStep = 0; calPos = -100; HWND t[2];
    for (int i = 0; i < 2; i++) { RECT r = S[i].rc; t[i] = CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,L"D1MM3R.Cal",APP,WS_POPUP,r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,hI,nullptr); }
    calWin[0] = t[0]; calWin[1] = t[1]; mouseUpdate();
    for (HWND x : calWin) ShowWindow(x,SW_SHOW); SetForegroundWindow(calWin[1-calMark]); SetFocus(calWin[1-calMark]);
}

// ---------- tray ----------
static void tray(DWORD msg) {
    NOTIFYICONDATAW n{}; n.cbSize = sizeof n; n.hWnd = hMain; n.uID = 1; n.uFlags = NIF_ICON|NIF_MESSAGE|NIF_TIP;
    n.uCallbackMessage = WM_TRAY; n.hIcon = icoSmall;
    std::wstring t = power ? L"D1MM3R – " + std::to_wstring(allVal()) + L" %" : L"D1MM3R – aus";
    lstrcpynW(n.szTip, t.c_str(), 128); Shell_NotifyIconW(msg, &n);
}
static void applyAll() { fxUpdate(); for (auto& s : S) applyOne(s); checkZ(); tray(NIM_MODIFY); InvalidateRect(hMain, nullptr, FALSE); SetTimer(hMain, 2, 700, nullptr); }
static void setVal(int c, int v) {
    v = std::clamp(v, MINB, 100);
    if (c < 0) for (auto& s : S) s.val = v; else S[c].val = v;
    applyAll();
}
static void step(int d) { for (auto& s : S) s.val = std::clamp(s.val+d, MINB, 100); applyAll(); }
static void keys() {
    for (int i = 1; i <= 3; i++) UnregisterHotKey(hMain, i);
    if (!optKeys) return;
    RegisterHotKey(hMain, HK_UP, MOD_CONTROL|MOD_ALT, VK_PRIOR);
    RegisterHotKey(hMain, HK_DOWN, MOD_CONTROL|MOD_ALT, VK_NEXT);
    RegisterHotKey(hMain, HK_TOGGLE, MOD_CONTROL|MOD_ALT|MOD_NOREPEAT, VK_END);
}
static void taskbarStyle(bool reshow) {
    bool vis = IsWindowVisible(hMain); if (vis) ShowWindow(hMain, SW_HIDE);
    LONG_PTR ex = GetWindowLongPtrW(hMain, GWL_EXSTYLE) & ~(WS_EX_APPWINDOW|WS_EX_TOOLWINDOW);
    SetWindowLongPtrW(hMain, GWL_EXSTYLE, ex | (optTaskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW));
    if (vis && reshow) { ShowWindow(hMain, SW_SHOW); SetForegroundWindow(hMain); }
}
static void openMain() {
    ShowWindow(hMain, IsIconic(hMain) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(hMain); raise();
}
static void menu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING|(power ? MF_CHECKED : 0), ID_TOGGLE, L"Abdunkeln");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (int v = 100; v >= 20; v -= 20) AppendMenuW(m, MF_STRING|(power && allVal() == v ? MF_CHECKED : 0), ID_LEVEL+v, (std::to_wstring(v)+L" %").c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_OPEN, L"Fenster öffnen"); AppendMenuW(m, MF_STRING, ID_EXIT, L"Beenden");
    SetMenuDefaultItem(m, ID_OPEN, FALSE);
    POINT p; GetCursorPos(&p); SetForegroundWindow(hMain);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, hMain, nullptr); PostMessageW(hMain, WM_NULL, 0, 0); DestroyMenu(m);
}

// ---------- drawing ----------
static const Color BG(255,13,15,18), PANEL(255,21,24,29), LINE(255,42,48,56), TXT(255,222,228,233), DIM(255,132,143,153), CYAN(255,38,214,232);
static const float FT = 104, FB = 212;   // fader travel
static float yOf(int v) { return FB - (v-MINB)*(FB-FT)/(100-MINB); }
static int vOf(float y) { return (int)std::lround(MINB + (FB-y)*(100-MINB)/(FB-FT)); }
static void rr(GraphicsPath& p, float x, float y, float w, float h, float r) {
    r *= 2; p.AddArc(x,y,r,r,180,90); p.AddArc(x+w-r,y,r,r,270,90); p.AddArc(x+w-r,y+h-r,r,r,0,90); p.AddArc(x,y+h-r,r,r,90,90); p.CloseFigure();
}
static void box(Graphics& g, float x, float y, float w, float h, float r, const Color& f, const Color& l) {
    GraphicsPath p; rr(p,x,y,w,h,r); SolidBrush b(f); g.FillPath(&b,&p); Pen n(l,1); g.DrawPath(&n,&p);
}
static void text(Graphics& g, const std::wstring& s, float x, float y, float w, float h, float sz, const Color& c, int al = 0, bool bold = false, bool wrap = false) {
    static FontFamily ff(L"Segoe UI"); Font f(ff.IsAvailable() ? &ff : FontFamily::GenericSansSerif(), sz, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    StringFormat sf; sf.SetAlignment(al == 0 ? StringAlignmentNear : al == 1 ? StringAlignmentCenter : StringAlignmentFar);
    sf.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter); if (!wrap) sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c); g.DrawString(s.c_str(), -1, &f, RectF(x,y,w,h), &sf, &b);
}
static void check(Graphics& g, float x, float y, bool on, bool hot) {
    box(g,x,y,18,18,4, on ? CYAN : PANEL, on ? CYAN : hot ? DIM : LINE);
    if (on) { Pen p(BG,2.4f); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
        PointF a[3] = {{x+4.5f,y+9.5f},{x+7.8f,y+12.8f},{x+13.5f,y+5.8f}}; g.DrawLines(&p,a,3); }
}
struct Opt { const wchar_t* t; const wchar_t* sub; bool* v; };
static Opt opts[] = {
    { L"Mit Windows starten", nullptr, &optAuto },
    { L"Minimiert starten", nullptr, &optTray },
    { L"Flackerfrei abdunkeln", nullptr, &optSmooth },
    { L"Monitorlicht mitregeln", nullptr, &optHw },
    { L"Dieses Fenster hell lassen", nullptr, &optBright },
    { L"X schließt nur in den Infobereich", nullptr, &optCloseTray },
    { L"In der Taskleiste zeigen", nullptr, &optTaskbar },
    { L"Maus an derselben Stelle", nullptr, &optMouse },
    { L"Tastenkürzel", L"Strg+Alt+Bild auf/ab, Strg+Alt+Ende", &optKeys } };
static const wchar_t* hwText() {
    static std::wstring t; t = opts[3].t; if (!optHw) return t.c_str(); int ok = 0, no = 0, last = 0;
    for (size_t i = 0; i < S.size(); i++) { int st = hwState(S[i]); if (st == 1) { ok++; last = (int)i+1; } else if (st == -1) no++; }
    if (ok+no < (int)S.size()) t = L"Monitorlicht (frage nach …)"; else if (!ok) t = L"Monitorlicht (geht hier nicht)"; else if (no) t = ok == 1 ? L"Monitorlicht (nur Bildschirm " + std::to_wstring(last) + L")" : L"Monitorlicht (nicht bei allen)";
    return t.c_str();
}
static float optY(int i) { return 68.f + i*22.f; }
static float swX() { return W()-14-44; }
// hit ids: 1 min, 2 close, 10/11 tabs, 20 power, 30+i checkbox, 50+i fader, 70+i value, 90+i option, 110 measure, 120 warm
static float wx0() { return 60; }
static float wx1() { return W()-62; }
static void setWarm(int v) { v = std::clamp(v,0,100); if (v == warm) return; warm = v; applyAll(); }
static int warmAt(float x) { int v = (int)std::lround((x-wx0())*100/(wx1()-wx0())); return v < 3 ? 0 : v; }
static int hit(float x, float y) {
    float w = W(), cw = colW();
    if (y < TOP) return x >= w-36 ? 2 : x >= w-72 ? 1 : 0;
    if (y < 62) { if (x >= swX()-4) return 20; if (x >= 14 && x < 98) return 10; if (x >= 98 && x < 170) return 11; return 0; }
    if (tab == 1) { if (S.size() == 2 && y >= optY(7)-2 && y < optY(7)+20 && x >= w-84) return 110;
        for (int i = 0; i < 9; i++) if (y >= optY(i)-2 && y < optY(i)+20 && x >= 10 && x < w-10) return 90+i; return 0; }
    if (y >= 264) return canWarm() ? 120 : 0;
    for (int i = 0; i < cols(); i++) { float X = colX(i); if (x < X || x >= X+cw) continue;
        if (y >= 68 && y < 92) return 30+i; if (y >= 92 && y < 224) return 50+i; if (y >= 226 && y < 254) return 70+i; }
    return 0;
}
static void paint(Graphics& g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf);
    float w = W(), h = H(), cw = colW(); SolidBrush bg(BG); g.FillRectangle(&bg,-1.f,-1.f,w+2,h+2);
    text(g,APP,12,2,140,TOP-2,13,TXT,0,true);
    if (hotId == 1 || hotId == 2) { SolidBrush b(hotId == 2 ? Color(255,196,43,43) : LINE); g.FillRectangle(&b,hotId == 2 ? w-36 : w-72,0.f,36.f,TOP-2); }
    { Pen p(TXT,1.2f); float y = 15; g.DrawLine(&p,w-58,y,w-50,y); g.DrawLine(&p,w-22,y-4,w-14,y+4); g.DrawLine(&p,w-14,y-4,w-22,y+4); }
    const wchar_t* tn[2] = { L"Bildschirme", L"Optionen" }; float tx[2] = {12,98}, tw[2] = {78,60};
    for (int i = 0; i < 2; i++) { text(g,tn[i],tx[i],34,tw[i]+10,24,13, tab == i || hotId == 10+i ? TXT : DIM);
        if (tab == i) { Pen p(CYAN,2); g.DrawLine(&p,tx[i]+3,60.f,tx[i]+tw[i]-3,60.f); } }
    { Pen p(LINE,1); g.DrawLine(&p,14.f,61.5f,w-14,61.5f); }
    { float x = swX(), y = 34, cx = x+22, cy = y+11.5f; box(g,x,y,44,22,6,power ? CYAN : PANEL,power ? CYAN : hotId == 20 ? DIM : LINE);      // on/off
      Pen p(power ? BG : hotId == 20 ? TXT : DIM,2); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); g.DrawArc(&p,cx-5.5f,cy-5.5f,11.f,11.f,-50,280); g.DrawLine(&p,cx,cy-7,cx,cy-1); }
    if (tab == 1) {
        for (int i = 0; i < 9; i++) { check(g,14,optY(i),*opts[i].v,hotId == 90+i); text(g,opts[i].v == &optSmooth && optSmooth && fxState < 0 && !fxOn() && power ? L"Flackerfrei (geht hier nicht)" : opts[i].v == &optMouse && S.size() != 2 ? L"Maus passend (nur bei 2 Schirmen)" : opts[i].v == &optHw ? hwText() : opts[i].t,38,optY(i)-3,w-46,24,13,TXT);
            if (opts[i].sub) text(g,opts[i].sub,38,optY(i)+16,w-46,16,11.5f,DIM); }
        if (S.size() == 2) text(g,L"Einmessen",w-84,optY(7)-3,72,24,13,hotId == 110 ? TXT : CYAN,2);
        bool ok = true; for (auto& s : S) if (IsWindowVisible(s.ov)) { DWORD a = 0; if (!GetWindowDisplayAffinity(s.ov,&a) || a != WDA_EXCLUDEFROMCAPTURE) ok = false; }
        text(g,ok ? std::wstring(L"1.9  ·  ") + (!power ? L"aus" : hwOn() ? gamOn() ? L"Monitor + Grafikkarte" : L"Monitor" : gamOn() ? L"Grafikkarte" : fxOn() ? L"Windows" : L"Scheibe") : std::wstring(L"Screenshots werden dunkel: Windows zu alt"),
             12,279,w-24,16,11,ok ? DIM : Color(255,255,150,90),2);
        return;
    }
    for (int i = 0; i < cols(); i++) {
        int c = colOf(i); float X = colX(i), cx = X+cw/2; bool on = c < 0 ? true : S[c].on, act = power && on; int v = getVal(c);
        box(g,X,68,cw,192,7,PANEL,LINE);
        if (c < 0) text(g,L"Alle",X,70,cw,24,13,TXT,1,true);
        else { check(g,cx-20,73,on,hotId == 30+i); text(g,std::to_wstring(c+1),cx+3,70,30,24,13,TXT,0,true); }
        { Pen t(LINE,1); for (int k = 0; k <= 9; k++) { float y = FB-k*(FB-FT)/9; float L = k%3 == 0 ? 11 : 6; g.DrawLine(&t,cx-14-L,y,cx-14,y); g.DrawLine(&t,cx+14,y,cx+14+L,y); } }
        float y = yOf(v);
        box(g,cx-3,FT-4,6,FB-FT+8,3,Color(255,8,9,11),LINE);
        if (FB+3-y > 6) { GraphicsPath p; rr(p,cx-2,y,4,FB+3-y,2); SolidBrush b(act ? CYAN : LINE); g.FillPath(&b,&p); }
        { GraphicsPath p; rr(p,cx-17,y-8,34,16,4); LinearGradientBrush b(PointF(0,y-9),PointF(0,y+9),Color(255,84,93,103),Color(255,40,46,53)); g.FillPath(&b,&p);
          Pen n((hotId == 50+i || drag == c) ? CYAN : Color(255,8,9,11),1); g.DrawPath(&n,&p); Pen m(act ? CYAN : DIM,2); g.DrawLine(&m,cx-11,y,cx+11,y); }
        bool ed = editIdx == c; box(g,cx-27,228,54,24,5,BG,ed ? CYAN : hotId == 70+i ? DIM : LINE);
        text(g,ed ? editBuf + L"|" : std::to_wstring(v)+L" %",cx-27,228,54,24,13,act ? TXT : DIM,1);
    }
    static const Color OR(255,255,160,64); bool can = canWarm(), act = can && power && warm > 0; float y = 279, x0 = wx0(), x1 = wx1(), x = x0+(x1-x0)*warm/100;      // warm light
    text(g,L"Warm",12,y-12,46,24,13,can ? TXT : DIM);
    if (!can) { text(g,L"geht hier nicht",x0-6,y-12,w-x0-8,24,13,DIM); return; }
    box(g,x0-4,y-3,x1-x0+8,6,3,Color(255,8,9,11),LINE);
    if (x-x0 > 3) { GraphicsPath p; rr(p,x0-3,y-2,x-x0+3,4,2); SolidBrush b(act ? OR : LINE); g.FillPath(&b,&p); }
    { GraphicsPath p; rr(p,x-7,y-9,14,18,4); LinearGradientBrush b(PointF(0,y-10),PointF(0,y+10),Color(255,84,93,103),Color(255,40,46,53)); g.FillPath(&b,&p);
      Pen n((hotId == 120 || drag == -3) ? OR : Color(255,8,9,11),1); g.DrawPath(&n,&p); Pen m(act ? OR : DIM,2); g.DrawLine(&m,x,y-5,x,y+5); }
    text(g,warm ? std::to_wstring(warm)+L" %" : L"aus",w-56,y-12,44,24,13,act ? TXT : DIM,2);
}

static void calPaint(HWND h, HDC dc) {
    RECT r; GetClientRect(h,&r); int a, b; bool vert = true; std::wstring sec; pairUp(a,b,vert,sec); bool mark = (h == calWin[1]) == (calMark == 1);
    HDC md = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc,r.right,r.bottom); HGDIOBJ o = SelectObject(md,bm); RECT cl; GetClipBox(dc,&cl); IntersectClipRect(md,cl.left,cl.top,cl.right,cl.bottom);
    { Graphics g(md); g.SetTextRenderingHint(TextRenderingHintAntiAlias); SolidBrush bg(BG); g.FillRectangle(&bg,-1,-1,(int)r.right+2,(int)r.bottom+2);
      float z = GetDpiForWindow(h)/96.f, w = (float)r.right, H = (float)r.bottom; int len = vert ? r.right : r.bottom; float p = mark ? len*(calStep ? 0.75f : 0.25f) : calPos+0.5f;
      SolidBrush c(CYAN); float t = std::max(2.f,2*z); if (vert) g.FillRectangle(&c,p-t/2,0.f,t,H); else g.FillRectangle(&c,0.f,p-t/2,w,t);
      if (!mark) { text(g,L"Linie " + std::to_wstring(calStep+1) + L" von 2",0,H/2-70*z,w,40*z,26*z,TXT,1,true);
        text(g,vert ? L"Schieb die Linie hier genau über die auf dem anderen Bildschirm und klick." : L"Schieb die Linie hier genau auf die Höhe der anderen und klick.",0,H/2-20*z,w,30*z,17*z,TXT,1);
        text(g,L"Esc oder Rechtsklick: abbrechen",0,H/2+16*z,w,26*z,14*z,DIM,1); } }
    BitBlt(dc,cl.left,cl.top,cl.right-cl.left,cl.bottom-cl.top,md,cl.left,cl.top,SRCCOPY); SelectObject(md,o); DeleteObject(bm); DeleteDC(md);
}

// ---------- main window ----------
static void resize(bool keep) {
    RECT r{}; if (keep) GetWindowRect(hMain,&r);
    SetWindowPos(hMain,nullptr,r.left,r.top,(int)std::lround(W()*Z),(int)std::lround(H()*Z),SWP_NOZORDER|SWP_NOACTIVATE|(keep ? 0 : SWP_NOMOVE));
    InvalidateRect(hMain,nullptr,FALSE);
}
static void commit() { if (editIdx == -2) return; int c = editIdx; editIdx = -2; if (!editBuf.empty()) setVal(c,_wtoi(editBuf.c_str())); InvalidateRect(hMain,nullptr,FALSE); }
static void keepOnScreen() {
    RECT r; GetWindowRect(hMain,&r); MONITORINFO mi{sizeof mi}; GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);
    int w = r.right-r.left, h = r.bottom-r.top, x = std::max((int)mi.rcWork.left,std::min((int)r.left,(int)mi.rcWork.right-w)), y = std::max((int)mi.rcWork.top,std::min((int)r.top,(int)mi.rcWork.bottom-h));
    SetWindowPos(hMain,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
static void setPower(bool p) { power = p; applyAll(); }
// the graphics card (or the Windows effect) darkens our window too: draw it brighter by the same amount, as far as white allows
static int selfDim() {
    if (!optBright) return 100;
    if (fxState == 1 && fxNow < 100) return fxNow;
    MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(MonitorFromWindow(hMain,MONITOR_DEFAULTTONEAREST),&mi)) return 100;
    for (auto& s : S) if (s.dev == mi.szDevice) return (int)std::ceil(s.gam);
    return 100;
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == msgTaskbar && msgTaskbar) { tray(NIM_ADD); return 0; }
    if (m == msgShow && msgShow) { openMain(); return 0; }
    float mx = GET_X_LPARAM(l)/Z, my = GET_Y_LPARAM(l)/Z;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h,&ps); RECT r; GetClientRect(h,&r);
        HDC md = CreateCompatibleDC(dc); BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = r.right; bi.bmiHeader.biHeight = -r.bottom; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        void* px = nullptr; HBITMAP b = CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&px,nullptr,0); if (!b) { EndPaint(h,&ps); DeleteDC(md); return 0; } HGDIOBJ o = SelectObject(md,b);
        { Graphics g(md); g.ScaleTransform(Z,Z); paint(g); }
        if (int k = selfDim(); k < 100) { GdiFlush(); BYTE t[256]; for (int i = 0; i < 256; i++) t[i] = (BYTE)std::min(255,i*100/k);
            BYTE* p = (BYTE*)px; for (size_t i = 0, n = (size_t)r.right*r.bottom*4; i < n; i++) p[i] = t[p[i]]; }
        BitBlt(dc,0,0,r.right,r.bottom,md,0,0,SRCCOPY); SelectObject(md,o); DeleteObject(b); DeleteDC(md); EndPaint(h,&ps); return 0; }
    case WM_NCHITTEST: { POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ScreenToClient(h,&p); return (p.y/Z < TOP && !hit(p.x/Z,p.y/Z)) ? HTCAPTION : HTCLIENT; }
    case WM_MOUSEMOVE: {
        if (!tracking) { TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t); tracking = true; }
        if (drag == -3) { setWarm(warmAt(mx)); return 0; }
        if (drag != -2) { setVal(drag,vOf(my)); return 0; }
        int n = hit(mx,my); if (n != hotId) { hotId = n; InvalidateRect(h,nullptr,FALSE); } return 0; }
    case WM_MOUSELEAVE: tracking = false; hotId = -1; InvalidateRect(h,nullptr,FALSE); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, hotId > 0 ? IDC_HAND : IDC_ARROW)); return TRUE; } break;
    case WM_LBUTTONDBLCLK: { int n = hit(mx,my); if (n == 120) { drag = -2; ReleaseCapture(); setWarm(0); return 0; } if (n >= 50 && n < 70) { drag = -2; ReleaseCapture(); setVal(colOf(n-50),100); return 0; } } // fall through
    case WM_LBUTTONDOWN: {
        int n = hit(mx,my); if (!(n >= 70 && n < 90)) commit();
        if (n == 1) { if (optTaskbar) ShowWindow(h,SW_MINIMIZE); else ShowWindow(h,SW_HIDE); }
        else if (n == 2) PostMessageW(h,WM_CLOSE,0,0);
        else if (n == 10 || n == 11) { tab = n-10; InvalidateRect(h,nullptr,FALSE); }
        else if (n == 20) setPower(!power);
        else if (n >= 30 && n < 50) { int c = colOf(n-30); if (c >= 0) { S[c].on = !S[c].on; applyAll(); } }
        else if (n >= 50 && n < 70) { sel = drag = colOf(n-50); SetCapture(h); setVal(drag,vOf(my)); }
        else if (n >= 70 && n < 90) { commit(); sel = editIdx = colOf(n-70); editBuf.clear(); InvalidateRect(h,nullptr,FALSE); }
        else if (n == 120) { drag = -3; SetCapture(h); setWarm(warmAt(mx)); InvalidateRect(h,nullptr,FALSE); }
        else if (n == 110) { optMouse = true; calStart(); }
        else if (n >= 90) { bool* v = opts[n-90].v; *v = !*v; if (v == &optSmooth) { if (*v) { if (fxState < 0) fxState = 0; for (auto& s : S) s.noGamma = false; } applyAll(); }
            if (v == &optHw) { hwList(*v); applyAll(); } if (v == &optAuto) { autoSet(*v); optAuto = autoGet(); } if (v == &optKeys) keys(); if (v == &optMouse) { if (S.size() != 2) *v = false; if (!mouseUpdate() && *v) calStart(); } if (v == &optTaskbar) taskbarStyle(true);
            if (v == &optBright) { if (!*v) SetWindowPos(h,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); raise(); }
            save(); InvalidateRect(h,nullptr,FALSE); }
        return 0; }
    case WM_LBUTTONUP: if (drag != -2) { drag = -2; ReleaseCapture(); InvalidateRect(h,nullptr,FALSE); } return 0;
    case WM_CAPTURECHANGED: drag = -2; return 0;
    case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)}; ScreenToClient(h,&p); if (tab) return 0;
        if (p.y/Z >= 264) { if (canWarm()) setWarm(warm+(GET_WHEEL_DELTA_WPARAM(w) > 0 ? 5 : -5)); return 0; }
        int c = sel; for (int i = 0; i < cols(); i++) if (p.x/Z >= colX(i) && p.x/Z < colX(i)+colW()) c = colOf(i);
        setVal(c,getVal(c)+(GET_WHEEL_DELTA_WPARAM(w) > 0 ? 5 : -5)); return 0; }
    case WM_CHAR: if (editIdx != -2 && w >= '0' && w <= '9' && editBuf.size() < 3) { editBuf += (wchar_t)w; InvalidateRect(h,nullptr,FALSE); } return 0;
    case WM_KEYDOWN:
        if (editIdx != -2) { if (w == VK_RETURN) commit(); else if (w == VK_ESCAPE) { editIdx = -2; } else if (w == VK_BACK && !editBuf.empty()) editBuf.pop_back(); InvalidateRect(h,nullptr,FALSE); return 0; }
        if (tab == 0) { int d = w == VK_UP ? 1 : w == VK_DOWN ? -1 : w == VK_PRIOR ? 10 : w == VK_NEXT ? -10 : 0; if (d) setVal(sel,getVal(sel)+d); if (w == VK_SPACE) setPower(!power); }
        return 0;
    case WM_HOTKEY: if (w == HK_TOGGLE) setPower(!power); else { if (!power) power = true; step(w == HK_UP ? 5 : -5); } return 0;
    case WM_TRAY: if (l == WM_LBUTTONUP) openMain(); else if (l == WM_RBUTTONUP) menu(); return 0;
    case WM_COMMAND: { int id = LOWORD(w); if (id == ID_TOGGLE) setPower(!power); else if (id == ID_OPEN) openMain(); else if (id == ID_EXIT) DestroyWindow(h);
        else if (id > ID_LEVEL && id <= ID_LEVEL+100) { power = true; setVal(S.size() > 1 ? -1 : 0,id-ID_LEVEL); } return 0; }
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) { commit(); PostMessageW(h,WM_DROPZ,0,0); } else PostMessageW(h,WM_DROPZ,1,0); return 0;
    case WM_HWREADY: applyAll(); return 0;
    case WM_HWSTEP: SetTimer(h,5,15,nullptr); return 0;
    case WM_DROPZ:
        if (w) raise();
        else if (optBright && GetForegroundWindow() != h) { HWND f = GetForegroundWindow();
            bool top = !f || (GetWindowLongPtrW(f,GWL_EXSTYLE) & WS_EX_TOPMOST);
            SetWindowPos(h,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            if (!top) SetWindowPos(h,f,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); raise(); }
        return 0;
    case WM_SIZE: if (w == SIZE_MINIMIZED && !optTaskbar) ShowWindow(h,SW_HIDE); return 0;
    case WM_EXITSIZEMOVE: savePos(); InvalidateRect(h,nullptr,FALSE); return 0;
    case WM_TIMER: if (w == 5) { if (!hwTick()) KillTimer(h,5); int a = selfDim(); fxUpdate(); for (auto& s : S) applyOne(s); if (selfDim() != a) InvalidateRect(h,nullptr,FALSE); } else if (w == 1) { gamKeep(); fxKeep(); checkZ(); } else if (w == 4) { checkZ(); if (--burst <= 0) KillTimer(h,4); } else if (w == 2) { KillTimer(h,2); save(); } else if (w == 3) { KillTimer(h,3); enumScreens(); resize(true); keepOnScreen(); applyAll(); } return 0;
    case WM_DISPLAYCHANGE: SetTimer(h,3,600,nullptr); return 0;
    case WM_DPICHANGED: { Z = LOWORD(w)/96.f; RECT* r = (RECT*)l; SetWindowPos(h,nullptr,r->left,r->top,(int)std::lround(W()*Z),(int)std::lround(H()*Z),SWP_NOZORDER|SWP_NOACTIVATE); InvalidateRect(h,nullptr,FALSE); return 0; }
    case WM_CLOSE: if (optCloseTray) ShowWindow(h,SW_HIDE); else DestroyWindow(h); return 0;
    case WM_ENDSESSION: if (w) { save(); savePos(); gamOff(); hwQuit(); } return 0;
    case WM_DESTROY: if (calWin[0]) calEnd(false); save(); optMouse = false; mouseUpdate(); savePos(); tray(NIM_DELETE); for (auto& s : S) DestroyWindow(s.ov); gamOff(); hwQuit(); fxApply(100); if (fxState == 1) magDone(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmd, int) {
    hI = inst; msgShow = RegisterWindowMessageW(L"D1MM3R.Show"); msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
    HANDLE mx = CreateMutexW(nullptr,TRUE,L"D1MM3R.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // the same file again: just show the window. Another file (a new version): the old one quits and this one takes over
        wchar_t me[MAX_PATH] = L"", other[MAX_PATH] = L""; GetModuleFileNameW(nullptr,me,MAX_PATH); HWND old = FindWindowW(L"D1MM3R.Main",nullptr); DWORD pid = 0;
        if (old) GetWindowThreadProcessId(old,&pid);
        if (HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid) : nullptr) {
            DWORD n = MAX_PATH; QueryFullProcessImageNameW(p,0,other,&n);
            if (other[0] && lstrcmpiW(me,other)) { PostMessageW(old,WM_COMMAND,ID_EXIT,0); WaitForSingleObject(p,5000); CloseHandle(mx); mx = CreateMutexW(nullptr,TRUE,L"D1MM3R.Single"); if (GetLastError() == ERROR_ALREADY_EXISTS) return 0; }
            else other[0] = 0;
            CloseHandle(p);
        }
        if (!other[0]) { AllowSetForegroundWindow(ASFW_ANY); PostMessageW(HWND_BROADCAST,msgShow,0,0); return 0; }
    }
    wchar_t ap[MAX_PATH]; SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,0,ap); std::wstring dir = std::wstring(ap)+L"\\D1MM3R"; CreateDirectoryW(dir.c_str(),nullptr); ini = dir+L"\\settings.ini"; dirPath = dir; DeleteFileW((dir+L"\\log.txt").c_str()); logLine("D1MM3R 1.9"); SetUnhandledExceptionFilter(onCrash);
    power = rd(L"app",L"power",1); optTray = rd(L"app",L"tray",0); optBright = rd(L"app",L"bright",1); optCloseTray = rd(L"app",L"closetray",0); optTaskbar = rd(L"app",L"taskbar",1); optKeys = rd(L"app",L"keys",0); optSmooth = rd(L"app",L"smooth",1); optMouse = rd(L"app",L"mouse",0); optHw = rd(L"app",L"hw",0); warm = std::clamp(rd(L"app",L"warm",0),0,100); optAuto = autoGet(); if (optAuto) autoSet(true);   // the start entry follows the file
    ULONG_PTR gt; GdiplusStartupInput gi; GdiplusStartup(&gt,&gi,nullptr);
    icoBig = (HICON)LoadImageW(inst,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),0);
    icoSmall = (HICON)LoadImageW(inst,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0);
    WNDCLASSEXW wc{}; wc.cbSize = sizeof wc; wc.hInstance = inst; wc.lpfnWndProc = ovProc; wc.lpszClassName = L"D1MM3R.Overlay"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassExW(&wc);
    wc.lpfnWndProc = proc; wc.lpszClassName = L"D1MM3R.Main"; wc.style = CS_DBLCLKS|CS_DROPSHADOW; wc.hbrBackground = nullptr; wc.hIcon = icoBig; wc.hIconSm = icoSmall; wc.hCursor = LoadCursorW(nullptr,IDC_ARROW); RegisterClassExW(&wc);
    wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"D1MM3R.Probe"; wc.style = 0; wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH); RegisterClassExW(&wc);
    wc.lpfnWndProc = calProc; wc.lpszClassName = L"D1MM3R.Cal"; wc.hbrBackground = nullptr; RegisterClassExW(&wc);
    enumScreens();
    int x = rd(L"app",L"x",-99999), y = rd(L"app",L"y",-99999);
    if (x == -99999) { RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0); x = (wa.left+wa.right)/2-200; y = (wa.top+wa.bottom)/2-200; }
    hMain = CreateWindowExW(optTaskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW,L"D1MM3R.Main",APP,WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU,x,y,400,400,nullptr,nullptr,inst,nullptr);
    Z = GetDpiForWindow(hMain)/96.f; if (Z <= 0) Z = 1; resize(false); keepOnScreen();
    int corner = 2; DwmSetWindowAttribute(hMain,33,&corner,sizeof corner);
    tray(NIM_ADD); keys(); SetTimer(hMain,1,500,nullptr);
    HWINEVENTHOOK h1 = SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,winEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK h2 = SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,nullptr,winEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK h3 = SetWinEventHook(EVENT_OBJECT_REORDER,EVENT_OBJECT_REORDER,nullptr,winEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    bool quiet = (cmd && wcsstr(cmd,L"/tray")) || optTray;
    if (!quiet) openMain(); else if (optTaskbar) ShowWindow(hMain,SW_SHOWMINNOACTIVE);
    MSG m; while (GetMessageW(&m,nullptr,0,0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    UnhookWinEvent(h1); UnhookWinEvent(h2); UnhookWinEvent(h3); GdiplusShutdown(gt); ReleaseMutex(mx); return 0;
}
