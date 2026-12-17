#pragma once
// Alpha10: QPC timestamps in microseconds, common timebase across processes.
// Timestamps are user-mode WM_INPUT receipt, NOT hardware event timestamps.
#include <cstdint>
#include <array>
#include <cmath>
#include <algorithm>
#include "rtx_reflex2_alpha02_input.h"
#ifdef _WIN32
#include <windows.h>
#endif
namespace dxvk { namespace reflex2_alpha10 {
using RawSample=reflex2_alpha02::RawSample;
constexpr uint32_t kMagic=0x52324139u;
constexpr uint64_t ms(uint64_t n) noexcept {return n*1000u;}
constexpr double toMs(uint64_t us) noexcept {return double(us)/1000.0;}
inline uint64_t ticksToUs(uint64_t ticks,uint64_t frequency) noexcept {
  if(!frequency)return 0;
  return ticks/frequency*1000000ull + uint64_t(double(ticks%frequency)*1000000.0/double(frequency));
}
#ifdef _WIN32
inline uint64_t nowUs() noexcept {
  static const uint64_t frequency=[](){LARGE_INTEGER f{};return QueryPerformanceFrequency(&f)&&f.QuadPart>0?uint64_t(f.QuadPart):uint64_t(0);}();
  LARGE_INTEGER t{};
  return frequency && QueryPerformanceCounter(&t) && t.QuadPart>=0 ? ticksToUs(uint64_t(t.QuadPart),frequency):0;
}
#endif
inline bool fresh(uint64_t now,uint64_t then,uint64_t maxUs) noexcept {
  return now && then && now>=then && now-then<=maxUs;
}
enum Reason : unsigned { Ready=0, NoStamp, NoFeed, Epoch, StaleBase, NoNewEvent, StaleEvent, Uncalibrated, Tiny, Large, Invalid, Count };
inline Reason validate(const RawSample& base,const RawSample& sample,uint64_t now) noexcept {
  if(base.magic!=kMagic||sample.magic!=kMagic||!base.active||!sample.active)return NoFeed;
  if(sample.epoch!=base.epoch)return Epoch;
  if(!fresh(now,base.tick,ms(100)) || sample.tick<base.tick)return StaleBase;
  if(sample.events<=base.events)return NoNewEvent;
  if(!fresh(now,sample.lastEvent,ms(100)) || sample.lastEvent<base.tick || sample.lastEvent>sample.tick)return StaleEvent;
  return Ready;
}
// Continuous cumulative-count history. Select a roughly 6 ms velocity baseline
// from observations in the SAME focus epoch. No raw input events are written to disk.
struct History {
  std::array<RawSample,32> data{};
  unsigned next=0,count=0;
  void clear() noexcept {next=count=0;}
  void push(const RawSample& s) noexcept {
    if(count){const auto& last=data[(next+data.size()-1)%data.size()];
      if(s.epoch!=last.epoch)clear();
      else if(s.events<=last.events || s.lastEvent<=last.lastEvent)return;
    }
    if(!s.lastEvent)return;
    data[next]=s;next=(next+1)%static_cast<unsigned>(data.size());count=std::min(unsigned(data.size()),count+1);
  }
  bool prior(const RawSample& s,RawSample& out) const noexcept {
    uint64_t best=UINT64_MAX;bool found=false;
    for(unsigned i=0;i<count;++i){const auto& p=data[i];
      if(p.epoch!=s.epoch || p.events>=s.events || !p.lastEvent || p.lastEvent>=s.lastEvent)continue;
      const uint64_t dt=s.lastEvent-p.lastEvent;
      if(dt<ms(1)||dt>ms(40))continue;
      const uint64_t distance=dt>=ms(6)?dt-ms(6):ms(6)-dt;
      if(distance<best){best=distance;out=p;found=true;}
    }
    return found;
  }
};
// Calibrated angular displacement from cumulative relative mouse counts.
// If one axis is uncalibrated, allow only minor cross-axis noise, not an
// arbitrary estimate of its gain. Keep previous safety limits.
inline Reason angularDelta(double dx,double dy,bool yawReady,bool pitchReady,double yaw,double pitch,double& x,double& y) noexcept {
  constexpr double rad=3.14159265358979323846/180.0;
  x=y=0;
  if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(yaw)||!std::isfinite(pitch))return Invalid;
  if((!yawReady&&std::abs(dx)>std::max(1.0,0.12*std::abs(dy))) ||
     (!pitchReady&&std::abs(dy)>std::max(1.0,0.12*std::abs(dx))))return Uncalibrated;
  x=pitchReady?dy*pitch:0;y=yawReady?dx*yaw:0;
  const double a=std::hypot(x,y);
  if(!std::isfinite(a))return Invalid;
  if(a<0.025*rad)return Tiny;
  if(a>12*rad)return Large;
  return Ready;
}
}} // namespace dxvk::reflex2_alpha10
