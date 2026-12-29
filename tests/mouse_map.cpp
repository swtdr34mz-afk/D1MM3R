// x86_64-w64-mingw32-g++ -std=c++17 -static -I.. mouse_map.cpp -o mouse_map.exe && wine mouse_map.exe
#define NOMINMAX
#include "../mouse.h"
#include <cstdio>
#include <cstdlib>
static int bad = 0;
static void near_(const char* n, double a, double b, double tol) { bool ok = std::abs(a-b) <= tol; printf("%s %s: %.1f (want %.1f)\n",ok?"ok  ":"FAIL",n,a,b); if (!ok) bad++; }
int main() {
    // big 4K screen on top, small 4K screen below, really 60 % as wide and starting at 42 %
    MouseMap m; m.A = {0,0,3840,2160}; m.B = {1396,2160,5236,4320}; bool sw; mouseOrder(m.A,m.B,m.vert,sw); near_("order",sw,0,0);
    m.ok = mouseFit(true,0.42+0.15,0.42+0.45,m.a0,m.k); near_("k",m.k,0.6,1e-6); near_("a0",m.a0,0.42,1e-6);
    POINT o{};
    auto down = [&](double u) { POINT c{(LONG)(u*3840),2159}, p{c.x,2165}; near_("goes down",mouseMap(m,c,p,o),1,0); return (o.x-1396)/3840.0*100; };
    near_("middle",down(0.5),8/0.6,0.1); near_("right side",down(0.99),57/0.6,0.1); near_("y",o.y,2165,0); near_("left of the small screen",down(0.1),0,0);
    for (int x = 1400; x < 5000; x += 397) { POINT c{x,2160}, p{x,2150}, q{}; mouseMap(m,c,p,q); near_("up y",q.y,2150,0); near_("up x",q.x,(0.42+0.6*(x-1396)/3840.0)*3840,1);
        POINT p2{q.x,2162}, b{}; POINT c2{q.x,2159}; mouseMap(m,c2,p2,b); near_("there and back",b.x,x,2); }
    { POINT c{5235,2160}, p{5235,2100}; mouseMap(m,c,p,o); near_("sticks out on the right",o.x,3839,0); }
    { POINT c{100,100}, p{200,2000}; near_("inside",mouseMap(m,c,p,o),0,0); POINT s{3839,100}, r{3900,100}; near_("side edge",mouseMap(m,s,r,o),0,0); }
    { POINT c{500,2159}, p{500,99999}; mouseMap(m,c,p,o); near_("huge jump stays on screen",o.y,4319,0); }
    // the same when the lines were shown on the other screen
    double a, k; mouseFit(false,(0.25-0.42)/0.6,(0.75-0.42)/0.6,a,k); near_("marked on A k",k,0.6,1e-6); near_("marked on A a0",a,0.42,1e-6);
    near_("wrong order refused",mouseFit(true,0.8,0.2,a,k),0,0);
    // side by side
    MouseMap h; h.A = {-1920,0,0,1080}; h.B = {0,0,3840,2160}; mouseOrder(h.B,h.A,h.vert,sw); near_("side: horizontal",h.vert,0,0); near_("side: swapped",sw,1,0);
    h.ok = true; h.a0 = 0; h.k = 1; { POINT c{-1,540}, p{3,540}; mouseMap(h,c,p,o); near_("side x",o.x,3,0); near_("side y",o.y,1080,2); }
    printf(bad ? "%d FAILED\n" : "all ok\n",bad); return bad;
}
