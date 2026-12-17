#pragma once
// Rotation-only inverse reprojection. Matrices are column-major (Remix convention).
#include "rtx_reflex2_alpha06_math.h"
#include <array>
#include <cmath>
namespace dxvk { namespace reflex2_alpha17 {
using reflex2_alpha06::Mat;
using M3=std::array<double,9>; // row major
using Push=std::array<float,12>; // 3 vec4 rows, std430 push constants
inline M3 mul(const M3& a,const M3& b) noexcept {
  M3 o{}; for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)o[i*3+j]+=a[i*3+k]*b[k*3+j];return o;
}
inline M3 transpose(const M3& a) noexcept {return {a[0],a[3],a[6],a[1],a[4],a[7],a[2],a[5],a[8]};}
inline M3 rotation(const Mat& a) noexcept {return {a[0],a[4],a[8],a[1],a[5],a[9],a[2],a[6],a[10]};}
inline bool inverse(const M3& a,M3& o) noexcept {
  o={a[4]*a[8]-a[5]*a[7],a[2]*a[7]-a[1]*a[8],a[1]*a[5]-a[2]*a[4],
     a[5]*a[6]-a[3]*a[8],a[0]*a[8]-a[2]*a[6],a[2]*a[3]-a[0]*a[5],
     a[3]*a[7]-a[4]*a[6],a[1]*a[6]-a[0]*a[7],a[0]*a[4]-a[1]*a[3]};
  const double d=a[0]*o[0]+a[1]*o[3]+a[2]*o[6];if(!std::isfinite(d)||std::abs(d)<1e-9)return false;
  for(auto& v:o){v/=d;if(!std::isfinite(v))return false;}return true;
}
inline bool projection(const Mat& p,M3& out) noexcept {
  for(auto v:p)if(!std::isfinite(v))return false;
  // Perspective only, no constant terms in x,y,w. Row z does not affect UV.
  if(std::abs(p[12])+std::abs(p[13])+std::abs(p[15])>1e-5)return false;
  out={p[0],p[4],p[8],p[1],p[5],p[9],p[3],p[7],p[11]};return true;
}
inline bool homography(const Mat& seed,const Mat& target,const Mat& seedP,const Mat& targetP,Push& push) noexcept {
  if(!reflex2_alpha06::rigid(seed)||!reflex2_alpha06::rigid(target))return false;
  M3 a{},b{},bi{};if(!projection(seedP,a)||!projection(targetP,b)||!inverse(b,bi))return false;
  // H = P_seed R_seed R_target^T P_target^-1. No translation or depth.
  const auto h=mul(mul(mul(a,rotation(seed)),transpose(rotation(target))),bi);
  for(int i=0;i<3;++i)for(int j=0;j<3;++j){if(!std::isfinite(h[i*3+j])||std::abs(h[i*3+j])>100)return false;push[i*4+j]=float(h[i*3+j]);}
  return true;
}
inline bool absoluteTarget(const reflex2_alpha06::Sample& anchor,const Mat& anchorView,
 double dx,double dy,double yawDegPerCount,double pitchDegPerCount,Mat& target) noexcept {
  using namespace reflex2_alpha06;
  if(!valid(anchor)||!rigid(anchorView)||!std::isfinite(dx)||!std::isfinite(dy)||
     !std::isfinite(yawDegPerCount)||!std::isfinite(pitchDegPerCount)||
     std::abs(yawDegPerCount)>0.5||std::abs(pitchDegPerCount)>0.5||
     std::abs(anchor.angles[2])>0.75)return false;
  const double yaw=dx*yawDegPerCount,pitch=dy*pitchDegPerCount;
  if(!std::isfinite(yaw)||!std::isfinite(pitch)||std::hypot(yaw,pitch)>30)return false;
  auto pose=anchor;pose.angles[0]=std::clamp(anchor.angles[0]+pitch,-89.0,89.0);
  pose.angles[1]=wrapDegrees(anchor.angles[1]+yaw);
  const auto rel=mul(rotation(view(pose)),transpose(rotation(view(anchor))));
  const auto r=mul(rel,rotation(anchorView));const auto pos=center(anchorView);target=anchorView;
  for(int i=0;i<3;++i){double t=0;for(int j=0;j<3;++j){target[j*4+i]=float(r[i*3+j]);t-=r[i*3+j]*pos[j];}target[12+i]=float(t);}
  return rigid(target);
}
}} // namespace
