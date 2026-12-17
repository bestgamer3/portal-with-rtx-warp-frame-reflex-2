// Alpha03 HUD telemetry: no device objects, locks, readbacks, or extra GPU submits.
#pragma once
#include <atomic>
#include <cstdint>
#include <algorithm>
#include <chrono>
namespace dxvk { namespace alpha03hud {
// 0 = no active presenter, 1 = on, 2 = off, 3 = stopped.
inline std::atomic<int> warpState{0};
inline std::atomic<unsigned> lastWake13{0},lastFresh13{0},inBatchFresh13{0};
inline std::atomic<unsigned> coverage11{0},lastBatch11{0};
inline std::atomic<uint64_t> gpuAgeUs11{0},gpuAgeAt11{0};
inline std::atomic<uint64_t> leadAt12{0};
inline std::atomic<uint32_t> leadUs12{0},leadKind12{0};
inline std::atomic<bool> menu11{false};
inline std::atomic<bool> visible{false};
inline std::atomic<uint64_t> lastEnqueueUs{0}, lastEnqueueMs{0}, lastAcceptMs{0}, accepted{0};
// Alpha04: status describes the latest decision, not whether Warp is armed.
// 0=none, 1=idle, 2=GPU busy, 3=no usable pose, 4=submitted, 5=paused, 6=pose lock busy.
inline std::atomic<int> decision{0};
inline std::atomic<uint64_t> batchBusy{0};
inline std::atomic<uint64_t> lateRefreshAccepted{0},lateRefreshHeld{0};
inline std::atomic<int> sourceState{0}; // 0 waiting, 1 sampled/unmatched, 2 matched
inline std::atomic<uint64_t> sourceSubmitted{0},sourcePosition{0},inputSubmitted{0};
inline std::atomic<uint32_t> poolLimit{0};
inline std::atomic<uint64_t> busy{0}, idle{0}, noPose{0}, poseBusy{0}, rawAccepted{0};
inline std::atomic<uint64_t> rawAgeUs{0}, rawAgeAt{0};
inline std::atomic<unsigned> rawReason{2};
inline std::atomic<uint64_t> rawRejects{0};
inline std::atomic<uint32_t> queueCap{0},drawAheadPct{70};
inline std::atomic<bool> a09Enabled{false};
inline std::atomic<uint64_t> fenceAgeUs{0},fenceAgeAt{0};
inline uint64_t nowMs() noexcept {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count());
}
struct Panel { uint32_t x=0,y=0,w=0,h=0; };
inline Panel panel(uint32_t width,uint32_t height) noexcept {
  if(width<320||height<200)return {};
  const uint32_t w=std::min(316u,width/3),h=std::min(200u,height/3);
  return {width-w-8u,8u,w,h};
}
inline bool recent(uint64_t now,uint64_t then,uint64_t window=2000) noexcept {
  return then!=0 && now>=then && now-then<=window;
}
}} // dxvk::alpha03hud
