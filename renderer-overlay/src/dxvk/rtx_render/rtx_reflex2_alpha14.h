#pragma once
#include <stdexcept>
#include "rtx_reflex2_alpha13.h"

namespace dxvk { namespace reflex2_alpha14 {
namespace cam = reflex2_alpha06;
namespace ti = reflex2_alpha10;
using cam::Mat;
enum class Gate { Normal, CheckTurn, Projection, Geometry, Jump };
enum class Route : unsigned { Normal, Sweep, Old, Large, Reverse };

// The 8 degree rule still governs normal seed interpolation. Separate a
// possible horizontal turn from a teleport, projection change or roll.
inline Gate inspect(const Mat& prev,const Mat& frame,const Mat& oldP,const Mat& p,double& yaw) noexcept {
  yaw=0;
  for(unsigned i=0;i<16u;++i)
    if(!std::isfinite(p[i]) || !std::isfinite(oldP[i]) ||
       std::abs(double(p[i])-oldP[i])>0.02)return Gate::Projection;
  if(!cam::rigid(prev)||!cam::rigid(frame))return Gate::Geometry;
  const double dist=cam::length(cam::subtract(cam::center(frame),cam::center(prev)));
  if(!std::isfinite(dist)||dist>12.0)return Gate::Jump;
  double r[3][3]{};cam::Vec axis{};
  const double a=cam::relativeRotation(frame,prev,r,axis);
  if(!std::isfinite(a))return Gate::Geometry;
  if(a<=8.0*cam::rad)return Gate::Normal;
  if(a>24.0*cam::rad || std::abs(axis[1])<0.90 || std::abs(axis[2])>0.30)return Gate::Jump;
  yaw=axis[1]*a;
  return Gate::CheckTurn;
}

inline bool measuredGain(double g) noexcept {
  return std::isfinite(g) && std::abs(g)>=0.000035 && std::abs(g)<=0.00873;
}
// Require real consecutive game observations and raw input in the same
// direction. Never treat a new projection or an unmatched pose as a sweep.
template<class Stamp>
inline bool corroborated(const Stamp& prev,const Stamp& cur,uint32_t id,const Mat& oldView,
                         const Mat& frame,double yaw,double gain) noexcept {
  if(cur.id!=id || uint32_t(id-prev.id)!=1u || !cur.valid || !prev.valid ||
     !cur.sourceValid || !prev.sourceValid || !measuredGain(gain) || !std::isfinite(yaw))return false;
  double d=0,u=0;
  if(!cam::aligned(prev.source,oldView,d,u)||!cam::aligned(cur.source,frame,d,u)||
     std::abs(cur.source.fov-prev.source.fov)>0.5 ||
     cam::length(cam::subtract(cur.source.origin,prev.source.origin))>12.0 ||
     cur.source.tick<prev.source.tick || cur.source.tick-prev.source.tick>120u)return false;
  const auto& a=prev.raw;const auto& b=cur.raw;
  if(ti::validate(a,b,b.tick)!=ti::Ready || b.tick<=a.tick ||
     !ti::fresh(b.tick,b.lastEvent,ti::ms(40)))return false;
  const double dx=double(b.x)-double(a.x),dy=double(b.y)-double(a.y);
  const double observed=dx*gain;
  return std::abs(dx)>=3 && std::abs(dx)>=2.0*std::abs(dy) &&
    observed*yaw>0 && std::abs(observed-yaw)<=0.60*std::abs(yaw);
}
// Select the newest uninterrupted part of a stroke, never the displacement
// of a stale camera. All points must belong to the same foreground epoch.
// The older anchor is used only to exclude already-consumed events.
inline Route recentYaw(const reflex2_alpha11::Feed& feed,const ti::RawSample& base,
                       uint64_t now,double gain,bool sweep,double& out) noexcept {
  out=0;
  const auto& cur=feed.latest;
  const auto reason=ti::validate(base,cur,now);
  if((reason!=ti::Ready && reason!=ti::StaleBase) || !measuredGain(gain) ||
     !ti::fresh(now,base.tick,ti::ms(150)) || !ti::fresh(now,cur.tick,ti::ms(12)) ||
     !ti::fresh(now,cur.lastEvent,ti::ms(12)) || cur.lastEvent>cur.tick ||
     cur.lastEvent<=base.tick || cur.events<=base.events ||
     feed.protocol!=reflex2_alpha11::ipcMagic || !feed.since || feed.since>base.tick ||
     feed.count<2 || feed.count>64 || feed.next>=64)return Route::Normal;
  const double full=(double(cur.x)-double(base.x))*gain;
  unsigned used=0;
  double dx=0,dy=0;
  uint64_t stamp=cur.lastEvent,event=cur.events;
  for(unsigned j=0;j<feed.count;++j){
    const auto& p=feed.points[(feed.next+63u-j)%64u];
    if(!j && (p.event!=cur.events || p.at!=cur.lastEvent || p.x!=cur.x || p.y!=cur.y))return Route::Normal;
    if(p.at<=base.tick || p.event<=base.events || p.at>stamp || cur.lastEvent-p.at>ti::ms(16))break;
    if(j && (p.event>=event || p.at==stamp))return Route::Normal;
    const auto& prior=feed.points[(feed.next+62u-j)%64u];
    const bool hasPrior=j+1u<feed.count && prior.event>=base.events && prior.at>=base.tick;
    if(!hasPrior && p.event!=base.events+1u)break;
    if(hasPrior && (prior.at>=p.at || prior.event>=p.event || p.at-prior.at>ti::ms(12)))break;
    const double vx=double(p.x)-double(hasPrior?prior.x:base.x);
    const double vy=double(p.y)-double(hasPrior?prior.y:base.y);
    if(vx*dx<0)break;
    if(vx!=0)++used;
    dx+=vx;dy+=vy;stamp=p.at;event=p.event;
  }
  if(used<2 || std::abs(dx)<2 || std::abs(dx)<2.0*std::abs(dy))return Route::Normal;
  const double v=dx*gain;
  if(!std::isfinite(v) || std::abs(v)<0.025*cam::rad || std::abs(v)>12.0*cam::rad)return Route::Normal;
  Route route=Route::Normal;
  if(sweep)route=Route::Sweep;
  else if(reason==ti::StaleBase)route=Route::Old;
  else if(v*full<0 && std::abs(v)>=0.10*cam::rad)route=Route::Reverse;
  else if(std::abs(full)>12.0*cam::rad)route=Route::Large;
  if(route!=Route::Normal)out=v;
  return route;
}
// Generated pictures use an estimated rotational seed. Neither the full
// old camera delta nor the entire generated-to-real gap is added to raw yaw.
inline bool seedAt(const Mat& prev,const Mat& frame,double t,Mat& seed) noexcept {
  if(!cam::rigid(prev)||!cam::rigid(frame)||!std::isfinite(t)||t<=0||t>1)return false;
  double r[3][3]{};cam::Vec axis{};
  const double a=cam::relativeRotation(frame,prev,r,axis);
  auto pos=cam::center(prev);const auto diff=cam::subtract(cam::center(frame),pos);
  if(!std::isfinite(a)||a>24.0*cam::rad || cam::length(diff)>12.0)return false;
  for(unsigned j=0;j<3;++j)pos[j]+=t*diff[j];
  return reflex2_alpha09::rotateAt(prev,axis,t*a,pos,seed);
}
}} // dxvk::reflex2_alpha14
