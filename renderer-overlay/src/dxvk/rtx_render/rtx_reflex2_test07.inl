// Portal RTX Reflex 2 / Test 07 - same initialized NGX context.
// Adapted from the locally validated Test 03/04 synthetic image probe.
// Included once by rtx_ngx_wrapper.cpp AFTER its NGX_CALL definition.
// No Init, Shutdown, new device, new instance, swapchain changes or FG DLL changes.
#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <initializer_list>

namespace dxvk { namespace reflex2_test07 {
constexpr uint32_t W=640, H=360;
constexpr unsigned Pairs=1;
constexpr int Shift=40;
constexpr VkDeviceSize Bytes=VkDeviceSize(W)*H*4;
constexpr auto Feature=static_cast<NVSDK_NGX_Feature>(15);

void vkCheck(VkResult r,const char* name) {
    if(r!=VK_SUCCESS) {
        Logger::err(str::format("[TEST07] ",name," VkResult=",int(r)));
        throw std::runtime_error(name);
    }
}
bool ngxCheck(NVSDK_NGX_Result r,const char* name) {
    Logger::info(str::format("[TEST07] ",name," NGX result=",static_cast<unsigned>(r)));
    return r==NVSDK_NGX_Result_Success;
}
struct Image { VkImage image{}; VkDeviceMemory memory{}; VkImageView view{}; NVSDK_NGX_Resource_VK resource{}; };
struct Buffer { VkBuffer buffer{}; VkDeviceMemory memory{}; };
struct Context {
    DxvkDevice* renderer{};
    VkDevice device{};
    VkPhysicalDevice physical{};
    VkCommandPool pool{};
    VkFence fence{};
    NVSDK_NGX_Parameter* params{};
    NVSDK_NGX_Handle* feature{};
    std::array<Image,4> images{};
    Buffer upload{},readback{};
    bool abandon=false;
    explicit Context(DxvkDevice* d):renderer(d),device(d->handle()),physical(d->adapter()->handle()) {}
    ~Context() {
        // All successfully submitted diagnostic work is fence-complete.
        // On a submit/wait failure, retain resources until device/process teardown;
        // destroying potentially in-flight resources would be unsafe.
        if(abandon) {
            Logger::err("[TEST07] GPU submission/wait failed; retaining private objects for process teardown. Quit the test.");
            return;
        }
        auto vk=renderer->vkd();
        if(pool) vk->vkDestroyCommandPool(device,pool,nullptr);
        if(fence) vk->vkDestroyFence(device,fence,nullptr);
        if(feature) ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_ReleaseFeature(feature)),"ReleaseFeature");
        if(params) ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_DestroyParameters(params)),"DestroyParameters");
        for(auto& a:images) {
            if(a.view) vk->vkDestroyImageView(device,a.view,nullptr);
            if(a.image) vk->vkDestroyImage(device,a.image,nullptr);
            if(a.memory) vk->vkFreeMemory(device,a.memory,nullptr);
        }
        for(auto* b:{&upload,&readback}) {
            if(b->buffer) vk->vkDestroyBuffer(device,b->buffer,nullptr);
            if(b->memory) vk->vkFreeMemory(device,b->memory,nullptr);
        }
    }
};
#define R207_IP(f) (c.renderer->adapter()->vki()->f)
#define R207_DP(f) (c.renderer->vkd()->f)
uint32_t memoryType(Context& c,uint32_t allowed,VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties mp{};
    R207_IP(vkGetPhysicalDeviceMemoryProperties)(c.physical,&mp);
    for(uint32_t i=0;i<mp.memoryTypeCount;++i)
        if((allowed & (1u<<i)) && (mp.memoryTypes[i].propertyFlags & flags)==flags) return i;
    throw std::runtime_error("No suitable Vulkan memory type");
}
void makeImage(Context& c,Image& a,VkFormat fmt,bool output,uint32_t width,uint32_t height,bool transferSrc) {
    VkFormatProperties fp{}; R207_IP(vkGetPhysicalDeviceFormatProperties)(c.physical,fmt,&fp);
    VkFormatFeatureFlags needed=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if(output) needed|=VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
    if(output||transferSrc) needed|=VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    if((fp.optimalTilingFeatures&needed)!=needed) throw std::runtime_error("Required optimal image format features unavailable");
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D; ci.format=fmt; ci.extent={width,height,1}; ci.mipLevels=1;ci.arrayLayers=1;
    ci.samples=VK_SAMPLE_COUNT_1_BIT; ci.tiling=VK_IMAGE_TILING_OPTIMAL;
    ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    if(output) ci.usage|=VK_IMAGE_USAGE_STORAGE_BIT;
    if(output||transferSrc) ci.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    vkCheck(R207_DP(vkCreateImage)(c.device,&ci,nullptr,&a.image),"vkCreateImage");
    VkMemoryRequirements mr{}; R207_DP(vkGetImageMemoryRequirements)(c.device,a.image,&mr);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ma.allocationSize=mr.size;
    ma.memoryTypeIndex=memoryType(c,mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkCheck(R207_DP(vkAllocateMemory)(c.device,&ma,nullptr,&a.memory),"vkAllocateMemory image");
    vkCheck(R207_DP(vkBindImageMemory)(c.device,a.image,a.memory,0),"vkBindImageMemory");
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=a.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=fmt;vi.subresourceRange=range;
    vkCheck(R207_DP(vkCreateImageView)(c.device,&vi,nullptr,&a.view),"vkCreateImageView");
    a.resource=NVSDK_NGX_Create_ImageView_Resource_VK(a.view,a.image,range,fmt,width,height,output);
}
void makeImage(Context& c,Image& a,VkFormat fmt,bool output) {makeImage(c,a,fmt,output,W,H,false);}
void makeBuffer(Context& c,Buffer& b,VkDeviceSize size,VkBufferUsageFlags usage) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=size;bi.usage=usage;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    vkCheck(R207_DP(vkCreateBuffer)(c.device,&bi,nullptr,&b.buffer),"vkCreateBuffer");
    VkMemoryRequirements mr{};R207_DP(vkGetBufferMemoryRequirements)(c.device,b.buffer,&mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=mr.size;
    ai.memoryTypeIndex=memoryType(c,mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkCheck(R207_DP(vkAllocateMemory)(c.device,&ai,nullptr,&b.memory),"vkAllocateMemory buffer");
    vkCheck(R207_DP(vkBindBufferMemory)(c.device,b.buffer,b.memory,0),"vkBindBufferMemory");
}
void transition(Context& c,VkCommandBuffer cmd,Image& a,VkImageLayout oldL,VkImageLayout newL,
                VkAccessFlags src,VkAccessFlags dst,VkPipelineStageFlags from,VkPipelineStageFlags to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=oldL;b.newLayout=newL;b.srcAccessMask=src;b.dstAccessMask=dst;
    b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=a.image;
    b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    R207_DP(vkCmdPipelineBarrier)(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
}
VkBufferImageCopy region(VkDeviceSize offset=0) {
    VkBufferImageCopy r{};r.bufferOffset=offset;r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};r.imageExtent={W,H,1};return r;
}
void submit(Context& c,VkQueue q,VkCommandBuffer cmd) {
    vkCheck(R207_DP(vkEndCommandBuffer)(cmd),"vkEndCommandBuffer");
    vkCheck(R207_DP(vkResetFences)(c.device,1,&c.fence),"vkResetFences");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount=1; si.pCommandBuffers=&cmd;
    // This is the dedicated DLFG queue, on its existing presentation worker.
    // The diagnostic never waits on a game semaphore or touches a game image.
    VkResult r=R207_DP(vkQueueSubmit)(q,1,&si,c.fence);
    if(r!=VK_SUCCESS) { c.abandon=true; vkCheck(r,"vkQueueSubmit"); }
    r=R207_DP(vkWaitForFences)(c.device,1,&c.fence,VK_TRUE,10000000000ULL);
    if(r!=VK_SUCCESS) { c.abandon=true; vkCheck(r,"vkWaitForFences"); }
}
void beginAgain(Context& c,VkCommandBuffer cmd) {
    vkCheck(R207_DP(vkResetCommandPool)(c.device,c.pool,0),"vkResetCommandPool");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkCheck(R207_DP(vkBeginCommandBuffer)(cmd,&bi),"vkBeginCommandBuffer");
}
std::vector<uint8_t> evaluate(Context& c,VkQueue queue,VkCommandBuffer cmd,bool rendered, unsigned frameId) {
    beginAgain(c,cmd);
    auto& out=c.images[2];
    transition(c,cmd,out,frameId==1?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        frameId==1?0:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
        frameId==1?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue sentinel{};sentinel.float32[0]=1;sentinel.float32[2]=1;sentinel.float32[3]=1;
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    R207_DP(vkCmdClearColorImage)(cmd,out.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&sentinel,1,&range);
    transition(c,cmd,out,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    // Experimental direct NGX parameter contract: see Warp Lab and NVIDIA's Vulkan sample.
    // Use actual NVSDK_NGX_Resource_VK wrappers, not raw VkImage handles.
    auto* p=c.params;
    p->Set("Latewarp.HudlessColor",static_cast<void*>(&c.images[0].resource));
    p->Set("Depth",static_cast<void*>(&c.images[1].resource));
    p->Set("Output",static_cast<void*>(&out.resource));
    for(const char* k:{"Latewarp.Backbuffer","Latewarp.UIColorAlpha","MotionVectors","Latewarp.NoWarpMask","Latewarp.MatrixBuffer"})p->Set(k,static_cast<void*>(nullptr));
    for(const char* k:{"Latewarp.HudlessColor","Latewarp.Depth","Latewarp.Output"}) {
        std::string s(k);p->Set((s+".Subrect.Base.X").c_str(),0u);p->Set((s+".Subrect.Base.Y").c_str(),0u);
        p->Set((s+".Subrect.Width").c_str(),W);p->Set((s+".Subrect.Height").c_str(),H);
    }
    std::array<float,16> prev={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    auto target=prev; if(!rendered)target[12]=2.0f*float(Shift)/float(W); // orthographic X translation, 40 pixels
    auto proj=prev;
    p->Set("Latewarp.WorldToViewMatrix",static_cast<void*>(target.data()));
    p->Set("Latewarp.ViewToClipMatrix",static_cast<void*>(proj.data()));
    p->Set("Latewarp.PrevRenderedWorldToViewMatrix",static_cast<void*>(prev.data()));
    p->Set("Latewarp.PrevRenderedViewToClipMatrix",static_cast<void*>(proj.data()));
    p->Set("Latewarp.DepthInverted",0u);p->Set("Latewarp.EvalFlags",0u);
    p->Set("Latewarp.UsePremultiplyUIAlpha",0u);p->Set("Latewarp.FrameID",frameId);
    p->Set("Latewarp.IsRenderedFrame",rendered?1u:0u);
    Logger::info(rendered?"[TEST07] baseline evaluation":"[TEST07] translated camera evaluation");
    if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_EvaluateFeature(cmd,c.feature,p,nullptr)),"EvaluateFeature")) throw std::runtime_error("Frame Warp EvaluateFeature failed");
    transition(c,cmd,out,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_MEMORY_WRITE_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    auto r=region();R207_DP(vkCmdCopyImageToBuffer)(cmd,out.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,c.readback.buffer,1,&r);
    VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=c.readback.buffer;b.offset=0;b.size=VK_WHOLE_SIZE;
    R207_DP(vkCmdPipelineBarrier)(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&b,0,nullptr);
    submit(c,queue,cmd);
    void* mapped=nullptr;vkCheck(R207_DP(vkMapMemory)(c.device,c.readback.memory,0,Bytes,0,&mapped),"vkMapMemory readback");
    std::vector<uint8_t> v(static_cast<size_t>(Bytes));std::memcpy(v.data(),mapped,v.size());R207_DP(vkUnmapMemory)(c.device,c.readback.memory);
    return v;
}
double mae(const std::vector<uint8_t>& a,const std::vector<uint8_t>& b,int shift,int margin) {
    double sum=0;uint64_t count=0;
    for(int y=margin;y<int(H)-margin;++y)for(int x=margin;x<int(W)-margin;++x) {
        int sx=x+shift;if(sx<0||sx>=int(W))continue;
        size_t i=(size_t(y)*W+x)*4,j=(size_t(y)*W+sx)*4;
        for(int k=0;k<3;++k){sum+=std::abs(int(a[i+k])-int(b[j+k]));++count;}
    }
    return count?sum/count:0;
}
int runImages(Context& c,VkQueue queue,VkCommandBuffer cmd) {
    makeImage(c,c.images[0],VK_FORMAT_R8G8B8A8_UNORM,false);
    // Raw 0..1 depth in a sampled R32 float color image (no stencil).
    makeImage(c,c.images[1],VK_FORMAT_R32_SFLOAT,false);
    makeImage(c,c.images[2],VK_FORMAT_R8G8B8A8_UNORM,true);
    makeBuffer(c,c.upload,Bytes*2,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    makeBuffer(c,c.readback,Bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    std::vector<uint8_t> input(static_cast<size_t>(Bytes));
    std::vector<float> depth(size_t(W)*H,0.5f);
    for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x){
        size_t i=(size_t(y)*W+x)*4;
        input[i]=uint8_t(30+((x/48)%2)*180);input[i+1]=uint8_t(20+((y/45)%2)*190);input[i+2]=uint8_t((x*255)/(W-1));input[i+3]=255;
    }
    // The synthetic image is verified in memory; no BMP file is required.
    void* mapped=nullptr;vkCheck(R207_DP(vkMapMemory)(c.device,c.upload.memory,0,Bytes*2,0,&mapped),"vkMapMemory upload");
    std::memcpy(mapped,input.data(),input.size());std::memcpy(static_cast<uint8_t*>(mapped)+Bytes,depth.data(),static_cast<size_t>(Bytes));R207_DP(vkUnmapMemory)(c.device,c.upload.memory);
    beginAgain(c,cmd);
    for(int i=0;i<2;++i){
        auto& a=c.images[i];transition(c,cmd,a,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        auto r=region(Bytes*i);R207_DP(vkCmdCopyBufferToImage)(cmd,c.upload.buffer,a.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r);
        transition(c,cmd,a,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }
    submit(c,queue,cmd);
    unsigned good=0;
    for(unsigned pair=0;pair<Pairs;++pair) {
        auto t0=std::chrono::steady_clock::now();
        const auto base=evaluate(c,queue,cmd,true,2*pair+1);
        const auto warp=evaluate(c,queue,cmd,false,2*pair+2);
        const double baseline=mae(base,input,0,0);
        const double same=mae(warp,input,0,64);
        const double minus=mae(warp,input,-Shift,64),plus=mae(warp,input,Shift,64);
        const bool pass=baseline<=2.0 && same>5.0 && minus<=2.0 && minus<same*0.5;
        good+=pass?1u:0u;
        auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
        Logger::info(str::format("[TEST07] PAIR=",pair+1,
                    " BASELINE_RGB_MAE=",baseline," WARP_RGB_MAE_UNSHIFTED=",same,
                    " WARP_RGB_MAE_MINUS40=",minus," WARP_RGB_MAE_PLUS40=",plus,
                    " WALL_MS_WITH_READBACK=",ms," RESULT=",pass?"PASS":"INCONCLUSIVE"));
    }
    return good==Pairs ? 0 : 8;
}

// Invoked only from NGXDLFGContext::evaluate AFTER successful DLSS-G evaluation.
// This tests separate private images on the same device/NGX context, not the
// current (unsubmitted) DLSS-G command buffer or generated output.
bool run(DxvkDevice* renderer) {
    if(!GetModuleHandleW(L"nvngx_latewarp.dll")) {
        Logger::warn("[TEST07] SKIP: Late Warp runtime not loaded by game NGX initialization");
        return false;
    }
    const auto& ext=renderer->extensions();
    if(!ext.nvxBinaryImport || !ext.nvxImageViewHandle ||
       !ext.khrBufferDeviceAddress || !ext.khrPushDescriptor) {
        Logger::warn("[TEST07] SKIP: required device extension not enabled");
        return false;
    }
    const auto& qs=renderer->queues();
    const auto& fg=qs.__DLFG_QUEUE;
    if(!fg.queueHandle || fg.queueHandle!=qs.present.queueHandle ||
        fg.queueHandle==qs.graphics.queueHandle ||
        fg.queueHandle==qs.transfer.queueHandle ||
        fg.queueHandle==qs.asyncCompute.queueHandle) {
        Logger::warn("[TEST07] SKIP: FG queue is not dedicated; no extra submission made");
        return false;
    }
    Context c(renderer);
    uint32_t n=0;
    R207_IP(vkGetPhysicalDeviceQueueFamilyProperties)(c.physical,&n,nullptr);
    std::vector<VkQueueFamilyProperties> qp(n);
    R207_IP(vkGetPhysicalDeviceQueueFamilyProperties)(c.physical,&n,qp.data());
    if(fg.queueFamily>=n || !(qp[fg.queueFamily].queueFlags&VK_QUEUE_COMPUTE_BIT)) {
        Logger::warn("[TEST07] SKIP: FG queue cannot execute compute");
        return false;
    }
    Logger::info(str::format("[TEST07] SAME_CONTEXT_BEGIN family=",fg.queueFamily,
                             " flags=",qp[fg.queueFamily].queueFlags,
                             " size=",W,"x",H," no NGX reinitialization"));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vkCheck(R207_DP(vkCreateFence)(c.device,&fi,nullptr,&c.fence),"vkCreateFence");
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex=fg.queueFamily;
    vkCheck(R207_DP(vkCreateCommandPool)(c.device,&pci,nullptr,&c.pool),"vkCreateCommandPool");
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool=c.pool; ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount=1;
    VkCommandBuffer cmd{};
    vkCheck(R207_DP(vkAllocateCommandBuffers)(c.device,&ai,&cmd),"vkAllocateCommandBuffers");
    if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_AllocateParameters(&c.params)),"AllocateParameters") || !c.params)
        return false;
    c.params->Set("Latewarp.Output.Width",W);
    c.params->Set("Latewarp.Output.Height",H);
    beginAgain(c,cmd);
    if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_CreateFeature1(c.device,cmd,Feature,c.params,&c.feature)),"CreateFeature1") || !c.feature)
        return false;
    submit(c,fg.queueHandle,cmd);
    Logger::info("[TEST07] SAME_CONTEXT_CREATE=PASS");
    return runImages(c,fg.queueHandle,cmd)==0;
}
void onFgSuccess(DxvkDevice* renderer,uint32_t index) {
    static const bool enabled=[] {
        wchar_t value[8]{};
        return GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_TEST07",value,8)==1 && value[0]==L'1';
    }();
    if(!enabled || index!=0) return;
    static std::atomic<unsigned> groups{0};
    static std::atomic<int> state{0}; // 0 waiting, 1 running, 2 passed, 3 failed/skipped, 4 later FG success
    if(state.load()==2) {
        state.store(4);
        Logger::info("[TEST07] FG_EVAL_AFTER=PASS (API result; not a display latency measurement)");
        return;
    }
    if(state.load()!=0 || ++groups<30) return;
    int expected=0;
    if(!state.compare_exchange_strong(expected,1)) return;
    Logger::info("[TEST07] FG_EVAL_BEFORE=PASS; starting one-shot private image test");
    bool ok=false;
    try { ok=run(renderer); }
    catch(const std::exception& e) { Logger::err(str::format("[TEST07] ERROR=",e.what())); }
    catch(...) { Logger::err("[TEST07] ERROR=unknown exception"); }
    Logger::info(ok?"[TEST07] SAME_CONTEXT_WARP=PASS":"[TEST07] SAME_CONTEXT_WARP=FAIL_OR_SKIP");
    state.store(ok?2:3);
}
#undef R207_IP
#undef R207_DP
}} // namespace dxvk::reflex2_test07
