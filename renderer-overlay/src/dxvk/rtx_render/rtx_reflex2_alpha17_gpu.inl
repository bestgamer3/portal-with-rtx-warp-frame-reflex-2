// Included inside reflex2_test08 namespace, after Capture. Slot-owned resources.
struct Rotation17Gpu {
  old::Context& c;
  VkSampler sampler{}; VkDescriptorSetLayout setLayout{}; VkDescriptorPool pool{};
  VkDescriptorSet set{}; VkPipelineLayout layout{}; VkPipeline pipeline{}; VkShaderModule shader{};
  explicit Rotation17Gpu(old::Context& ctx):c(ctx){}
  ~Rotation17Gpu(){
    if(c.abandon)return; auto vk=c.renderer->vkd();
    if(pipeline)vk->vkDestroyPipeline(c.device,pipeline,nullptr);
    if(shader)vk->vkDestroyShaderModule(c.device,shader,nullptr);
    if(layout)vk->vkDestroyPipelineLayout(c.device,layout,nullptr);
    if(pool)vk->vkDestroyDescriptorPool(c.device,pool,nullptr);
    if(setLayout)vk->vkDestroyDescriptorSetLayout(c.device,setLayout,nullptr);
    if(sampler)vk->vkDestroySampler(c.device,sampler,nullptr);
  }
  void init(){
    auto vk=c.renderer->vkd();
    wchar_t path[32768]{}; const auto n=GetEnvironmentVariableW(L"PORTALRTX_ALPHA17_SPV",path,32768);
    if(!n||n>=32768)throw std::runtime_error("Alpha17 SPIR-V path missing");
    std::ifstream f(std::filesystem::path(path),std::ios::binary|std::ios::ate);
    const std::streamoff bytes=f.tellg();if(bytes<20||bytes>1048576||static_cast<size_t>(bytes)%4)throw std::runtime_error("Alpha17 invalid SPIR-V file");
    std::vector<uint32_t> words(static_cast<size_t>(bytes)/4);f.seekg(0);f.read(reinterpret_cast<char*>(words.data()),static_cast<std::streamsize>(bytes));
    if(!f||words[0]!=0x07230203u)throw std::runtime_error("Alpha17 invalid SPIR-V magic");
    VkFormatProperties fp{};c.renderer->adapter()->vki()->vkGetPhysicalDeviceFormatProperties(c.physical,VK_FORMAT_R8G8B8A8_UNORM,&fp);
    if(!(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))throw std::runtime_error("Alpha17 linear sampler unsupported");
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=words.size()*4;sm.pCode=words.data();
    vkCheck(vk->vkCreateShaderModule(c.device,&sm,nullptr,&shader),"Alpha17 shader");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_LINEAR;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;si.maxLod=0;
    vkCheck(vk->vkCreateSampler(c.device,&si,nullptr,&sampler),"Alpha17 sampler");
    VkDescriptorSetLayoutBinding b[2]{};b[0]={0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};b[1]={1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
    VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};ds.bindingCount=2;ds.pBindings=b;
    vkCheck(vk->vkCreateDescriptorSetLayout(c.device,&ds,nullptr,&setLayout),"Alpha17 descriptor layout");
    VkDescriptorPoolSize ps[2]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dp.maxSets=1;dp.poolSizeCount=2;dp.pPoolSizes=ps;
    vkCheck(vk->vkCreateDescriptorPool(c.device,&dp,nullptr,&pool),"Alpha17 descriptor pool");
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};da.descriptorPool=pool;da.descriptorSetCount=1;da.pSetLayouts=&setLayout;
    vkCheck(vk->vkAllocateDescriptorSets(c.device,&da,&set),"Alpha17 descriptor set");
    VkDescriptorImageInfo ii[2]={{sampler,c.images[Color].view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,c.images[Output].view,VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet w[2]{};for(unsigned i=0;i<2;++i){w[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w[i].dstSet=set;w[i].dstBinding=i;w[i].descriptorCount=1;w[i].descriptorType=b[i].descriptorType;w[i].pImageInfo=&ii[i];}
    vk->vkUpdateDescriptorSets(c.device,2,w,0,nullptr);
    VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,48};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&setLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
    vkCheck(vk->vkCreatePipelineLayout(c.device,&pl,nullptr,&layout),"Alpha17 pipeline layout");
    VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=shader;cp.stage.pName="main";
    vkCheck(vk->vkCreateComputePipelines(c.device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"Alpha17 pipeline");
  }
  void dispatch(VkCommandBuffer cmd,const reflex2_alpha17::Push& h,VkExtent3D e){
    auto vk=c.renderer->vkd();vk->vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vk->vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
    vk->vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,48,h.data());
    vk->vkCmdDispatch(cmd,(e.width+7)/8,(e.height+7)/8,1);
  }
};
