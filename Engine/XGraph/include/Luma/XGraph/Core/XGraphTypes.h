#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "Luma/Core/Types.h"

namespace Luma::XGraph {

using NodeId = u64;
using PinId = u64;
using LinkId = u64;
using GraphId = u64;
using VariableId = u64;
using FunctionId = u64;

constexpr NodeId kInvalidNodeId = 0;
constexpr PinId kInvalidPinId = 0;
constexpr LinkId kInvalidLinkId = 0;
constexpr GraphId kInvalidGraphId = 0;

struct ColorRGBA {
    u8 r = 200;
    u8 g = 200;
    u8 b = 200;
    u8 a = 255;

    constexpr bool operator==(const ColorRGBA&) const = default;
    static constexpr ColorRGBA RGB(u8 r_, u8 g_, u8 b_, u8 a_ = 255) noexcept {
        return {r_, g_, b_, a_};
    }
};

// Matches the 6 node kinds in Luma_XGraph_Node_Registry.json (E/A/P/F/D/G).
enum class NodeKind : u8 {
    Event = 0,       // E: no incoming Exec, triggers on external event
    Action,          // A: impure action with Exec In -> Then (or explicit Exec)
    Pure,            // P: side-effect-free, no Exec pins
    Flow,            // F: control flow routing with explicit Exec pins
    Latent,          // D: async/delayed completion without blocking main thread
    GraphIntrinsic,  // G: compiler/graph structural intrinsic (Entry, Return, Macro, State)
};

// Matches the graph contexts in Luma_XGraph_Complete_Node_And_Icon_Specification.md.
enum class GraphContextKind : u32 {
    None                 = 0,
    GameplayEventGraph   = 1u << 0,
    ComponentGraph       = 1u << 1,
    LevelGraph           = 1u << 2,
    InterfaceGraph       = 1u << 3,
    FunctionGraph        = 1u << 4,
    MacroGraph           = 1u << 5,
    AnimationPoseGraph   = 1u << 6,
    UIWidgetGraph        = 1u << 7,
    EditorUtilityGraph   = 1u << 8,
    StateMachineSubgraph = 1u << 9,
    AllGameplay          = GameplayEventGraph | ComponentGraph | LevelGraph | FunctionGraph | MacroGraph,
    All                  = 0xFFFFFFFFu,
};

constexpr GraphContextKind operator|(GraphContextKind a, GraphContextKind b) noexcept {
    return static_cast<GraphContextKind>(static_cast<u32>(a) | static_cast<u32>(b));
}
constexpr GraphContextKind operator&(GraphContextKind a, GraphContextKind b) noexcept {
    return static_cast<GraphContextKind>(static_cast<u32>(a) & static_cast<u32>(b));
}
constexpr bool HasContext(GraphContextKind mask, GraphContextKind flag) noexcept {
    return (static_cast<u32>(mask) & static_cast<u32>(flag)) != 0;
}

enum class ExecutionPhase : u8 {
    Core = 0,
    Beta,
    Advanced,
};

enum class ImplementationStatus : u8 {
    Registered = 0,   // Definition exists and is discoverable
    EditorReady,      // Can be created, edited, connected, serialized
    RuntimeBound,     // Actual engine operation or native execution is connected
    Verified,         // Functional behavior has passed automated tests
    ApiPending,       // Required engine subsystem/API is unavailable
    Experimental,     // Implementation exists but requires further validation
    Deprecated,       // Retained for compatibility
};

enum class ThreadPolicy : u8 {
    AnyThread = 0,
    MainThread,
    WorkerThread,
    PhysicsThread,
    RenderThread,
};

enum class AuthorityPolicy : u8 {
    Any = 0,
    ServerOnly,
    ClientOnly,
    OwningClient,
    LocalOnly,
};

enum class LatencyPolicy : u8 {
    Synchronous = 0,
    Latent,
    AsyncTask,
};

enum class PinDirection : u8 {
    Input = 0,
    Output,
};

enum class PinClassification : u8 {
    Execution = 0,
    Data,
    Delegate,
    Event,
    Wildcard,
    ObjectRef,
    AssetRef,
    ClassRef,
    SoftRef,
    Container,
    Struct,
};

enum class ContainerKind : u8 {
    None = 0,
    Array,
    Set,
    Map,
    Optional,
};

enum class TypeConstraint : u8 {
    None = 0,
    Any,
    Numeric,
    Comparable,
    Equatable,
    Object,
    Enum,
    Struct,
    SameAsGroup,
};

// Deterministic FNV-1a 64-bit hash for stable string-to-ID mapping.
constexpr u64 HashString64(std::string_view s) noexcept {
    u64 h = 14695981039346656037ull;
    for (unsigned char c : s) {
        h ^= static_cast<u64>(c);
        h *= 1099511628211ull;
    }
    return h;
}

const char* ToString(NodeKind kind) noexcept;
const char* ToString(ExecutionPhase phase) noexcept;
const char* ToString(ImplementationStatus status) noexcept;
const char* ToString(ThreadPolicy policy) noexcept;
const char* ToString(AuthorityPolicy policy) noexcept;
const char* ToString(LatencyPolicy policy) noexcept;
const char* ToString(PinDirection dir) noexcept;
const char* ToString(PinClassification cls) noexcept;
const char* ToString(ContainerKind kind) noexcept;
const char* ToString(GraphContextKind ctx) noexcept;

NodeKind ParseNodeKind(std::string_view s) noexcept;
ExecutionPhase ParseExecutionPhase(std::string_view s) noexcept;
GraphContextKind ParseGraphContextMask(std::string_view s) noexcept;
ColorRGBA HeaderColorForNodeKind(NodeKind kind, std::string_view category = {}) noexcept;

}  // namespace Luma::XGraph
