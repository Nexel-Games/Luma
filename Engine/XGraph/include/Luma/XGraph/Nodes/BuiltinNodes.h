#pragma once

#include "Luma/XGraph/Core/XGraphRegistry.h"

namespace Luma::XGraph {

// Registers runtime execution bindings for all implemented XGraph node categories
// and bridges them to Luma::EngineAPI, Luma::CRXSH, Luma::Input, Luma::Audio,
// Luma::UI, Luma::Terrain, and Luma::Scene where those engine APIs exist.
void RegisterBuiltinNodeCatalog(NodeRegistry& registry);
void RegisterCoreExecutionBindings(NodeRegistry& registry);
void RegisterCoreExtendedBindings(NodeRegistry& registry);
void RegisterMathContainerBindings(NodeRegistry& registry);
void RegisterMathContainerExtendedBindings(NodeRegistry& registry);
void RegisterGameplayBindings(NodeRegistry& registry);
void RegisterThirdPersonBindings(NodeRegistry& registry);
void RegisterWaterscapeBindings(NodeRegistry& registry);
void RegisterLumeniteBindings(NodeRegistry& registry);
void RegisterLumeXBindings(NodeRegistry& registry);
void RegisterFrameworkBindings(NodeRegistry& registry);
void RegisterTransformBindings(NodeRegistry& registry);
void RegisterRandomNoiseBindings(NodeRegistry& registry);
void RegisterTextFormatBindings(NodeRegistry& registry);
void RegisterContainerBindings(NodeRegistry& registry);
void RegisterDebugDrawBindings(NodeRegistry& registry);
void RegisterStateMachineBindings(NodeRegistry& registry);
void RegisterTimerBindings(NodeRegistry& registry);
void RegisterSceneExtBindings(NodeRegistry& registry);
void RegisterNavigationBindings(NodeRegistry& registry);
void RegisterEngineApiBindings(NodeRegistry& registry);

}  // namespace Luma::XGraph
