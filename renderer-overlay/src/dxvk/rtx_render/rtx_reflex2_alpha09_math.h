// Independent Vulkan adaptation of the behavior documented by
// https://github.com/chasmlol/reflex2-framewarp-reshade (chasmlol, MIT).
// No upstream C++ or runtime binaries copied. Pure, testable camera math.
#pragma once
#include "rtx_reflex2_alpha06_math.h"
namespace dxvk { namespace reflex2_alpha09 {
using namespace reflex2_alpha06;
inline bool rotateAt(const Mat& ref,const Vec& axis,double radians,const Vec& pos,Mat& out) noexcept {
  if(!rigid(ref)||!finite(axis)||!finite(pos)||!std::isfinite(radians))return false;
  const double x=axis[0],y=axis[1],z=axis[2],c=std::cos(radians),s=std::sin(radians),t=1-c;
  const double r[3][3]={{c+x*x*t,x*y*t-z*s,x*z*t+y*s},{y*x*t+z*s,c+y*y*t,y*z*t-x*s},{z*x*t-y*s,z*y*t+x*s,c+z*z*t}};
  out=ref;
  for(unsigned i=0;i<3;++i){
    double tr=0;
    for(unsigned j=0;j<3;++j){
      double v=0;
      for(unsigned k=0;k<3;++k)v+=r[i][k]*ref[4*j+k];
      out[4*j+i]=float(v);tr-=v*pos[j];
    }
    out[12+i]=float(tr);
  }
  return rigid(out);
}
// Generated pictures are assumed to be uniformly spaced from previous to current.
// Their actual provider-internal cameras/depth are not available. Reject jumps.
inline bool interpolate(const Mat& previous,const Mat& current,double fraction,Mat& result) noexcept {
  if(!rigid(previous)||!rigid(current)||!std::isfinite(fraction)||fraction<0||fraction>1)return false;
  double r[3][3]{};Vec axis{};const double a=relativeRotation(current,previous,r,axis);
  const auto from=center(previous),to=center(current);const auto delta=subtract(to,from);
  if(!std::isfinite(a)||a>8*rad||length(delta)>12.0)return false;
  Vec p=from;for(unsigned i=0;i<3;++i)p[i]+=fraction*delta[i];
  return rotateAt(previous,axis,a*fraction,p,result);
}
inline bool limitTarget(const Mat& seed,const Mat& desired,bool move,Mat& result,double& degrees,double& units,double maxDegrees=2.5) noexcept {
  degrees=units=0;
  if(!rigid(seed)||!rigid(desired))return false;
  double r[3][3]{};Vec axis{};const double a=relativeRotation(desired,seed,r,axis);
  auto p=center(seed);const auto d=subtract(center(desired),p);const double dist=length(d);
  if(!std::isfinite(a)||a>12*rad||!std::isfinite(dist)||dist>16)return false;
  const double applied=std::min(a,std::clamp(maxDegrees,2.5,4.0)*rad),shift=move?std::min(2.0,dist):0;
  for(unsigned i=0;i<3;++i)p[i]+=dist>1e-9?d[i]*(shift/dist):0;
  if(applied<0.025*rad&&shift<0.025)return false;
  degrees=applied/rad;units=shift;
  return rotateAt(seed,axis,applied,p,result);
}
// Short velocity extrapolation, not an assertion of measured display latency.
// dx/dy are radians over a recent sample interval. Never extrapolate reversal,
// stale input or an implausible spike. Extra prediction capped at 0.75 degrees.
inline void drawAhead(double& x,double& y,double dx,double dy,double intervalMs,double ageMs,double fraction,double horizonMs=6.0) noexcept {
  if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(dx)||!std::isfinite(dy)||
     !std::isfinite(intervalMs)||!std::isfinite(ageMs)||!std::isfinite(fraction)||!std::isfinite(horizonMs)||
     intervalMs<1||intervalMs>40||ageMs<0||ageMs>20||fraction<=0||horizonMs<=0)return;
  const double motion=std::hypot(x,y),recent=std::hypot(dx,dy);
  if(motion<0.025*rad||recent<0.005*rad||recent>8*rad||x*dx+y*dy<=0)return;
  double scale=std::clamp(fraction,0.0,1.0)*std::clamp(horizonMs,0.0,12.0)/intervalMs;
  scale=std::min(scale,0.75*rad/recent);x+=dx*scale;y+=dy*scale;
}
}} // namespace dxvk::reflex2_alpha09
