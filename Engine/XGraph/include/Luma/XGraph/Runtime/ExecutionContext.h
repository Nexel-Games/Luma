#pragma once

#include <any>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/XGraph/Core/XGraphDiagnostics.h"
#include "Luma/XGraph/Core/XGraphNode.h"
#include "Luma/XGraph/Runtime/RuntimeValues.h"

namespace Luma {
class Scene;
}

namespace Luma::XGraph {

class Graph;
struct GraphFunction;
class ExecutionContext;

struct NodeExecutionResult {
    bool succeeded = true;
    std::string nextExecPin = "Then";  // empty = stop this branch
    bool latentPending = false;
    std::string errorMessage;
};

using NodeExecuteFn = std::function<NodeExecutionResult(
    ExecutionContext& ctx, const NodeInstance& node,
    const std::unordered_map<std::string, RuntimeValue>& inputs,
    std::unordered_map<std::string, RuntimeValue>& outputs)>;

// Per-graph-instance runtime state (variables, stateful node memory, latent tasks, output log).
// Never stored globally on NodeDefinition so multiple graph instances stay isolated.
class GraphRuntimeState {
public:
    std::unordered_map<std::string, RuntimeValue> variables;
    std::unordered_map<NodeId, std::any> nodeState;  // DoOnce, DoN, Gate, FlipFlop, MultiGate, etc.
    std::unordered_map<std::string, RuntimeValue> lastOutputs;
    std::vector<std::string> printLog;
    u64 executionSteps = 0;
    u64 maxExecutionSteps = 100000;
    bool aborted = false;

    struct LatentTimer {
        NodeId nodeId = kInvalidNodeId;
        f64 remainingSeconds = 0.0;
        std::string completionPin = "Completed";
        bool cancelled = false;
    };
    std::vector<LatentTimer> pendingTimers;

    // Repeating / pausable timers created by `set_timer` and friends. A timer
    // owns a delegate value that is invoked every time it elapses (and every
    // period when looping). Handles are stable for the life of the graph state.
    struct TimerRecord {
        u32 id = 0;
        f64 duration = 0.0;
        f64 elapsed = 0.0;
        bool paused = false;
        bool looping = false;
        bool cancelled = false;
        RuntimeValue callback;
    };
    std::unordered_map<u32, TimerRecord> timers;
    u32 nextTimerId = 1;

    // `wait_until` style latent waits: a predicate delegate polled on an
    // interval until it returns true or the timeout expires.
    struct ConditionalWait {
        NodeId nodeId = kInvalidNodeId;
        RuntimeValue predicate;
        f64 pollInterval = 0.0;
        f64 sinceLastPoll = 0.0;
        f64 elapsed = 0.0;
        f64 timeout = -1.0;  // < 0 = wait forever
    };
    std::vector<ConditionalWait> pendingWaits;

    void Reset() {
        nodeState.clear();
        lastOutputs.clear();
        printLog.clear();
        pendingTimers.clear();
        timers.clear();
        pendingWaits.clear();
        executionSteps = 0;
        aborted = false;
    }
};

class ExecutionContext {
public:
    ExecutionContext(const Graph& graph, GraphRuntimeState& state,
                     API::ApiContext* apiCtx = nullptr, DiagnosticLog* diagnostics = nullptr);

    const Graph& GetGraph() const noexcept { return m_graph; }
    GraphRuntimeState& State() noexcept { return m_state; }
    const GraphRuntimeState& State() const noexcept { return m_state; }
    API::ApiContext* Api() noexcept { return m_apiContext; }
    DiagnosticLog* Diagnostics() noexcept { return m_diagnostics; }

    Scene* GetScene() const noexcept;
    API::EntityHandle OwnerEntity() const noexcept { return m_ownerEntity; }
    void SetOwnerEntity(API::EntityHandle e) noexcept { m_ownerEntity = e; }

    // Graph variables as Get/Set Variable see them. Inside a function call the
    // function's inputs and local variables shadow the caller's; any other
    // name reads and writes the calling graph's variables (Blueprint
    // member-variable semantics), so callbacks and functions can change state.
    // Read falls back to the declared default of the nearest graph declaring it.
    bool ReadVariable(const std::string& name, RuntimeValue& out) const;
    void WriteVariable(const std::string& name, RuntimeValue value);

    f64 DeltaSeconds() const noexcept { return m_deltaSeconds; }
    void SetDeltaSeconds(f64 dt) noexcept { m_deltaSeconds = dt; }

    // Evaluates a connected input pin (pulling pure upstream nodes on demand) or returns its default.
    RuntimeValue EvaluateInput(const NodeInstance& node, std::string_view pinName);

    // Executes an execution chain starting from `nodeId` (triggered by an Event or Flow output).
    bool ExecuteFromNode(NodeId nodeId, std::string_view entryExecPin = {});

    // Advances latent timers by `dt` seconds and fires completed branches without blocking.
    void TickLatent(f64 dt);

    // --- Delegates & functions (real subgraph execution) --------------------
    //
    // A delegate value carries a function name and the graph it lives in, so it
    // survives being stored in a variable or passed to a timer. Function bodies
    // are subgraphs: calling one executes the subgraph's FunctionEntry chain and
    // reads the FunctionReturn node's inputs as the result. Calls are re-entrant
    // and depth-limited; every call gets isolated variable/state storage.

    // Builds a delegate value referring to `functionName` in `graph`.
    static RuntimeValue MakeDelegate(GraphId graph, std::string functionName);
    static bool IsDelegate(const RuntimeValue& value);

    // Invokes a delegate value with positional arguments. On success `results`
    // holds the function's return values in declaration order.
    bool InvokeDelegate(const RuntimeValue& delegate, const std::vector<RuntimeValue>& args,
                        std::vector<RuntimeValue>& results);

    // Registers a latent condition wait (node resumes on "Completed").
    void AddConditionalWait(NodeId nodeId, RuntimeValue predicate, f64 pollInterval,
                            f64 timeout);

    // Invokes a function declared on this graph by name.
    bool CallFunction(std::string_view functionName, const std::vector<RuntimeValue>& args,
                      std::vector<RuntimeValue>& results);

    // Maximum delegate/function nesting depth before the call fails.
    static constexpr u32 kMaxCallDepth = 32;
    u32 CallDepth() const noexcept { return m_callDepth; }

    // Logs a runtime error into DiagnosticLog and returns a failed NodeExecutionResult.
    NodeExecutionResult Fail(const NodeInstance& node, std::string message, std::string code = "XG_EXEC_ERR");

private:
    // Runs one function body in an isolated frame and gathers its return values.
    bool InvokeFunction(const Graph& target, const GraphFunction& fn,
                        const std::vector<RuntimeValue>& args,
                        std::vector<RuntimeValue>& results);

    bool ExecuteNodeStep(NodeId nodeId, std::unordered_map<NodeId, RuntimeValue>& pureCache);
    RuntimeValue EvaluateOutputPin(NodeId nodeId, PinId pinId,
                                   std::unordered_map<NodeId, RuntimeValue>& pureCache);

    const Graph& m_graph;
    GraphRuntimeState& m_state;
    API::ApiContext* m_apiContext = nullptr;
    DiagnosticLog* m_diagnostics = nullptr;
    API::EntityHandle m_ownerEntity{};
    f64 m_deltaSeconds = 1.0 / 60.0;
    u32 m_callDepth = 0;
    ExecutionContext* m_caller = nullptr;  // set for function-call frames
};

}  // namespace Luma::XGraph
