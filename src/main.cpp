#include "vulkan/vulkan.h"
#include "shaderc/shaderc.hpp"

#define VMA_IMPLEMENTATION
#include "vulkan/../vma/vk_mem_alloc.h"

#include "renderdoc_app.h"
#include "Windows.h"

#include <memory>
#include <print>
#include <vector>
#include <string>
#include <stdexcept>

namespace
{
  const char* sShader = R"(
#version 450
#extension GL_EXT_buffer_reference : require

layout(buffer_reference) buffer Pointer
{
  float number;
};

layout(push_constant) uniform PushConstants
{
  Pointer ptr;
};

layout(local_size_x = 1) in;
void main()
{
  ptr.number *= 2;
}
)";

  template<typename T>
  [[nodiscard]] T* ToPtr(T v)
  {
    return &v;
  }

  std::vector<uint32_t> CompileShader(const char* shader)
  {
    auto compiler = shaderc::Compiler();
    auto result = compiler.CompileGlslToSpv(std::string(shader), shaderc_compute_shader, "");
    if (result.GetNumErrors() != 0)
    {
      std::println("Error compiling shader: {}", result.GetErrorMessage());
      throw std::runtime_error("Error compiling shader");
    }

    return std::vector(result.begin(), result.end());
  }

  void CheckVkResult(VkResult result)
  {
    if (result != VK_SUCCESS)
    {
      //throw std::runtime_error("Result was not VK_SUCCESS");
    }
  }
} // namespace

