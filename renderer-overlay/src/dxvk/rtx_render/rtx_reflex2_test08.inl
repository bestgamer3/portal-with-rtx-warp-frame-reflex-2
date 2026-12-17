// Test08B. Actual generated-frame capture, one-shot yaw and optional copy to present.
// Private-image evaluation; no NGX re-init or changes to FG runtime.
// Included only by rtx_ngx_wrapper.cpp, after the validated Test07 helper.
#pragma once
#include "rtx_reflex2_test08.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <algorithm>
#include <limits>
#include <mutex>
#include <cstring>  // Alpha19 reason accounting
#include <cwchar>
#include "rtx_reflex2_alpha02_input.h"
#include "rtx_reflex2_alpha03_hud.h"
#include "rtx_reflex2_alpha06_reader.h"
#include "rtx_reflex2_alpha09_math.h"
#include "rtx_reflex2_alpha14.h"
#include "rtx_reflex2_alpha17_math.h"

namespace dxvk { namespace reflex2_test08 {
namespace old = reflex2_test07;
using old::vkCheck;
using old::ngxCheck;

static std::atomic<int> phase{0}; // 0 armed, 1 recording/replay, 2 completed, 3 failed, 4 later FG eval
constexpr unsigned Color=0, Depth=1, Output=2, Motion=3;

struct Capture {
  old::Context c;
  std::array<VkExtent3D,4> size{};
  std::array<float,16> world{},projection{},previousWorld{},previousProjection{},targetWorld{};
  std::filesystem::path folder;
  uint32_t frameId=0, generated=0;
  VkImage presentTarget = VK_NULL_HANDLE;
  bool displayRequested = false;
  explicit Capture(DxvkDevice* d) : c(d) {}
};

#include "rtx_reflex2_alpha17_gpu.inl"

static std::array<float,16> matrix(const Matrix4d& m) {
  std::array<float,16> a{};
  for (unsigned i=0;i<4;++i) {
    a[4*i]=float(m[i].x); a[4*i+1]=float(m[i].y);
    a[4*i+2]=float(m[i].z); a[4*i+3]=float(m[i].w);
  }
  for(float f:a) if(!std::isfinite(f)) throw std::runtime_error("Nonfinite camera matrix");
  return a;
}

static bool enabled() {
  wchar_t v[8]{};
  // Alpha18 uses F8 for the continuous warp toggle. Prevent the old
  // one-shot Test08B F8-preview from stealing that gesture.
  if(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA19_LAUNCH",v,8)==1 && v[0]==L'1')return false;
  return GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_TEST08B",v,8)==1 && v[0]==L'1';
}
static std::filesystem::path outputFolder() {
  DWORD n=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_TEST08B_OUT",nullptr,0);
  if(!n || n>32767) throw std::runtime_error("Missing TEST08 output directory");
  std::wstring v(n,L'\0');
  DWORD got=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_TEST08B_OUT",v.data(),n);
  if(!got || got>=n) throw std::runtime_error("Invalid TEST08 output directory");
  v.resize(got);
  std::filesystem::path p(v);
  if(!p.is_absolute() || !std::filesystem::is_directory(p))
    throw std::runtime_error("TEST08 output directory does not exist");
  return p;
}

static bool compatible(const Rc<DxvkImageView>& v, VkFormat expected) {
  if(!v.ptr()) return false;
  const auto& i=v->imageInfo();
  const auto r=v->subresources();
  return i.format==expected && v->info().format==expected &&
    i.type==VK_IMAGE_TYPE_2D && i.sampleCount==VK_SAMPLE_COUNT_1_BIT &&
    i.extent.depth==1 && i.extent.width>=64 && i.extent.height>=64 &&
    i.extent.width<=1920 && i.extent.height<=1080 &&
    (i.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT) &&
    r.aspectMask==VK_IMAGE_ASPECT_COLOR_BIT && r.baseMipLevel==0 &&
    r.levelCount==1 && r.baseArrayLayer==0 && r.layerCount==1;
}
static VkDeviceSize bytes(VkExtent3D e) { return VkDeviceSize(e.width)*e.height*4; }

static void copyInput(Capture& a, VkCommandBuffer cmd,
                      const Rc<DxvkImageView>& v, unsigned slot,
                      VkImageLayout inputLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
  auto& c=a.c;
  old::Image source{};
  source.image=v->imageHandle();
  auto& dst=c.images[slot];
  // Generated output is in PRESENT layout, not yet presented. Depth and
  // motion are shader-read. Restore each original layout in the same batch.
  old::transition(c,cmd,source,inputLayout,
      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
      VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  old::transition(c,cmd,dst,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkImageCopy r{};
  r.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  r.dstSubresource=r.srcSubresource; r.extent=a.size[slot];
  c.renderer->vkd()->vkCmdCopyImage(cmd,source.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r);
  old::transition(c,cmd,source,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
      inputLayout,VK_ACCESS_TRANSFER_READ_BIT,
      VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  old::transition(c,cmd,dst,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
      VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
}

Capture* record(DxvkDevice* renderer, VkCommandBuffer cmd,
                const Rc<DxvkImageView>& color, const Rc<DxvkImageView>& depth,
                const Rc<DxvkImageView>& motion, const RtCamera& camera,
                uint32_t frameId, uint32_t interpolatedCount) {
  // One capture per process. F8 previews privately, F9 permits one present copy.
  static const bool armed=enabled();
  if(!armed || phase.load()!=0) return nullptr;
  const bool displayRequested=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
  if(!displayRequested && !(GetAsyncKeyState(VK_F8)&0x8000)) return nullptr;
  int expected=0;
  if(!phase.compare_exchange_strong(expected,1)) return nullptr;
  Logger::info(displayRequested?"[TEST08B] F9_PRESENT_TRIGGER; FG_EVAL_BEFORE=PASS (recorded batch)":"[TEST08B] F8_PREVIEW_TRIGGER; FG_EVAL_BEFORE=PASS (recorded batch)");
  try {
    if(!GetModuleHandleW(L"nvngx_latewarp.dll"))
      throw std::runtime_error("Late Warp runtime not loaded");
    const auto& ext=renderer->extensions();
    if(!ext.nvxBinaryImport || !ext.nvxImageViewHandle || !ext.khrBufferDeviceAddress || !ext.khrPushDescriptor)
      throw std::runtime_error("Missing required Vulkan device extensions");
    const auto& qs=renderer->queues();
    const auto& fg=qs.__DLFG_QUEUE;
    if(!fg.queueHandle || fg.queueHandle!=qs.present.queueHandle ||
       fg.queueHandle==qs.graphics.queueHandle || fg.queueHandle==qs.transfer.queueHandle ||
       fg.queueHandle==qs.asyncCompute.queueHandle)
      throw std::runtime_error("FG queue is not dedicated; no additional GPU work");
    if(!compatible(color,VK_FORMAT_R8G8B8A8_UNORM) ||
       !compatible(depth,VK_FORMAT_R32_SFLOAT) ||
       !compatible(motion,VK_FORMAT_R16G16_SFLOAT)) {
      Logger::warn(str::format("[TEST08B] INPUT_FORMATS color=",color.ptr()?int(color->imageInfo().format):-1,
        " depth=",depth.ptr()?int(depth->imageInfo().format):-1," motion=",motion.ptr()?int(motion->imageInfo().format):-1));
      throw std::runtime_error("Unsupported format, extent, or subresource. Expected RGBA8/R32F/RG16F, <=1920x1080, transfer-source usage.");
    }
    if(depth->imageInfo().extent.width!=motion->imageInfo().extent.width ||
       depth->imageInfo().extent.height!=motion->imageInfo().extent.height)
      throw std::runtime_error("Depth and motion extents differ");
    auto p=std::make_unique<Capture>(renderer);
    auto& c=p->c;
    uint32_t n=0;
    renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(c.physical,&n,nullptr);
    std::vector<VkQueueFamilyProperties> qp(n);
    renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(c.physical,&n,qp.data());
    if(fg.queueFamily>=n || !(qp[fg.queueFamily].queueFlags&VK_QUEUE_COMPUTE_BIT))
      throw std::runtime_error("FG queue cannot execute compute");
    p->folder=outputFolder();
    p->frameId=frameId; p->generated=interpolatedCount;
    p->presentTarget=color->imageHandle();
    p->displayRequested=displayRequested;
    if(!(color->imageInfo().usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
      throw std::runtime_error("Generated output lacks transfer destination usage");
    p->size[Color]=color->imageInfo().extent;
    p->size[Depth]=depth->imageInfo().extent;
    p->size[Motion]=motion->imageInfo().extent;
    p->size[Output]=p->size[Color];
    const auto& w=camera.getWorldToView();
    const auto& proj=camera.getViewToProjection();
    p->world=matrix(w); p->projection=matrix(proj);
    p->previousWorld=matrix(camera.getPreviousWorldToView());
    p->previousProjection=matrix(camera.getPreviousViewToProjection());
    // Controlled 1.5 degree rotation about camera-space Y, not a sampled late pose.
    Matrix4d yaw;
    const double angle=1.5*3.14159265358979323846/180.0;
    yaw[0].x=std::cos(angle); yaw[0].z=-std::sin(angle);
    yaw[2].x=std::sin(angle); yaw[2].z=std::cos(angle);
    p->targetWorld=matrix(yaw*w);
    for(unsigned i:{Color,Depth,Motion,Output}) {
      VkFormat fmt=i==Depth?VK_FORMAT_R32_SFLOAT:i==Motion?VK_FORMAT_R16G16_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM;
      old::makeImage(c,c.images[i],fmt,i==Output,p->size[i].width,p->size[i].height,true);
    }
    VkDeviceSize maxBytes=0;
    for(auto e:p->size) maxBytes=std::max(maxBytes,bytes(e));
    old::makeBuffer(c,c.readback,maxBytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    // Allocate every private object before appending any copy command.
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vkCheck(renderer->vkd()->vkCreateFence(c.device,&fi,nullptr,&c.fence),"Test08 vkCreateFence");
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pci.queueFamilyIndex=fg.queueFamily;
    vkCheck(renderer->vkd()->vkCreateCommandPool(c.device,&pci,nullptr,&c.pool),"Test08 vkCreateCommandPool");
    Logger::info(str::format("[TEST08B] CAPTURE_RECORD frame=",frameId," generated=",interpolatedCount,
      " color=",p->size[Color].width,"x",p->size[Color].height,
      " depth=",p->size[Depth].width,"x",p->size[Depth].height,
      " motion=",p->size[Motion].width,"x",p->size[Motion].height));
    // No allocations or fallible SDK calls after recording starts.
    copyInput(*p,cmd,color,Color,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    copyInput(*p,cmd,depth,Depth);
    copyInput(*p,cmd,motion,Motion);
    return p.release();
  } catch(const std::exception& e) {
    Logger::warn(str::format("[TEST08B] SKIP=",e.what()));
  } catch(...) { Logger::warn("[TEST08B] SKIP=unknown preparation error"); }
  phase.store(3);
  return nullptr;
}

static void save(const Capture& a,const char* name,const std::vector<uint8_t>& b) {
  std::ofstream f(a.folder/name,std::ios::binary|std::ios::trunc);
  f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
  if(!f) throw std::runtime_error(std::string("Cannot save ")+name);
}

static std::vector<uint8_t> read(Capture& a,VkQueue q,VkCommandBuffer cmd,unsigned slot) {
  auto& c=a.c;auto& img=c.images[slot];auto e=a.size[slot];
  auto vk=c.renderer->vkd();
  std::vector<uint8_t> result(static_cast<size_t>(bytes(e)));
  old::beginAgain(c,cmd);
  old::transition(c,cmd,img,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent=e;
  vk->vkCmdCopyImageToBuffer(cmd,img.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,c.readback.buffer,1,&copy);
  old::transition(c,cmd,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=c.readback.buffer;b.size=VK_WHOLE_SIZE;
  vk->vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&b,0,nullptr);
  old::submit(c,q,cmd);
  void* mapped=nullptr;
  vkCheck(vk->vkMapMemory(c.device,c.readback.memory,0,bytes(e),0,&mapped),"Test08 map readback");
  std::memcpy(result.data(),mapped,result.size());vk->vkUnmapMemory(c.device,c.readback.memory);
  return result;
}

static void subrect(NVSDK_NGX_Parameter* p,const char* key,VkExtent3D e) {
  std::string s(key);
  p->Set((s+".Subrect.Base.X").c_str(),0u);p->Set((s+".Subrect.Base.Y").c_str(),0u);
  p->Set((s+".Subrect.Width").c_str(),e.width);p->Set((s+".Subrect.Height").c_str(),e.height);
}

static std::vector<uint8_t> evaluate(Capture& a,VkQueue q,VkCommandBuffer cmd,bool rendered) {
  auto& c=a.c;auto& dst=c.images[Output];auto p=c.params;
  old::beginAgain(c,cmd);
  old::transition(c,cmd,dst,rendered?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_GENERAL,
    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,rendered?0:VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    VK_ACCESS_TRANSFER_WRITE_BIT,rendered?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkClearColorValue sentinel{};sentinel.float32[0]=1;sentinel.float32[2]=1;sentinel.float32[3]=1;
  VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  c.renderer->vkd()->vkCmdClearColorImage(cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&sentinel,1,&r);
  old::transition(c,cmd,dst,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  // Generated frame is already composited. Seed history with the generated
  // image, using the current rendered frame camera/depth as approximation.
  // This is not production generated-frame reprojection or late-sampled pose.
  p->Set("Latewarp.HudlessColor",static_cast<void*>(&c.images[Color].resource));
  p->Set("Depth",static_cast<void*>(&c.images[Depth].resource));
  p->Set("Output",static_cast<void*>(&dst.resource));
  // Capture real motion vectors but leave them unused in this first replay:
  // the Late Warp-specific coordinate/scale convention has not been verified.
  for(const char* k:{"Latewarp.Backbuffer","Latewarp.UIColorAlpha","MotionVectors","Latewarp.NoWarpMask","Latewarp.MatrixBuffer"})
    p->Set(k,static_cast<void*>(nullptr));
  subrect(p,"Latewarp.HudlessColor",a.size[Color]);subrect(p,"Latewarp.Depth",a.size[Depth]);
  subrect(p,"Latewarp.Output",a.size[Output]);
  p->Set("Latewarp.WorldToViewMatrix",static_cast<void*>((rendered?a.world:a.targetWorld).data()));
  p->Set("Latewarp.ViewToClipMatrix",static_cast<void*>(a.projection.data()));
  // Current rendered camera/depth approximate the generated frame camera.
  // Both calls use this same reference; no interpolated depth is available.
  p->Set("Latewarp.PrevRenderedWorldToViewMatrix",static_cast<void*>(a.world.data()));
  p->Set("Latewarp.PrevRenderedViewToClipMatrix",static_cast<void*>(a.projection.data()));
  p->Set("Latewarp.DepthInverted",0u);p->Set("Latewarp.EvalFlags",0u);
  p->Set("Latewarp.UsePremultiplyUIAlpha",0u);p->Set("Latewarp.FrameID",rendered?1u:2u);
  p->Set("Latewarp.IsRenderedFrame",rendered?1u:0u);
  const auto result=NGX_CALL(NVSDK_NGX_VULKAN_EvaluateFeature(cmd,c.feature,p,nullptr));
  Logger::info(str::format("[TEST08B] ",rendered?"BASELINE":"YAW"," EVALUATE_RESULT=",static_cast<unsigned>(result)));
  if(result!=NVSDK_NGX_Result_Success) throw std::runtime_error("Late Warp evaluation rejected actual inputs");
  old::submit(c,q,cmd);
  return read(a,q,cmd,Output);
}

static double rgbMae(const std::vector<uint8_t>& a,const std::vector<uint8_t>& b) {
  if(a.empty() || a.size()!=b.size()) throw std::runtime_error("Readback length mismatch");
  double sum=0;
  for(size_t i=0;i<a.size();i+=4) for(unsigned j=0;j<3;++j) sum+=std::abs(int(a[i+j])-int(b[i+j]));
  return sum/(double(a.size()/4)*3.0);
}
static double sentinelFraction(const std::vector<uint8_t>& a) {
  size_t n=0;
  for(size_t i=0;i<a.size();i+=4) if(a[i]==255 && a[i+1]==0 && a[i+2]==255) ++n;
  return double(n)/double(a.size()/4);
}
static void metadata(const Capture& a) {
  std::ofstream f(a.folder/"capture.json",std::ios::trunc);
  f<<std::setprecision(9)<<"{\n\"frameId\":"<<a.frameId<<",\"generatedCount\":"<<a.generated
   <<",\"width\":"<<a.size[Color].width<<",\"height\":"<<a.size[Color].height
   <<",\"depthWidth\":"<<a.size[Depth].width<<",\"depthHeight\":"<<a.size[Depth].height
   <<",\"motionWidth\":"<<a.size[Motion].width<<",\"motionHeight\":"<<a.size[Motion].height
   <<",\"colorFormat\":\"RGBA8_UNORM\",\"depthFormat\":\"R32_SFLOAT\",\"motionFormat\":\"R16G16_SFLOAT\","
   <<"\"yawDegrees\":1.5,\"motionSuppliedToWarp\":false,\"colorContainsHud\":true"
   <<",\"sourceIsGenerated\":true,\"generatedIndex\":0,\"approximateRenderedDepthAndCamera\":true"
   <<",\"displayRequested\":"<<(a.displayRequested?"true":"false")
   <<",\"protectionMode\":\"fixed_screen_rectangles_not_layers\"";
  auto arr=[&](const char* name,const std::array<float,16>& v){
    f<<",\n\""<<name<<"\":[";
    for(unsigned i=0;i<16;++i) { if(i) f<<",";f<<v[i]; }
    f<<"]";
  };
  arr("worldToView",a.world);arr("viewToClip",a.projection);arr("previousWorldToView",a.previousWorld);
  arr("previousViewToClip",a.previousProjection);arr("targetWorldToView",a.targetWorld);
  f<<"\n}\n";
  if(!f) throw std::runtime_error("Cannot save capture.json");
}


// Diagnostic protection only: preserve the lower-right gun region, lower-left
// HUD region and a small center reticle region. Rectangles are not semantic
// masks. Edges can have seams and some scenery will remain unwarped.
static std::array<VkImageCopy,3> protectedRegions(VkExtent3D e) {
  auto rect=[](uint32_t x,uint32_t y,uint32_t w,uint32_t h) {
    VkImageCopy r{};
    r.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    r.dstSubresource=r.srcSubresource;
    r.srcOffset={int32_t(x),int32_t(y),0};r.dstOffset=r.srcOffset;
    r.extent={w,h,1};return r;
  };
  const uint32_t x=e.width*68/100,y=e.height*55/100;
  const uint32_t cx=e.width*47/100,cy=e.height*47/100;
  return {rect(x,y,e.width-x,e.height-y),
          rect(0,e.height*82/100,e.width*22/100,e.height-e.height*82/100),
          rect(cx,cy,e.width*53/100-cx,e.height*53/100-cy)};
}

static std::vector<uint8_t> protect(Capture& a,VkQueue q,VkCommandBuffer cmd) {
  auto& c=a.c;auto& src=c.images[Color];auto& dst=c.images[Output];
  const auto regions=protectedRegions(a.size[Color]);
  old::beginAgain(c,cmd);
  old::transition(c,cmd,src,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  old::transition(c,cmd,dst,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  c.renderer->vkd()->vkCmdCopyImage(cmd,src.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,uint32_t(regions.size()),regions.data());
  old::transition(c,cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  old::transition(c,cmd,dst,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  old::submit(c,q,cmd);
  return read(a,q,cmd,Output);
}

static bool verifyRegions(const Capture& a,const std::vector<uint8_t>& src,
                          const std::vector<uint8_t>& composed) {
  if(src.size()!=composed.size() || src.size()!=bytes(a.size[Color]))return false;
  for(const auto& r:protectedRegions(a.size[Color]))
    for(uint32_t y=0;y<r.extent.height;++y) {
      size_t pos=(size_t(r.srcOffset.y+y)*a.size[Color].width+size_t(r.srcOffset.x))*4;
      if(std::memcmp(src.data()+pos,composed.data()+pos,size_t(r.extent.width)*4)!=0)return false;
    }
  return true;
}

// Called before the first generated image is presented, after the stock batch
// fence completed. The same dedicated FG/present queue owns this acquired image.
// No extra present semaphore is needed: the GPU copy is fence-complete before
// the stock present call, which still consumes its original semaphore.
static std::vector<uint8_t> copyPresent(Capture& a,VkQueue q,VkCommandBuffer cmd,bool& copied) {
  auto& c=a.c;auto& src=c.images[Output];old::Image target{};
  target.image=a.presentTarget;
  std::vector<uint8_t> result(static_cast<size_t>(bytes(a.size[Output])));
  old::beginAgain(c,cmd);
  old::transition(c,cmd,src,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT,VK_ACCESS_TRANSFER_READ_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  old::transition(c,cmd,target,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkImageCopy r{};r.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  r.dstSubresource=r.srcSubresource;r.extent=a.size[Output];
  c.renderer->vkd()->vkCmdCopyImage(cmd,src.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    target.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r);
  old::transition(c,cmd,target,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy check{};check.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  check.imageExtent=a.size[Output];
  c.renderer->vkd()->vkCmdCopyImageToBuffer(cmd,target.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    c.readback.buffer,1,&check);
  old::transition(c,cmd,target,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  host.buffer=c.readback.buffer;host.size=VK_WHOLE_SIZE;
  c.renderer->vkd()->vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
    VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
  old::transition(c,cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  old::submit(c,q,cmd);
  copied=true;
  Logger::info("[TEST08B] GENERATED_PRESENT_COPY_GPU_COMPLETE=PASS (one generated frame only)");
  void* mapped=nullptr;
  vkCheck(c.renderer->vkd()->vkMapMemory(c.device,c.readback.memory,0,bytes(a.size[Output]),0,&mapped),
    "Test08B map swapchain readback");
  std::memcpy(result.data(),mapped,result.size());
  c.renderer->vkd()->vkUnmapMemory(c.device,c.readback.memory);
  return result;
}

FinishResult finish(Capture* capture,VkFence completedFence,bool submitted) {
  if(!capture) return FinishResult::Unchanged;
  std::unique_ptr<Capture> a(capture);
  auto& c=a->c;
  auto vk=c.renderer->vkd();
  // If submission failed, completion is uncertain. Keep diagnostic allocations
  // alive until process teardown instead of freeing possibly referenced images.
  if(!submitted || !completedFence) {
    c.abandon=true; phase.store(3);
    Logger::err("[TEST08B] CAPTURE_SUBMIT_FAILED; quit the test");
    return FinishResult::QueueFailed;
  }
  VkResult ready=vk->vkWaitForFences(c.device,1,&completedFence,VK_TRUE,10000000000ULL);
  if(ready!=VK_SUCCESS) {
    c.abandon=true;phase.store(3);
    Logger::err(str::format("[TEST08B] CAPTURE_FENCE_FAILED=",int(ready)," quit the test"));
    return FinishResult::QueueFailed;
  }
  Logger::info("[TEST08B] GENERATED_CAPTURE_GPU_COMPLETE=PASS");
  bool copied=false;
  try {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool=c.pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;
    VkCommandBuffer cmd{};
    vkCheck(vk->vkAllocateCommandBuffers(c.device,&ai,&cmd),"Test08 allocate command buffer");
    VkQueue q=c.renderer->queues().__DLFG_QUEUE.queueHandle;
    metadata(*a);
    auto source=read(*a,q,cmd,Color);save(*a,"source.rgba",source);
    auto depth=read(*a,q,cmd,Depth);save(*a,"depth.f32",depth);
    auto motion=read(*a,q,cmd,Motion);save(*a,"motion.rg16f",motion);
    float lo=std::numeric_limits<float>::infinity(),hi=-lo;
    size_t invalid=0,total=depth.size()/4;
    for(size_t i=0;i<depth.size();i+=4) {
      float d;std::memcpy(&d,depth.data()+i,4);
      if(!std::isfinite(d) || d<0.0f || d>1.0f) {++invalid;continue;}
      lo=std::min(lo,d);hi=std::max(hi,d);
    }
    Logger::info(str::format("[TEST08B] REAL_INPUTS_CAPTURED depth_min=",lo," max=",hi,
      " invalid=",invalid,"/",total," motion_captured=1 motion_used_for_warp=0"));
    if(!total || invalid>total/20 || !(hi>lo))
      throw std::runtime_error("Depth is not a varied normalized 0..1 image; capture preserved");
    if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_AllocateParameters(&c.params)),"Test08 AllocateParameters") || !c.params)
      throw std::runtime_error("AllocateParameters failed");
    c.params->Set("Latewarp.Output.Width",a->size[Output].width);
    c.params->Set("Latewarp.Output.Height",a->size[Output].height);
    old::beginAgain(c,cmd);
    if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_CreateFeature1(c.device,cmd,old::Feature,c.params,&c.feature)),
       "Test08 CreateFeature1") || !c.feature) throw std::runtime_error("Frame Warp feature creation failed");
    old::submit(c,q,cmd);
    Logger::info("[TEST08B] REAL_IMAGE_CREATE=PASS");
    auto start=std::chrono::steady_clock::now();
    auto baseline=evaluate(*a,q,cmd,true);save(*a,"baseline.rgba",baseline);
    auto warp=evaluate(*a,q,cmd,false);save(*a,"yaw.rgba",warp);
    double baselineError=rgbMae(source,baseline),delta=rgbMae(baseline,warp);
    double sentinel=sentinelFraction(warp);
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    Logger::info(str::format("[TEST08B] BASELINE_MAE=",baselineError," YAW_VS_BASELINE_MAE=",delta,
      " YAW_SENTINEL_FRACTION=",sentinel," WALL_MS_WITH_READBACK_AND_IO=",ms));
    Logger::info("[TEST08B] GENERATED_IMAGE_EVALUATIONS=PASS (API and GPU readback; geometric quality not verified)");
    const bool changed=baselineError<=2.0 && delta>=0.5 && delta<=35.0 && sentinel<0.01;
    Logger::info(changed?"[TEST08B] GENERATED_WARP=PLAUSIBLE_NEEDS_VISUAL_CHECK":
                         "[TEST08B] GENERATED_WARP=INCONCLUSIVE_NO_PRESENT_COPY");
    if(changed) {
      auto composed=protect(*a,q,cmd);
      save(*a,"protected.rgba",composed);
      const bool regionsOk=verifyRegions(*a,source,composed);
      const double compositeDelta=rgbMae(source,composed);
      Logger::info(str::format("[TEST08B] PROTECTED_REGIONS_EXACT=",regionsOk?1:0,
        " COMPOSITE_MAE=",compositeDelta," FIXED_RECTANGLES_NOT_SEMANTIC_LAYERS=1"));
      if(a->displayRequested && regionsOk && compositeDelta>=0.25 && compositeDelta<=35.0
         && sentinelFraction(composed)<0.01) {
        auto swapchainReadback=copyPresent(*a,q,cmd,copied);
        const bool exact=swapchainReadback==composed;
        Logger::info(str::format("[TEST08B] SWAPCHAIN_READBACK_EXACT=",exact?1:0,
          " RGB_MAE=",rgbMae(swapchainReadback,composed)));
        save(*a,"present_candidate.rgba",swapchainReadback);
      } else Logger::info("[TEST08B] PRESENT_COPY_SKIPPED (preview or output gate)");
    }
    // Complete private destruction before the next game FG evaluation.
    phase.store(2);
  } catch(const std::exception& e) {
    Logger::err(str::format("[TEST08B] REPLAY_FAILED=",e.what()));
    phase.store(3);
  } catch(...) { Logger::err("[TEST08B] REPLAY_FAILED=unknown exception");phase.store(3); }
  if(c.abandon) return FinishResult::QueueFailed;
  return copied ? FinishResult::Copied : FinishResult::Unchanged;
}

void onFgSuccess(uint32_t index) {
  if(index!=0) return;
  int expected=2;
  if(phase.compare_exchange_strong(expected,4))
    Logger::info("[TEST08B] FG_EVAL_AFTER=PASS (API result)");
}

// Alpha02: all generated frames, separate foreground-only raw mouse feed,
// persistent private images and explicit NGX lifetime synchronization.
namespace input02=dxvk::reflex2_alpha02;
namespace source06=dxvk::reflex2_alpha06;
namespace timing09=dxvk::reflex2_alpha09;
namespace timing10=dxvk::reflex2_alpha10;
namespace timing11=dxvk::reflex2_alpha11;
namespace timing14=dxvk::reflex2_alpha14;
namespace timing13=dxvk::reflex2_alpha13;
namespace timing12=dxvk::reflex2_alpha12;
struct RawReader {
  timing11::Feed recent{};
  // Alpha25: use the last *validated, same-epoch* IPC snapshot only during
  // transient mutex contention, for at most 6 ms. Never synthesize counts.
  bool cache25=true;
  uint64_t ipcContention25=0,ipcCache25=0,ipcMiss25=0;
  HANDLE mapping=nullptr, lock=nullptr;
  const timing11::Feed* shared=nullptr;
  uint64_t nextOpen=0;
  timing10::History history;
  void remember(const input02::RawSample& in) {history.push(in);}
  ~RawReader(){if(shared)UnmapViewOfFile(shared);if(lock)CloseHandle(lock);if(mapping)CloseHandle(mapping);}
  bool read(input02::RawSample& out) {
    const uint64_t now=GetTickCount64();
    if(!shared) {
      if(now<nextOpen)return false;
      nextOpen=now+500;
      wchar_t name[128]{};
      DWORD n=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA14_RAW",name,128);
      if(!n || n>=128)return false;
      mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
      if(!mapping)return false;
      std::wstring mutexName=std::wstring(name)+L"-lock";
      lock=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,mutexName.c_str());
      if(lock)shared=static_cast<const timing11::Feed*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(recent)));
      if(!shared){if(lock)CloseHandle(lock);CloseHandle(mapping);lock=mapping=nullptr;return false;}
      Logger::info("[ALPHA14] QPC_MOUSE_IPC_CONNECTED protocol=3 unit=us");
    }
    DWORD status=WaitForSingleObject(lock,0);
    if(status==WAIT_TIMEOUT){
      ++ipcContention25;
      // A cached observation is safer than reading shared memory unlocked.
      // It is only usable briefly; the caller still checks frame identity,
      // epoch, anchor, camera pose, fresh event and homography.
      const auto& cached=recent.latest;
      if(cache25 && recent.protocol==timing11::ipcMagic &&
         cached.magic==timing10::kMagic && cached.active==1 &&
         timing10::fresh(timing10::nowUs(),cached.tick,6000u)){
        out=cached;++ipcCache25;return true;
      }
      ++ipcMiss25;return false;
    }
    if(status==WAIT_ABANDONED){ReleaseMutex(lock);return false;}
    if(status!=WAIT_OBJECT_0)return false;
    recent=*shared;ReleaseMutex(lock);
    if(recent.protocol!=timing11::ipcMagic||recent.count>64||recent.next>=64)return false;
    out=recent.latest;
    const uint64_t readTick=timing10::nowUs();
    const bool ok=out.magic==timing10::kMagic && out.active==1 && timing10::fresh(readTick,out.tick,timing10::ms(100));
    if(ok){
      input02::RawSample prior{};
      if(out.lastEvent>6000u && recent.at(out.lastEvent-6000u,prior))remember(prior);
      remember(out);
    }else history.clear();
    return ok;
  }
};
struct PoseStamp {
  uint32_t id=0;
  bool valid=false;
  input02::RawSample raw{},anchor{};
  unsigned offsetMs=0;
  double fittedYaw=0,fittedPitch=0;
  bool sourceValid=false,inputValid=false;
  source06::Sample source{};
};
// Alpha05: independently fenced NGX contexts. Never reuse one slot for two
// in-flight images. A complete batch is reserved before recording depth copies.
struct WarpSlot {
  std::unique_ptr<Capture> capture;
  std::unique_ptr<Rotation17Gpu> gpu17;
  VkCommandBuffer cmd=VK_NULL_HANDLE;
  bool inFlight=false,flightWarp=false,depthPending=false;
  bool configured=false,outputInitialized=false;
  uint32_t evalId=0;
  VkQueryPool marker11=VK_NULL_HANDLE;
  uint64_t selectionUs=0,enqueueUs=0;
  unsigned picture11=0;
  timing14::Route acceptedRoute14=timing14::Route::Normal;
  bool marked11=false,unique12=false;
  bool predicted12=false,feedback12=false,clipped12=false;
  uint32_t lead12=0;
  uint64_t inputTick=0,inputEpoch=0,inputEvents=0;
  bool inputPresent=false;
};
struct StableGain {
  double value=0,candidate=0;
  unsigned confidence=0, outliers=0;
  bool ready() const {return confidence>=3;}
  void learn(double radians,double counts) {
    if(std::abs(counts)<3 || !std::isfinite(radians))return;
    const double v=radians/counts,mag=std::abs(v);
    if(mag<0.000035||mag>0.00873)return;
    if(!confidence){value=v;confidence=1;return;}
    const double ratio=v/value;
    if(ratio>=0.55 && ratio<=1.8){
      value=0.88*value+0.12*v;confidence=std::min(12u,confidence+1);outliers=0;return;
    }
    // A mismatched raw/camera interval must not reset a good calibration.
    const double r=outliers?v/candidate:0;
    if(!outliers||r<0.67||r>1.5){candidate=v;outliers=1;return;}
    candidate=0.75*candidate+0.25*v;
    if(++outliers>=4){value=candidate;confidence=3;outliers=0;}
  }
};
struct Continuous {
  DxvkDevice* device=nullptr;
  HWND window=nullptr;
  std::mutex poseMutex;
  std::array<float,16> latest{};
  uint32_t latestId=0;
  bool havePose=false;
  std::chrono::steady_clock::time_point latestAt{};
  std::array<PoseStamp,16> stamps{};
  RawReader raw;
  timing11::Alignment alignment;
  bool align11=true;
  uint64_t rawEpoch11=0;
  std::atomic<uint64_t> starts12{0};
  unsigned timestampBits=0;
  uint64_t anchorGpu=0,anchorUs=0,deviationNs=0,nextCalibration=0;
  double periodNs=0.0;
  uint64_t alignedFrames=0,alignedUses=0,measured=0,rejectedMarkers=0;
  uint64_t lastEpoch11=0,lastEvents11=0,distinctReports=0;
  std::array<uint64_t,6> rawIndex{};
  std::array<uint64_t,6> attempts11{};
  std::array<uint64_t,6> accepted11{};
  std::array<uint64_t,6> newer11{};
  source06::Reader sourceReader;
  unsigned sourceConfidence=0,inputConfidence=0;
  uint64_t sourceSamples=0,sourceMatched=0,sourceRejected=0,sourceCopied=0,sourceTranslated=0;
  uint64_t cameraWait18=0, rawWait18=0; // Diagnostics only; no bypass of safety checks.
  double batchTranslation=0;
  bool engineInput=true,batchInput=false,lateRefresh=true;
  uint64_t refreshTried=0,refreshAccepted=0,refreshHeld=0;
  bool timing09Enabled=true;
  double ahead09=0.50;
  std::array<timing12::Budget,6> timing12BySlot{};
  timing12::Prediction extra12{};
  bool clipped12=false,wide13=true;
  unsigned fresh13=0;
  uint64_t single13=0;
  bool sweep14=false,turns14=true;
  timing14::Route route14=timing14::Route::Normal;
  uint64_t checked14=0,verified14=0,failed14=0,projection14=0,jump14=0,missing14=0;
  std::array<uint64_t,5> routes14{};
  uint64_t predictions12=0,feedback12=0,clamps12=0,leadTotal12=0;
  uint64_t paced12=0,adjusted12=0,earlyTotal12=0,uniqueMeasured12=0;
  bool early16=true;
  bool rotation17=false;
  bool soft20=false;  // Keep old GPU HUD-copy bypass for in-shader masks.
  // Alpha21 optional calibration from consecutive verified game-side view angles.
  bool dualAxis21=true,bounded21=true;
  // Alpha22: bounded motion extrapolation is a visible-latency experiment.
  // 0 disables it. No changes to raw-camera validation or picture safety gates.
  unsigned predictUs22=2000,wakeUs22=1500;
  double predictCapDeg22=0.85;
  // Alpha25: observational (no GPU waits) per-picture wake budget.
  // The cap intentionally trades a little input freshness for completion
  // margin, instead of ever forcing an invalid camera/image through.
  bool adaptiveWake25=true;
  unsigned wakeMax25=3500;
  uint64_t adaptiveSamples25=0,adaptiveLarger25=0;
  uint64_t adaptiveSum25=0;
  uint64_t forecastUsed22=0,forecastSubmitted22=0,forecastCapped22=0,forecastNoHistory22=0,forecastOld22=0,forecastUnstable22=0;
  double forecastAngleTotal22=0;

  uint64_t dualAxisSamples21=0,boundedTurns21=0,boundedFailed21=0,noMotion21=0;
  uint64_t partialAxis27=0, targetRetry27=0, targetRecovered27=0, missingSlots27=0;
  uint64_t reserveIdentity42=0,coverageOutside42=0,coverageCapped42=0,coverageFailed42=0;
  uint64_t gainRescue41=0,gainDropped41=0,rollRecovered41=0,rollRejected41=0,targetFailed41=0,idle41=0;
  uint64_t warpToOriginal41=0,originalToWarp41=0,unsafeExit41=0,idleExit41=0;
  int previousDecision41=-1;uint32_t previousFrame41=0;unsigned previousPicture41=0,previousGenerated41=0;
  uint64_t baseId21=0,baseRaw21=0,baseSource21=0,basePose21=0,baseAlign21=0;

  double yaw17=0,pitch17=0;
  double lastYaw34=0;
  uint64_t yawEpoch34=0,yawTick34=0,heldYaw34=0,pitchRetry34=0;
  // Alpha19: retain within-session verified mouse gain over focus-epoch changes.
  // All per-frame raw epoch, camera pose, freshness and distortion checks remain.
  bool persist19=true;
  uint64_t retainedCalibrationEpochs19=0,ignoredMinorAxis19=0;
  std::array<uint64_t,8> skipReasons19{};
  uint64_t accepted17=0,rejected17=0,unavailable17=0;
  std::array<uint64_t,6> pictures17{};
  uint64_t earlyWake16=0,measuredWake16=0;
  bool pageUpHeld=false,pageDownHeld=false;
  uint64_t pageUpAt=0,pageDownAt=0;
  uint64_t pictureSamples=0,interpolatedSeeds=0,rawPictures=0,predictedPictures=0;
  uint64_t currentFrameFallback=0,noFreshTarget=0,limitRejected=0;
  std::array<std::atomic<uint64_t>,timing10::Count> rawDecisions{};
  uint64_t velocityWindows=0;
  uint64_t inputTick09=0,inputEpoch09=0,inputEvents09=0,lastObservedEpoch=0,lastObservedEvent=0;
  std::atomic<DWORD> verifiedGamePid{0};
  uint64_t inputCopied=0;
  StableGain yaw,pitch;
  uint64_t lastCameraMotion=0;
  bool yawReported=false,pitchReported=false;
  std::array<WarpSlot,18> slots{};
  std::array<WarpSlot*,6> batch{};
  unsigned poolLimit=8,batchCount=0,batchGenerated=0;
  bool batchPoseValid=false;
  std::array<float,16> batchTarget{};
  double batchDegrees=0;
  int batchSource=0;
  double batchRawAge=0; uint64_t batchBusy=0, batchReserved=0, batchNoPose=0;
  bool on=true, stopped=false, allFrames=true, prediction=false, splitSeed=false;
  // Alpha48: opt-in startup and visible-cursor menu protection.
  bool menuGuard48=false, menuBypass48=false;
  uint64_t menuChecks48=0, menuBypasses48=0;
  uint64_t busySkips=0, motionGateSkips=0, completed=0, renderedAccepted=0, firstSignals=0, splitWaits=0;
  double maxCpuMs=0;
  bool f8Held=false;
  uint64_t f8At=0;
  bool pending=false,batchReady=false,queueChecked=false;
  uint64_t attempted=0,copied=0,accepted=0,noMotion=0,rawCopied=0,queuedCopied=0,predictedCopied=0;
  std::array<uint64_t,6> byIndex{};
  double accumulatedMs=0;
};
// The present thread copies each lead into its pacer job while holding
// the presenter lifetime lock. No render-state pointer crosses to the pacer.
uint32_t wakeLead12(Continuous* s,unsigned picture) {
  if(!s||picture>=6)return 1700u;
  // A17 has a distinct GPU cost model; do not inherit A16's 28ms early wake.
  if(s->rotation17){
    if(!s->adaptiveWake25)return s->wakeUs22;
    const auto now=timing10::nowUs();
    // Completed GPU query observations only. Never wait on a fence or query.
    const auto estimate=s->timing12BySlot[picture].estimate(now,true);
    unsigned wake=s->wakeUs22;
    if(estimate){
      wake=std::clamp(estimate+750u,s->wakeUs22,s->wakeMax25);
      ++s->adaptiveSamples25;s->adaptiveSum25+=wake;
      if(wake>s->wakeUs22)++s->adaptiveLarger25;
    }
    return wake;
  }
  const auto now=timing10::nowUs();
  const auto cost=s->timing12BySlot[picture].estimate(now,true);
  const auto wake=s->early16?s->timing12BySlot[picture].wakeUs(now):1700u;
  ++s->paced12;s->earlyTotal12+=wake;
  if(cost)++s->measuredWake16;
  if(wake>1700u)++s->earlyWake16;
  if(s->paced12<=6u || s->paced12%360u==0u)
    Logger::info(str::format("[ALPHA16] SCHED picture=",picture," gpu_select_to_finish_us=",cost,
      " wake_lead_us=",wake," adaptive=",s->early16));
  return wake;
}
// The present worker holds this lock across the full generated-frame batch.
// NGXContext::shutdown takes it before shutting down NGX. Pose publication
// deliberately uses a separate mutex (no present-queue lock inversion).
static std::mutex continuousLifetime;
static std::vector<Continuous*> liveContinuous;
std::unique_lock<std::mutex> lockContinuous(Continuous* s) {
  return s?std::unique_lock<std::mutex>(continuousLifetime):std::unique_lock<std::mutex>();
}
// Called only after SUCCESS on this slot's private fence. Its observation
// time is deliberately excluded from the GPU measurement. Never wait for
// query results or use a timestamp from an earlier use of the slot.
static void consumeMarker11(Continuous& s,WarpSlot& slot) {
  if(!slot.marked11)return;
  slot.marked11=false;
  if(!slot.flightWarp||!slot.inputPresent||!slot.inputTick||!s.on||!slot.marker11)return;
  auto& c=slot.capture->c;
  auto v=c.renderer->vkd();
  const auto now=timing10::nowUs();
  uint64_t ticks[2]{};
  ++s.rejectedMarkers;
  if(!timing10::fresh(now,slot.inputTick,500000u) || s.timestampBits<36 ||
     v->vkGetQueryPoolResults(c.device,slot.marker11,0,2,sizeof(ticks),ticks,sizeof(uint64_t),
                                VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;
  if(now>=s.nextCalibration){
    s.nextCalibration=now+250000u;
    VkCalibratedTimestampInfoEXT domains[2]={
      {VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT,nullptr,VK_TIME_DOMAIN_DEVICE_EXT},
      {VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT,nullptr,VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_EXT}};
    uint64_t pair[2]{},error=0;
    LARGE_INTEGER freq{};
    if(v->vkGetCalibratedTimestampsEXT && QueryPerformanceFrequency(&freq)&&freq.QuadPart>0 &&
       v->vkGetCalibratedTimestampsEXT(c.device,2,domains,pair,&error)==VK_SUCCESS && error<=250000u){
      s.anchorUs=timing10::ticksToUs(pair[1],uint64_t(freq.QuadPart));s.anchorGpu=pair[0];s.deviationNs=error;
    }
  }
  if(!timing10::fresh(timing10::nowUs(),s.anchorUs,500000u))return;
  const auto start=timing11::gpuUs(ticks[0],s.anchorGpu,s.anchorUs,s.periodNs,s.timestampBits,s.deviationNs);
  const auto end=timing11::gpuUs(ticks[1],s.anchorGpu,s.anchorUs,s.periodNs,s.timestampBits,s.deviationNs);
  if(!start||end<start||start+300u<slot.enqueueUs||end>now+300u||
     !timing10::fresh(end,slot.inputTick,250000u)||slot.selectionUs<slot.inputTick||
     slot.enqueueUs<slot.selectionUs||end<slot.enqueueUs)return;
  --s.rejectedMarkers;
  ++s.measured;
  if(slot.picture11<6)s.timing12BySlot[slot.picture11].observe(slot.selectionUs,end);
  // Reused reports still teach GPU cost but do not count a second time
  // as a fresh mouse turn.
  if(!slot.unique12)return;
  ++s.uniqueMeasured12;
  alpha03hud::gpuAgeUs11.store(end-slot.inputTick,std::memory_order_relaxed);
  alpha03hud::gpuAgeAt11.store(alpha03hud::nowMs(),std::memory_order_release);
  if(s.uniqueMeasured12<=12 || s.uniqueMeasured12%3==0)
    Logger::info(str::format("[ALPHA14] GPU_SAMPLE report_to_select_us=",slot.selectionUs-slot.inputTick,
      " select_to_submit_us=",slot.enqueueUs-slot.selectionUs," submit_to_end_us=",end-slot.enqueueUs,
      " report_to_end_us=",end-slot.inputTick," marker_span_us=",end-start," calibration_bound_ns=",s.deviationNs," picture=",slot.picture11));
}

// Fence a stock depth copy if its reserved frame never reached finishContinuous.
// Called only under continuousLifetime, on the dedicated FG queue. If the
// queue is uncertain, retain the objects until device teardown, never reuse.
static bool sealDepth(WarpSlot& slot) {
  if(!slot.depthPending)return true;
  auto& c=slot.capture->c;
  if(c.abandon||slot.inFlight){c.abandon=true;return false;}
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  auto vk=c.renderer->vkd();
  if(vk->vkResetFences(c.device,1,&c.fence)!=VK_SUCCESS ||
     vk->vkQueueSubmit(c.renderer->queues().__DLFG_QUEUE.queueHandle,1,&si,c.fence)!=VK_SUCCESS){
    c.abandon=true;return false;
  }
  slot.depthPending=false;slot.inFlight=true;slot.flightWarp=false;return true;
}
static bool releaseSlot(Continuous& s,WarpSlot& slot) {
  bool ok=true;
  if(slot.capture) {
    auto& c=slot.capture->c;
    if(slot.depthPending && !c.abandon)sealDepth(slot);
    if(slot.inFlight && !c.abandon) {
      // Only wait during destruction/reconfiguration, never during steady-state async warp.
      const auto r=c.renderer->vkd()->vkWaitForFences(c.device,1,&c.fence,VK_TRUE,10000000000ULL);
      if(r!=VK_SUCCESS)c.abandon=true;
      else { consumeMarker11(s,slot);if(slot.flightWarp)++s.completed; slot.inFlight=false;slot.flightWarp=false; }
    }
    if(c.abandon)ok=false;
    else {
      if(slot.marker11)c.renderer->vkd()->vkDestroyQueryPool(c.device,slot.marker11,nullptr);
      // Release NGX handles before destroying Vulkan views/memory and before
      // the renderer calls Shutdown1. Never call release twice.
      if(c.feature) {
        const auto result=NGX_CALL(NVSDK_NGX_VULKAN_ReleaseFeature(c.feature));
        ok=ngxCheck(result,"Alpha02 ReleaseFeature");c.feature=nullptr;
      }
      if(c.params && ok) {
        const auto result=NGX_CALL(NVSDK_NGX_VULKAN_DestroyParameters(c.params));
        ok=ngxCheck(result,"Alpha02 DestroyParameters");c.params=nullptr;
      }
      if(!ok)c.abandon=true;
    }
    slot.marker11=VK_NULL_HANDLE;slot.marked11=false;
    slot.gpu17.reset(); // Context is still alive, and fence was checked above.
    slot.capture.reset();
    Logger::info(ok?"[ALPHA05] PRIVATE_RELEASE=PASS":"[ALPHA05] PRIVATE_RELEASE=UNSAFE_OR_FAILED; retained until device teardown");
  }
  slot.cmd=VK_NULL_HANDLE;slot.configured=false;slot.outputInitialized=false;slot.evalId=0;
  slot.inFlight=false;slot.flightWarp=false;slot.depthPending=false;
  slot.inputTick=slot.inputEpoch=slot.inputEvents=0;slot.inputPresent=false;
  return ok;
}
static bool releasePrivate(Continuous& s) {
  bool ok=true;
  for(auto& slot:s.slots)if(!releaseSlot(s,slot))ok=false;
  s.pending=false;s.batchReady=false;s.batchCount=0;s.batchPoseValid=false;
  return ok;
}
Continuous* createContinuous(DxvkDevice* device,HWND window) {
  wchar_t v[8]{};
  if(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA03",v,8)!=1 || v[0]!=L'1')return nullptr;
  auto p=std::make_unique<Continuous>();p->device=device;p->window=window;
  for(auto& count:p->rawDecisions)count.store(0,std::memory_order_relaxed);
  wchar_t input[8]{};
  p->engineInput=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA07_INPUT",input,8)==1 && input[0]==L'0');
  p->align11=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA14_ALIGN",input,8)==1 && input[0]==L'0');
  p->early16=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA16_EARLY",input,8)==1 && input[0]==L'0');
  p->rotation17=GetEnvironmentVariableW(L"PORTALRTX_ALPHA17_ROTATION",input,8)==1 && input[0]==L'1';
  p->menuGuard48=p->rotation17 && GetEnvironmentVariableW(L"PORTALRTX_ALPHA48_MENU_GUARD",input,8)==1 && input[0]==L'1';
  if(p->menuGuard48){
    p->on=false; // Never crop the initial menu; F8 arms gameplay Warp.
    Logger::info("[ALPHA48] MENU_GUARD enabled=1 start_off=1 F8=arm");
  }
  p->persist19=!(GetEnvironmentVariableW(L"PORTALRTX_ALPHA19_PERSIST_GAIN",input,8)==1 && input[0]==L'0');
  p->soft20=p->rotation17 && (GetEnvironmentVariableW(L"PORTALRTX_ALPHA20_SOFT_RECTS",input,8)==1 && input[0]==L'1');
  p->dualAxis21=!(GetEnvironmentVariableW(L"PORTALRTX_ALPHA21_DUAL_AXIS",input,8)==1 && input[0]==L'0');
  p->bounded21=!(GetEnvironmentVariableW(L"PORTALRTX_ALPHA21_BOUNDED_TURNS",input,8)==1 && input[0]==L'0');
  auto read22=[](const wchar_t* key,unsigned def,unsigned maximum) -> unsigned {
    wchar_t b[16]{};const DWORD n=GetEnvironmentVariableW(key,b,16);
    if(!n || n>=16)return def;
    unsigned x=0;
    for(DWORD j=0;j<n;++j){if(b[j]<L'0'||b[j]>L'9')return def;
      x=x*10u+unsigned(b[j]-L'0');if(x>maximum)return def;}
    return x;
  };
  p->predictUs22=read22(L"PORTALRTX_ALPHA22_PRED_US",2000,3500);
  p->wakeUs22=std::clamp(read22(L"PORTALRTX_ALPHA22_WAKE_US",1500,1900),1200u,1900u);
  p->predictCapDeg22=double(read22(L"PORTALRTX_ALPHA22_CAP_CENTIDEG",85,125))/100.0;
  p->adaptiveWake25=!(GetEnvironmentVariableW(L"PORTALRTX_ALPHA25_ADAPTIVE_WAKE",input,8)==1 && input[0]==L'0');
  p->wakeMax25=std::max(p->wakeUs22,read22(L"PORTALRTX_ALPHA25_MAX_WAKE_US",3500,24000));
  p->raw.cache25=!(GetEnvironmentVariableW(L"PORTALRTX_ALPHA25_IPC_CACHE",input,8)==1 && input[0]==L'0');
  if(p->rotation17)Logger::info(str::format("[ALPHA25] MODE adaptive_wake=",p->adaptiveWake25,
    " wake_limit_us=",p->wakeMax25," ipc_cache=",p->raw.cache25,
    " alpha22_prediction_preserved=1 source_validation_unchanged=1 no_scanout_measurement=1"));
  if(p->rotation17)Logger::info(str::format("[ALPHA22] MODE predictive_lead_us=",p->predictUs22,
    " wake_lead_us=",p->wakeUs22," predicted_cap_deg=",p->predictCapDeg22,
    " requires_continuous_same_epoch_motion=1 safety_guards_unchanged=1 scanout_not_measured=1"));
  if(p->rotation17)Logger::info(str::format("[ALPHA21] MODE=rotation_only dual_axis_gain=",p->dualAxis21,
    " bounded_turns=",p->bounded21," visual_shader=launcher_selected no_unvalidated_camera_fallback=1"));
  if(p->rotation17)Logger::info(str::format("[ALPHA20] MODE=rotation_only soft_protection=",p->soft20,
    " shader_edge_fill=selected_by_launcher input_timing_unchanged=1 stock_24deg_safety=1"));
  if(p->rotation17)Logger::info(str::format("[ALPHA19] MODE=stable_rotation retained_gain=",p->persist19,
    " minor_cross_axis_filter=1 safety=original_24deg_camera_epoch_freshness"));
  auto gain17=[](const wchar_t* key){
    wchar_t text[64]{}; const auto n=GetEnvironmentVariableW(key,text,64);
    if(!n||n>=64)return 0.0; wchar_t* end=nullptr;const double g=std::wcstod(text,&end);
    return end==text+n && std::isfinite(g) && std::abs(g)>=0.0001 && std::abs(g)<=0.5?g:0.0;
  };
  p->yaw17=gain17(L"PORTALRTX_ALPHA17_YAW_DEG_PER_COUNT");
  p->pitch17=gain17(L"PORTALRTX_ALPHA17_PITCH_DEG_PER_COUNT");
  Logger::info(str::format("[ALPHA17] MODE=",p->rotation17?"rotation_only":"alpha16", " yaw_gain_deg=",p->yaw17," pitch_gain_deg=",p->pitch17));
  if(p->rotation17){
    wchar_t root18[32768]{};
    const DWORD rn18=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA06_ROOT",root18,32768);
    wchar_t raw18[128]{};
    const DWORD mn18=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA14_RAW",raw18,128);
    Logger::info(str::format("[ALPHA18] CAMERA_READER armed=",p->sourceReader.enabled(),
      " root=",(rn18>0 && rn18<32768)?"explicit":"auto_game_process",
      " raw_mapping=",(mn18>0 && mn18<128)?"configured":"MISSING",
      " module_verification=required"));
  }
  p->allFrames=true;
  p->turns14=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA14_TURNS",input,8)==1 && input[0]==L'0');
  p->wide13=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA14_WIDE",input,8)==1 && input[0]==L'0');
  alpha03hud::lastFresh13.store(0,std::memory_order_relaxed);
  alpha03hud::lastWake13.store(0,std::memory_order_relaxed);
  alpha03hud::leadAt12.store(0,std::memory_order_relaxed);
  alpha03hud::lastBatch11.store(0,std::memory_order_relaxed);
  p->poolLimit=p->rotation17?18u:8u;
  alpha03hud::coverage11.store(0,std::memory_order_relaxed);
  alpha03hud::gpuAgeAt11.store(0,std::memory_order_relaxed);
  wchar_t timing[8]{};
  p->timing09Enabled=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA09",timing,8)==1 && timing[0]==L'0');
  wchar_t ahead[8]{};
  const DWORD nAhead=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA09_AHEAD_TENTHS",ahead,8);
  if(nAhead==1 && ahead[0]>=L'0' && ahead[0]<=L'9')p->ahead09=double(ahead[0]-L'0')/10.0;
  else if(nAhead==2 && ahead[0]==L'1' && ahead[1]==L'0')p->ahead09=1.0;
  alpha03hud::drawAheadPct.store(static_cast<uint32_t>(std::lround(p->ahead09*100)),std::memory_order_relaxed);
  alpha03hud::a09Enabled.store(p->timing09Enabled,std::memory_order_relaxed);
  alpha03hud::fenceAgeAt.store(0,std::memory_order_relaxed);
  alpha03hud::rawAgeAt.store(0,std::memory_order_relaxed);
  alpha03hud::rawReason.store(timing10::NoFeed,std::memory_order_relaxed);
  alpha03hud::rawRejects.store(0,std::memory_order_relaxed);
  Logger::info("[ALPHA14] QPC_TIMING_ARMED unit=us; receipt timestamps not hardware or scanout");
  Logger::info(str::format("[ALPHA16] EARLY_WARP adaptive=",p->early16," max_lead_us=28000," 
    " min_gpu_samples=4, preserves_original_present_timestamps=1"));
  Logger::info(str::format("[ALPHA09] TIMING_ARMED adaptation=1 enabled=",p->timing09Enabled," draw_ahead=",p->ahead09," input_delay_ms=0"));
  wchar_t refresh[8]{};
  p->lateRefresh=!(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA08_REFRESH",refresh,8)==1 && refresh[0]==L'0');
  p->splitSeed=false;
  {std::lock_guard<std::mutex> guard(continuousLifetime);liveContinuous.push_back(p.get());}
  alpha03hud::warpState.store(p->on?1:2,std::memory_order_relaxed);
  alpha03hud::decision.store(0,std::memory_order_relaxed);
  Logger::info(str::format("[ALPHA05] WARP_READY batch_coherent=1 pool_limit=",p->poolLimit," coverage_all=",p->allFrames," max_rotation_deg=2.5"));
  alpha03hud::sourceState.store(0,std::memory_order_relaxed);
  alpha03hud::sourceSubmitted.store(0,std::memory_order_relaxed);
  alpha03hud::sourcePosition.store(0,std::memory_order_relaxed);
  Logger::info("[ALPHA06] CAMERA_FEED_ARMED read_only=1 fallback=alpha05");
  alpha03hud::inputSubmitted.store(0,std::memory_order_relaxed);
  alpha03hud::poolLimit.store(p->poolLimit,std::memory_order_relaxed);
  alpha03hud::lateRefreshAccepted.store(0,std::memory_order_relaxed);
  alpha03hud::lateRefreshHeld.store(0,std::memory_order_relaxed);
  Logger::info(str::format("[ALPHA08] CAMERA_FEED_ARMED late_refresh=",p->lateRefresh," slots=",p->poolLimit));
  Logger::info(str::format("[ALPHA05] ARMED default=ON sync=async split_seed=",p->splitSeed,
    " F8=toggle all_pictures_locked=1 Alt+F12=stop"));
  return p.release();
}
void shutdownContinuousForDevice(DxvkDevice* device) {
  std::lock_guard<std::mutex> guard(continuousLifetime);
  for(auto* s:liveContinuous)if(s->device==device){
    s->on=false;s->stopped=true;
    alpha03hud::warpState.store(3,std::memory_order_relaxed);
    Logger::info("[ALPHA03] PRE_NGX_SHUTDOWN");
    releasePrivate(*s);
  }
}
static void logTurns14(const Continuous& s);
void destroyContinuous(Continuous* s) {
  if(!s)return;
  std::lock_guard<std::mutex> guard(continuousLifetime);
  if(s->menuGuard48)Logger::info(str::format("[ALPHA48] FINAL menu_checks=",s->menuChecks48," menu_bypasses=",s->menuBypasses48));
  if(s->rotation17)Logger::info(str::format("[ALPHA42] FINAL reserve_identity=",s->reserveIdentity42,
    " coverage_outside=",s->coverageOutside42," coverage_capped=",s->coverageCapped42,
    " coverage_failed=",s->coverageFailed42));
  if(s->rotation17)Logger::info(str::format("[ALPHA41] FINAL gain_rescue=",s->gainRescue41,
    " gain_dropped=",s->gainDropped41," roll_recovered=",s->rollRecovered41," roll_rejected=",s->rollRejected41,
    " target_failed=",s->targetFailed41," idle=",s->idle41,
    " warp_to_original=",s->warpToOriginal41," original_to_warp=",s->originalToWarp41,
    " unsafe_exit=",s->unsafeExit41," idle_exit=",s->idleExit41));
  if(s->rotation17)Logger::info(str::format("[ALPHA34] FINAL held_yaw=",s->heldYaw34," pitch_retry=",s->pitchRetry34," partial_axis=",s->partialAxis27," target_retry=",s->targetRetry27," target_recovered=",s->targetRecovered27," missing_slots=",s->missingSlots27," pool=",s->poolLimit," no_gpu_wait_added=1"));
  if(s->rotation17)Logger::info(str::format("[ALPHA25] FINAL ipc_contentions=",s->raw.ipcContention25,
    " cache_hits=",s->raw.ipcCache25," cache_misses=",s->raw.ipcMiss25,
    " adaptive_samples=",s->adaptiveSamples25," adaptive_extended=",s->adaptiveLarger25,
    " adaptive_avg_us=",s->adaptiveSamples25?s->adaptiveSum25/s->adaptiveSamples25:0u,
    " max_wake_us=",s->wakeMax25," no_forced_warps=1"));
  if(s->rotation17)Logger::info(str::format("[ALPHA22] FINAL forecast_used=",s->forecastUsed22,
    " forecast_submitted=",s->forecastSubmitted22,
    " forecast_capped=",s->forecastCapped22," no_history=",s->forecastNoHistory22,
    " stale_event=",s->forecastOld22," unstable_or_reversal=",s->forecastUnstable22,
    " total_forecast_degrees=",s->forecastAngleTotal22,
    " wake_us=",s->wakeUs22," configured_predict_us=",s->predictUs22,
    " input_to_photon_not_measured=1"));
  if(s->rotation17)Logger::info(str::format("[ALPHA21] FINAL dual_axis_samples=",s->dualAxisSamples21,
    " bounded_turns=",s->boundedTurns21," bounded_failed=",s->boundedFailed21,
    " tiny_motion_passthrough=",s->noMotion21,
    " base_id=",s->baseId21," base_raw=",s->baseRaw21,
    " base_source=",s->baseSource21," base_pose=",s->basePose21,
    " base_align=",s->baseAlign21," no_forced_stale_pose=1"));
  if(s->rotation17)Logger::info(str::format("[ALPHA19] FINAL retained_gain_epochs=",s->retainedCalibrationEpochs19,
    " filtered_micro_axis=",s->ignoredMinorAxis19,
    " skips_base_stamp=",s->skipReasons19[0]," skips_raw_feed=",s->skipReasons19[1],
    " skips_discontinuity=",s->skipReasons19[2]," skips_uncalibrated=",s->skipReasons19[3],
    " skips_rotation_range=",s->skipReasons19[4]," skips_target_invalid=",s->skipReasons19[5],
    " skips_pose_lock=",s->skipReasons19[6]," skips_other=",s->skipReasons19[7]));
  if(s->rotation17)Logger::info(str::format("[ALPHA17] FINAL submitted=",s->accepted17," skipped=",s->rejected17," partial_or_busy_batches=",s->unavailable17,
     " g1=",s->pictures17[0]," g2=",s->pictures17[1]," g3=",s->pictures17[2]," g4=",s->pictures17[3]," g5=",s->pictures17[4]," real=",s->pictures17[5]," scanout_not_measured=1"));
  releasePrivate(*s);
  logTurns14(*s);
  Logger::info(str::format("[ALPHA16] FINAL adaptive=",s->early16," measured_wakes=",s->measuredWake16,
    " early_wakes=",s->earlyWake16," total_wake_us=",s->earlyTotal12));
  Logger::info(str::format("[ALPHA14] RESPONSE predicted=",s->predictions12,
    " onsets=",s->starts12.load(std::memory_order_relaxed)," feedback=",s->feedback12," capped=",s->clamps12," total_lead_us=",s->leadTotal12,
    " paced=",s->paced12," adjusted=",s->adjusted12," total_wake_us=",s->earlyTotal12,
    " distinct_gpu=",s->uniqueMeasured12," draw_pct=",std::lround(s->ahead09*100)));
  Logger::info(str::format("[ALPHA14] FINAL aligned_frames=",s->alignedFrames,
    " aligned_raw_checks=",s->alignedUses," measured=",s->measured," rejected_markers=",s->rejectedMarkers,
    " distinct_reports=",s->distinctReports," raw0=",s->rawIndex[0]," raw1=",s->rawIndex[1]," raw2=",s->rawIndex[2]," rawR=",s->rawIndex[5]));
  for(unsigned n=0;n<6;++n)Logger::info(str::format("[ALPHA14] COVERAGE slot=",n,
    " sampled=",s->attempts11[n]," accepted=",s->accepted11[n]," raw=",s->rawIndex[n]," distinct=",s->newer11[n]));
  Logger::info(str::format("[ALPHA05] FINAL attempted=",s->attempted," copied=",s->copied,
    " accepted_present=",s->accepted," gpu_fence_completed=",s->completed," skipped_no_pose_or_motion=",s->noMotion,
    " busy_skips=",s->busySkips," batch_busy=",s->batchBusy," batch_reserved=",s->batchReserved," batch_no_pose=",s->batchNoPose," motion_gate_skips=",s->motionGateSkips," rendered_accepted=",s->renderedAccepted," first_signals=",s->firstSignals,
    " split_seed_waits=",s->splitWaits," cpu_enqueue_mean_ms=",s->copied?s->accumulatedMs/double(s->copied):0.0,
    " cpu_enqueue_max_ms=",s->maxCpuMs,
    " raw=",s->rawCopied," queued=",s->queuedCopied," prediction=",s->predictedCopied,
    " index0=",s->byIndex[0]," index1=",s->byIndex[1]," index2=",s->byIndex[2],
    " index3=",s->byIndex[3]," index4=",s->byIndex[4]," index5=",s->byIndex[5]));
  Logger::info(str::format("[ALPHA06] SOURCE_FINAL samples=",s->sourceSamples,
    " matched=",s->sourceMatched," rejected=",s->sourceRejected,
    " engine_pose_submitted=",s->sourceCopied," translation_submitted=",s->sourceTranslated));
  Logger::info(str::format("[ALPHA08] FINAL engine_input_submitted=",s->inputCopied," pool_limit=",s->poolLimit,
    " batch_reserved=",s->batchReserved," batch_busy=",s->batchBusy," batch_no_pose=",s->batchNoPose,
    " late_refresh_tried=",s->refreshTried," late_refresh_accepted=",s->refreshAccepted," late_refresh_held=",s->refreshHeld));
  Logger::info(str::format("[ALPHA09] FINAL picture_samples=",s->pictureSamples," interpolated_seeds=",s->interpolatedSeeds,
    " raw_pictures=",s->rawPictures," predicted_pictures=",s->predictedPictures," observed_event=",s->lastObservedEvent));
  Logger::info(str::format("[ALPHA09_FIX01] FINAL current_frame_fallback=",s->currentFrameFallback,
    " no_fresh_target=",s->noFreshTarget," target_limit_rejected=",s->limitRejected,
    " fallback_is_not_late_input=1"));
  Logger::info(str::format("[ALPHA14] RAW_FINAL ready=",s->rawDecisions[timing10::Ready].load(),
    " no_stamp=",s->rawDecisions[timing10::NoStamp].load()," no_feed=",s->rawDecisions[timing10::NoFeed].load(),
    " epoch=",s->rawDecisions[timing10::Epoch].load()," stale_base=",s->rawDecisions[timing10::StaleBase].load(),
    " no_new_event=",s->rawDecisions[timing10::NoNewEvent].load()," stale_event=",s->rawDecisions[timing10::StaleEvent].load(),
    " uncalibrated=",s->rawDecisions[timing10::Uncalibrated].load()," tiny=",s->rawDecisions[timing10::Tiny].load(),
    " large=",s->rawDecisions[timing10::Large].load()," invalid=",s->rawDecisions[timing10::Invalid].load(),
    " velocity_windows=",s->velocityWindows," target_limit_rejected=",s->limitRejected));
  alpha03hud::sourceState.store(0,std::memory_order_relaxed);
  liveContinuous.erase(std::remove(liveContinuous.begin(),liveContinuous.end(),s),liveContinuous.end());
  if(liveContinuous.empty())alpha03hud::warpState.store(0,std::memory_order_relaxed);
  delete s;
}
static bool gameForeground(const Continuous& s) {
  HWND fg=GetForegroundWindow();
  if(!fg)return false;
  DWORD a=0,b=0;GetWindowThreadProcessId(fg,&a);
  if(s.window&&IsWindow(s.window))GetWindowThreadProcessId(s.window,&b);
  // Keep the foreground restriction. A previously verified game PID may
  // still own the active window after a swapchain/HWND transition.
  return a!=0 && (a==b || (s.timing09Enabled && a==s.verifiedGamePid.load(std::memory_order_relaxed)));
}
// Check cursor at reservation AND late present. Fail closed if Windows
// cannot report cursor state. No waiting or change to the input forecast.
static bool menuGuard48(Continuous& s) {
  if(!s.menuGuard48)return false;
  CURSORINFO ci{};ci.cbSize=sizeof(ci);
  const bool bypass=!GetCursorInfo(&ci) || ci.flags!=0;
  ++s.menuChecks48;
  if(bypass)++s.menuBypasses48;
  if(bypass!=s.menuBypass48){
    s.menuBypass48=bypass;
    Logger::info(bypass?"[ALPHA48] MENU_BYPASS stock_picture=1":"[ALPHA48] GAMEPLAY_CURSOR_HIDDEN");
  }
  return bypass;
}
static bool edge(int key,bool& held,uint64_t& last) {
  const bool down=(GetAsyncKeyState(key)&0x8000)!=0;
  const auto now=GetTickCount64();
  const bool fire=down&&!held&&(!last||now-last>=650);
  held=down;if(fire)last=now;return fire;
}
static void stopContinuous(Continuous& s,const char* why) {
  s.on=false;s.stopped=true;
  alpha03hud::warpState.store(3,std::memory_order_relaxed);
  Logger::warn(str::format("[ALPHA03] DISABLED=",why,"; original FG path retained when queue is healthy"));
}
static void pollKeys(Continuous& s) {
  if(!gameForeground(s)){s.f8Held=s.pageUpHeld=s.pageDownHeld=true;return;}
  if((GetAsyncKeyState(VK_MENU)&0x8000)&&(GetAsyncKeyState(VK_F12)&0x8000)){stopContinuous(s,"Alt+F12");return;}
  if(s.timing09Enabled && !s.rotation17){
    double gain=s.ahead09;
    if(edge(VK_PRIOR,s.pageUpHeld,s.pageUpAt))gain=std::min(1.0,gain+0.1);
    if(edge(VK_NEXT,s.pageDownHeld,s.pageDownAt))gain=std::max(0.0,gain-0.1);
    if(std::abs(gain-s.ahead09)>0.001){s.ahead09=gain;alpha03hud::drawAheadPct.store(static_cast<uint32_t>(std::lround(gain*100)),std::memory_order_relaxed);
      Logger::info(str::format("[ALPHA09] DRAW_AHEAD=",gain));}
  }
  if(edge(VK_F8,s.f8Held,s.f8At)){
    s.timing12BySlot={};
    alpha03hud::leadAt12.store(0,std::memory_order_relaxed);
    alpha03hud::lastBatch11.store(0,std::memory_order_relaxed);
    alpha03hud::gpuAgeAt11.store(0,std::memory_order_relaxed);
    alpha03hud::rawAgeAt.store(0,std::memory_order_relaxed);
    alpha03hud::coverage11.store(0,std::memory_order_relaxed);
    alpha03hud::fenceAgeAt.store(0,std::memory_order_relaxed);for(auto& slot:s.slots)slot.inputPresent=false;s.on=!s.on;alpha03hud::warpState.store(s.on?1:2,std::memory_order_relaxed);Logger::info(s.on?"[ALPHA03] CONTINUOUS_ON":"[ALPHA03] CONTINUOUS_OFF");}
}
constexpr double alpha02Rad=3.14159265358979323846/180.0;
static bool rotationDelta(const std::array<float,16>& newer,const std::array<float,16>& reference,double& x,double& y,double& angle) {
  double r[3][3]{};
  for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)for(unsigned k=0;k<3;++k)
    r[i][j]+=double(newer[4*k+i])*double(reference[4*k+j]);
  x=r[2][1]-r[1][2];y=r[0][2]-r[2][0];const double z=r[1][0]-r[0][1];
  const double norm=std::sqrt(x*x+y*y+z*z);
  const double c=std::clamp((r[0][0]+r[1][1]+r[2][2]-1.0)*0.5,-1.0,1.0);
  angle=std::atan2(0.5*norm,c);
  if(!std::isfinite(angle)||norm<1e-7||angle>12.0*alpha02Rad)return false;
  x*=angle/norm;y*=angle/norm;return true;
}
void publishCamera(Continuous* s,const RtCamera& camera,uint32_t frameId) {
  if(!s)return;
  try {
    auto pose=matrix(camera.getWorldToView());
    std::lock_guard<std::mutex> l(s->poseMutex);
    PoseStamp stamp{};stamp.id=frameId;stamp.valid=s->raw.read(stamp.raw);
    if(s->rotation17 && !stamp.valid && (++s->rawWait18<=8 || s->rawWait18%240==0))
      Logger::warn(str::format("[ALPHA18] RAW_WAIT frame=",frameId,
        " raw_mapping_or_helper_missing=1"));
    // Capture the game-side main view at camera publication. The snapshot is
    // useful only when it agrees with this exact renderer pose. The reader
    // never calls a function in the game or changes its memory.
    if(s->sourceReader.sample(s->window,stamp.source)) {
      s->verifiedGamePid.store(s->sourceReader.pid,std::memory_order_relaxed);
      ++s->sourceSamples;
      double d=0,u=0;
      const bool matched=source06::aligned(stamp.source,pose,d,u);
      if(matched){
        ++s->sourceMatched;
        s->sourceConfidence=std::min(4u,s->sourceConfidence+1);
        stamp.sourceValid=s->sourceConfidence>=2;
        if(source06::inputAligned(stamp.source,0.6))s->inputConfidence=std::min(4u,s->inputConfidence+1);
        else s->inputConfidence=0;
        stamp.inputValid=stamp.sourceValid && s->inputConfidence>=2;
        if(s->havePose){
          const auto& prev=s->stamps[s->latestId%s->stamps.size()];
          if(prev.sourceValid && source06::length(source06::subtract(stamp.source.origin,prev.source.origin))>0.03)
            s->lastCameraMotion=GetTickCount64();
        }
      }else{++s->sourceRejected;s->sourceConfidence=0;s->inputConfidence=0;}
      alpha03hud::sourceState.store(stamp.sourceValid?2:1,std::memory_order_relaxed);
      if(s->sourceSamples<=8 || s->sourceSamples%240==0)
        Logger::info(str::format("[ALPHA06] SOURCE_SAMPLE frame=",frameId," matched=",matched,
          " rotation_error_deg=",d," position_error_source_units=",u," confidence=",s->sourceConfidence,
          " fov=",stamp.source.fov));
    }else{
      s->sourceConfidence=0;s->inputConfidence=0;
      alpha03hud::sourceState.store(s->sourceReader.connected?1:0,std::memory_order_relaxed);
      if(s->rotation17 && (++s->cameraWait18<=8 || s->cameraWait18%240==0)){
        Logger::warn(str::format("[ALPHA18] CAMERA_WAIT frame=",frameId,
          " reason=",s->sourceReader.lastFailure,
          " raw_stamp_valid=",stamp.valid,
          " reader_connected=",s->sourceReader.connected,
          " samples=",s->sourceSamples));
      }
    }
    double x=0,y=0,angle=0;
    const bool consecutive=s->havePose && uint32_t(frameId-s->latestId)==1;
    const bool rotated=consecutive && rotationDelta(pose,s->latest,x,y,angle);
    if(stamp.valid && s->rawEpoch11!=stamp.raw.epoch){
      // A focus change creates a new raw mouse epoch, but does NOT change the
      // game's mouse sensitivity by itself. Previous Alpha versions erased
      // the proven axis gains on every such change, creating a long interval
      // of uncalibrated_axis skips. Keep only validated same-process gains;
      // discard candidates/history and never mix counts between epochs.
      const bool retain=s->rotation17 && s->persist19 && (s->yaw.ready()||s->pitch.ready());
      s->rawEpoch11=stamp.raw.epoch;
      if(!retain){s->yaw={};s->pitch={};s->yawReported=false;s->pitchReported=false;}
      else{
        if(!s->yaw.ready()){s->yaw={};s->yawReported=false;}
        else{s->yaw.candidate=0;s->yaw.outliers=0;}
        if(!s->pitch.ready()){s->pitch={};s->pitchReported=false;}
        else{s->pitch.candidate=0;s->pitch.outliers=0;}
        ++s->retainedCalibrationEpochs19;
        if(s->retainedCalibrationEpochs19<=8 || s->retainedCalibrationEpochs19%30==0)
          Logger::info(str::format("[ALPHA19] CALIBRATION_RETAINED epoch=",stamp.raw.epoch,
            " yaw=",s->yaw.ready()," pitch=",s->pitch.ready()));
      }
      s->alignment.clear(); // Per-epoch input timing anchors are never retained.
    }
    if(rotated && angle>0.04*alpha02Rad)s->lastCameraMotion=GetTickCount64();
    if(consecutive && stamp.valid && rotated && angle<8*alpha02Rad) {
      const auto& prev=s->stamps[s->latestId%s->stamps.size()];
      if(prev.valid && prev.id==s->latestId && prev.raw.epoch==stamp.raw.epoch &&
         stamp.raw.tick>=prev.raw.tick && stamp.raw.tick-prev.raw.tick<timing10::ms(150)) {
        const double dx=double(stamp.raw.x-prev.raw.x),dy=double(stamp.raw.y-prev.raw.y);
        // Learn only reasonably dominant single-axis motion to avoid camera
        // roll / portal transitions and mismatched input-frame intervals.
        if(std::abs(dy)<=std::abs(dx)*0.5 && std::abs(x)<=std::abs(y)*0.7)s->yaw.learn(y,dx);
        if(std::abs(dx)<=std::abs(dy)*0.5 && std::abs(y)<=std::abs(x)*0.7)s->pitch.learn(x,dy);
        // Alpha21: when both axes move, the game camera's independently
        // verified INPUT angles let us fit each mouse axis without demanding
        // near-pure horizontal/vertical motion. All values are tied to this
        // frame, one input epoch, verified Source view and the renderer pose.
        // The existing StableGain outlier filter still validates repetitions.
        if(s->dualAxis21 && stamp.sourceValid && prev.sourceValid &&
           source06::inputAligned(stamp.source,0.4) &&
           source06::inputAligned(prev.source,0.4) &&
           std::abs(stamp.source.fov-prev.source.fov)<0.25 &&
           source06::length(source06::subtract(stamp.source.origin,prev.source.origin))<6.0){
          const double dyaw=std::remainder(stamp.source.inputAngles[1]-prev.source.inputAngles[1],360.0);
          const double dpitch=std::remainder(stamp.source.inputAngles[0]-prev.source.inputAngles[0],360.0);
          const double cp=std::cos(stamp.source.angles[0]*alpha02Rad);
          if(std::isfinite(dyaw)&&std::isfinite(dpitch)&&
             std::abs(dyaw)<7.0 && std::abs(dpitch)<7.0 && cp>0.5){
            const double gameYaw=-dyaw*cp*alpha02Rad;
            const double gamePitch=dpitch*alpha02Rad;
            // Corroborate axis direction and approximate magnitude with the
            // independently measured renderer delta before learning a gain.
            const bool yawCoherent=gameYaw*y>0.0 && std::abs(gameYaw)>=0.25*std::abs(y) &&
                                   std::abs(gameYaw)<=4.0*std::abs(y);
            const bool pitchCoherent=gamePitch*x>0.0 && std::abs(gamePitch)>=0.25*std::abs(x) &&
                                     std::abs(gamePitch)<=4.0*std::abs(x);
            if(std::abs(dx)>=3 && std::abs(dyaw)>=0.06 && yawCoherent)
              s->yaw.learn(gameYaw,dx);
            if(std::abs(dy)>=3 && std::abs(dpitch)>=0.06 && pitchCoherent)
              s->pitch.learn(gamePitch,dy);
            if(yawCoherent||pitchCoherent)++s->dualAxisSamples21;
          }
        }
        if(s->yaw.ready()&&!s->yawReported){s->yawReported=true;Logger::info("[ALPHA03] RAW_YAW_CALIBRATED");}
        if(s->pitch.ready()&&!s->pitchReported){s->pitchReported=true;Logger::info("[ALPHA03] RAW_PITCH_CALIBRATED");}
        if(!s->yaw.ready())s->yawReported=false;
        if(!s->pitch.ready())s->pitchReported=false;
      }
    }
    // A raw snapshot from CS publication can already include part of the
    // next game tick. Estimate the consumed prefix, never add both poses.
    stamp.anchor=stamp.raw;
    if(!stamp.valid || !consecutive || !stamp.sourceValid || !s->align11 ||
       !source06::rigid(pose) || !source06::rigid(s->latest)){
      s->alignment.clear();
    }else{
      double r[3][3]{};source06::Vec axis{};
      const double delta=source06::relativeRotation(pose,s->latest,r,axis);
      const auto& prev=s->stamps[s->latestId%s->stamps.size()];
      if(!prev.sourceValid || !std::isfinite(delta) || delta>8*alpha02Rad ||
         std::abs(stamp.source.fov-prev.source.fov)>0.5 ||
         source06::length(source06::subtract(stamp.source.origin,prev.source.origin))>12.0){
        s->alignment.clear();
      }else{
        stamp.offsetMs=s->alignment.add(s->raw.recent,timing10::nowUs(),axis[1]*delta,axis[0]*delta,stamp.anchor);
        if(stamp.offsetMs){
          stamp.fittedYaw=s->alignment.yawGain;stamp.fittedPitch=s->alignment.pitchGain;
          ++s->alignedFrames;
        }else if(prev.valid && prev.id==s->latestId &&
                 timing12::onset(s->raw.recent,prev.raw,timing10::nowUs(),delta,
                   s->yaw.ready()?s->yaw.value:0.0,s->pitch.ready()?s->pitch.value:0.0,stamp.anchor)){
          s->lastCameraMotion=GetTickCount64();
          s->starts12.fetch_add(1,std::memory_order_relaxed);
        }
      }
    }
    s->stamps[frameId%s->stamps.size()]=stamp;
    s->latest=pose;s->latestId=frameId;s->havePose=true;s->latestAt=std::chrono::steady_clock::now();
  } catch(...) {std::lock_guard<std::mutex> l(s->poseMutex);s->havePose=false;}
}
static bool sameExtent(VkExtent3D a,VkExtent3D b){return a.width==b.width&&a.height==b.height&&a.depth==b.depth;}
enum class PoseSource { Raw,Queued,Prediction,Source,CurrentFrame };
static const char* sourceName(PoseSource s){return s==PoseSource::Source?"verified_game_camera":s==PoseSource::Raw?"raw_mouse_relative_to_camera":s==PoseSource::Queued?"newer_queued_camera":s==PoseSource::CurrentFrame?"interpolated_current_frame":"bounded_prediction";}
// poseMutex protects the reader and the matching stamp ring on both threads.
// Mode 0 captures alignment diagnostics while leaving Alpha05 behavior intact.
static bool sourceCorrection(Continuous& s,uint32_t frameId,const std::array<float,16>& frame,
                             std::array<float,16>& target,double& degrees,double& translation,double& ageMs,bool* usedInput=nullptr) {
  if(usedInput)*usedInput=false;
  const auto& stamp=s.stamps[frameId%s.stamps.size()];
  if(!s.sourceReader.mode || !stamp.sourceValid || stamp.id!=frameId)return false;
  source06::Sample late{};
  if(!s.sourceReader.sample(s.window,late))return false;
  const uint64_t now=GetTickCount64();
  if(now<stamp.source.tick||now-stamp.source.tick>120||now<late.tick||now-late.tick>20)return false;
  // Use only the bounded input residual after matching successive main-view
  // samples. The ordinary Alpha06 pose correction remains the fallback.
  if(s.engineInput && stamp.inputValid && source06::correctedInput(stamp.source,late,frame,
      s.sourceReader.mode==1,target,degrees,translation)) {
    if(usedInput)*usedInput=true;
    ageMs=static_cast<double>(now-late.tick);return true;
  }
  if(!source06::corrected(stamp.source,late,frame,s.sourceReader.mode==1,target,degrees,translation))return false;
  ageMs=static_cast<double>(now-late.tick);return true;
}
// Called only under poseMutex. A raw sample must contain real post-anchor
// movement, have the same focus epoch, and have calibrated axes. Do not depend
// on lastCameraMotion: the first movement after idle is precisely the case
// where a newer raw sample can precede a newer game pose.
static bool lateRawDelta(Continuous& s,uint32_t frameId,double& x,double& y,double& ageMs,input02::RawSample* used=nullptr,
                         const input02::RawSample* observed=nullptr,bool validRead=false) {
  const auto& base=s.stamps[frameId%s.stamps.size()];
  auto reason=[&](timing10::Reason r){
    s.rawDecisions[r].fetch_add(1,std::memory_order_relaxed);
    alpha03hud::rawReason.store(unsigned(r),std::memory_order_relaxed);
    if(r!=timing10::Ready)alpha03hud::rawRejects.fetch_add(1,std::memory_order_relaxed);
    return r==timing10::Ready;
  };
  input02::RawSample sample{};
  if(!base.valid || base.id!=frameId)return reason(timing10::NoStamp);
  if(observed){
    if(!validRead)return reason(timing10::NoFeed);
    sample=*observed;
  }else if(!s.raw.read(sample))return reason(timing10::NoFeed);
  const uint64_t tick=timing10::nowUs();
  const auto validation=timing10::validate(base.anchor,sample,tick);
  if(validation!=timing10::Ready)return reason(validation);
  const double dx=double(sample.x)-double(base.anchor.x),dy=double(sample.y)-double(base.anchor.y);
  const bool fy=base.fittedYaw!=0,fp=base.fittedPitch!=0;
  bool single13=false;
  const auto angular=timing13::angular(dx,dy,fy||s.yaw.ready(),fp||s.pitch.ready(),
    fy?base.fittedYaw:s.yaw.value,fp?base.fittedPitch:s.pitch.value,x,y,single13);
  if(single13 && !s.wide13)return reason(timing10::Uncalibrated);
  if(single13)++s.single13;
  if(base.offsetMs && angular==timing10::Ready)++s.alignedUses;
  if(angular!=timing10::Ready)return reason(angular);
  ageMs=timing10::toMs(tick-sample.lastEvent);
  if(used)*used=sample;
  return reason(timing10::Ready);
}
static bool rawRotationTarget(Capture& a,double x,double y,double& degrees,double limit=1.25) {
  const double magnitude=std::hypot(x,y);
  if(!std::isfinite(magnitude)||magnitude<0.025*alpha02Rad)return false;
  const double applied=std::min(magnitude,limit*alpha02Rad);
  x/=magnitude;y/=magnitude;
  const double ca=std::cos(applied),sa=std::sin(applied),t=1.0-ca;
  const double rot[3][3]={{ca+x*x*t,x*y*t,y*sa},{y*x*t,ca+y*y*t,-x*sa},{-y*sa,x*sa,ca}};
  a.targetWorld=a.world;
  for(unsigned col=0;col<4;++col)for(unsigned row=0;row<3;++row){
    double v=0;for(unsigned k=0;k<3;++k)v+=rot[row][k]*a.world[4*col+k];a.targetWorld[4*col+row]=float(v);
  }
  degrees=applied/alpha02Rad;return true;
}
static bool cameraCorrection(Continuous& s,Capture& a,double& degrees,PoseSource& source,double& ageMs) {
  s.batchTranslation=0;s.batchInput=false;
  double x=0,y=0,angle=0;
  bool chosen=false;
  {
    std::unique_lock<std::mutex> guard(s.poseMutex,std::try_to_lock);
    if(!guard.owns_lock())return false;
    if(sourceCorrection(s,a.frameId,a.world,a.targetWorld,degrees,s.batchTranslation,ageMs,&s.batchInput)){
      source=PoseSource::Source;return true;
    }
    input02::RawSample rawSample{};
    if(lateRawDelta(s,a.frameId,x,y,ageMs,&rawSample)) {
      chosen=true;source=PoseSource::Raw;
      if(s.timing09Enabled){s.inputTick09=rawSample.lastEvent;s.inputEpoch09=rawSample.epoch;s.inputEvents09=rawSample.events;}
    }
    if(!chosen) {
      const uint32_t ahead=s.latestId-a.frameId;
      const auto age=std::chrono::steady_clock::now()-s.latestAt;
      if(s.havePose&&ahead>=1&&ahead<=2&&age<std::chrono::milliseconds(150)&&rotationDelta(s.latest,a.world,x,y,angle)){
        source=PoseSource::Queued;chosen=true;
      }
    }
  }
  if(!chosen && s.prediction && rotationDelta(a.world,a.previousWorld,x,y,angle)){
    x*=0.35;y*=0.35;source=PoseSource::Prediction;chosen=true;
  }
  if(!chosen)return false;
  return rawRotationTarget(a,x,y,degrees);
}
static void logTurns14(const Continuous& s) {
  Logger::info(str::format("[ALPHA14] TURNS checked=",s.checked14," verified=",s.verified14,
    " unverified=",s.failed14," projection=",s.projection14," jump=",s.jump14,
    " missing=",s.missing14," sweep=",s.routes14[1]," old=",s.routes14[2],
    " large=",s.routes14[3]," reversed=",s.routes14[4]));
}
// Called only on the presentation thread with the pose lock held.
static bool verifyTurn14(const Continuous& s,uint32_t id,const source06::Mat& oldView,
                         const source06::Mat& frame,double yaw){
  if(!s.turns14 || !s.wide13 || !s.timing09Enabled || !s.havePose)return false;
  const auto& prev=s.stamps[(id-1u)%s.stamps.size()];
  const auto& cur=s.stamps[id%s.stamps.size()];
  const double gain=cur.fittedYaw!=0?cur.fittedYaw:(s.yaw.ready()?s.yaw.value:0.0);
  return timing14::corroborated(prev,cur,id,oldView,frame,yaw,gain);
}
// The newest input is already in s.raw.recent. Reuse that single IPC read.
// Require uninterrupted camera continuity when a newer pose is available.
static timing14::Route turnWindow14(const Continuous& s,const Capture& a,double& out){
  using Route=timing14::Route;
  const auto& base=s.stamps[a.frameId%s.stamps.size()];
  if(!s.turns14 || !s.wide13 || !s.havePose || !base.valid || !base.sourceValid ||
     base.id!=a.frameId || uint32_t(s.latestId-a.frameId)>2u)return Route::Normal;
  double d=0,u=0;
  if(!source06::aligned(base.source,a.world,d,u))return Route::Normal;
  const auto& next=s.stamps[s.latestId%s.stamps.size()];
  if(next.id!=s.latestId || !next.valid || !next.sourceValid ||
     next.raw.epoch!=base.anchor.epoch ||
     !source06::aligned(next.source,s.latest,d,u))return Route::Normal;
  for(uint32_t n=1;n<=uint32_t(s.latestId-a.frameId);++n){
    const auto& cur=s.stamps[(a.frameId+n)%s.stamps.size()];
    const auto& prev=s.stamps[(a.frameId+n-1u)%s.stamps.size()];
    if(!cur.valid || cur.id!=a.frameId+n || !cur.sourceValid || !source06::valid(cur.source) ||
       cur.raw.epoch!=base.anchor.epoch || cur.source.tick<prev.source.tick ||
       std::abs(cur.source.fov-base.source.fov)>0.5 ||
       source06::length(source06::subtract(cur.source.origin,prev.source.origin))>12.0)return Route::Normal;
    const auto older=source06::view(prev.source),newer=source06::view(cur.source);
    double yaw=0;
    const auto gate=timing14::inspect(older,newer,a.projection,a.projection,yaw);
    if(gate!=timing14::Gate::Normal &&
       (gate!=timing14::Gate::CheckTurn || !verifyTurn14(s,a.frameId+n,older,newer,yaw)))return Route::Normal;
  }
  const double gain=base.fittedYaw!=0?base.fittedYaw:(s.yaw.ready()?s.yaw.value:0.0);
  return timing14::recentYaw(s.raw.recent,base.anchor,timing10::nowUs(),gain,s.sweep14,out);
}

// Alpha09: each picture chooses its own current input, instead of refusing
// a late sample because it disagrees with the first picture's pose source.
// Prefer calibrated post-camera raw counts; do not add the same full mouse
// delta to the newer Source pose. Source position is only used on real frames.
static bool pictureCorrection(Continuous& s,Capture& a,uint32_t index,bool real,
                              double& degrees,PoseSource& source,double& ageMs) {
  s.route14=timing14::Route::Normal;
  double bound13=2.5;
  s.extra12={};s.clipped12=false;
  ++s.pictureSamples;s.inputTick09=s.inputEpoch09=s.inputEvents09=0;
  const auto frame=a.world;
  s.batchInput=false;s.batchTranslation=0;
  bool have=false;
  {
    std::unique_lock<std::mutex> guard(s.poseMutex,std::try_to_lock);
    if(guard.owns_lock()){
      double x=0,y=0;input02::RawSample sample{};
      input02::RawSample observed14{};
      const bool got14=s.raw.read(observed14);
      double stroke14=0;
      const auto route14=got14?turnWindow14(s,a,stroke14):timing14::Route::Normal;
      if(route14!=timing14::Route::Normal){
        auto seed=frame;
        if(!real && (!s.batchGenerated || index>=s.batchGenerated ||
           !timing14::seedAt(a.previousWorld,frame,double(index+1u)/double(s.batchGenerated+1u),seed)))return false;
        // Preserve each picture's center. Apply only the observed horizontal
        // suffix, no velocity prediction and no generated-to-real catch-up.
        a.world=seed;
        if(!rawRotationTarget(a,0,stroke14,degrees,4.0) || !source06::rigid(a.targetWorld)){
          a.world=frame;return false;
        }
        s.route14=route14;
        s.clipped12=std::abs(stroke14)>4.0*alpha02Rad;
        s.inputTick09=observed14.lastEvent;s.inputEpoch09=observed14.epoch;
        s.inputEvents09=observed14.events;source=PoseSource::Raw;
        ageMs=timing10::toMs(timing10::nowUs()-observed14.lastEvent);
        ++s.rawPictures;
        if(!real)++s.interpolatedSeeds;
        alpha03hud::rawReason.store(unsigned(timing10::Ready),std::memory_order_relaxed);
        return true;
      }
      if(s.sweep14)return false;
      if(lateRawDelta(s,a.frameId,x,y,ageMs,&sample,&observed14,got14)){
        const auto& stamp=s.stamps[a.frameId%s.stamps.size()];
        const double gY=stamp.fittedYaw!=0?stamp.fittedYaw:(s.yaw.ready()?s.yaw.value:0.0);
        const double gP=stamp.fittedPitch!=0?stamp.fittedPitch:(s.pitch.ready()?s.pitch.value:0.0);
        const unsigned which=real?5u:index;
        if(which<6u){
          s.extra12=timing12::predict(s.raw.recent,s.timing12BySlot[which],
                                     timing10::nowUs(),x,y,gP,gY,s.ahead09);
          if(s.extra12.leadMs>0)++s.velocityWindows;
          x+=s.extra12.pitch;y+=s.extra12.yaw;
        }
        bound13=timing13::turnLimit(s.wide13,ageMs);
        // Alpha15: small allowance for freshly sampled turns that A14 capped.
        // Never relax the cap on older samples or failed calibration.
        if(s.wide13 && std::isfinite(ageMs) && ageMs>=0.0 && ageMs<=8.0 &&
           (s.yaw.ready() || stamp.fittedYaw!=0))
          bound13=std::min(5.0,bound13+0.75);
        s.clipped12=std::hypot(x,y)>bound13*alpha02Rad;
        have=rawRotationTarget(a,x,y,degrees,bound13);
        if(have){source=PoseSource::Raw;s.inputTick09=sample.lastEvent;s.inputEpoch09=sample.epoch;s.inputEvents09=sample.events;
          ++s.rawPictures;if(s.extra12.moved())++s.predictedPictures;}
      }
    }
  }
  if(s.sweep14)return false;
  if(!have)have=cameraCorrection(s,a,degrees,source,ageMs);
  auto seed=frame;
  bool interpolated=false;
  if(!real && s.batchGenerated && index<s.batchGenerated){
    bool projectionStable=true;
    for(unsigned i=0;i<16;++i)if(std::abs(a.projection[i]-a.previousProjection[i])>0.02f)projectionStable=false;
    if(projectionStable)interpolated=timing09::interpolate(a.previousWorld,frame,
      double(index+1)/double(s.batchGenerated+1),seed);
  }
  // With no newer input, bring the interpolated orientation all the way
  // to the known frame within the normal angular limit. Never extrapolate
  // from the previous frame or count this as a new mouse report.
  auto target=a.targetWorld;
  if(!have){
    ++s.noFreshTarget;
    if(real||!interpolated)return false;
    target=frame;
    source=PoseSource::CurrentFrame;
    s.batchTranslation=0;s.batchInput=false;ageMs=0;
    s.inputTick09=s.inputEpoch09=s.inputEvents09=0;
  }
  if(source==PoseSource::Raw){
    double rel12[3][3]{};source06::Vec axis12{};
    if(source06::relativeRotation(target,seed,rel12,axis12)>bound13*alpha02Rad)s.clipped12=true;
  }
  // Real-frame depth still approximates generated-frame depth. Do not
  // predict translation on generated frames; the seed's center is retained.
  if(!timing09::limitTarget(seed,target,real && source==PoseSource::Source && s.batchTranslation>0.0,a.targetWorld,degrees,s.batchTranslation,bound13)){
    ++s.limitRejected;
    // Preserve the safety threshold. If only the desired late target is rejected,
    // try the already validated generated-view interpolation toward the current frame.
    if(real || !interpolated || source==PoseSource::CurrentFrame ||
       !timing09::limitTarget(seed,frame,false,a.targetWorld,degrees,s.batchTranslation)){
      a.world=frame;return false;
    }
    source=PoseSource::CurrentFrame;s.batchInput=false;ageMs=0;
    s.inputTick09=s.inputEpoch09=s.inputEvents09=0;
  }
  a.world=seed;
  if(interpolated)++s.interpolatedSeeds;
  if(source==PoseSource::CurrentFrame)++s.currentFrameFallback;
  return true;
}
// Alpha08: sample again at the existing later-image recording point. No new
// GPU waits or changes to queue/semaphore ownership. Keep the initial source
// for the entire batch; accept only a small, validated target step. If the
// newer sample is stale, unavailable, or a discontinuity, hold the prior pose.
static void refreshLateTarget(Continuous& s,Capture& a) {
  if(!s.lateRefresh||!s.batchPoseValid)return;
  const auto source=static_cast<PoseSource>(s.batchSource);
  if(source!=PoseSource::Source && source!=PoseSource::Raw)return;
  ++s.refreshTried;
  bool ok=false,usedInput=s.batchInput;
  double degrees=s.batchDegrees,translation=s.batchTranslation;
  double age=s.batchRawAge;
  a.targetWorld=s.batchTarget;
  {
    std::unique_lock<std::mutex> guard(s.poseMutex,std::try_to_lock);
    if(guard.owns_lock()) {
      if(source==PoseSource::Source) {
        ok=sourceCorrection(s,a.frameId,a.world,a.targetWorld,degrees,translation,age,&usedInput);
        // Do not switch between engine-angle residual and plain camera inside a batch.
        if(usedInput!=s.batchInput)ok=false;
      } else {
        double x=0,y=0;
        if(lateRawDelta(s,a.frameId,x,y,age))ok=rawRotationTarget(a,x,y,degrees);
      }
    }
  }
  if(ok && source06::lateStepAllowed(s.batchTarget,a.targetWorld)) {
    s.batchTarget=a.targetWorld;s.batchDegrees=degrees;
    s.batchTranslation=translation;s.batchRawAge=age;
    ++s.refreshAccepted;alpha03hud::lateRefreshAccepted.fetch_add(1,std::memory_order_relaxed);
  } else {
    ++s.refreshHeld;alpha03hud::lateRefreshHeld.fetch_add(1,std::memory_order_relaxed);
  }
  a.targetWorld=s.batchTarget;
}
// The fence belongs to us, not a rotating stock command-list pool.
// Completion is checked without blocking; busy frames use the original FG path.
static bool readyForReuse(Continuous& s,WarpSlot& slot) {
  if(slot.capture && slot.capture->c.abandon)return false;
  if(slot.depthPending && !sealDepth(slot)){stopContinuous(s,"unsealed depth copy");return false;}
  if(!slot.inFlight)return true;
  auto& c=slot.capture->c;
  const auto r=c.renderer->vkd()->vkGetFenceStatus(c.device,c.fence);
  if(r==VK_NOT_READY){++s.busySkips;alpha03hud::busy.fetch_add(1,std::memory_order_relaxed);
    alpha03hud::decision.store(2,std::memory_order_relaxed);return false;}
  if(r!=VK_SUCCESS){c.abandon=true;stopContinuous(s,"private fence error");return false;}
  consumeMarker11(s,slot);
  if(slot.flightWarp)++s.completed;
  if(s.timing09Enabled && s.on && slot.flightWarp && slot.inputPresent && slot.inputTick &&
     (slot.inputEpoch>s.lastObservedEpoch || (slot.inputEpoch==s.lastObservedEpoch && slot.inputEvents>s.lastObservedEvent))){
    const uint64_t now=timing10::nowUs();
    if(timing10::fresh(now,slot.inputTick,timing10::ms(250))){
      s.lastObservedEpoch=slot.inputEpoch;s.lastObservedEvent=slot.inputEvents;
      alpha03hud::fenceAgeUs.store(now-slot.inputTick,std::memory_order_relaxed);
      alpha03hud::fenceAgeAt.store(alpha03hud::nowMs(),std::memory_order_release);
    }
  }
  slot.inputTick=slot.inputEpoch=slot.inputEvents=0;slot.inputPresent=false;
  slot.inFlight=false;slot.flightWarp=false;return true;
}
static void submitPrivate(Continuous& s,WarpSlot& slot,VkQueue q,bool hasCommands,VkSemaphore signal,bool warp) {
  auto& c=slot.capture->c;
  if(hasCommands)vkCheck(c.renderer->vkd()->vkEndCommandBuffer(slot.cmd),"Alpha03 end");
  const auto reset=c.renderer->vkd()->vkResetFences(c.device,1,&c.fence);
  if(reset!=VK_SUCCESS){c.abandon=true;vkCheck(reset,"Alpha05 reset fence");}
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  if(hasCommands){si.commandBufferCount=1;si.pCommandBuffers=&slot.cmd;}
  if(signal){si.signalSemaphoreCount=1;si.pSignalSemaphores=&signal;}
  if(warp && slot.marked11)slot.enqueueUs=timing10::nowUs();
  const auto r=c.renderer->vkd()->vkQueueSubmit(q,1,&si,c.fence);
  if(r!=VK_SUCCESS){c.abandon=true;vkCheck(r,"Alpha03 submit");}
  slot.inFlight=true;slot.flightWarp=warp;slot.depthPending=false;
  if(signal)++s.firstSignals;
}
static void gpuOrder(WarpSlot& slot) {
  VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  barrier.srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  barrier.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  slot.capture->c.renderer->vkd()->vkCmdPipelineBarrier(slot.cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&barrier,0,nullptr,0,nullptr);
}
static void prepareContinuous(Continuous& s,WarpSlot& slot,DxvkDevice* renderer,
    VkExtent3D color,VkExtent3D depth) {
  if(slot.capture && sameExtent(slot.capture->size[Color],color) &&
       sameExtent(slot.capture->size[Depth],depth))return;
  // readyForReuse confirmed previous submissions are fence-complete; resize can recreate
  // the private feature and images. Never free uncertain in-flight resources.
  if(!releaseSlot(s,slot))throw std::runtime_error("Previous private resource release failed");
  slot.outputInitialized=false;slot.evalId=0;
  auto p=std::make_unique<Capture>(renderer);auto& c=p->c;
  p->size[Color]=color;p->size[Depth]=depth;p->size[Output]=color;
  old::makeImage(c,c.images[Color],VK_FORMAT_R8G8B8A8_UNORM,false,color.width,color.height,true);
  old::makeImage(c,c.images[Depth],VK_FORMAT_R32_SFLOAT,false,depth.width,depth.height,false);
  old::makeImage(c,c.images[Output],VK_FORMAT_R8G8B8A8_UNORM,true,color.width,color.height,false);
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkCheck(renderer->vkd()->vkCreateFence(c.device,&fi,nullptr,&c.fence),"Test09 fence");
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.queueFamilyIndex=renderer->queues().__DLFG_QUEUE.queueFamily;
  vkCheck(renderer->vkd()->vkCreateCommandPool(c.device,&pci,nullptr,&c.pool),"Test09 pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=c.pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;
  vkCheck(renderer->vkd()->vkAllocateCommandBuffers(c.device,&ai,&slot.cmd),"Test09 command buffer");
  slot.capture=std::move(p);
  Logger::info(str::format("[ALPHA03] RESOURCES_CREATED color=",color.width,"x",color.height,
    " depth=",depth.width,"x",depth.height," readback=0"));
}
static void prepareRotation17(Continuous& s,WarpSlot& slot,DxvkDevice* renderer,VkExtent3D e) {
  if(slot.capture && slot.gpu17 && sameExtent(slot.capture->size[Color],e))return;
  if(!releaseSlot(s,slot))throw std::runtime_error("Alpha17 previous slot unsafe");
  auto p=std::make_unique<Capture>(renderer);auto& c=p->c;
  p->size[Color]=p->size[Output]=e;
  old::makeImage(c,c.images[Color],VK_FORMAT_R8G8B8A8_UNORM,false,e.width,e.height,true);
  old::makeImage(c,c.images[Output],VK_FORMAT_R8G8B8A8_UNORM,true,e.width,e.height,false);
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkCheck(renderer->vkd()->vkCreateFence(c.device,&fi,nullptr,&c.fence),"Alpha17 fence");
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pci.queueFamilyIndex=renderer->queues().__DLFG_QUEUE.queueFamily;
  vkCheck(renderer->vkd()->vkCreateCommandPool(c.device,&pci,nullptr,&c.pool),"Alpha17 pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=c.pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;
  vkCheck(renderer->vkd()->vkAllocateCommandBuffers(c.device,&ai,&slot.cmd),"Alpha17 command buffer");
  auto gpu=std::make_unique<Rotation17Gpu>(c);gpu->init();
  slot.capture=std::move(p);slot.gpu17=std::move(gpu);
}
static bool recordRotation17(Continuous& s,DxvkDevice* renderer,const Rc<DxvkImageView>& color,
                             const RtCamera& camera,uint32_t frameId,uint32_t generatedCount) {
  if(!generatedCount||generatedCount>5||!compatible(color,VK_FORMAT_R8G8B8A8_UNORM)||
     !(color->imageInfo().usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return false;
  try{
    const auto& qs=renderer->queues();const auto& fg=qs.__DLFG_QUEUE;
    if(!fg.queueHandle||fg.queueHandle!=qs.present.queueHandle||fg.queueHandle==qs.graphics.queueHandle||
       fg.queueHandle==qs.transfer.queueHandle||fg.queueHandle==qs.asyncCompute.queueHandle)
      throw std::runtime_error("Alpha17 needs dedicated FG/present queue");
    if(!s.queueChecked){
      uint32_t n=0;renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(renderer->adapter()->handle(),&n,nullptr);
      std::vector<VkQueueFamilyProperties> props(n);
      renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(renderer->adapter()->handle(),&n,props.data());
      if(fg.queueFamily>=n||!(props[fg.queueFamily].queueFlags&VK_QUEUE_COMPUTE_BIT))throw std::runtime_error("Alpha17 FG queue cannot compute");
      const auto gran=props[fg.queueFamily].minImageTransferGranularity;
      if(gran.width!=1||gran.height!=1||gran.depth!=1)throw std::runtime_error("Alpha17 transfer granularity");
      s.timestampBits=props[fg.queueFamily].timestampValidBits;
      s.periodNs=double(renderer->adapter()->deviceProperties().limits.timestampPeriod);s.queueChecked=true;
    }
    const auto world=matrix(camera.getWorldToView()),prev=matrix(camera.getPreviousWorldToView());
    const auto proj=matrix(camera.getViewToProjection()),prevP=matrix(camera.getPreviousViewToProjection());
    if(!source06::rigid(world)||!source06::rigid(prev))return false;
    for(unsigned i=0;i<16;++i)if(std::abs(proj[i]-prevP[i])>0.02f)return false;
    double r[3][3]{};source06::Vec axis{};
    if(source06::relativeRotation(world,prev,r,axis)>24*alpha02Rad||source06::length(source06::subtract(source06::center(world),source06::center(prev)))>12.0)return false;
    reflex2_alpha17::Push identity{};if(!reflex2_alpha17::homography(world,world,proj,proj,identity))return false;
    // Reserve as many independently fenced slots as possible. No stock depth copies.
    // The first slot owns the deferred first-present semaphore, even if its Warp skips.
    std::array<WarpSlot*,6> selected{};unsigned found=0;
    for(unsigned i=0;i<s.poolLimit && found<generatedCount+1;++i){
      auto& slot=s.slots[i];if(!readyForReuse(s,slot)){if(s.stopped)return false;continue;}
      prepareRotation17(s,slot,renderer,color->imageInfo().extent);
      auto& a=*slot.capture;a.world=world;a.previousWorld=prev;a.projection=proj;a.previousProjection=prevP;a.frameId=frameId;
      if(s.timestampBits>=36 && !slot.marker11){VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};qi.queryType=VK_QUERY_TYPE_TIMESTAMP;qi.queryCount=2;
        VkQueryPool qp=VK_NULL_HANDLE;if(renderer->vkd()->vkCreateQueryPool(renderer->handle(),&qi,nullptr,&qp)==VK_SUCCESS)slot.marker11=qp;}
      selected[found++]=&slot;
    }
    s.missingSlots27+=generatedCount+1-found;
    if(!found){++s.unavailable17;return false;}
    s.batch=selected;s.batchCount=generatedCount+1;s.pending=true;
    if(found<s.batchCount)++s.unavailable17;
    ++s.batchReserved;return true;
  }catch(const std::exception& e){stopContinuous(s,e.what());}catch(...){stopContinuous(s,"Alpha17 setup failure");}
  return false;
}
static void configureContinuous(WarpSlot& slot,VkQueue q);
bool recordContinuous(Continuous* s,DxvkDevice* renderer,VkCommandBuffer cmd,
                const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,
                const RtCamera& camera,uint32_t frameId,uint32_t generatedCount) {
  if(!s)return false;
  alpha03hud::coverage11.store(0,std::memory_order_relaxed);
  s->fresh13=0;
  alpha03hud::inBatchFresh13.store(0,std::memory_order_relaxed);
  s->pending=false;s->batchReady=false;s->batchCount=0;s->batchPoseValid=false;s->batch={};
  s->batchGenerated=generatedCount;
  if(generatedCount>5)return false;
  if(generatedCount!=0 && s->checked14%120u==0u && s->batchReserved%120u==0u)Logger::info(str::format("[ALPHA26] BATCH generated=",generatedCount));
  if(s->stopped)return false;
  pollKeys(*s);
  if(!s->on || s->stopped || alpha03hud::menu11.load(std::memory_order_relaxed) || !gameForeground(*s) || menuGuard48(*s)){alpha03hud::decision.store(5,std::memory_order_relaxed);return false;}
  if(s->rotation17)return recordRotation17(*s,renderer,color,camera,frameId,generatedCount);
  s->sweep14=false;
  if(++s->checked14%48u==0u)logTurns14(*s);
  source06::Mat world14{},prev14{};
  auto gate14=timing14::Gate::Geometry;
  double yaw14=0;
  try {
    world14=matrix(camera.getWorldToView());prev14=matrix(camera.getPreviousWorldToView());
    gate14=timing14::inspect(prev14,world14,matrix(camera.getPreviousViewToProjection()),
                                      matrix(camera.getViewToProjection()),yaw14);
  } catch(const std::runtime_error&) {gate14=timing14::Gate::Geometry;}
  if(gate14==timing14::Gate::Projection){
    ++s->projection14;alpha03hud::decision.store(8,std::memory_order_relaxed);return false;
  }
  if(gate14==timing14::Gate::Geometry || gate14==timing14::Gate::Jump){
    ++s->jump14;alpha03hud::decision.store(7,std::memory_order_relaxed);return false;
  }
  // Avoid unnecessary depth copies while idle, but wake for newly arrived mouse
  // input even if the most recently published camera has not moved yet.
  {
    std::unique_lock<std::mutex> guard(s->poseMutex,std::try_to_lock);
    if(!guard.owns_lock()) {
      ++s->motionGateSkips;alpha03hud::poseBusy.fetch_add(1,std::memory_order_relaxed);
      alpha03hud::decision.store(6,std::memory_order_relaxed);return false;
    }
    if(gate14==timing14::Gate::CheckTurn){
      if(!verifyTurn14(*s,frameId,prev14,world14,yaw14)){
        ++s->failed14;
        // Alpha15: a fast ordinary turn must not discard all four pictures
        // when a fresh, independently bounded mouse delta is available.
        // Projection, matrix, geometry and >24-degree jump gates still reject.
        double freshPitch15=0,freshYaw15=0,freshAge15=0;
        const bool fresh15=lateRawDelta(*s,frameId,freshPitch15,freshYaw15,freshAge15);
        const double radians15=std::hypot(freshPitch15,freshYaw15);
        if(!fresh15 || !std::isfinite(freshAge15) || freshAge15>10.0 ||
           !std::isfinite(radians15) || radians15<0.025*alpha02Rad ||
           radians15>5.0*alpha02Rad) {
          alpha03hud::decision.store(9,std::memory_order_relaxed);return false;
        }
        // Normal per-picture correction revalidates the mouse delta.
      } else {
        s->sweep14=true;++s->verified14;
      }
    }
    const uint64_t tick=GetTickCount64();
    double x=0,y=0,age=0;
    std::array<float,16> directTarget{};
    double directDegrees=0,directTranslation=0;
    const bool movingRecently=s->sweep14 || (s->lastCameraMotion && tick>=s->lastCameraMotion && tick-s->lastCameraMotion<(s->timing09Enabled?500u:250u));
    const bool directMotion=!movingRecently && s->havePose && s->latestId==frameId && sourceCorrection(*s,frameId,s->latest,
      directTarget,directDegrees,directTranslation,age);
    if(!movingRecently && !directMotion && !lateRawDelta(*s,frameId,x,y,age)) {
      ++s->motionGateSkips;alpha03hud::idle.fetch_add(1,std::memory_order_relaxed);
      alpha03hud::decision.store(1,std::memory_order_relaxed);return false;
    }
  }
  // Reserve a complete batch (up to 4x FG) or leave every image unmodified.
  // This avoids alternating warp/no-warp within a moving batch simply because
  // the previous private command buffer is still in flight.
  if(!generatedCount || generatedCount>5)return false;
  const unsigned needed=generatedCount+1u;
  std::array<WarpSlot*,6> selected{};unsigned found=0;
  for(unsigned i=0;i<s->poolLimit && found<needed;++i){
    auto& slot=s->slots[i];
    if(readyForReuse(*s,slot))selected[found++]=&slot;
    if(s->stopped)return false;
  }
  if(found!=needed){++s->batchBusy;alpha03hud::batchBusy.fetch_add(1,std::memory_order_relaxed);alpha03hud::decision.store(2,std::memory_order_relaxed);return false;}
  try {
    if(!GetModuleHandleW(L"nvngx_latewarp.dll"))throw std::runtime_error("Late Warp runtime absent");
    const auto& ext=renderer->extensions();
    if(!ext.nvxBinaryImport||!ext.nvxImageViewHandle||!ext.khrBufferDeviceAddress||!ext.khrPushDescriptor)
      throw std::runtime_error("Missing Vulkan extension");
    const auto& qs=renderer->queues();const auto& fg=qs.__DLFG_QUEUE;
    if(!fg.queueHandle||fg.queueHandle!=qs.present.queueHandle||fg.queueHandle==qs.graphics.queueHandle||
      fg.queueHandle==qs.transfer.queueHandle||fg.queueHandle==qs.asyncCompute.queueHandle)
      throw std::runtime_error("FG queue not dedicated");
    if(!compatible(color,VK_FORMAT_R8G8B8A8_UNORM)||!compatible(depth,VK_FORMAT_R32_SFLOAT)||
       !(color->imageInfo().usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))
      throw std::runtime_error("Unsupported frame format/extent/usage; use previous 1280x600 output");
    if(!s->queueChecked) {
      uint32_t n=0;renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(renderer->adapter()->handle(),&n,nullptr);
      std::vector<VkQueueFamilyProperties> props(n);
      renderer->adapter()->vki()->vkGetPhysicalDeviceQueueFamilyProperties(renderer->adapter()->handle(),&n,props.data());
      if(fg.queueFamily>=n||!(props[fg.queueFamily].queueFlags&VK_QUEUE_COMPUTE_BIT))
        throw std::runtime_error("FG queue cannot compute");
      const auto gran=props[fg.queueFamily].minImageTransferGranularity;
      if(gran.width!=1||gran.height!=1||gran.depth!=1)throw std::runtime_error("Unsupported FG transfer granularity");
      s->timestampBits=props[fg.queueFamily].timestampValidBits;
      s->periodNs=double(renderer->adapter()->deviceProperties().limits.timestampPeriod);
      Logger::info(str::format("[ALPHA14] QUEUE bits=",s->timestampBits," period_ns=",s->periodNs));
      s->queueChecked=true;
    }
    // Each slot owns its images and feature. Allocate lazily and warm up
    // before touching stock depth, so allocation failure leaves stock intact.
    for(unsigned i=0;i<needed;++i){
      auto& slot=*selected[i];
      prepareContinuous(*s,slot,renderer,color->imageInfo().extent,depth->imageInfo().extent);
      configureContinuous(slot,fg.queueHandle);
      if(s->timestampBits>=36 && !slot.marker11){
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType=VK_QUERY_TYPE_TIMESTAMP;info.queryCount=2;
        VkQueryPool pool11=VK_NULL_HANDLE;
        if(renderer->vkd()->vkCreateQueryPool(renderer->handle(),&info,nullptr,&pool11)==VK_SUCCESS)slot.marker11=pool11;
        else {s->timestampBits=0;Logger::warn("[ALPHA14] Warp timestamps unavailable");}
      }
      // Multiple live feature handles are an experimental provider contract.
      // Do not record a batch if the runtime aliases another slot's handle.
      for(auto& other:s->slots){
        if(&other!=&slot && other.configured && other.capture &&
           other.capture->c.feature==slot.capture->c.feature){
          slot.capture->c.abandon=true;
          throw std::runtime_error("NGX returned a shared feature handle, disabling Warp");
        }
      }
      auto& a=*slot.capture;
      a.world=matrix(camera.getWorldToView());a.projection=matrix(camera.getViewToProjection());
      a.previousWorld=matrix(camera.getPreviousWorldToView());a.previousProjection=matrix(camera.getPreviousViewToProjection());a.frameId=frameId;
    }
    s->batch=selected;s->batchCount=needed;
    {
      auto& ctx11=selected[0]->capture->c;
      old::Image src11{};src11.image=depth->imageHandle();
      old::transition(ctx11,cmd,src11,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkImageCopy area11{};
      area11.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};area11.dstSubresource=area11.srcSubresource;
      area11.extent=depth->imageInfo().extent;
      for(unsigned i=0;i<needed;++i){
        auto& dep=selected[i]->capture->c.images[Depth];
        old::transition(ctx11,cmd,dep,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        renderer->vkd()->vkCmdCopyImage(cmd,src11.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          dep.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&area11);
        selected[i]->depthPending=true;
      }
      old::transition(ctx11,cmd,src11,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
      for(unsigned i=0;i<needed;++i){
        auto& dep=selected[i]->capture->c.images[Depth];
        old::transition(ctx11,cmd,dep,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
          VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
      }
    }
    ++s->batchReserved;
    s->pending=true;return true;
  } catch(const std::exception& e) {stopContinuous(*s,e.what());}
    catch(...) {stopContinuous(*s,"unknown preparation error");}
  return false;
}
static void configureContinuous(WarpSlot& slot,VkQueue q) {
  if(slot.configured)return;
  auto& a=*slot.capture;auto& c=a.c;
  if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_AllocateParameters(&c.params)),"Test09 allocate")||!c.params)
    throw std::runtime_error("AllocateParameters failed");
  c.params->Set("Latewarp.Output.Width",a.size[Output].width);
  c.params->Set("Latewarp.Output.Height",a.size[Output].height);
  old::beginAgain(c,slot.cmd);
  if(!ngxCheck(NGX_CALL(NVSDK_NGX_VULKAN_CreateFeature1(c.device,slot.cmd,old::Feature,c.params,&c.feature)),
    "Test09 create")||!c.feature)throw std::runtime_error("CreateFeature failed");
  old::submit(c,q,slot.cmd);
  auto p=c.params;
  p->Set("Latewarp.HudlessColor",static_cast<void*>(&c.images[Color].resource));
  p->Set("Depth",static_cast<void*>(&c.images[Depth].resource));
  p->Set("Output",static_cast<void*>(&c.images[Output].resource));
  for(const char* k:{"Latewarp.Backbuffer","Latewarp.UIColorAlpha","MotionVectors","Latewarp.NoWarpMask","Latewarp.MatrixBuffer"})
    p->Set(k,static_cast<void*>(nullptr));
  subrect(p,"Latewarp.HudlessColor",a.size[Color]);subrect(p,"Latewarp.Depth",a.size[Depth]);
  subrect(p,"Latewarp.Output",a.size[Output]);
  p->Set("Latewarp.DepthInverted",0u);p->Set("Latewarp.EvalFlags",0u);
  p->Set("Latewarp.UsePremultiplyUIAlpha",0u);
  slot.configured=true;
  Logger::info("[ALPHA05] PERSISTENT_FEATURE_CREATE=PASS");
}
static void recordEvaluation(WarpSlot& slot,bool seed,const Rc<DxvkImageView>* generated=nullptr,bool begin=true) {
  auto& a=*slot.capture;auto& c=a.c;auto p=c.params;auto& dst=c.images[Output];
  if(begin)old::beginAgain(c,slot.cmd);
  if(seed && slot.marked11){
    c.renderer->vkd()->vkCmdResetQueryPool(slot.cmd,slot.marker11,0,2);
    c.renderer->vkd()->vkCmdWriteTimestamp(slot.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,slot.marker11,0);
  }
  // Include commands from earlier submissions on the same dedicated queue.
  gpuOrder(slot);
  if(seed && generated)copyInput(a,slot.cmd,*generated,Color,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  old::transition(c,slot.cmd,dst,(slot.outputInitialized||!seed)?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,
    VK_IMAGE_LAYOUT_GENERAL,(slot.outputInitialized||!seed)?VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT:0,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    (slot.outputInitialized||!seed)?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  // Seed from this acquired image. In fast mode a full memory barrier orders the
  // two evaluations in one command buffer; split mode retains Alpha02's seed fence.
  // Provider handling of two evaluations in one recording is experimental.
  p->Set("Latewarp.WorldToViewMatrix",static_cast<void*>((seed?a.world:a.targetWorld).data()));
  p->Set("Latewarp.ViewToClipMatrix",static_cast<void*>(a.projection.data()));
  p->Set("Latewarp.PrevRenderedWorldToViewMatrix",static_cast<void*>(a.world.data()));
  p->Set("Latewarp.PrevRenderedViewToClipMatrix",static_cast<void*>(a.projection.data()));
  p->Set("Latewarp.FrameID",++slot.evalId);p->Set("Latewarp.IsRenderedFrame",seed?1u:0u);
  const auto result=NGX_CALL(NVSDK_NGX_VULKAN_EvaluateFeature(slot.cmd,c.feature,p,nullptr));
  if(result!=NVSDK_NGX_Result_Success) {
    Logger::err(str::format("[ALPHA03] EVALUATE_FAILED seed=",seed," result=",static_cast<unsigned>(result)));
    throw std::runtime_error("Late Warp evaluation failed");
  }
}
// Enabled only by a launcher supplying the matching Alpha40 shader.
static bool compose40() {
  static const bool enabled=[](){
    wchar_t v[8]{};
    return GetEnvironmentVariableW(L"PORTALRTX_ALPHA40_COMPOSE",v,8)==1 && v[0]==L'1';
  }();
  return enabled;
}
static void recordProtectAndPresent(WarpSlot& slot,bool softRects20=false,bool composeHud40=false) {
  auto& a=*slot.capture;auto& c=a.c;auto& dst=c.images[Output];
  old::Image target{};target.image=a.presentTarget;
  const auto extent=a.size[Color];
  const auto regions=protectedRegions(extent);
  std::array<timing11::Box,4> holes{};
  // Alpha20: shader handles feathered protection when enabled. Do not
  // overwrite the smooth mask with three hard unwarped rectangles.
  if(!softRects20)for(unsigned j=0;j<3;++j){
    const auto& r=regions[j];holes[j]={uint32_t(r.srcOffset.x),uint32_t(r.srcOffset.y),r.extent.width,r.extent.height};
  }
  if(!composeHud40 && alpha03hud::visible.load(std::memory_order_relaxed)){
    const auto b=alpha03hud::panel(extent.width,extent.height);holes[3]={b.x,b.y,b.w,b.h};
  }
  const timing11::Regions spans(extent.width,extent.height,holes);
  std::array<VkImageCopy,45> copies{};
  for(unsigned j=0;j<spans.count;++j){
    const auto b=spans.spans[j];auto& r=copies[j];
    r.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};r.dstSubresource=r.srcSubresource;
    r.srcOffset={int32_t(b.x),int32_t(b.y),0};r.dstOffset=r.srcOffset;r.extent={b.w,b.h,1};
  }
  old::transition(c,slot.cmd,dst,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  old::transition(c,slot.cmd,target,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  if(spans.count)c.renderer->vkd()->vkCmdCopyImage(slot.cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    target.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,spans.count,copies.data());
  old::transition(c,slot.cmd,target,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  old::transition(c,slot.cmd,dst,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
}
// Alpha22: very short, guarded motion forecast for *continuous* movement only.
// No forward projection for a new motion, a reversal, a paused mouse, a new
// focus epoch or mismatched timestamps. No extra camera data is fabricated.
// This can reduce visual trailing but is NOT a physical end-to-end latency claim.
struct Forecast22 {
  double x=0,y=0,angle=0;
  bool used=false,capped=false;
};
static Forecast22 forecastMotion22(const input02::RawSample& raw,
   const input02::RawSample& recent,const input02::RawSample& older,
   uint64_t now,unsigned leadUs,double capDegrees,double gainYaw,double gainPitch,
   double anchoredDx,double anchoredDy) {
  Forecast22 ret{};
  if(!leadUs || !now || !raw.lastEvent || now<raw.lastEvent)return ret;
  const uint64_t age=now-raw.lastEvent;
  if(age>7000u || raw.active!=1 || recent.epoch!=raw.epoch || older.epoch!=raw.epoch ||
     raw.events<=recent.events || recent.events<=older.events ||
     recent.lastEvent>=raw.lastEvent || older.lastEvent>=recent.lastEvent)return ret;
  const uint64_t dt1=raw.lastEvent-recent.lastEvent,dt0=recent.lastEvent-older.lastEvent;
  if(dt1<2000u||dt1>24000u||dt0<2000u||dt0>24000u)return ret;
  // Prediction decays to zero once the last reported movement becomes old.
  const double ageWeight=std::clamp((7000.0-double(age))/3500.0,0.0,1.0);
  if(ageWeight<=0.0)return ret;
  auto axis=[&](int64_t v2,int64_t v1,int64_t v0,double gain,double fromBase){
    if(!std::isfinite(gain)||std::abs(gain)<0.0001 || std::abs(gain)>0.5)return 0.0;
    const double newer=double(v2)-double(v1),earlier=double(v1)-double(v0);
    if(std::abs(newer)<2.0||std::abs(earlier)<2.0||newer*earlier<=0.0||newer*fromBase<=0.0)return 0.0;
    const double speed1=newer/double(dt1),speed0=earlier/double(dt0);
    const double ratio=speed1/speed0;
    if(!std::isfinite(ratio)||ratio<0.55||ratio>1.8)return 0.0;
    const double counts=speed1*double(leadUs)*ageWeight;
    return std::isfinite(counts)?counts:0.0;
  };
  ret.x=axis(raw.x,recent.x,older.x,gainYaw,anchoredDx);
  ret.y=axis(raw.y,recent.y,older.y,gainPitch,anchoredDy);
  const double angle=std::hypot(ret.x*gainYaw,ret.y*gainPitch);
  if(!std::isfinite(angle)||angle<=0.0){ret.x=ret.y=0;return ret;}
  if(angle>capDegrees){const double scale=capDegrees/angle;
    ret.x*=scale;ret.y*=scale;ret.capped=true;}
  ret.angle=std::hypot(ret.x*gainYaw,ret.y*gainPitch);
  ret.used=ret.angle>0.0001;
  return ret;
}
// Alpha41: keep the same measured anchor and bounded correction. The old
// builder rejects even a 360-degree equivalent roll or a bad inactive gain.
// A modest, stable measured roll can be carried through the exact Euler
// rotation; large/animated roll remains a safety rejection.
static bool recover41() {
  static const bool enabled=[](){
    wchar_t v[8]{};
    return GetEnvironmentVariableW(L"PORTALRTX_ALPHA41_RECOVER",v,8)==1 && v[0]==L'1';
  }();
  return enabled;
}
// BEGIN_ALPHA41_MATH (offline test extracts these exact functions)
static bool gainOK41(double g) noexcept {return std::isfinite(g)&&std::abs(g)<=0.5;}
static double safeGain41(double preferred,double measured,double held,bool& rescued,bool& dropped) noexcept {
  if(gainOK41(preferred))return preferred;
  if(gainOK41(measured)&&measured!=0){rescued=true;return measured;}
  if(gainOK41(held)&&held!=0){rescued=true;return held;}
  dropped=true;return 0.0;
}
enum class Target41 { Ok, Roll, Invalid };
static Target41 buildTarget41(const source06::Sample& source,const source06::Sample& newest,
    const source06::Mat& frame,double dx,double dy,double gy,double gp,source06::Mat& target,
    bool& rollRecovered) noexcept {
  using namespace source06;
  using namespace reflex2_alpha17;
  rollRecovered=false;
  if(!valid(source)||!valid(newest)||!rigid(frame)||!std::isfinite(dx)||!std::isfinite(dy)||
     !gainOK41(gy)||!gainOK41(gp))return Target41::Invalid;
  auto base=source;
  base.angles[2]=wrapDegrees(base.angles[2]);
  const double roll=std::abs(base.angles[2]);
  // At ordinary roll use precisely the old target builder, after normalization.
  if(roll<=0.75){
    rollRecovered=std::abs(source.angles[2])>0.75;
    return absoluteTarget(base,frame,dx,dy,gy,gp,target)?Target41::Ok:Target41::Invalid;
  }
  // A cutscene/portal-induced roll or fast-changing roll is not mouse yaw.
  if(roll>12.0 || std::abs(wrapDegrees(newest.angles[2]-base.angles[2]))>1.0)
    return Target41::Roll;
  const double yaw=dx*gy,pitch=dy*gp;
  if(!std::isfinite(yaw)||!std::isfinite(pitch)||std::hypot(yaw,pitch)>30.0)return Target41::Invalid;
  // Preserve real camera roll rather than zeroing it. Relative Source camera
  // orientation is composed with the original rendered camera, not a new pose.
  auto pose=base;
  pose.angles[0]=std::clamp(base.angles[0]+pitch,-89.0,89.0);
  pose.angles[1]=wrapDegrees(base.angles[1]+yaw);
  const auto rel=mul(rotation(view(pose)),transpose(rotation(view(base))));
  const auto r=mul(rel,rotation(frame));const auto pos=center(frame);
  target=frame;
  for(int i=0;i<3;++i){double t=0;for(int j=0;j<3;++j){target[4*j+i]=float(r[3*i+j]);t-=r[3*i+j]*pos[j];}target[12+i]=float(t);}
  if(!rigid(target))return Target41::Invalid;
  rollRecovered=true;return Target41::Ok;
}
// END_ALPHA41_MATH
// Alpha42 uses actual pixels already rendered in a fixed, smaller viewport.
// Not renderer overscan: no change to camera projection, render resolution,
// DLSS, or swapchain size. A fixed-scale shader is required.
static bool fixed42(){
  static const bool enabled=[](){wchar_t v[8]{};return GetEnvironmentVariableW(L"PORTALRTX_ALPHA42_FIXED",v,8)==1&&v[0]==L'1';}();
  return enabled;
}
static unsigned reserve42(){
  static const unsigned percent=[](){
    wchar_t v[8]{};const auto n=GetEnvironmentVariableW(L"PORTALRTX_ALPHA42_RESERVE",v,8);
    if(n==1&&v[0]==L'8')return 8u;
    if(n==2&&v[0]==L'1'&&v[1]==L'5')return 15u;
    return 0u;
  }();
  return fixed42()?percent:0u;
}
static bool strict42(){
  static const bool enabled=[](){wchar_t v[8]{};return GetEnvironmentVariableW(L"PORTALRTX_ALPHA42_STRICT",v,8)==1&&v[0]==L'1';}();
  return fixed42()&&reserve42()>0&&enabled;
}
// BEGIN_ALPHA42_MATH
static bool covered42(const reflex2_alpha17::Push& h,double scale,unsigned width,unsigned height) noexcept {
  if(width<2||height<2||!std::isfinite(scale)||scale<=0||scale>1)return false;
  const double ex=1.0-1.0/width,ey=1.0-1.0/height;
  // The denominator and image-bound inequalities are affine in the
  // input point. Positive denominator at all corners proves the bound
  // everywhere in the rectangle. Check texel-center coverage.
  for(int i=-1;i<=1;i+=2)for(int j=-1;j<=1;j+=2){
    const double x=i*ex*scale,y=j*ey*scale;
    const double w=h[8]*x+h[9]*y+h[10];
    const double u=h[0]*x+h[1]*y+h[2],v=h[4]*x+h[5]*y+h[6];
    if(!std::isfinite(w)||!std::isfinite(u)||!std::isfinite(v)||w<=1e-6||
       std::abs(u)>ex*w+1e-7||std::abs(v)>ey*w+1e-7)return false;
  }
  return true;
}
static bool limitCoverage42(const source06::Mat& seed,const source06::Mat& proj,
    const source06::Vec& axis,double degrees,double scale,unsigned width,unsigned height,
    source06::Mat& target,reflex2_alpha17::Push& h,double& applied) noexcept {
  using namespace source06;
  if(!std::isfinite(degrees)||degrees<0||degrees>24.001)return false;
  const auto position=center(target);
  Mat best=seed;reflex2_alpha17::Push bestH{};
  if(!reflex2_alpha17::homography(seed,best,proj,proj,bestH)||!covered42(bestH,scale,width,height))return false;
  double lo=0,hi=degrees;
  // Retain only a proven candidate; no stale pose is used. Search is
  // optional and only invoked on an out-of-coverage strict-mode turn.
  for(unsigned i=0;i<10;++i){
    const double mid=(lo+hi)*0.5;
    Mat candidate{};reflex2_alpha17::Push candidateH{};
    if(reflex2_alpha09::rotateAt(seed,axis,mid*rad,position,candidate)&&
       reflex2_alpha17::homography(seed,candidate,proj,proj,candidateH)&&
       covered42(candidateH,scale,width,height)){lo=mid;best=candidate;bestH=candidateH;}
    else hi=mid;
  }
  target=best;h=bestH;applied=lo;return true;
}
// END_ALPHA42_MATH
// Alpha17 independent target: absolute Source angles + unconsumed cumulative counts.
// No velocity prediction, no depth, no NGX evaluation. The game's camera is the
// authoritative re-anchor each verified frame. Input consumption alignment remains estimated.
static bool targetRotation17(Continuous& s,Capture& a,unsigned index,bool real,
                              reflex2_alpha17::Push& h,input02::RawSample& raw,double& degrees,const char*& reason,
                              bool& forecasted22) {
  forecasted22=false;
  reason="pose_lock";std::unique_lock<std::mutex> lock(s.poseMutex,std::try_to_lock);if(!lock.owns_lock())return false;
  reason="base_stamp";const auto& base=s.stamps[a.frameId%s.stamps.size()];
  if(base.id!=a.frameId){++s.baseId21;return false;}
  if(!base.valid){++s.baseRaw21;return false;}
  if(!base.sourceValid){++s.baseSource21;return false;}
  if(!source06::rigid(a.world)){++s.basePose21;return false;}
  double alignDeg=0,alignPos=0;
  if(!source06::aligned(base.source,a.world,alignDeg,alignPos)){++s.baseAlign21;return false;}
  // Read freshest cumulative report after pacing, not the render-thread snapshot.
  reason="raw_feed";if(!s.raw.read(raw))return false;
  const uint64_t now=timing10::nowUs();
  if(!timing10::fresh(now,raw.tick,timing10::ms(20))||raw.epoch!=base.anchor.epoch||raw.events<base.anchor.events||
     !timing10::fresh(now,base.anchor.tick,timing10::ms(180))||raw.tick<base.anchor.tick)return false;
  if(raw.events>base.anchor.events && (!raw.lastEvent||raw.lastEvent<base.anchor.tick||raw.lastEvent>raw.tick))return false;
  // Use the actual game camera corresponding to this rendered picture, not a
  // later, potentially portal-transformed camera. Reject discontinuities using latest verified stamp.
  reason="camera_discontinuity";if(!s.havePose||uint32_t(s.latestId-a.frameId)>3)return false;
  const auto& newest=s.stamps[s.latestId%s.stamps.size()];
  if(!newest.sourceValid||!newest.valid||newest.raw.epoch!=raw.epoch||
     std::abs(newest.source.fov-base.source.fov)>0.5||source06::length(source06::subtract(newest.source.origin,base.source.origin))>12.0)return false;
  double rr[3][3]{};source06::Vec axis{};if(source06::relativeRotation(s.latest,a.world,rr,axis)>24*alpha02Rad)return false;
  double dx=double(raw.x)-double(base.anchor.x),dy=double(raw.y)-double(base.anchor.y);
  // Auto gains are relative view-axis radians/count; convert to Source Euler signs.
  const double cp=std::cos(base.source.angles[0]*alpha02Rad);
  double gy=s.yaw17!=0?s.yaw17:((base.fittedYaw!=0||s.yaw.ready())&&cp>0.5?-(base.fittedYaw!=0?base.fittedYaw:s.yaw.value)/alpha02Rad/cp:0.0);
  // Reuse a calibrated scalar only, never an earlier pose or input report.
  if(gy!=0 && std::isfinite(gy) && std::abs(gy)<=0.5 && cp>0.65 && s.yaw.ready()){
    s.lastYaw34=gy;s.yawEpoch34=raw.epoch;s.yawTick34=now;
  }else if(gy==0 && cp<=0.5 && s.yaw.ready() && s.lastYaw34!=0 &&
           s.yawEpoch34==raw.epoch && timing10::fresh(now,s.yawTick34,timing10::ms(750))){
    gy=s.lastYaw34;++s.heldYaw34;
  }
  double gp=s.pitch17!=0?s.pitch17:(base.fittedPitch!=0?base.fittedPitch:(s.pitch.ready()?s.pitch.value:0.0))/alpha02Rad;
  if(recover41()){
    const double measuredYaw=s.yaw.ready()&&cp>0.5?-s.yaw.value/alpha02Rad/cp:0.0;
    const double measuredPitch=s.pitch.ready()?s.pitch.value/alpha02Rad:0.0;
    const double held=s.yawEpoch34==raw.epoch&&timing10::fresh(now,s.yawTick34,timing10::ms(750))?s.lastYaw34:0.0;
    bool rescued=false,dropped=false;
    // A nonfinite/out-of-range fitted scalar must not poison a valid axis
    // or an inactive axis. No new gain is fabricated.
    gy=safeGain41(gy,measuredYaw,held,rescued,dropped);
    gp=safeGain41(gp,measuredPitch,0.0,rescued,dropped);
    if(rescued)++s.gainRescue41;
    if(dropped)++s.gainDropped41;
  }
  // Alpha19: a one-count (or <=12%) cross-axis wobble must not veto a
  // calibrated movement on the other axis. This matches the already-present
  // Alpha10 deadzone policy; substantive unknown-axis motion still rejects.
  if(gy==0.0 && std::abs(dx)<=std::max(1.0,0.12*std::abs(dy))){
    if(dx!=0.0)++s.ignoredMinorAxis19;
    dx=0.0;
  }
  if(gp==0.0 && std::abs(dy)<=std::max(1.0,0.12*std::abs(dx))){
    if(dy!=0.0)++s.ignoredMinorAxis19;
    dy=0.0;
  }
  reason="uncalibrated_axis";
  // Preserve a verified axis rather than rejecting both. Never invent a gain.
  if((std::abs(dx)>0 && gy==0)||(std::abs(dy)>0 && gp==0)){
    if(gy==0)dx=0;
    if(gp==0)dy=0;
    if(dx==0 && dy==0)return false;
    ++s.partialAxis27;
  }
  // Apply a small forecast only after validated raw+camera+epoch checks above.
  // The same downstream absoluteTarget / 24-degree / homography guards apply.
  if(s.predictUs22 && raw.events>base.anchor.events){
    input02::RawSample previous{},older{};
    if(s.raw.history.prior(raw,previous)&&s.raw.history.prior(previous,older)){
      const auto extra=forecastMotion22(raw,previous,older,now,s.predictUs22,
        s.predictCapDeg22,gy,gp,dx,dy);
      if(extra.used){dx+=extra.x;dy+=extra.y;forecasted22=true;++s.forecastUsed22;
        if(extra.capped)++s.forecastCapped22;
        s.forecastAngleTotal22+=extra.angle;
        if(s.forecastUsed22<=6 || s.forecastUsed22%300==0)
          Logger::info(str::format("[ALPHA22] FORECAST frame=",a.frameId,
            " picture=",real?5:index," add_dx=",extra.x," add_dy=",extra.y,
            " angle_deg=",extra.angle," event_age_us=",now-raw.lastEvent));
      }else if(now>=raw.lastEvent && now-raw.lastEvent>7000u)++s.forecastOld22;
      else ++s.forecastUnstable22;
    }else ++s.forecastNoHistory22;
  }
  // Alpha21: best-effort *bounded* rotation for very large, fresh mouse moves.
  // This does NOT bypass camera/focus/epoch/pose validation. Beyond the safe
  // rotation limit it reduces only the incremental input target, and checks
  // the final homography. It never fabricates a camera stamp.
  auto seed=a.world;
  reason="generated_seed";if(!real && !timing14::seedAt(a.previousWorld,a.world,double(index+1)/double(s.batchGenerated+1),seed))return false;
  double scaled=1.0;
  const double requested=std::hypot(dx*gy,dy*gp);
  if(s.bounded21 && std::isfinite(requested) && requested>29.0)
    scaled=29.0/requested;  // absoluteTarget retains its original 30-degree safety limit.
  reason="target_invalid";
  if(recover41()){
    // Scripted roll with no unconsumed input is not a late mouse correction.
    // Keep the generated camera's own pose; do not yank it to the real
    // camera during the intro animation or when the user is inactive.
    if(std::abs(source06::wrapDegrees(base.source.angles[2]))>0.75 &&
       dx==0.0 && dy==0.0 && raw.events==base.anchor.events){
      ++s.idle41;reason="no_motion";return false;
    }
    bool rollRecovered=false;
    const auto result=buildTarget41(base.source,newest.source,a.world,dx*scaled,dy*scaled,gy,gp,a.targetWorld,rollRecovered);
    if(result!=Target41::Ok && (s.targetFailed41+s.rollRejected41<6 || (s.targetFailed41+s.rollRejected41)%240==0))
      Logger::info(str::format("[ALPHA41] TARGET_REJECT frame=",a.frameId," roll=",base.source.angles[2],
        " newest_roll=",newest.source.angles[2]," yaw_gain=",gy," pitch_gain=",gp," request_deg=",requested,
        " cause=",result==Target41::Roll?"animated_roll":"invalid_math"));
    if(result==Target41::Roll){
      // A scripted tilt can dominate early startup. Preserve stock images
      // when roll is outside the proven range; do not replay stale pose.
      ++s.rollRejected41;reason="animated_roll";return false;
    }
    if(result!=Target41::Ok){++s.targetFailed41;return false;}
    if(rollRecovered){++s.rollRecovered41;++s.targetRetry27;++s.targetRecovered27;}
  }else if(!reflex2_alpha17::absoluteTarget(base.source,a.world,dx*scaled,dy*scaled,gy,gp,a.targetWorld)){
    // Retry only with a smaller correction from the same validated anchor.
    // Do not bypass the target builder or reuse an invalid output matrix.
    ++s.targetRetry27;
    bool recovered=false;
    // At a pitch stop, shrinking both axes can discard an entire horizontal turn.
    const double pitch34=base.source.angles[0];
    if(std::isfinite(pitch34) && std::abs(pitch34)<=89.0 && gp!=0 && std::isfinite(gp) &&
       std::abs(pitch34+dy*scaled*gp)>89.0 && scaled>0){
      const double limit34=dy*gp>0?89.0:-89.0;
      const double clipped34=(limit34-pitch34)/(gp*scaled);
      if(std::isfinite(clipped34) && std::abs(clipped34)<=std::abs(dy) &&
         reflex2_alpha17::absoluteTarget(base.source,a.world,dx*scaled,clipped34*scaled,gy,gp,a.targetWorld)){
        dy=clipped34;recovered=true;++s.pitchRetry34;
      }
    }
    for(unsigned retry=0;!recovered && retry<5;++retry){
      scaled*=0.5;
      if(reflex2_alpha17::absoluteTarget(base.source,a.world,dx*scaled,dy*scaled,gy,gp,a.targetWorld)){
        recovered=true;break;
      }
    }
    if(!recovered)return false;
    ++s.targetRecovered27;
  }
  reason="rotation_range";degrees=source06::relativeRotation(a.targetWorld,seed,rr,axis)/alpha02Rad;
  // Alpha40: clamp the actual seed-to-target rotation along its geodesic.
  // Unlike the old 0.76 retry, crossing 24 degrees cannot suddenly jump
  // backwards by several degrees. Use no prior-frame state or new waits.
  if(compose40() && s.bounded21 && std::isfinite(degrees) && degrees>24.0 && degrees<90.0){
    if(!reflex2_alpha09::rotateAt(seed,axis,24.0*alpha02Rad,source06::center(a.targetWorld),a.targetWorld))return false;
    degrees=source06::relativeRotation(a.targetWorld,seed,rr,axis)/alpha02Rad;
    // Float matrix construction can land fractionally above the limit.
    if(!std::isfinite(degrees)||degrees>24.001)return false;
    degrees=std::min(degrees,24.0);
    ++s.boundedTurns21;
  }else if(s.bounded21 && std::isfinite(degrees) && degrees>24.0 && degrees<90.0){
    // Limit the reprojection to a tolerable range; don't remove the 24-degree cap.
    // Search works only when the source camera is already validated above.
    for(unsigned step=0;step<8 && degrees>23.5;++step){
      scaled*=0.76;
      if(!reflex2_alpha17::absoluteTarget(base.source,a.world,dx*scaled,dy*scaled,gy,gp,a.targetWorld))return false;
      degrees=source06::relativeRotation(a.targetWorld,seed,rr,axis)/alpha02Rad;
    }
  }
  if(s.bounded21 && scaled<1.0){
    if(std::isfinite(degrees) && degrees<=24.0)++s.boundedTurns21;
    else ++s.boundedFailed21;
  }
  if(!std::isfinite(degrees)||degrees>24.0)return false;
  if(degrees<0.025){++s.noMotion21;if(recover41()){reason="no_motion";++s.idle41;}return false;} // Original picture is correct.
  reason="homography";if(!reflex2_alpha17::homography(seed,a.targetWorld,a.projection,a.projection,h))return false;
  if(fixed42()){
    const auto e=a.size[Color];const double scale=1.0-double(reserve42())/100.0;
    if(!covered42(h,scale,e.width,e.height)){
      ++s.coverageOutside42;
      if(strict42()){
        // Recompute the axis after Alpha40's cap, whose prior axis may have
        // been updated by the actual measured target rotation.
        const double actual=source06::relativeRotation(a.targetWorld,seed,rr,axis)/alpha02Rad;
        if(!limitCoverage42(seed,a.projection,axis,actual,scale,e.width,e.height,a.targetWorld,h,degrees)){
          ++s.coverageFailed42;reason="coverage42";return false;
        }
        ++s.coverageCapped42;
        if(degrees<0.025){++s.idle41;reason="no_motion";return false;}
      }
    }
  }
  if(s.accepted17<8 || s.accepted17%120==0)Logger::info(str::format("[ALPHA17] POSE frame=",a.frameId,
    " source_pitch=",base.source.angles[0]," source_yaw=",base.source.angles[1]," anchor_event=",base.anchor.events,
    " anchor_offset_ms=",base.offsetMs," dx=",dx," dy=",dy," yaw_gain_deg=",gy," pitch_gain_deg=",gp));
  reason="ok";return true;
}
static void recordRotationGpu17(WarpSlot& slot,const Rc<DxvkImageView>& color,const reflex2_alpha17::Push& h,bool softRects20){
  auto& a=*slot.capture;auto& c=a.c;auto& dst=c.images[Output];
  old::beginAgain(c,slot.cmd);
  if(slot.marked11){c.renderer->vkd()->vkCmdResetQueryPool(slot.cmd,slot.marker11,0,2);c.renderer->vkd()->vkCmdWriteTimestamp(slot.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,slot.marker11,0);}
  gpuOrder(slot);copyInput(a,slot.cmd,color,Color,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  old::transition(c,slot.cmd,dst,slot.outputInitialized?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
    slot.outputInitialized?VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT:0,VK_ACCESS_SHADER_WRITE_BIT,
    slot.outputInitialized?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  auto push=h;
  const bool separate=compose40() && softRects20;
  if(separate){
    // Use the previously unused padding. No descriptor or push ABI change.
    push[3]=alpha03hud::visible.load(std::memory_order_relaxed)?1.f:0.f;
    push[7]=fixed42()?42.f:40.f;
    if(fixed42())push[11]=1.f-float(reserve42())/100.f;
    static bool announced40=false;
    if(!announced40){
      Logger::info("[ALPHA40] COMPOSE full_image=1 hud_snapshot=1 rotation_geodesic=1 no_extra_wait=1");
      if(recover41())Logger::info("[ALPHA41] RECOVER stable_roll=12 gain_fallback=1 transition_counters=1 no_extra_wait=1");
      if(fixed42())Logger::info(str::format("[ALPHA42] FIXED scale=",1.f-float(reserve42())/100.f,
        " strict=",strict42()," true_overscan=0 no_extra_wait=1"));
      announced40=true;
    }
  }
  slot.gpu17->dispatch(slot.cmd,push,a.size[Color]);
  recordProtectAndPresent(slot,softRects20,separate);
  if(slot.marked11)c.renderer->vkd()->vkCmdWriteTimestamp(slot.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,slot.marker11,1);
}
// Count consecutive eligible picture decisions (not actual scanout). A
// discontinuous batch, toggle, menu, or focus loss breaks the chain.
static void decision41(Continuous& s,uint32_t frame,unsigned picture,bool real,bool warped,bool idle) {
  if(!recover41())return;
  const bool consecutive=s.previousDecision41>=0 && s.previousGenerated41==s.batchGenerated &&
    ((frame==s.previousFrame41 && (real?s.previousPicture41+1==s.batchGenerated:
       s.previousPicture41+1==picture && s.previousPicture41<s.batchGenerated)) ||
     (uint32_t(frame-s.previousFrame41)==1 && picture==0 && !real &&
       s.previousPicture41==s.batchGenerated));
  if(consecutive){
    if(s.previousDecision41==1&&!warped){++s.warpToOriginal41;if(idle)++s.idleExit41;else ++s.unsafeExit41;}
    else if(s.previousDecision41==0&&warped)++s.originalToWarp41;
  }
  s.previousDecision41=warped?1:0;s.previousFrame41=frame;
  s.previousPicture41=real?s.batchGenerated:picture;s.previousGenerated41=s.batchGenerated;
}
static FinishResult finishRotation17(Continuous& s,WarpSlot& slot,const Rc<DxvkImageView>& color,
                                    unsigned index,bool real,VkSemaphore firstSignal){
  auto& a=*slot.capture;auto& c=a.c;const auto q=c.renderer->queues().__DLFG_QUEUE.queueHandle;
  auto skip=[&](){
    if(c.abandon)return FinishResult::QueueFailed;
    if(slot.inFlight)return slot.flightWarp?FinishResult::Copied:FinishResult::Unchanged;
    if(firstSignal){try{submitPrivate(s,slot,q,false,firstSignal,false);}catch(...){c.abandon=true;stopContinuous(s,"Alpha17 first signal failure");return FinishResult::QueueFailed;}}
    return FinishResult::Unchanged;
  };
  if(s.stopped||!s.on||alpha03hud::menu11.load(std::memory_order_relaxed)||!gameForeground(s)||menuGuard48(s)){s.previousDecision41=-1;return skip();}
  if((GetAsyncKeyState(VK_MENU)&0x8000)&&(GetAsyncKeyState(VK_F12)&0x8000)){stopContinuous(s,"Alt+F12");return skip();}
  if(!compatible(color,VK_FORMAT_R8G8B8A8_UNORM)||!sameExtent(color->imageInfo().extent,a.size[Color])||!(color->imageInfo().usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return skip();
  reflex2_alpha17::Push h{};input02::RawSample raw{};double degrees=0;const char* reason="unknown";
  bool forecasted22=false;
  const unsigned n=real?5u:index;++s.attempts11[n];
  bool identity42=false;
  if(!targetRotation17(s,a,index,real,h,raw,degrees,reason,forecasted22)){
    ++s.rejected17;
    decision41(s,a.frameId,index,real,false,std::strcmp(reason,"no_motion")==0);
    const unsigned cause=std::strcmp(reason,"base_stamp")==0?0u:
      std::strcmp(reason,"raw_feed")==0?1u:
      std::strcmp(reason,"camera_discontinuity")==0?2u:
      std::strcmp(reason,"uncalibrated_axis")==0?3u:
      std::strcmp(reason,"rotation_range")==0?4u:
      std::strcmp(reason,"target_invalid")==0?5u:
      std::strcmp(reason,"pose_lock")==0?6u:7u;
    ++s.skipReasons19[cause];
    if(s.rejected17<=20||s.rejected17%120==0)Logger::info(str::format("[ALPHA17] SKIP frame=",a.frameId," picture=",n," reason=",reason," degrees=",degrees));
    // Only in the optional reserve profile: keep the exact same static
    // crop on this eligible picture, without inventing a camera target.
    // Same private slot/semaphore owner; extra GPU work versus a skip.
    if(!reserve42()||!s.soft20||!compose40())return skip();
    identity42=true;h={};h[0]=h[5]=h[10]=1.f;raw={};forecasted22=false;
  
  }
  try{
    slot.selectionUs=timing10::nowUs();a.presentTarget=color->imageHandle();
    slot.picture11=n;slot.marked11=!identity42&&slot.marker11&&raw.lastEvent&&timing10::fresh(slot.selectionUs,raw.lastEvent,timing10::ms(180));
    slot.inputTick=slot.marked11?raw.lastEvent:0;slot.inputEpoch=raw.epoch;slot.inputEvents=raw.events;slot.inputPresent=false;
    slot.unique12=false;slot.predicted12=false;slot.feedback12=false;slot.clipped12=false;slot.lead12=0;slot.acceptedRoute14=timing14::Route::Normal;
    recordRotationGpu17(slot,color,h,s.soft20);submitPrivate(s,slot,q,true,firstSignal,true);
    slot.outputInitialized=true;
    if(identity42){
      ++s.reserveIdentity42;++s.copied;++s.attempted;
      return FinishResult::Copied; // not a late mouse correction
    }
    decision41(s,a.frameId,index,real,true,false);
    ++s.accepted17;++s.pictures17[n];++s.copied;++s.attempted;++s.rawCopied;
    if(forecasted22)++s.forecastSubmitted22;
    const auto elapsed=timing10::nowUs()-slot.selectionUs;
    alpha03hud::decision.store(4,std::memory_order_relaxed);alpha03hud::rawAccepted.fetch_add(1,std::memory_order_relaxed);
    alpha03hud::lastEnqueueUs.store(elapsed,std::memory_order_relaxed);alpha03hud::lastEnqueueMs.store(alpha03hud::nowMs(),std::memory_order_release);
    s.accumulatedMs+=double(elapsed)/1000.0;s.maxCpuMs=std::max(s.maxCpuMs,double(elapsed)/1000.0);
    if(s.accepted17<=16||s.accepted17%30==0)Logger::info(str::format("[ALPHA17] WARP frame=",a.frameId," picture=",n," event=",raw.events," epoch=",raw.epoch,
      " angle_deg=",degrees," selection_us=",slot.selectionUs," event_us=",raw.lastEvent," enqueue_cost_us=",elapsed,
      " submitted_not_displayed=1 depth=0 ngx=0"));
    return FinishResult::Copied;
  }catch(const std::exception& e){stopContinuous(s,e.what());}catch(...){stopContinuous(s,"Alpha17 recording error");}
  return skip();
}
// generatedIndex == UINT32_MAX denotes the original rendered image (FG path).
// The first present signal is deferred by the caller. Even a skipped warp must
// signal it and fence the private depth copy, or the first present would hang.
FinishResult finishContinuous(Continuous* s,VkFence /*stockFence*/,bool submitted,
                              const Rc<DxvkImageView>& color,uint32_t generatedIndex,
                              VkSemaphore firstPresentSignal) {
  const bool first=generatedIndex==0,real=generatedIndex==UINT32_MAX;
  if(!s||!s->batchCount)return firstPresentSignal?FinishResult::QueueFailed:FinishResult::Unchanged;
  const unsigned index=real?s->batchGenerated:generatedIndex;
  if(index>=s->batchCount)return FinishResult::Unchanged;
  if(!s->batch[index])return firstPresentSignal?FinishResult::QueueFailed:FinishResult::Unchanged;
  auto& slot=*s->batch[index];auto& a=*slot.capture;auto& c=a.c;
  if(first){
    if(!s->pending||!firstPresentSignal||!submitted){
      for(unsigned i=0;i<s->batchCount;++i)if(s->batch[i])s->batch[i]->capture->c.abandon=true;
      stopContinuous(*s,"stock batch not submitted");return FinishResult::QueueFailed;
    }
    s->pending=false;s->batchReady=true;
  }else if(!s->batchReady)return FinishResult::Unchanged;
  if(s->rotation17)return finishRotation17(*s,slot,color,index,real,firstPresentSignal);
  VkQueue q=c.renderer->queues().__DLFG_QUEUE.queueHandle;
  auto unchanged=[&](){
    if(c.abandon)return FinishResult::QueueFailed;
    if(slot.inFlight)return slot.flightWarp?FinishResult::Copied:FinishResult::Unchanged;
    // Even a skipped frame owns a depth copy in the stock submission.
    // Fence it, and signal the first image semaphore exactly once.
    if(slot.depthPending || first){
      try{submitPrivate(*s,slot,q,false,firstPresentSignal,false);}
      catch(...){c.abandon=true;stopContinuous(*s,"depth/present signal failed");return FinishResult::QueueFailed;}
    }
    return FinishResult::Unchanged;
  };
  if(s->stopped||!s->on||alpha03hud::menu11.load(std::memory_order_relaxed)||!gameForeground(*s))return unchanged();
  if((GetAsyncKeyState(VK_MENU)&0x8000)&&(GetAsyncKeyState(VK_F12)&0x8000)){stopContinuous(*s,"Alt+F12");return unchanged();}
  ++s->attempts11[real?5u:index];
  double degrees=0;PoseSource source=PoseSource::Queued;double rawAge=0;
  if(s->timing09Enabled){
    if(!pictureCorrection(*s,a,generatedIndex,real,degrees,source,rawAge)){
      ++s->noMotion;++s->batchNoPose;alpha03hud::noPose.fetch_add(1,std::memory_order_relaxed);
      if(s->sweep14)++s->missing14;
      alpha03hud::decision.store(s->sweep14?10:3,std::memory_order_relaxed);return unchanged();
    }
  }else{
  if(first){
    // Use one bounded late correction for the entire batch, rather than a
    // different pose or motion threshold for each generated image.
    s->batchPoseValid=cameraCorrection(*s,a,degrees,source,rawAge);
    if(s->batchPoseValid){s->batchTarget=a.targetWorld;s->batchDegrees=degrees;
      s->batchSource=static_cast<int>(source);s->batchRawAge=rawAge;}
    else ++s->batchNoPose;
  }
  if(!s->batchPoseValid){++s->noMotion;alpha03hud::noPose.fetch_add(1,std::memory_order_relaxed);
    alpha03hud::decision.store(3,std::memory_order_relaxed);return unchanged();}
  if(!first)refreshLateTarget(*s,a);
  a.targetWorld=s->batchTarget;degrees=s->batchDegrees;
  source=static_cast<PoseSource>(s->batchSource);rawAge=s->batchRawAge;
  }
  if(!compatible(color,VK_FORMAT_R8G8B8A8_UNORM)||!sameExtent(color->imageInfo().extent,a.size[Color])||
    !(color->imageInfo().usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)){
    stopContinuous(*s,"frame format changed");return unchanged();
  }
  slot.selectionUs=timing10::nowUs();
  ++s->attempted;a.presentTarget=color->imageHandle();
  try{
    const auto start=std::chrono::steady_clock::now();
    slot.marked11=slot.marker11 && source==PoseSource::Raw && s->inputTick09 && !s->splitSeed;
    recordEvaluation(slot,true,&color);
    if(s->splitSeed){
      old::submit(c,q,slot.cmd);slot.outputInitialized=true;++s->splitWaits;
      recordEvaluation(slot,false);
    }else recordEvaluation(slot,false,nullptr,false);
    recordProtectAndPresent(slot);
    if(slot.marked11)c.renderer->vkd()->vkCmdWriteTimestamp(slot.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,slot.marker11,1);
    slot.picture11=real?5u:index;
    slot.unique12=false;
    slot.acceptedRoute14=s->route14;
    slot.predicted12=source==PoseSource::Raw && s->extra12.moved();
    slot.feedback12=slot.predicted12 && s->extra12.measured;
    slot.clipped12=source==PoseSource::Raw && s->clipped12;
    slot.lead12=slot.predicted12?uint32_t(std::lround(s->extra12.leadMs*1000.0)):0u;
    submitPrivate(*s,slot,q,true,firstPresentSignal,true);
    slot.inputTick=s->timing09Enabled?s->inputTick09:0;
    slot.inputEpoch=s->inputEpoch09;slot.inputEvents=s->inputEvents09;slot.inputPresent=false;
    slot.outputInitialized=true;
    ++s->copied;
    if(source==PoseSource::Source){
      ++s->sourceCopied;
      if(s->batchInput){++s->inputCopied;alpha03hud::inputSubmitted.fetch_add(1,std::memory_order_relaxed);}
      alpha03hud::sourceSubmitted.fetch_add(1,std::memory_order_relaxed);
      if(s->batchTranslation>0.0){
        ++s->sourceTranslated;
        alpha03hud::sourcePosition.fetch_add(1,std::memory_order_relaxed);
      }
      if(s->sourceCopied<=8 || s->sourceCopied%120==0)
        Logger::info(str::format("[ALPHA06] SOURCE_WARP_SUBMITTED frame=",a.frameId,
          " index=",generatedIndex," rotation_deg=",degrees," translation_source_units=",s->batchTranslation,
          " engine_input_residual=",s->batchInput," read_age_ms=",rawAge));
    }else if(source==PoseSource::Raw)++s->rawCopied;else if(source==PoseSource::Queued)++s->queuedCopied;else if(source==PoseSource::Prediction)++s->predictedCopied;
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    s->accumulatedMs+=ms;s->maxCpuMs=std::max(s->maxCpuMs,ms);
    alpha03hud::decision.store(s->route14==timing14::Route::Normal?4:10+int(s->route14),std::memory_order_relaxed);
    if(source==PoseSource::Raw){
      alpha03hud::rawAccepted.fetch_add(1,std::memory_order_relaxed);
      if(first||s->timing09Enabled){alpha03hud::rawAgeUs.store(static_cast<uint64_t>(std::max(0.0,rawAge)*1000.0),std::memory_order_relaxed);
        alpha03hud::rawAgeAt.store(alpha03hud::nowMs(),std::memory_order_release);}
    }
    alpha03hud::lastEnqueueUs.store(static_cast<uint64_t>(ms*1000.0),std::memory_order_relaxed);
    alpha03hud::lastEnqueueMs.store(alpha03hud::nowMs(),std::memory_order_release);
    if(s->copied<=6||s->copied%120==0)Logger::info(str::format("[ALPHA05] WARP_GPU_ENQUEUED count=",s->copied,
      " index=",generatedIndex," rendered=",real," degrees=",degrees," pose=",sourceName(source)," cpu_enqueue_ms=",ms,
      " mean_cpu_ms=",s->accumulatedMs/double(s->copied)," split_seed=",s->splitSeed," readback=0"));
    return FinishResult::Copied; // submitted, not yet GPU fence-complete
  }catch(const std::exception& e){stopContinuous(*s,e.what());}catch(...){stopContinuous(*s,"unknown GPU error");}
  return unchanged();
}
void onContinuousPresent(Continuous* s,uint32_t generatedIndex) {
  if(!s)return;
  ++s->accepted;
  const unsigned i=generatedIndex==UINT32_MAX?s->batchGenerated:generatedIndex;
  if(i<s->batchCount && s->batch[i]){
    auto& slot=*s->batch[i];slot.inputPresent=true;
    const unsigned n=generatedIndex==UINT32_MAX?5u:generatedIndex;
    ++s->accepted11[n];
    if(slot.inputTick)++s->routes14[unsigned(slot.acceptedRoute14)];
    alpha03hud::coverage11.fetch_or(1u<<n,std::memory_order_relaxed);
    if(slot.inputTick){
      ++s->rawIndex[n];
      if(slot.predicted12){++s->predictions12;s->leadTotal12+=slot.lead12;}
      if(slot.feedback12)++s->feedback12;
      if(slot.clipped12)++s->clamps12;
      alpha03hud::leadUs12.store(slot.lead12,std::memory_order_relaxed);
      alpha03hud::leadKind12.store(slot.feedback12?2u:(slot.predicted12?1u:0u),std::memory_order_relaxed);
      alpha03hud::leadAt12.store(alpha03hud::nowMs(),std::memory_order_release);
      if(slot.inputEpoch!=s->lastEpoch11||slot.inputEvents>s->lastEvents11){
        slot.unique12=true;
        s->fresh13|=1u<<n;
        alpha03hud::inBatchFresh13.store(s->fresh13,std::memory_order_relaxed);
        s->lastEpoch11=slot.inputEpoch;s->lastEvents11=slot.inputEvents;++s->distinctReports;++s->newer11[n];
      }
    }
  }
  alpha03hud::accepted.fetch_add(1,std::memory_order_relaxed);
  alpha03hud::lastAcceptMs.store(alpha03hud::nowMs(),std::memory_order_relaxed);
  if(generatedIndex==UINT32_MAX)++s->renderedAccepted;
  else if(generatedIndex<s->byIndex.size())++s->byIndex[generatedIndex];
  if(s->accepted%120u==0u || s->accepted==1)
    Logger::info(str::format("[ALPHA14] LIVE accepted=",s->accepted," distinct=",s->distinctReports,
      " g1=",s->newer11[0]," g2=",s->newer11[1]," g3=",s->newer11[2]," g4=",s->newer11[3]," g5=",s->newer11[4]," real=",s->newer11[5],
      " raw=",s->rawIndex[0]+s->rawIndex[1]+s->rawIndex[2]+s->rawIndex[3]+s->rawIndex[4]+s->rawIndex[5],
      " single_checks=",s->single13," capped=",s->clamps12," predicted=",s->predictions12,
      " limit=",s->wide13?4.0:2.5));
  if(s->accepted<=6||s->accepted%120==0)Logger::info(str::format("[ALPHA05] WARP_PRESENT_ACCEPTED count=",s->accepted," index=",generatedIndex," (scanout not measured)"));
}

}} // namespace dxvk::reflex2_test08
