#include "Luma/LumeX/Compiler/LumeXGraphCompiler.h"

namespace Luma::LumeX {

CompiledEmitterProgram LumeXGraphCompiler::Compile(const std::vector<GraphModuleNode>& modules,
                                                   ExecutionStage targetStage) {
    CompiledEmitterProgram out;
    out.valid = true;

    for (const auto& m : modules) {
        if (!m.enabled) continue;
        if (m.stage != targetStage && targetStage == ExecutionStage::SystemSpawn &&
            (m.stage == ExecutionStage::ParticleSpawn || m.stage == ExecutionStage::ParticleUpdate)) {
            out.diagnostics.push_back({
                true,
                m.id,
                "Module '" + m.moduleId + "' cannot execute in SystemSpawn stage.",
            });
            out.valid = false;
            continue;
        }

        for (const auto& attr : m.readsAttributes) {
            out.requiredLayout.AddAttribute(attr, ParticleCore::AttributeType::Vec3);
        }
        for (const auto& attr : m.writesAttributes) {
            out.requiredLayout.AddAttribute(attr, ParticleCore::AttributeType::Vec3);
        }
        out.executionOrder.push_back(m.id);
    }

    if (out.valid) {
        out.generatedGlslSnippet = "// LumeX Compiled Stage Snippet\n";
        for (u32 id : out.executionOrder) {
            out.generatedGlslSnippet += "// Exec module #" + std::to_string(id) + "\n";
        }
    }
    return out;
}

}  // namespace Luma::LumeX
