// Where the mouse has to come out when it changes between two screens of different real size.
// Positions along the shared edge are fractions (0..1): place on A = a0 + k * place on B. No Windows calls, so it can be tested alone.
#pragma once
#include <windows.h>
#include <algorithm>
struct MouseMap { bool ok = false, vert = true; RECT A{}, B{}; double a0 = 0, k = 1; };   // A is above (vert) or left of B

static bool mouseOrder(const RECT& a, const RECT& b, bool& vert, bool& swapped) {
    if (b.top >= a.bottom) { vert = true; swapped = false; } else if (a.top >= b.bottom) { vert = true; swapped = true; }
    else if (b.left >= a.right) { vert = false; swapped = false; } else if (a.left >= b.right) { vert = false; swapped = true; }
    else return false;
    return true;
}
// two lines at 1/4 and 3/4 of the marked screen were seen at p1 and p2 on the other one
static bool mouseFit(bool markOnB, double p1, double p2, double& a0, double& k) {
    double kk = (p2-p1)*2, c0 = p1-kk/4; if (kk < 0.1 || kk > 10) return false;
    if (markOnB) { k = kk; a0 = c0; } else { k = 1/kk; a0 = -c0/kk; }
    return true;
}
static bool mouseMap(const MouseMap& m, POINT cur, POINT pt, POINT& out) {
    if (!m.ok) return false;
    bool inA = PtInRect(&m.A,cur), inB = PtInRect(&m.B,cur); if (inA == inB) return false;
    // s = along the shared edge, t = across it
    auto s = [&](POINT p) { return m.vert ? p.x : p.y; }; auto t = [&](POINT p) { return m.vert ? p.y : p.x; };
    LONG as = m.vert ? m.A.left : m.A.top, al = (m.vert ? m.A.right : m.A.bottom)-as, bs = m.vert ? m.B.left : m.B.top, bl = (m.vert ? m.B.right : m.B.bottom)-bs;
    LONG a1 = m.vert ? m.A.top : m.A.left, a2 = m.vert ? m.A.bottom : m.A.right, b1 = m.vert ? m.B.top : m.B.left, b2 = m.vert ? m.B.bottom : m.B.right;
    LONG os, ot;
    if (inA) { if (t(pt) < a2) return false;
        double v = ((s(pt)-as+0.5)/al - m.a0)/m.k; os = bs + (LONG)std::clamp(v*bl,0.0,bl-1.0); ot = std::min(b1+(t(pt)-a2),b2-1);
    } else { if (t(pt) >= b1) return false;
        double u = m.a0 + m.k*(s(pt)-bs+0.5)/bl; os = as + (LONG)std::clamp(u*al,0.0,al-1.0); ot = std::max(a2-(b1-t(pt)),a1); }
    out = m.vert ? POINT{os,ot} : POINT{ot,os}; return true;
}