int main()
{
  RENDERDOC_API_1_1_2* rdoc_api = NULL;

  // At init, on windows
  if (!LoadLibraryA("C:/Program Files/RenderDoc/renderdoc.dll"))
  {
    assert(0); 
  }

  if (HMODULE mod = GetModuleHandleA("renderdoc.dll"))
  {
    pRENDERDOC_GetAPI RENDERDOC_GetAPI = (pRENDERDOC_GetAPI)GetProcAddress(mod, "RENDERDOC_GetAPI");
    int ret                            = RENDERDOC_GetAPI(eRENDERDOC_API_Version_1_1_2, (void**)&rdoc_api);
    assert(ret == 1);
  }

  if (rdoc_api)
  {
    rdoc_api->SetCaptureFilePathTemplate("captures/cap");
  }

  auto instance = VkInstance{};
  CheckVkResult(vkCreateInstance(ToPtr(VkInstanceCreateInfo{
                                   .sType            = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                   .pApplicationInfo = ToPtr(VkApplicationInfo{
                                     .sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                     .pApplicationName   = "Cool Vulkan App",
                                     .applicationVersion = 1,
                                     .pEngineName        = nullptr,
                                     .engineVersion      = 0,
                                     .apiVersion         = VK_API_VERSION_1_3,
                                   }),
                                 }),
    nullptr,
    &instance));

  auto physicalDeviceCount = uint32_t{};
  CheckVkResult(vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, nullptr));
  auto physicalDevices = std::make_unique<VkPhysicalDevice[]>(physicalDeviceCount);
  CheckVkResult(vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, physicalDevices.get()));

  auto physicalDevice = physicalDevices[0];

  auto queueFamilyCount = uint32_t{};
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
  auto queueFamilyProperties = std::make_unique<VkQueueFamilyProperties[]>(queueFamilyCount);
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilyProperties.get());

  auto queueFamilyIndex = uint32_t{}; 
  for (uint32_t i = 0; i < queueFamilyCount; i++)
  {
    if (queueFamilyProperties[i].queueFlags & VK_QUEUE_COMPUTE_BIT)
    {
      queueFamilyIndex = i;
      break;
    }
  }

  float queuePriority = 1;
  auto device         = VkDevice{};
  CheckVkResult(vkCreateDevice(physicalDevice,
    ToPtr(VkDeviceCreateInfo{
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,

      .pNext = ToPtr(VkPhysicalDeviceFeatures2{
        .sType    = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext    = ToPtr(VkPhysicalDeviceVulkan12Features{
             .sType               = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
             .pNext               = ToPtr(VkPhysicalDeviceVulkan13Features{
                             .sType            = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                             .synchronization2 = VK_TRUE,
          }),
             .bufferDeviceAddress = VK_TRUE,
        }),
        .features = VkPhysicalDeviceFeatures{},
      }),

      .queueCreateInfoCount = 1,
      .pQueueCreateInfos    = ToPtr(VkDeviceQueueCreateInfo{
           .sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
           .queueFamilyIndex = queueFamilyIndex,
           .queueCount       = 1,
           .pQueuePriorities = &queuePriority,
      }),
    }),
    nullptr,
    &device));

  auto queue = VkQueue{};
  vkGetDeviceQueue(device, queueFamilyIndex, 0, &queue);

  auto commandPool = VkCommandPool{};
  CheckVkResult(vkCreateCommandPool(device,
    ToPtr(VkCommandPoolCreateInfo{
      .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags            = 0,
      .queueFamilyIndex = queueFamilyIndex,
  }), nullptr, &commandPool));

  auto commandBuffer = VkCommandBuffer{};
  CheckVkResult(vkAllocateCommandBuffers(device,
    ToPtr(VkCommandBufferAllocateInfo{
      .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool        = commandPool,
      .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = 1,
    }),
    &commandBuffer));

  auto shaderCode = CompileShader(sShader);
  auto shaderModule = VkShaderModule{};
  CheckVkResult(vkCreateShaderModule(device,
    ToPtr(VkShaderModuleCreateInfo{
      .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = shaderCode.size() * sizeof(uint32_t),
      .pCode    = shaderCode.data(),
    }),
    nullptr,
    &shaderModule));

  auto pipelineLayout = VkPipelineLayout{};
  CheckVkResult(vkCreatePipelineLayout(device,
    ToPtr(VkPipelineLayoutCreateInfo{
      .sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount         = 0,
      .pSetLayouts            = nullptr,
      .pushConstantRangeCount = 1,
      .pPushConstantRanges    = ToPtr(VkPushConstantRange{
           .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
           .offset     = 0,
           .size       = sizeof(VkDeviceAddress),
      }),
    }),
    nullptr,
    &pipelineLayout));

  auto pipeline = VkPipeline{};
  CheckVkResult(vkCreateComputePipelines(device,
    VK_NULL_HANDLE,
    1,
    ToPtr(VkComputePipelineCreateInfo{
      .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
      .stage =
        VkPipelineShaderStageCreateInfo{
          .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage  = VK_SHADER_STAGE_COMPUTE_BIT,
          .module = shaderModule,
          .pName  = "main",
        },
      .layout = pipelineLayout,
    }),
    nullptr,
    &pipeline));

  auto allocator = VmaAllocator{};
  CheckVkResult(vmaCreateAllocator(ToPtr(VmaAllocatorCreateInfo{
                                     .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
                                     .physicalDevice   = physicalDevice,
                                     .device           = device,
                                     .pVulkanFunctions = ToPtr(VmaVulkanFunctions{
                                       .vkGetInstanceProcAddr               = vkGetInstanceProcAddr,
                                       .vkGetDeviceProcAddr                 = vkGetDeviceProcAddr,
                                       .vkGetPhysicalDeviceProperties       = vkGetPhysicalDeviceProperties,
                                       .vkGetPhysicalDeviceMemoryProperties = vkGetPhysicalDeviceMemoryProperties,
                                       .vkAllocateMemory                    = vkAllocateMemory,
                                       .vkFreeMemory                        = vkFreeMemory,
                                       .vkMapMemory                         = vkMapMemory,
                                       .vkUnmapMemory                       = vkUnmapMemory,
                                       .vkFlushMappedMemoryRanges           = vkFlushMappedMemoryRanges,
                                       .vkInvalidateMappedMemoryRanges      = vkInvalidateMappedMemoryRanges,
                                       .vkBindBufferMemory                  = vkBindBufferMemory,
                                       .vkBindImageMemory                   = vkBindImageMemory,
                                       .vkGetBufferMemoryRequirements       = vkGetBufferMemoryRequirements,
                                       .vkGetImageMemoryRequirements        = vkGetImageMemoryRequirements,
                                       .vkCreateBuffer                      = vkCreateBuffer,
                                       .vkDestroyBuffer                     = vkDestroyBuffer,
                                       .vkCreateImage                       = vkCreateImage,
                                       .vkDestroyImage                      = vkDestroyImage,
                                       .vkCmdCopyBuffer                     = vkCmdCopyBuffer,
                                       .vkGetDeviceBufferMemoryRequirements = vkGetDeviceBufferMemoryRequirements,
                                       .vkGetDeviceImageMemoryRequirements  = vkGetDeviceImageMemoryRequirements,
                                     }),
                                     .instance         = instance,
                                     .vulkanApiVersion = VK_API_VERSION_1_3,
                                   }),
    &allocator));

  auto buffer = VkBuffer{};
  auto allocation = VmaAllocation{};
  const uint32_t bufferUsageFlags = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT |
                         VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                         VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                         VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

  CheckVkResult(vmaCreateBuffer(allocator,
    ToPtr(VkBufferCreateInfo{
      .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size        = sizeof(float),
      .usage       = bufferUsageFlags,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    }),
    ToPtr(VmaAllocationCreateInfo{
      .flags         = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
      .usage         = VMA_MEMORY_USAGE_AUTO,
      .requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
    }),
    &buffer,
    &allocation,
    nullptr));

  void* mappedMemory;
  CheckVkResult(vmaMapMemory(allocator, allocation, &mappedMemory));

  float* pFloat = static_cast<float*>(mappedMemory);
  *pFloat = 1.0f;

  [[maybe_unused]] const auto deviceAddress = vkGetBufferDeviceAddress(device,
    ToPtr(VkBufferDeviceAddressInfo{
      .sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
      .buffer = buffer,
    }));

  std::println("pFloat BEFORE: {}", *pFloat);

  if (rdoc_api)
    rdoc_api->StartFrameCapture(NULL, NULL);

  CheckVkResult(vkBeginCommandBuffer(commandBuffer, ToPtr(VkCommandBufferBeginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO})));
  vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
  vkCmdPushConstants(commandBuffer, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(VkDeviceAddress), &deviceAddress);
  vkCmdDispatch(commandBuffer, 1, 1, 1);
  CheckVkResult(vkEndCommandBuffer(commandBuffer));

  auto fence = VkFence{};
  vkCreateFence(device, ToPtr(VkFenceCreateInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}), nullptr, &fence);
  vkQueueSubmit2(queue,
    1,
    ToPtr(VkSubmitInfo2{
      .sType                  = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .commandBufferInfoCount = 1,
      .pCommandBufferInfos    = ToPtr(VkCommandBufferSubmitInfo{
           .sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
           .commandBuffer = commandBuffer,
      }),
    }),
    fence);

  vkWaitForFences(device, 1, &fence, VK_TRUE, ~0ull);

  if (rdoc_api)
    rdoc_api->EndFrameCapture(NULL, NULL);

  std::println("pFloat AFTER:  {}", *pFloat);
}