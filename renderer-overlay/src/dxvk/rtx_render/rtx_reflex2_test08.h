// Test08B: one-shot generated-frame preview / optional present experiment.
// Included after the RTX Remix device, camera, and image-view declarations.
#pragma once
#include <mutex>
namespace dxvk { namespace reflex2_test08 {
struct Capture;
Capture* record(DxvkDevice* renderer, VkCommandBuffer cmd,
                const Rc<DxvkImageView>& color,
                const Rc<DxvkImageView>& depth,
                const Rc<DxvkImageView>& motion,
                const RtCamera& camera, uint32_t frameId, uint32_t interpolatedCount);
enum class FinishResult { Unchanged, Copied, QueueFailed };
FinishResult finish(Capture* capture, VkFence completedFence, bool submitted);
void onFgSuccess(uint32_t index);

// Test09A: persistent per-presenter state. Only the pose feed is shared with CS.
struct Continuous;
uint32_t wakeLead12(Continuous* state,unsigned picture);
Continuous* createContinuous(DxvkDevice* device, HWND window);
std::unique_lock<std::mutex> lockContinuous(Continuous* state);
void shutdownContinuousForDevice(DxvkDevice* device);
void destroyContinuous(Continuous* state);
void publishCamera(Continuous* state, const RtCamera& camera, uint32_t frameId);
bool recordContinuous(Continuous* state, DxvkDevice* renderer, VkCommandBuffer cmd,
                      const Rc<DxvkImageView>& color, const Rc<DxvkImageView>& depth,
                      const RtCamera& camera, uint32_t frameId, uint32_t generatedCount);
FinishResult finishContinuous(Continuous* state, VkFence completedFence, bool submitted,
                              const Rc<DxvkImageView>& color, uint32_t generatedIndex,
                              VkSemaphore firstPresentSignal = VK_NULL_HANDLE);
void onContinuousPresent(Continuous* state, uint32_t generatedIndex);
}} // namespace dxvk::reflex2_test08
