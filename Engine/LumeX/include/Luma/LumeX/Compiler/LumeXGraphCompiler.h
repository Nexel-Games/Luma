#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/ParticleCore/ParticleCoreTypes.h"

namespace Luma::LumeX {

struct GraphModuleNode {
    u32 id = 0;
    std::string moduleId;
    ExecutionStage stage = ExecutionStage::ParticleUpdate;
    std::vector<std::string> readsAttributes;
    std::vector<std::string> writesAttributes;
    bool enabled = true;
};

struct GraphCompileDiagnostic {
    bool isError = false;
    u32 nodeId = 0;
    std::string message;
};

struct CompiledEmitterProgram {
    bool valid = false;
    ParticleCore::ParticleLayout requiredLayout;
    std::vector<u32> executionOrder;
    std::string generatedGlslSnippet;
    std::vector<GraphCompileDiagnostic> diagnostics;
};

// Compiles a LumeX module/graph stack into a validated attribute layout,
// topologically ordered execution list, and GPU GLSL compute snippet.
class LumeXGraphCompiler {
public:
    static CompiledEmitterProgram Compile(const std::vector<GraphModuleNode>& modules,
                                          ExecutionStage targetStage = ExecutionStage::ParticleUpdate);
};

}  // namespace Luma::LumeX
