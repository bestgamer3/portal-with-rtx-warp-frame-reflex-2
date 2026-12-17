#pragma once
// Shared, platform-neutral input and timing math. No hardware timestamp claims.
#include "rtx_reflex2_alpha10_input.h"
#include <limits>
namespace dxvk { namespace reflex2_alpha11 {
namespace time10 = reflex2_alpha10;
using time10::RawSample;
constexpr uint32_t ipcMagic=0x52324142u;
constexpr unsigned candidates=13;
struct Point {
  uint64_t event=0, at=0;
  int64_t x=0,y=0;
};
// Up to 64 one-millisecond bins. A bin contains the last cumulative sample.
// Same mutex as the header. Drop the entire history on a focus transition.
struct Feed {
  RawSample latest{};
  uint32_t protocol=ipcMagic,next=0,count=0,reserved=0;
  uint64_t since=0;
  std::array<Point,64> points{};
  void store(const RawSample& s) noexcept {
    if(!since||latest.epoch!=s.epoch||!s.active||s.tick<latest.tick){
      count=next=0;since=s.tick;points={};
    }
    latest=s;
    if(!s.active||!s.lastEvent||!s.events)return;
    const unsigned last=(next+63u)%64u;
    if(count && points[last].event==s.events)return;
    const bool coalesce=count && points[last].at/1000u==s.lastEvent/1000u;
    points[coalesce?last:next]={s.events,s.lastEvent,s.x,s.y};
    if(!coalesce){next=(next+1u)%64u;count=std::min(64u,count+1u);}
  }
  bool at(uint64_t cutoff,RawSample& out) const noexcept {
    if(protocol!=ipcMagic||!latest.active||!since||cutoff<since||count>64u||next>=64u)return false;
    out=latest;out.tick=cutoff;
    for(unsigned j=0;j<count;++j){
      const Point& p=points[(next+63u-j)%64u];
      if(p.at<=cutoff){
        out.x=p.x;out.y=p.y;out.events=p.event;out.lastEvent=p.at;
        return true;
      }
    }
    if(count==64u || (count && points[0].event!=1))return false;
    out.x=out.y=0;out.events=out.lastEvent=0;return true;
  }
};
static_assert(sizeof(Feed)==2128,"Alpha11 IPC layout changed");
struct AxisFit {
  double aa=0,ac=0,cc=0;
  unsigned moving=0;
  void add(double angle,double counts) noexcept {
    aa+=angle*angle;ac+=angle*counts;cc+=counts*counts;
    if(std::abs(counts)>=3 && std::abs(angle)>0.00045)++moving;
  }
  bool useful() const noexcept {
    return moving>=4 && aa>1e-5 && cc>32 && std::isfinite(ac) &&
      std::abs(ac/cc)>=0.000035 && std::abs(ac/cc)<=0.00873;
  }
  double quality() const noexcept {return useful()?std::clamp(ac*ac/(aa*cc),0.0,1.0):0;}
};
// Fit a common camera sampling offset against successive observed rotations.
// Only use nonzero offsets if a recent window decisively beats zero lag.
// Pure steady motion cannot identify the offset and stays at zero by design.
struct Alignment {
  struct Frame {std::array<Point,candidates> counts{};double yaw=0,pitch=0;uint64_t time=0;};
  std::array<Frame,15> ring{};
  unsigned used=0,next=0,agree=0,chosen=0;
  uint64_t epoch=0;
  double yawGain=0,pitchGain=0;
  void clear() noexcept {used=next=agree=chosen=0;yawGain=pitchGain=0;epoch=0;}
  unsigned add(const Feed& feed,uint64_t now,double yaw,double pitch,RawSample& base) noexcept {
    if(!feed.latest.active||!std::isfinite(yaw)||!std::isfinite(pitch)||
       std::hypot(yaw,pitch)>0.13962634||now<24000u){clear();return 0;}
    if(epoch!=feed.latest.epoch || (used && !time10::fresh(now,ring[(next+14u)%15u].time,80000u)))clear();
    epoch=feed.latest.epoch;
    Frame f{};f.yaw=yaw;f.pitch=pitch;f.time=now;
    for(unsigned d=0;d<candidates;++d){
      RawSample v{};
      if(!feed.at(now-2000u*d,v)){clear();return 0;}
      f.counts[d]={v.events,v.lastEvent,v.x,v.y};
    }
    ring[next]=f;next=(next+1u)%15u;used=std::min(15u,used+1u);
    yawGain=pitchGain=0;
    if(used<8)return 0;
    double top=0,zero=0;unsigned best=0;
    AxisFit winY{},winP{};
    for(unsigned d=0;d<candidates;++d){
      AxisFit y{},p{};
      for(unsigned j=1;j<used;++j){
        const auto& b=ring[(next+15u-j)%15u];const auto& a=ring[(next+14u-j)%15u];
        y.add(b.yaw,double(b.counts[d].x)-double(a.counts[d].x));
        p.add(b.pitch,double(b.counts[d].y)-double(a.counts[d].y));
      }
      const double score=(y.quality()*y.aa+p.quality()*p.aa)/std::max(1e-12,y.aa+p.aa);
      if(!d)zero=score;
      if(score>top){top=score;best=d;winY=y;winP=p;}
    }
    if(top<0.86||top<zero+0.055||!best){agree=chosen=0;return 0;}
    agree=(chosen && std::abs(int(chosen)-int(best))<=1)?std::min(4u,agree+1u):1u;
    chosen=best;
    if(agree<3u)return 0;
    const auto& prior=ring[(next+13u)%15u].counts[chosen];
    const auto& cur=f.counts[chosen];
    const double dy=winY.quality()>=0.86?winY.ac/winY.cc:0;
    const double dp=winP.quality()>=0.86?winP.ac/winP.cc:0;
    const double error=std::hypot(dy*(double(cur.x)-double(prior.x))-yaw,dp*(double(cur.y)-double(prior.y))-pitch);
    if(error>0.0025+0.35*std::hypot(yaw,pitch))return 0;
    if(!feed.at(now-2000u*chosen,base))return 0;
    yawGain=dy;pitchGain=dp;return 2u*chosen;
  }
};
struct Window {
  uint64_t start=0;
  // One budget across the whole batch, including the first fence wait.
  uint32_t remainingMs(uint64_t now) const noexcept {
    if(!start||now<start||now-start>=32000u)return 0;
    return static_cast<uint32_t>((32000u-(now-start))/1000u);
  }
};
// Relate a timestamp to the host QPC anchor. Handle wrap and reject clocks
// that cannot represent the calibration window or exceed the error bound.
inline uint64_t gpuUs(uint64_t stamp,uint64_t anchorGpu,uint64_t anchorUs,
                      double period,unsigned bits,uint64_t deviationNs) noexcept {
  if(bits<36||bits>64||!anchorUs||!std::isfinite(period)||period<=0||
     period>10000||deviationNs>250000u)return 0;
  const uint64_t mask=UINT64_MAX>>(64u-bits);
  const uint64_t fwd=(stamp-anchorGpu)&mask,back=(anchorGpu-stamp)&mask;
  const double delta=double(std::min(fwd,back))*period/1000.0;
  if(delta>750000.0||delta>=double(anchorUs)||std::ldexp(period,int(bits)-1)<750000000.0)return 0;
  const auto us=static_cast<uint64_t>(delta+0.5);
  return fwd<=back?anchorUs+us:anchorUs-us;
}
// Raster complement of at most four fixed HUD rectangles. Disjoint horizontal
// strips leave protected pixels of the acquired swapchain image untouched.
struct Box { uint32_t x,y,w,h; };
struct Regions {
  std::array<Box,45> spans{};
  unsigned count=0;
  Regions(uint32_t w,uint32_t h,const std::array<Box,4>& holes) noexcept {
    std::array<uint32_t,10> edges{};edges[0]=0;edges[1]=h;unsigned n=2;
    for(auto b:holes)if(b.h && b.w){edges[n++]=b.y;edges[n++]=b.y+b.h;}
    for(unsigned j=1;j<n;++j){
      const auto v=edges[j];unsigned i=j;
      while(i && edges[i-1]>v){edges[i]=edges[i-1];--i;}edges[i]=v;
    }
    for(unsigned j=1;j<n;++j){
      const uint32_t y=edges[j-1],end=edges[j];
      if(end<=y||end>h)continue;
      uint32_t x=0;
      while(x<w){
        uint32_t right=x,left=w;
        for(auto b:holes)if(b.w&&y>=b.y&&y-b.y<b.h){
          if(b.x<=x)right=std::max(right,b.x+b.w);
          else left=std::min(left,b.x);
        }
        if(right>x){x=right;continue;}
        spans[count++]={x,y,left-x,end-y};x=left;
      }
    }
  }
};
}} // dxvk::reflex2_alpha11
