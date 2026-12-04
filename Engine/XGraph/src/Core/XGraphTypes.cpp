#include "Luma/XGraph/Core/XGraphTypes.h"

#include <algorithm>
#include <cctype>

namespace Luma::XGraph {

const char* ToString(NodeKind kind) noexcept {
    switch (kind) {
        case NodeKind::Event:          return "Event";
        case NodeKind::Action:         return "Action";
        case NodeKind::Pure:           return "Pure";
        case NodeKind::Flow:           return "Flow";
        case NodeKind::Latent:         return "Latent";
        case NodeKind::GraphIntrinsic: return "GraphIntrinsic";
    }
    return "Action";
}

const char* ToString(ExecutionPhase phase) noexcept {
    switch (phase) {
        case ExecutionPhase::Core:     return "Core";
        case ExecutionPhase::Beta:     return "Beta";
        case ExecutionPhase::Advanced: return "Advanced";
    }
    return "Core";
}

const char* ToString(ImplementationStatus status) noexcept {
    switch (status) {
        case ImplementationStatus::Registered:   return "registered";
        case ImplementationStatus::EditorReady:  return "editor_ready";
        case ImplementationStatus::RuntimeBound: return "runtime_bound";
        case ImplementationStatus::Verified:     return "verified";
        case ImplementationStatus::ApiPending:   return "api_pending";
        case ImplementationStatus::Experimental: return "experimental";
        case ImplementationStatus::Deprecated:   return "deprecated";
    }
    return "registered";
}

const char* ToString(ThreadPolicy policy) noexcept {
    switch (policy) {
        case ThreadPolicy::AnyThread:     return "AnyThread";
        case ThreadPolicy::MainThread:    return "MainThread";
        case ThreadPolicy::WorkerThread:  return "WorkerThread";
        case ThreadPolicy::PhysicsThread: return "PhysicsThread";
        case ThreadPolicy::RenderThread:  return "RenderThread";
    }
    return "MainThread";
}

const char* ToString(AuthorityPolicy policy) noexcept {
    switch (policy) {
        case AuthorityPolicy::Any:          return "Any";
        case AuthorityPolicy::ServerOnly:   return "ServerOnly";
        case AuthorityPolicy::ClientOnly:   return "ClientOnly";
        case AuthorityPolicy::OwningClient: return "OwningClient";
        case AuthorityPolicy::LocalOnly:    return "LocalOnly";
    }
    return "Any";
}

const char* ToString(LatencyPolicy policy) noexcept {
    switch (policy) {
        case LatencyPolicy::Synchronous: return "Synchronous";
        case LatencyPolicy::Latent:      return "Latent";
        case LatencyPolicy::AsyncTask:   return "AsyncTask";
    }
    return "Synchronous";
}

const char* ToString(PinDirection dir) noexcept {
    return dir == PinDirection::Input ? "Input" : "Output";
}

const char* ToString(PinClassification cls) noexcept {
    switch (cls) {
        case PinClassification::Execution: return "Execution";
        case PinClassification::Data:      return "Data";
        case PinClassification::Delegate:  return "Delegate";
        case PinClassification::Event:     return "Event";
        case PinClassification::Wildcard:  return "Wildcard";
        case PinClassification::ObjectRef: return "ObjectRef";
        case PinClassification::AssetRef:  return "AssetRef";
        case PinClassification::ClassRef:  return "ClassRef";
        case PinClassification::SoftRef:   return "SoftRef";
        case PinClassification::Container: return "Container";
        case PinClassification::Struct:    return "Struct";
    }
    return "Data";
}

const char* ToString(ContainerKind kind) noexcept {
    switch (kind) {
        case ContainerKind::None:     return "None";
        case ContainerKind::Array:    return "Array";
        case ContainerKind::Set:      return "Set";
        case ContainerKind::Map:      return "Map";
        case ContainerKind::Optional: return "Optional";
    }
    return "None";
}

const char* ToString(GraphContextKind ctx) noexcept {
    switch (ctx) {
        case GraphContextKind::GameplayEventGraph:   return "GameplayEventGraph";
        case GraphContextKind::ComponentGraph:       return "ComponentGraph";
        case GraphContextKind::LevelGraph:           return "LevelGraph";
        case GraphContextKind::InterfaceGraph:       return "InterfaceGraph";
        case GraphContextKind::FunctionGraph:        return "FunctionGraph";
        case GraphContextKind::MacroGraph:           return "MacroGraph";
        case GraphContextKind::AnimationPoseGraph:   return "AnimationPoseGraph";
        case GraphContextKind::UIWidgetGraph:        return "UIWidgetGraph";
        case GraphContextKind::EditorUtilityGraph:   return "EditorUtilityGraph";
        case GraphContextKind::StateMachineSubgraph: return "StateMachineSubgraph";
        default:                                     return "GameplayEventGraph";
    }
}

NodeKind ParseNodeKind(std::string_view s) noexcept {
    if (s == "E" || s == "Event") return NodeKind::Event;
    if (s == "A" || s == "Action") return NodeKind::Action;
    if (s == "P" || s == "Pure") return NodeKind::Pure;
    if (s == "F" || s == "Flow") return NodeKind::Flow;
    if (s == "D" || s == "Latent") return NodeKind::Latent;
    if (s == "G" || s == "GraphIntrinsic") return NodeKind::GraphIntrinsic;
    return NodeKind::Action;
}

ExecutionPhase ParseExecutionPhase(std::string_view s) noexcept {
    if (s == "Beta") return ExecutionPhase::Beta;
    if (s == "Advanced") return ExecutionPhase::Advanced;
    return ExecutionPhase::Core;
}

GraphContextKind ParseGraphContextMask(std::string_view s) noexcept {
    if (s.find("Animation") != std::string_view::npos) {
        return GraphContextKind::AnimationPoseGraph | GraphContextKind::StateMachineSubgraph;
    }
    if (s.find("UI Canvas") != std::string_view::npos) {
        return GraphContextKind::UIWidgetGraph;
    }
    if (s.find("Editor Utility") != std::string_view::npos) {
        return GraphContextKind::EditorUtilityGraph;
    }
    if (s.find("State Subgraph") != std::string_view::npos) {
        return GraphContextKind::AllGameplay | GraphContextKind::StateMachineSubgraph;
    }
    return GraphContextKind::AllGameplay;
}

ColorRGBA HeaderColorForNodeKind(NodeKind kind, std::string_view /*category*/) noexcept {
    switch (kind) {
        case NodeKind::Event:          return ColorRGBA::RGB(148, 36, 44);
        case NodeKind::Flow:           return ColorRGBA::RGB(74, 82, 98);
        case NodeKind::Pure:           return ColorRGBA::RGB(44, 108, 72);
        case NodeKind::Latent:         return ColorRGBA::RGB(42, 98, 138);
        case NodeKind::GraphIntrinsic: return ColorRGBA::RGB(108, 66, 132);
        case NodeKind::Action:
        default:                       return ColorRGBA::RGB(46, 84, 136);
    }
}

}  // namespace Luma::XGraph
