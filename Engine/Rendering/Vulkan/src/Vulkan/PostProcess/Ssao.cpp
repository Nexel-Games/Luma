#include "Vulkan/PostProcess/Ssao.h"

namespace Luma {

f32 CombineAmbientOcclusion(f32 materialAO, f32 ssao, bool ssaoEnabled) {
    return ssaoEnabled ? materialAO * ssao : materialAO;
}

}  // namespace Luma
