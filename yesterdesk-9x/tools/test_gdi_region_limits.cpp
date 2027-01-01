// SPDX-License-Identifier: GPL-2.0-or-later
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_data.h"
#endif
#include <cstdlib>
// libstdc++ wraps <stdlib.h> with using std::malloc: take it before the
// allocator is renamed below.
#include <stdlib.h>
#include <cstdio>
#include <cstring>
#include <new>
static bool fail_malloc,fail_new;
static void *checked_malloc(size_t size){return fail_malloc?nullptr:std::malloc(size);}
void *operator new[](std::size_t size,const std::nothrow_t &) noexcept {
    if(fail_new)return nullptr;try{return ::operator new[](size);}catch(...){return nullptr;}
}
#define malloc checked_malloc
#include "../src/gdi.cpp"
#undef malloc
// Stand-ins for the runtime outside the sources this runner compiled on
// its own; built as the hosts are, it links all of the runtime.
#ifndef NEO98_RUNTIME_CONTENT
namespace GdiTrueType {bool AbcWidths(const Font &,unsigned,unsigned,int *){std::abort();}}
#endif
static unsigned checks;
#define CHECK(x) do {++checks;if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::abort();}} while(0)
int main(){
#ifdef NEO98_RUNTIME_CONTENT
    // The tables of setup's drive C: (tools/runner_windows_data.h).
    if (!RunnerWindowsData::Load()) return 1;
#endif

    using namespace Gdi;
    // Cross both the old region count and the shared 8192-range mapping cap.
    unsigned regions[9000]{};
    for(unsigned i=0;i<9000;++i){regions[i]=CreateRegionRect(i,0,i+1,1);CHECK(regions[i]);}
    for(unsigned i=0;i<9000;++i){CHECK(RegionContainsPoint(regions[i],i,0));CHECK(!RegionContainsPoint(regions[i],i+1,0));}
    for(auto h:regions)CHECK(DeleteObject(h));
    // The clip built band by band is the region the unions one by one give,
    // to the byte, for rectangles that overlap, touch and come in any order.
    unsigned seed=1;const auto random=[&](unsigned n){seed=seed*1103515245u+12345u;return int((seed>>16)%n);};
    for(unsigned turn=0;turn<3000;++turn){
        const unsigned count=random(turn%7?24:200);const int wide=turn%3?40:900;
        Span spans[400];const unsigned one=region_store.Create({0,0,0,0}),all=region_store.Create({0,0,0,0});CHECK(one&&all);
        for(unsigned i=0;i<count;++i){
            const short x=short(random(wide)-10),y=short(random(wide)-10);
            spans[i]={x,y,short(x+1+random(wide/3)),short(y+1+random(wide/3))};
            CHECK(Win98Region::Append(region_store,region_store.state,one,{unsigned(x),unsigned(y),unsigned(spans[i].right),unsigned(spans[i].bottom)}));
        }
        CHECK(AppendSpans(all,spans,count));
        const unsigned p=region_store.Pointer(one),q=region_store.Pointer(all),n=region_store.Read32(p+14);
        CHECK(region_store.Read32(q+14)==n);
        for(unsigned i=14;i<n;i+=2)CHECK(region_store.Read16(p+i)==region_store.Read16(q+i)||(i>=30&&region_store.Read16(q+i)==(q&0xffff)&&region_store.Read16(p+i)==(p&0xffff)));
        region_store.Destroy(one);region_store.Destroy(all);
    }
    ShutdownBitmaps();
    fail_new=true;CHECK(!region_store.Allocate(42));fail_new=false;
    const unsigned bytes=(4u<<20)+64;
    const auto raw=region_store.Allocate(bytes);CHECK(raw);
    const auto address=region_store.Pointer(raw);
    region_store.Write32(address,0x12345678);region_store.Write32(address+bytes-4,0x87654321);
    fail_malloc=true;CHECK(!region_store.Reallocate(raw,bytes*2));fail_malloc=false;
    CHECK(region_store.Pointer(raw)==address&&region_store.Size(raw)==bytes);
    CHECK(region_store.Read32(address)==0x12345678&&region_store.Read32(address+bytes-4)==0x87654321);
    CHECK(region_store.Reallocate(raw,bytes*2)==raw);
    const auto moved=region_store.Pointer(raw);
    CHECK(region_store.Read32(moved)==0x12345678&&region_store.Read32(moved+bytes-4)==0x87654321);
    CHECK(region_store.Read32(moved+bytes*2-4)==0);
    CHECK(!region_store.Free(raw));CHECK(!region_store.Pointer(raw));
    // A failed mapping expansion leaves current address caches and data valid.
    unsigned mappings[20000]{},n=0;unsigned char byte=17;
    while(n<bitmap_store.range_capacity){mappings[n]=bitmap_store.Map(&byte,1);CHECK(mappings[n]);++n;}
    auto first=bitmap_store.ranges[mappings[0]-1].base;CHECK(bitmap_store.Read8(first)==17);
    fail_new=true;CHECK(!bitmap_store.Map(&byte,1));fail_new=false;
    CHECK(bitmap_store.Read8(first)==17);
    const auto extra=bitmap_store.Map(&byte,1);CHECK(extra);CHECK(bitmap_store.Read8(first)==17);
    bitmap_store.Unmap(extra);for(unsigned i=0;i<n;++i)bitmap_store.Unmap(mappings[i]);
    ShutdownBitmaps();CHECK(!LiveObjects());
    std::printf("GDI region limits PASS: %u checks, ASan/UBSan\n",checks);
}
