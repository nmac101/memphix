// SPDX-License-Identifier: GPL-2.0-or-later
// StretchDIBits samples only what the clip region shows (win98_dib_stretch_native.h).
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_fonts.h"
#endif
#include "../src/gdi.cpp"
#include <cstdio>
#include <cstdlib>
#ifndef NEO98_RUNTIME_CONTENT
namespace GdiTrueType {bool AbcWidths(const Font &,unsigned,unsigned,int *){std::abort();}}
#endif
#define CHECK(x) do{if(!(x)){fprintf(stderr,"stretch clip line %d: %s\n",__LINE__,#x);return 1;}}while(0)
struct Memory final:Gdi::DibIO{
 unsigned char data[0x20000]{};unsigned error=0;
 unsigned char *At(unsigned p,unsigned n){return p>=0x10000&&p-0x10000<=sizeof data&&n<=sizeof data-(p-0x10000)?data+(p-0x10000):nullptr;}
 bool Read(unsigned p,void *out,unsigned n)override{auto *v=At(p,n);if(v)memcpy(out,v,n);return v;}
 bool Write(unsigned p,const void *in,unsigned n)override{auto *v=At(p,n);if(v)memcpy(v,in,n);return v;}
 bool Probe(unsigned p,bool)override{return At(p,1);}
 void Error(unsigned n)override{error=n;}
 void Fault(const char *s)override{fprintf(stderr,"fault: %s\n",s);abort();}
 bool AllocateDib(unsigned,Gdi::DibLease &)override{return false;}
 void Header(unsigned depth,unsigned width,int height){
  const unsigned header[10]={40,width,unsigned(height),1|(depth<<16)};memcpy(data,header,sizeof header);
 }
};
static unsigned Call(Memory &m,const char *name,std::initializer_list<unsigned> values){unsigned a[13]{},i=0;for(unsigned n:values)a[i++]=n;return Gdi::IsStretchApi(name)?Gdi::StretchApi(name,a,m):Gdi::DibApi(name,a,m);}
int main(){
#ifdef NEO98_RUNTIME_CONTENT
 if(!RunnerWindowsData::LoadWithFonts())return 1;
#endif
 using namespace Gdi;static Memory m;
 // A clip region shows the same pixels as the whole picture does there.
 {
  static unsigned full[64*64],part[64*64];
  const unsigned whole_dc=CreateSurfaceDC({reinterpret_cast<unsigned char*>(full),64,64,256,32});
  unsigned seed=1;const auto pick=[&](unsigned n){seed=seed*1103515245u+12345u;return (seed>>16)%n;};
  for(unsigned i=0;i<sizeof m.data-0x1000;++i)m.data[0x1000+i]=(unsigned char)pick(256);
  unsigned sum=0;
  for(unsigned round=0;round<3000;++round){
   const unsigned depths[]={4,8,16,24,32},depth=depths[pick(5)];const int w=1+int(pick(90)),h=1+int(pick(90));
   m.Header(depth,unsigned(w),pick(2)?h:-h);
   for(unsigned i=0x28;i<0x428;++i)m.data[i]=(unsigned char)pick(256);
   const int sx=int(pick(unsigned(w))),sy=int(pick(unsigned(h))),sw=1+int(pick(unsigned(w-sx))),sh=1+int(pick(unsigned(h-sy)));
   const int x=int(pick(40))-10,y=int(pick(40))-10,dw=1+int(pick(80)),dh=1+int(pick(80));
   const unsigned mode=1+pick(3);
   memset(full,0x55,sizeof full);memset(part,0x55,sizeof part);
   const unsigned part_dc=CreateSurfaceDC({reinterpret_cast<unsigned char*>(part),64,64,256,32});CHECK(part_dc);
   RECT shown[4];const unsigned count=1+pick(4);
   bool seen[64*64]{};
   for(auto &rect:shown){
    const int l=int(pick(64)),t=int(pick(64)),r=l+1+int(pick(unsigned(64-l))),b=t+1+int(pick(unsigned(64-t)));
    if(&rect>=shown+count)break;
    rect={l,t,r,b};
    for(int v=t;v<b;++v)for(int u=l;u<r;++u)seen[v*64+u]=true;
   }
   CHECK(IntersectVisibleRegion(part_dc,shown,count));
   for(const unsigned dc:{whole_dc,part_dc}){Call(m,"SetStretchBltMode",{dc,mode});CHECK(Call(m,"StretchDIBits",{dc,unsigned(x),unsigned(y),unsigned(dw),unsigned(dh),unsigned(sx),unsigned(sy),unsigned(sw),unsigned(sh),0x11000,0x10000,0,SRCCOPY}));}
   for(const auto &picture:{full,part})for(unsigned i=0;i<64*64;++i)sum=(sum^picture[i])*16777619u;
   // DIBENG's own stretch, 32 bits onto 32, rounds anew at each clip as on Windows.
   if(depth!=32||(dw==sw&&dh==sh))for(unsigned i=0;i<64*64;++i)CHECK(!((part[i]^(seen[i]?full[i]:0x55555555u))&0xffffff));
   CHECK(DeleteDC(part_dc));
  }
  printf("pictures %08x\n",sum);
  CHECK(DeleteDC(whole_dc));
 }
 puts("STRETCH CLIP PASS");return 0;
}
