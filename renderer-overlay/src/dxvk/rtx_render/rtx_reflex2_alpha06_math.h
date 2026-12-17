// Alpha06: pure Source camera math, independent of Windows and Vulkan.
// Source coordinates: right, up, negative forward (right-handed view).
#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace dxvk { namespace reflex2_alpha06 {
using Mat=std::array<float,16>;
using Vec=std::array<double,3>;
constexpr double rad=3.14159265358979323846/180.0;
struct Sample {
  Vec origin{}, angles{}, inputAngles{};
  double fov=0;
  uint64_t tick=0;
};
inline double length(const Vec& v) noexcept {
  return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
}
inline Vec subtract(const Vec& a,const Vec& b) noexcept {
  return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};
}
inline bool finite(const Vec& v) noexcept {
  for(auto x:v)if(!std::isfinite(x))return false;
  return true;
}
inline bool valid(const Sample& p) noexcept {
  if(!finite(p.origin)||!finite(p.angles)||!finite(p.inputAngles)||
     !std::isfinite(p.fov)||p.fov<20||p.fov>170)return false;
  for(auto x:p.origin)if(std::abs(x)>1000000)return false;
  for(auto x:p.angles)if(std::abs(x)>10000)return false;
  for(auto x:p.inputAngles)if(std::abs(x)>10000)return false;
  return true;
}
inline Vec center(const Mat& m) noexcept {
  Vec p{};
  for(unsigned col=0;col<3;++col)
    for(unsigned row=0;row<3;++row)p[col]-=double(m[4*col+row])*m[12+row];
  return p;
}
inline bool rigid(const Mat& m) noexcept {
  for(float x:m)if(!std::isfinite(x))return false;
  if(std::abs(m[3])+std::abs(m[7])+std::abs(m[11])+std::abs(m[15]-1)>0.005)return false;
  for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
    double d=0;
    for(unsigned k=0;k<3;++k)d+=double(m[4*i+k])*m[4*j+k];
    if(std::abs(d-(i==j?1.0:0.0))>0.003)return false;
  }
  const double det=m[0]*(double(m[5])*m[10]-double(m[9])*m[6])-
    m[4]*(double(m[1])*m[10]-double(m[9])*m[2])+
    m[8]*(double(m[1])*m[6]-double(m[5])*m[2]);
  return std::abs(det-1.0)<0.005;
}
inline Mat view(const Sample& p) noexcept {
  const double sp=std::sin(p.angles[0]*rad),cp=std::cos(p.angles[0]*rad);
  const double sy=std::sin(p.angles[1]*rad),cy=std::cos(p.angles[1]*rad);
  const double sr=std::sin(p.angles[2]*rad),cr=std::cos(p.angles[2]*rad);
  const double r[3][3]={{-sr*sp*cy+cr*sy,-sr*sp*sy-cr*cy,-sr*cp},
    {cr*sp*cy+sr*sy,cr*sp*sy-sr*cy,cr*cp},{-cp*cy,-cp*sy,sp}};
  Mat m{};m[15]=1;
  for(unsigned row=0;row<3;++row){
    double t=0;
    for(unsigned col=0;col<3;++col){
      m[4*col+row]=float(r[row][col]);t-=r[row][col]*p.origin[col];
    }
    m[12+row]=float(t);
  }
  return m;
}
inline double relativeRotation(const Mat& a,const Mat& b,double (&r)[3][3],Vec& axis) noexcept {
  for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
    r[i][j]=0;
    for(unsigned k=0;k<3;++k)r[i][j]+=double(a[4*k+i])*b[4*k+j];
  }
  axis={r[2][1]-r[1][2],r[0][2]-r[2][0],r[1][0]-r[0][1]};
  const double n=length(axis);
  const double angle=std::atan2(n*0.5,std::clamp((r[0][0]+r[1][1]+r[2][2]-1)*0.5,-1.0,1.0));
  if(n>1e-9)for(auto& x:axis)x/=n;
  else axis={1,0,0};
  return angle;
}
inline bool aligned(const Sample& p,const Mat& frame,double& deg,double& dist) noexcept {
  if(!valid(p)||!rigid(frame))return false;
  double r[3][3]{};Vec axis{};
  deg=relativeRotation(view(p),frame,r,axis)/rad;
  dist=length(subtract(p.origin,center(frame)));
  return std::isfinite(deg)&&std::isfinite(dist)&&deg<=1.25&&dist<=2.0;
}
// Only use a pair with a matching base pose and an unchanged FOV.
// Apply RELATIVE motion, not the absolute Source view, to preserve the
// rendered frame's exact camera and avoid jumps from small alignment error.
inline bool corrected(const Sample& base,const Sample& late,const Mat& frame,
                      bool translate,Mat& result,double& deg,double& units,double rotationLimit=1.25) noexcept {
  deg=units=0;
  double alignmentDeg=0,alignmentUnits=0;
  if(!aligned(base,frame,alignmentDeg,alignmentUnits)||!valid(late)||
     late.tick<base.tick||late.tick-base.tick>120||
     std::abs(late.fov-base.fov)>0.5)return false;
  Vec d=subtract(late.origin,base.origin),axis{};
  const double displacement=length(d);
  double relative[3][3]{};
  const double a=relativeRotation(view(late),view(base),relative,axis);
  // Reject large jumps and camera discontinuities (portals/cutscenes).
  if(!std::isfinite(a)||a>8*rad||!std::isfinite(displacement)||displacement>12.0)return false;
  // Use a conservative rotation bound and optional two-Source-unit translation.
  const double applied=std::min(a,std::clamp(rotationLimit,0.0,1.75)*rad);
  const double shift=translate?std::min(displacement,2.0):0.0;
  if(applied<0.04*rad&&shift<0.03)return false;
  const double scale=displacement>1e-9?shift/displacement:0;
  Vec pos=center(frame);
  for(unsigned k=0;k<3;++k)pos[k]+=d[k]*scale;
  const double x=axis[0],y=axis[1],z=axis[2],c=std::cos(applied),s=std::sin(applied),t=1-c;
  const double r[3][3]={{c+x*x*t,x*y*t-z*s,x*z*t+y*s},
    {y*x*t+z*s,c+y*y*t,y*z*t-x*s},{z*x*t-y*s,z*y*t+x*s,c+z*z*t}};
  result=frame;
  for(unsigned row=0;row<3;++row){
    double tr=0;
    for(unsigned col=0;col<3;++col){
      double v=0;
      for(unsigned k=0;k<3;++k)v+=r[row][k]*frame[4*col+k];
      result[4*col+row]=float(v);
      tr-=v*pos[col];
    }
    result[12+row]=float(tr);
  }
  if(!rigid(result))return false;
  deg=applied/rad;units=shift;
  return true;
}
// Alpha07: use the engine's view-angle change only when both endpoints
// agree with the main view. Compensate just the residual not already present
// in the late camera. Never add a second copy of the full mouse rotation.
inline double wrapDegrees(double angle) noexcept {return std::remainder(angle,360.0);}
inline bool inputAligned(const Sample& p,double limit) noexcept {
  if(!valid(p)||std::abs(p.angles[0])>88.0||std::abs(p.inputAngles[0])>88.0||
     std::abs(wrapDegrees(p.angles[2]))>0.75||std::abs(wrapDegrees(p.inputAngles[2]))>0.75)return false;
  return std::hypot(wrapDegrees(p.inputAngles[0]-p.angles[0]),
                    wrapDegrees(p.inputAngles[1]-p.angles[1]))<=limit;
}
inline bool correctedInput(const Sample& base,const Sample& late,const Mat& frame,
                           bool translate,Mat& result,double& deg,double& units) noexcept {
  if(!inputAligned(base,0.6)||!inputAligned(late,2.0)||late.tick<base.tick||
     late.tick-base.tick>100||std::abs(late.fov-base.fov)>0.25)return false;
  // Reject disagreement with the main view on large turns/teleports before
  // even considering the input angles. corrected() rechecks the transform.
  double r[3][3]{};Vec axis{};
  if(relativeRotation(view(late),view(base),r,axis)>6.0*rad||
     length(subtract(late.origin,base.origin))>8.0)return false;
  Vec residual{},cameraDelta{};
  for(unsigned k=0;k<2;++k){
    cameraDelta[k]=wrapDegrees(late.angles[k]-base.angles[k]);
    const double inputDelta=wrapDegrees(late.inputAngles[k]-base.inputAngles[k]);
    residual[k]=wrapDegrees(inputDelta-cameraDelta[k]);
  }
  const double mag=length(residual),motion=length(cameraDelta);
  if(!std::isfinite(mag)||mag<0.06||mag>1.5)return false;
  // Reject contradictory residuals during substantial main-camera motion;
  // a rapid reversal falls back to the actual main camera rather than guessing.
  if(motion>0.25 && (residual[0]*cameraDelta[0]+residual[1]*cameraDelta[1]) < -0.1*mag*motion)return false;
  Sample fused=late;
  const double gain=0.75*std::min(1.0,1.0/mag);
  for(unsigned k=0;k<2;++k)fused.angles[k]+=gain*residual[k];
  if(std::abs(fused.angles[0])>88.0)return false;
  return corrected(base,fused,frame,translate,result,deg,units,1.75);
}
// Alpha08: refuse abrupt intra-batch changes. The proposed pose must remain
// close to the last accepted target, with finite rigid transforms. Holding the
// old target on rejection preserves the earlier batch-coherent fallback.
inline bool lateStepAllowed(const Mat& current,const Mat& next,
                            double maxDegrees=0.45,double maxUnits=0.5) noexcept {
  if(!rigid(current)||!rigid(next))return false;
  double r[3][3]{};Vec axis{};
  const double turn=relativeRotation(next,current,r,axis)/rad;
  const double shift=length(subtract(center(next),center(current)));
  return std::isfinite(turn)&&std::isfinite(shift)&&turn<=maxDegrees&&shift<=maxUnits&&
         (turn>=0.025||shift>=0.025);
}
}} // namespace dxvk::reflex2_alpha06
