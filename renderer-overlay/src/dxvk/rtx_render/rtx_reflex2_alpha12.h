#pragma once
// Portal RTX implementation of short-window mouse prediction, inspired by
// chasmlol's FrameWarp notes (see REFERENCES_ALPHA12.txt). No D3D12 dependency.
#include "rtx_reflex2_alpha11.h"
namespace dxvk { namespace reflex2_alpha12 {
namespace t10=reflex2_alpha10;
namespace t11=reflex2_alpha11;
constexpr double deg12=3.14159265358979323846/180.0;

// One short rolling history per generated position and one for the real picture.
// Only previously completed GPU work is observed. There is no query wait here.
struct Budget {
  std::array<uint32_t,9> time{};
  uint64_t at=0;
  unsigned count=0,next=0;
  bool observe(uint64_t selectUs,uint64_t endUs) noexcept {
    if(!selectUs||endUs<=selectUs||endUs-selectUs>160000u || endUs<=at)return false;
    if(at && endUs-at>500000u)count=next=0;
    time[next]=uint32_t(endUs-selectUs);at=endUs;
    next=(next+1u)%9u;count=std::min(count+1u,9u);return true;
  }
  uint32_t estimate(uint64_t now,bool upper=false) const noexcept {
    if(count<4||!t10::fresh(now,at,500000u))return 0;
    auto data=time;
    for(unsigned i=1;i<count;++i){
      const auto v=data[i];unsigned j=i;
      while(j && data[j-1]>v){data[j]=data[j-1];--j;}
      data[j]=v;
    }
    return data[upper?(count*3u/4u):(count-1u)/2u];
  }
  // Alpha16: the GPU can take tens of milliseconds to reach a submitted warp.
  // Its *completion* delay, not the ~0.5ms GPU command span, is the lead we need.
  // Keep 1.7ms until >=4 valid measurements; cap at 28ms so the stock
  // 32ms late-picture ticket timeout and present queue ownership remain intact.
  // Early dispatch trades some sampling freshness for a chance to finish
  // before the existing presentation target. It does not bypass the pacer.
  uint32_t wakeUs(uint64_t now) const noexcept {
    const auto t=estimate(now,true);
    return t?std::clamp(t+1200u,1700u,28000u):1700u;
  }
};
// A stationary camera can be published just after the first mouse reports
// of a new turn. On that one frame only, recover a previously quiet prefix.
// Call only after verifying consecutive matching Source poses and stable FOV.
inline bool onset(const t11::Feed& feed,const t10::RawSample& prev,uint64_t now,
                  double rotation,double yawGain,double pitchGain,t10::RawSample& anchor) noexcept {
  const auto& cur=feed.latest;
  if(now<=8000u||!cur.active||!prev.active||prev.magic!=t10::kMagic||cur.magic!=prev.magic||
     prev.epoch!=cur.epoch||cur.events<=prev.events||!t10::fresh(now,prev.tick,55000u)||
     !t10::fresh(now,cur.lastEvent,8000u)||cur.lastEvent<=prev.tick||
     (prev.lastEvent && (prev.lastEvent>now||now-prev.lastEvent<35000u))||
     !std::isfinite(rotation)||rotation<0||rotation>0.005*deg12)return false;
  t10::RawSample candidate{};
  if(!feed.at(now-8000u,candidate)||candidate.events!=prev.events||
     candidate.x!=prev.x||candidate.y!=prev.y)return false;
  double x=0,y=0;
  if(t10::angularDelta(double(cur.x)-double(prev.x),double(cur.y)-double(prev.y),
       yawGain!=0,pitchGain!=0,yawGain,pitchGain,x,y)!=t10::Ready||
       std::hypot(x,y)>1.0*deg12)return false;
  anchor=candidate;return true;
}
struct Prediction {
  double pitch=0,yaw=0,leadMs=0;
  bool measured=false;
  bool moved()const noexcept{return pitch!=0||yaw!=0;}
};
// Keep an orthogonal twitch or a vertical reversal from disabling yaw.
// Require the short and long windows to agree. Limit prediction when slowing.
inline double axisLead(double net,double recent,double tail,double windowMs,double tailMs,double leadMs) noexcept {
  if(!std::isfinite(net)||!std::isfinite(recent)||!std::isfinite(tail)||
     recent*net<=0 || tail*recent<=0 || std::abs(recent)>6*deg12 ||
     std::abs(tail)>4*deg12 || windowMs<3 || tailMs<1 || leadMs<=0)return 0;
  const double speed=std::min(std::abs(recent)/windowMs,std::abs(tail)/tailMs);
  return std::copysign(std::min(std::abs(net),speed*leadMs),recent);
}
inline Prediction predict(const t11::Feed& feed,const Budget& budget,uint64_t now,
    double pitch,double yaw,double pitchGain,double yawGain,double fraction) noexcept {
  Prediction result{};
  const auto& cur=feed.latest;
  if(cur.active!=1 || cur.magic!=t10::kMagic || !t10::fresh(now,cur.lastEvent,6000u) ||
     !std::isfinite(fraction)||fraction<=0 || cur.lastEvent<=5000u)return result;
  t10::RawSample back{},tail{};
  if(!feed.at(cur.lastEvent-5000u,back)||!feed.at(cur.lastEvent-2000u,tail)||
     !back.lastEvent||tail.lastEvent<back.lastEvent||tail.lastEvent>=cur.lastEvent||
     cur.lastEvent-back.lastEvent>11000u || cur.events<=tail.events ||feed.count<3u)return result;
  // At 125 Hz both lookbacks can select the same bucket. Require the
  // preceding independent report as evidence for direction in that case.
  if(tail.events==back.events){
    if(cur.lastEvent-tail.lastEvent<4000u || tail.lastEvent<=1000u ||
       !feed.at(tail.lastEvent-1000u,back) || !back.lastEvent ||
       back.lastEvent>=tail.lastEvent || tail.lastEvent-back.lastEvent>11000u)return result;
  }
  if(tail.events<=back.events||cur.lastEvent-tail.lastEvent>11000u)return result;
  // Most recent independent bucket detects even a one-report direction change.
  const auto& before=feed.points[(feed.next+62u)%64u];
  if(!before.at||before.at>=cur.lastEvent||before.event>=cur.events)return result;
  const auto cost=budget.estimate(now);
  const double age=t10::toMs(now-cur.lastEvent);
  const double fade=std::clamp((6.0-age)/3.5,0.0,1.0);
  const double dt=t10::toMs(cur.lastEvent-back.lastEvent),dtTail=t10::toMs(cur.lastEvent-tail.lastEvent);
  const double lead=std::min(12.0,(cost?t10::toMs(cost):6.0)+age)*std::min(1.0,fraction)*fade;
  const auto axis=[&](int64_t c,int64_t b,int64_t t,int64_t p,double scale,double net){
    if((double(c)-double(p))*scale*net<0)return 0.0;
    return axisLead(net,(double(c)-double(b))*scale,(double(c)-double(t))*scale,dt,dtTail,lead);
  };
  result.yaw=axis(cur.x,back.x,tail.x,before.x,yawGain,yaw);
  result.pitch=axis(cur.y,back.y,tail.y,before.y,pitchGain,pitch);
  const double extra=std::hypot(result.pitch,result.yaw);
  if(extra>0.75*deg12){const double k=0.75*deg12/extra;result.pitch*=k;result.yaw*=k;}
  result.leadMs=lead;result.measured=cost!=0;
  return result;
}
}} // namespace
