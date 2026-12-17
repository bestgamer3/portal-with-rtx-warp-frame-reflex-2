#pragma once
#include "rtx_reflex2_alpha12.h"
#include "rtx_reflex2_alpha09_math.h"

// Per-batch scheduling. All clocks are QPC microseconds. These are upper
// bounds for a stalled job, never requested delays on the successful path.
namespace dxvk { namespace reflex2_alpha13 {
constexpr uint64_t stockMax=64000u;
constexpr uint64_t postMax=64000u;
constexpr uint64_t ticketMax=32000u;
struct Window {
  uint64_t start=0,gpuReady=0;
  static uint64_t left(uint64_t base,uint64_t now,uint64_t limit) noexcept {
    if(!base||now<base||now-base>=limit)return 0;
    return limit-(now-base);
  }
  uint64_t stockNs(uint64_t now)const noexcept {
    return std::min<uint64_t>(4000u,left(start,now,stockMax))*1000u;
  }
  uint32_t ticketMs(uint64_t begin,uint64_t now)const noexcept {
    if(!gpuReady || begin<gpuReady || gpuReady<start)return 0;
    const auto rem=std::min(left(start,now,stockMax+postMax),
                    std::min(left(gpuReady,now,postMax),left(begin,now,ticketMax)));
    return static_cast<uint32_t>(std::min<uint64_t>(4u,(rem+999u)/1000u));
  }
};
// Poll in short, cancellable slices. Recurring timeouts do not reset the
// deadline. Pacer wake events are hints. The ticket is the actual condition.
enum class State { Ready, Deadline, Stopped, Error };
template<class Now,class Stop,class Wait>
inline State waitStock(Window& w,Now now,Stop stop,Wait wait){
  w.start=now();w.gpuReady=0;
  for(unsigned n=0;n<40u;++n){
    if(stop())return State::Stopped;
    const uint64_t slice=w.stockNs(now());
    if(!slice)return State::Deadline;
    auto r=wait(slice);
    if(r==State::Ready){w.gpuReady=now();return State::Ready;}
    if(r!=State::Deadline)return r;
  }
  return State::Deadline;
}
template<class Now,class Stop,class Ready,class Wait>
inline State waitPicture(const Window& w,Now now,Stop stop,Ready ready,Wait wait){
  const auto begin=now();
  for(unsigned n=0;n<64u;++n){
    if(stop())return State::Stopped;
    if(ready())return State::Ready;
    const uint32_t slice=w.ticketMs(begin,now());
    if(!slice)return ready()?State::Ready:State::Deadline;
    if(!wait(slice))return State::Error;
  }
  return ready()?State::Ready:State::Deadline;
}
// One calibrated axis may be live while the other is still learning.
// Use only a dominant, measured axis. Never infer sensitivity from the other.
inline reflex2_alpha10::Reason angular(double dx,double dy,bool yawOk,bool pitchOk,
    double yaw,double pitch,double& x,double& y,bool& single) noexcept {
  namespace t=reflex2_alpha10;
  single=false;
  auto result=t::angularDelta(dx,dy,yawOk,pitchOk,yaw,pitch,x,y);
  if(result!=t::Uncalibrated || yawOk==pitchOk)return result;
  if(yawOk && std::abs(dx)>=2*std::abs(dy))
    result=t::angularDelta(dx,0,true,false,yaw,0,x,y);
  else if(pitchOk && std::abs(dy)>=2*std::abs(dx))
    result=t::angularDelta(0,dy,false,true,0,pitch,x,y);
  single=result==t::Ready;
  return result;
}
// Keep original discontinuity checks. Only a fresh calibrated turn can
// use the wider angular limit. The same bound applies after interpolation.
inline double turnLimit(bool wide,double age) noexcept {
  return wide && age>=0.0 && age<=12.0 ? 4.0 : 2.5;
}
}} // namespace
