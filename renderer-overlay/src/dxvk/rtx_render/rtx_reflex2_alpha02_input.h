#pragma once
// Shared between the separate mouse-only helper and the renderer. No input
// injection, keyboard recording, global hooks, or raw event log.
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace dxvk { namespace reflex2_alpha02 {
constexpr uint32_t kRawMagic=0x52324132u;
struct RawSample {
  uint32_t magic=kRawMagic, active=0;
  uint64_t epoch=0, tick=0, events=0, lastEvent=0;
  int64_t x=0,y=0;
};
static_assert(sizeof(RawSample)==56,"Alpha02 mouse IPC layout");
// A conservative, signed estimate of camera radians per relative mouse count.
// Reject abrupt changes and require multiple consistent observations.
struct Gain {
  double value=0;
  unsigned confidence=0;
  bool ready() const {return confidence>=5;}
  void learn(double radians,double counts) {
    if(std::abs(counts)<3 || !std::isfinite(radians))return;
    const double v=radians/counts, mag=std::abs(v);
    if(mag<0.000035 || mag>0.00873)return;
    if(!confidence || value*v<=0 || mag>std::abs(value)*2.5 || mag<std::abs(value)*0.4) {
      value=v;confidence=1;return;
    }
    value=0.8*value+0.2*v;
    if(confidence<20)++confidence;
  }
};
}} // namespace dxvk::reflex2_alpha02
