#include "Vulkan/Overlay/VulkanOverlaySurfacePass.h"

#include <algorithm>

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanShader.h"

namespace Luma {

VulkanOverlaySurfacePass::VulkanOverlaySurfacePass(VkPhysicalDevice physical, VkDevice device,
                                                   const std::string& shaderDir, VkFormat colorFormat,
                                                   VkFormat depthFormat) : m_device(device) {
    m_vertices = CreateBuffer(physical, device, sizeof(Vertex) * kMaxVertices * 2,
                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (!m_vertices.buffer) return;
    VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Math::Mat4)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.pushConstantRangeCount = 1; layout.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(device, &layout, nullptr, &m_layout) != VK_SUCCESS) return;
    VkShaderModule vert = LoadShaderModule(device, shaderDir + "/overlay_surface.vert.spv");
    VkShaderModule frag = LoadShaderModule(device, shaderDir + "/overlay_surface.frag.spv");
    if (!vert || !frag) { LUMA_LOG_ERROR("VulkanOverlaySurfacePass", "Failed to load overlay surface shaders"); if (vert) vkDestroyShaderModule(device, vert, nullptr); if (frag) vkDestroyShaderModule(device, frag, nullptr); return; }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (auto& stage : stages) { stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stage.pName = "main"; }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vert;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = frag;
    VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[2] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; input.vertexBindingDescriptionCount = 1; input.pVertexBindingDescriptions = &binding; input.vertexAttributeDescriptionCount = 2; input.pVertexAttributeDescriptions = attrs;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; viewport.viewportCount = 1; viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; raster.polygonMode = VK_POLYGON_MODE_FILL; raster.cullMode = VK_CULL_MODE_NONE; raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; depth.depthTestEnable = VK_TRUE; depth.depthWriteEnable = VK_FALSE; depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{}; blend.blendEnable = VK_TRUE; blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; blend.colorBlendOp = VK_BLEND_OP_ADD; blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; blend.alphaBlendOp = VK_BLEND_OP_ADD; blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo colors{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; colors.attachmentCount = 1; colors.pAttachments = &blend;
    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dynamic.dynamicStateCount = 2; dynamic.pDynamicStates = dynamicStates;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; rendering.colorAttachmentCount = 1; rendering.pColorAttachmentFormats = &colorFormat; rendering.depthAttachmentFormat = depthFormat;
    VkGraphicsPipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; pipeline.pNext = &rendering; pipeline.stageCount = 2; pipeline.pStages = stages; pipeline.pVertexInputState = &input; pipeline.pInputAssemblyState = &assembly; pipeline.pViewportState = &viewport; pipeline.pRasterizationState = &raster; pipeline.pMultisampleState = &multisample; pipeline.pDepthStencilState = &depth; pipeline.pColorBlendState = &colors; pipeline.pDynamicState = &dynamic; pipeline.layout = m_layout;
    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline, nullptr, &m_pipeline) != VK_SUCCESS) { m_pipeline = VK_NULL_HANDLE; LUMA_LOG_ERROR("VulkanOverlaySurfacePass", "Failed to create overlay surface pipeline"); }
    vkDestroyShaderModule(device, vert, nullptr); vkDestroyShaderModule(device, frag, nullptr);
}

VulkanOverlaySurfacePass::~VulkanOverlaySurfacePass() { if (m_pipeline) vkDestroyPipeline(m_device, m_pipeline, nullptr); if (m_layout) vkDestroyPipelineLayout(m_device, m_layout, nullptr); DestroyBuffer(m_device, m_vertices); }

void VulkanOverlaySurfacePass::Record(VkCommandBuffer cmd, const OverlaySurfaceVertex* vertices, u32 vertexCount, const Math::Mat4& viewProjection, u32 width, u32 height, u32 slot) {
    if (!Valid() || !vertices || vertexCount < 3 || width == 0 || height == 0) return;
    vertexCount = std::min(vertexCount - vertexCount % 3, kMaxVertices);
    auto* destination = static_cast<Vertex*>(m_vertices.mapped) + (slot % 2) * kMaxVertices;
    for (u32 i = 0; i < vertexCount; ++i) destination[i] = {{vertices[i].position.x, vertices[i].position.y, vertices[i].position.z}, {vertices[i].color.x, vertices[i].color.y, vertices[i].color.z, vertices[i].alpha}};
    const VkDeviceSize offset = (slot % 2) * kMaxVertices * sizeof(Vertex);
    VkViewport viewport{0.0f, 0.0f, static_cast<f32>(width), static_cast<f32>(height), 0.0f, 1.0f}; VkRect2D scissor{{0, 0}, {width, height}};
    vkCmdSetViewport(cmd, 0, 1, &viewport); vkCmdSetScissor(cmd, 0, 1, &scissor); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline); vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(viewProjection), &viewProjection); vkCmdBindVertexBuffers(cmd, 0, 1, &m_vertices.buffer, &offset); vkCmdDraw(cmd, vertexCount, 1, 0, 0);
}

}  // namespace Luma
