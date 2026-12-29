// SPDX-License-Identifier: GPL-2.0-or-later
// The optimized region storage must preserve exact subtraction rectangles.
#include "../src/user.cpp"
#include "../src/gdi_truetype.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
// Stand-ins for the runtime outside the sources this runner compiled on
// its own; built as the hosts are, it links all of the runtime.
#ifndef NEO98_RUNTIME_CONTENT
namespace GdiTrueType { bool AbcWidths(const Font &, unsigned, unsigned, int *) { std::abort(); } }
#endif
using R = Gdi::RECT;
static unsigned random_state = 6061;
static unsigned random_value() { random_state ^= random_state << 13; random_state ^= random_state >> 17; random_state ^= random_state << 5; return random_state; }
static void append(std::vector<R> &list, R r) { if (r.left < r.right && r.top < r.bottom) list.push_back(r); }
static void reference(std::vector<R> &list, R cut)
{
    if (cut.left >= cut.right || cut.top >= cut.bottom) return;
    std::vector<R> untouched, hit;
    for (auto a : list) {
        if (cut.left >= a.right || cut.right <= a.left || cut.top >= a.bottom || cut.bottom <= a.top) untouched.push_back(a);
        else hit.push_back(a);
    }
    for (auto a : hit) {
        int top = cut.top > a.top ? cut.top : a.top, bottom = cut.bottom < a.bottom ? cut.bottom : a.bottom;
        append(untouched,{a.left,a.top,a.right,top}); append(untouched,{a.left,bottom,a.right,a.bottom});
        append(untouched,{a.left,top,cut.left > a.left ? cut.left : a.left,bottom});
        append(untouched,{cut.right < a.right ? cut.right : a.right,top,a.right,bottom});
    }
    list = untouched;
}
static R rectangle() { int x=int(random_value()%80)-20,y=int(random_value()%80)-20; return {x,y,x+int(random_value()%40),y+int(random_value()%40)}; }
static void compare(const User::RectList &a, const std::vector<R> &b)
{
    if (a.n != b.size()) std::abort();
    for (unsigned i=0;i<a.n;++i) if (!User::SameRect(a.r[i],b[i])) std::abort();
}
// Whole lists: which points are covered, each at most once.
static std::vector<int> points(const User::RectList &a)
{
    std::vector<int> grid(64*64);
    for (unsigned i=0;i<a.n;++i) for (int y=a.r[i].top;y<a.r[i].bottom;++y) for (int x=a.r[i].left;x<a.r[i].right;++x) if (++grid[y*64+x]>1) std::abort();
    return grid;
}
// Rows of rectangles, as GDI gives the shape of the web desktop.
static void rows(User::RectList &a)
{
    for (int y=random_value()%4;y<60;y+=random_value()%4) {
        const int bottom=y+1+random_value()%4;
        for (int x=random_value()%9;x<60;x+=1+random_value()%6) { const int right=x+1+random_value()%4; a.Append({x,y,right,bottom}); x=right-1; }
        y=bottom;
    }
}
static void whole_lists()
{
    unsigned many=0;
    for (unsigned scene=0;scene<4000;++scene) {
        User::RectList cuts, from;
        rows(cuts); if (!cuts.Banded()) std::abort();
        many+=cuts.n>8;
        if (scene%2) rows(from); else from.Append({int(random_value()%20),int(random_value()%20),40+int(random_value()%20),40+int(random_value()%20)});
        const auto a=points(from),b=points(cuts);
        // A window moves over both: the before and after of SettleGeometry.
        User::RectList before(from),after(from);
        before.Subtract(R{10,10,30,30}); after.Subtract(R{15,12,35,32});
        const auto was=points(before),now=points(after);
        after.Cancel(before); after.Subtract(before);
        const auto exposed=points(after);
        from.Subtract(cuts);
        const auto left=points(from);
        for (unsigned i=0;i<a.size();++i) if (left[i]!=(a[i]&&!b[i]) || exposed[i]!=(now[i]&&!was[i])) std::abort();
    }
    if (many<3000) std::abort();
}
int main()
{
    whole_lists();
    for (unsigned scene=0;scene<2000;++scene) {
        User::RectList actual; std::vector<R> expected;
        for (unsigned i=0,n=scene%20+1;i<n;++i) { auto r=rectangle();actual.Append(r);append(expected,r); }
        for (unsigned i=0;i<30;++i) {
            auto cut=rectangle();actual.Subtract(cut);reference(expected,cut);compare(actual,expected);
            User::RectList copy(actual);compare(copy,expected);copy=copy;compare(copy,expected);
            User::RectList assigned;assigned=actual;compare(assigned,expected);
        }
    }
    puts("EXPLORER REGIONS PASS: 60000 subtractions, exact rectangles/order, inline/heap copies, ASan/UBSan");
}
