#include "Luma/XGraph/Runtime/ExecutionContext.h"

#include <algorithm>

#include "Luma/XGraph/Core/XGraphRegistry.h"
#include "Luma/XGraph/Graph/XGraph.h"
#include "Luma/XGraph/Types/TypeConversion.h"

namespace Luma::XGraph {

namespace {

constexpr const char* kDelegateType = "DelegateRef";
constexpr const char* kDelegateFunctionKey = "function";
constexpr const char* kDelegateGraphKey = "graph";

bool IsEntryNode(std::string_view nodeTypeId) {
    return nodeTypeId.find("function_entry") != std::string_view::npos ||
           nodeTypeId.find("macro_entry") != std::string_view::npos;
}

bool IsReturnNode(std::string_view nodeTypeId) {
    return nodeTypeId.find("function_return") != std::string_view::npos ||
           nodeTypeId.find("macro_exit") != std::string_view::npos;
}

const NodeInstance* FindFirstNode(const Graph& graph, bool (*predicate)(std::string_view)) {
    for (const auto& node : graph.Nodes()) {
        if (predicate(node->nodeTypeId)) return node.get();
    }
    return nullptr;
}

}  // namespace

ExecutionContext::ExecutionContext(const Graph& graph, GraphRuntimeState& state,
                                   API::ApiContext* apiCtx, DiagnosticLog* diagnostics)
    : m_graph(graph), m_state(state), m_apiContext(apiCtx), m_diagnostics(diagnostics) {}

Scene* ExecutionContext::GetScene() const noexcept {
    return m_apiContext ? &m_apiContext->GetScene() : nullptr;
}

NodeExecutionResult ExecutionContext::Fail(const NodeInstance& node, std::string message, std::string code) {
    if (m_diagnostics) {
        m_diagnostics->Error(std::move(code), message, {}, m_graph.Id(), node.nodeId);
    }
    NodeExecutionResult r;
    r.succeeded = false;
    r.nextExecPin.clear();
    r.errorMessage = std::move(message);
    return r;
}

RuntimeValue ExecutionContext::EvaluateInput(const NodeInstance& node, std::string_view pinName) {
    const PinInstance* pin = node.FindPinByName(pinName, PinDirection::Input);
    if (!pin) return {};
    if (pin->connectedLinkIds.empty()) {
        return RuntimeValue::FromSerialValue(pin->defaultValue, pin->EffectiveTypeId());
    }
    const Connection* link = m_graph.FindLink(pin->connectedLinkIds.front());
    if (!link) return {};

    std::unordered_map<NodeId, RuntimeValue> pureCache;
    RuntimeValue raw = EvaluateOutputPin(link->fromNodeId, link->fromPinId, pureCache);
    if (link->isAutoConverted && raw.typeId != pin->EffectiveTypeId()) {
        RuntimeValue converted;
        if (TypeConversion::Convert(raw, pin->EffectiveTypeId(), converted)) {
            return converted;
        }
    }
    return raw;
}

RuntimeValue ExecutionContext::EvaluateOutputPin(NodeId nodeId, PinId pinId,
                                                 std::unordered_map<NodeId, RuntimeValue>& pureCache) {
    const NodeInstance* node = m_graph.FindNode(nodeId);
    if (!node) return {};
    const PinInstance* pin = node->FindOutput(pinId);
    if (!pin) return {};

    // Check if an impure/event node already produced a cached output for this pin.
    std::string cacheKey = std::to_string(nodeId) + ":" + pin->name;
    if (auto it = m_state.lastOutputs.find(cacheKey); it != m_state.lastOutputs.end()) {
        return it->second;
    }

    const auto& reg = NodeRegistry::Default();
    const NodeExecuteFn* fn = reg.FindRuntimeBinding(node->nodeTypeId);
    if (!fn) {
        if (m_diagnostics) {
            m_diagnostics->Warning("XG_NO_BINDING",
                                   "No runtime binding for node '" + node->nodeTypeId + "'",
                                   {}, m_graph.Id(), nodeId, pinId);
        }
        return {};
    }

    std::unordered_map<std::string, RuntimeValue> inputs;
    for (const auto& inPin : node->inputs) {
        if (inPin.isExec) continue;
        if (inPin.connectedLinkIds.empty()) {
            inputs[inPin.name] = RuntimeValue::FromSerialValue(inPin.defaultValue, inPin.EffectiveTypeId());
        } else {
            const Connection* link = m_graph.FindLink(inPin.connectedLinkIds.front());
            if (link) {
                inputs[inPin.name] = EvaluateOutputPin(link->fromNodeId, link->fromPinId, pureCache);
            }
        }
    }

    std::unordered_map<std::string, RuntimeValue> outputs;
    NodeExecutionResult res = (*fn)(*this, *node, inputs, outputs);
    if (!res.succeeded) return {};

    for (const auto& [k, val] : outputs) {
        m_state.lastOutputs[std::to_string(nodeId) + ":" + k] = val;
    }
    auto outIt = outputs.find(pin->name);
    return outIt != outputs.end() ? outIt->second : RuntimeValue{};
}

bool ExecutionContext::ExecuteFromNode(NodeId nodeId, std::string_view entryExecPin) {
    const NodeInstance* start = m_graph.FindNode(nodeId);
    if (!start) return false;

    std::unordered_map<NodeId, RuntimeValue> pureCache;
    if (!entryExecPin.empty()) {
        const PinInstance* outPin = start->FindPinByName(entryExecPin, PinDirection::Output);
        if (!outPin) return false;
        for (LinkId lid : outPin->connectedLinkIds) {
            if (const Connection* link = m_graph.FindLink(lid)) {
                if (!ExecuteNodeStep(link->toNodeId, pureCache)) return false;
            }
        }
        return true;
    }
    return ExecuteNodeStep(nodeId, pureCache);
}

bool ExecutionContext::ExecuteNodeStep(NodeId nodeId, std::unordered_map<NodeId, RuntimeValue>& pureCache) {
    if (m_state.aborted) return false;
    if (++m_state.executionSteps > m_state.maxExecutionSteps) {
        m_state.aborted = true;
        if (m_diagnostics) {
            m_diagnostics->Fatal("XG_RUNAWAY_LOOP",
                                 "Execution exceeded max step limit (" + std::to_string(m_state.maxExecutionSteps) + ").",
                                 "Check for infinite loops.", m_graph.Id(), nodeId);
        }
        return false;
    }

    const NodeInstance* node = m_graph.FindNode(nodeId);
    if (!node) return false;

    if (!node->enabled) {
        // Bypass disabled node along default Then/Completed exec pin if present.
        if (const PinInstance* thenPin = node->FindPinByName("Then", PinDirection::Output)) {
            for (LinkId lid : thenPin->connectedLinkIds) {
                if (const Connection* link = m_graph.FindLink(lid)) {
                    if (!ExecuteNodeStep(link->toNodeId, pureCache)) return false;
                }
            }
        }
        return true;
    }

    const auto& reg = NodeRegistry::Default();
    const NodeDefinition* def = reg.FindNodeDefinition(node->nodeTypeId);
    if (def && def->availability == ImplementationStatus::ApiPending) {
        Fail(*node, "Cannot execute '" + def->displayName + "': required engine API is unavailable.", "XG_API_PENDING");
        return false;
    }

    const NodeExecuteFn* fn = reg.FindRuntimeBinding(node->nodeTypeId);
    if (!fn) {
        Fail(*node, "Missing runtime binding for '" + node->nodeTypeId + "'.", "XG_NO_BINDING");
        return false;
    }

    std::unordered_map<std::string, RuntimeValue> inputs;
    for (const auto& inPin : node->inputs) {
        if (inPin.isExec) continue;
        if (inPin.connectedLinkIds.empty()) {
            inputs[inPin.name] = RuntimeValue::FromSerialValue(inPin.defaultValue, inPin.EffectiveTypeId());
        } else {
            const Connection* link = m_graph.FindLink(inPin.connectedLinkIds.front());
            if (link) {
                inputs[inPin.name] = EvaluateOutputPin(link->fromNodeId, link->fromPinId, pureCache);
            }
        }
    }

    std::unordered_map<std::string, RuntimeValue> outputs;
    NodeExecutionResult res = (*fn)(*this, *node, inputs, outputs);
    for (const auto& [k, val] : outputs) {
        m_state.lastOutputs[std::to_string(nodeId) + ":" + k] = val;
    }

    if (!res.succeeded) {
        if (m_diagnostics && !res.errorMessage.empty()) {
            m_diagnostics->Error("XG_EXEC_FAILED", res.errorMessage, {}, m_graph.Id(), nodeId);
        }
        return false;
    }

    if (res.latentPending || res.nextExecPin.empty()) {
        return true;
    }

    // Special handling for Sequence / Multi-output or standard single Exec output
    if (const PinInstance* nextPin = node->FindPinByName(res.nextExecPin, PinDirection::Output)) {
        for (LinkId lid : nextPin->connectedLinkIds) {
            if (const Connection* link = m_graph.FindLink(lid)) {
                if (!ExecuteNodeStep(link->toNodeId, pureCache)) return false;
            }
        }
    }
    return true;
}

void ExecutionContext::TickLatent(f64 dt) {
    for (auto& t : m_state.pendingTimers) {
        if (t.cancelled) continue;
        t.remainingSeconds -= dt;
        if (t.remainingSeconds <= 0.0) {
            t.cancelled = true;
            ExecuteFromNode(t.nodeId, t.completionPin);
        }
    }
    std::erase_if(m_state.pendingTimers, [](const GraphRuntimeState::LatentTimer& t) {
        return t.cancelled;
    });

    // Repeatable timers: advance, then invoke their callback once per elapsed
    // period (catching up on long frames without spinning forever).
    for (auto& [id, timer] : m_state.timers) {
        (void)id;
        if (timer.cancelled || timer.paused || timer.duration <= 0.0) continue;
        timer.elapsed += dt;
        u32 fired = 0;
        while (timer.elapsed >= timer.duration && !timer.cancelled && fired < 64) {
            timer.elapsed -= timer.duration;
            ++fired;
            std::vector<RuntimeValue> results;
            if (!InvokeDelegate(timer.callback, {}, results) && m_diagnostics) {
                m_diagnostics->Warning("XG_TIMER_CALLBACK",
                                       "Timer callback delegate could not be invoked.",
                                       {}, m_graph.Id(), kInvalidNodeId);
            }
            if (!timer.looping) {
                timer.cancelled = true;
                break;
            }
        }
    }
    std::erase_if(m_state.timers, [](const auto& entry) { return entry.second.cancelled; });

    // Poll latent condition waits. A wait that resolves runs its Completed
    // branch; one that times out runs TimedOut.
    for (auto& wait : m_state.pendingWaits) {
        wait.elapsed += dt;
        wait.sinceLastPoll += dt;
        const bool pollDue = wait.pollInterval <= 0.0 || wait.sinceLastPoll >= wait.pollInterval;
        bool satisfied = false;
        if (pollDue) {
            wait.sinceLastPoll = 0.0;
            std::vector<RuntimeValue> results;
            if (InvokeDelegate(wait.predicate, {}, results) && !results.empty()) {
                satisfied = results.front().AsBool(false);
            }
        }
        const bool timedOut = wait.timeout >= 0.0 && wait.elapsed >= wait.timeout;
        if (satisfied || timedOut) {
            const NodeId nodeId = wait.nodeId;
            wait.nodeId = kInvalidNodeId;
            ExecuteFromNode(nodeId, satisfied ? "Completed" : "TimedOut");
        }
    }
    std::erase_if(m_state.pendingWaits,
                  [](const GraphRuntimeState::ConditionalWait& w) {
                      return w.nodeId == kInvalidNodeId;
                  });
}

void ExecutionContext::AddConditionalWait(NodeId nodeId, RuntimeValue predicate, f64 pollInterval,
                                          f64 timeout) {
    GraphRuntimeState::ConditionalWait wait;
    wait.nodeId = nodeId;
    wait.predicate = std::move(predicate);
    wait.pollInterval = pollInterval;
    wait.timeout = timeout;
    m_state.pendingWaits.push_back(std::move(wait));
}

// --- Delegates & functions ---------------------------------------------------

RuntimeValue ExecutionContext::MakeDelegate(GraphId graph, std::string functionName) {
    RuntimeStruct members;
    members[kDelegateGraphKey] = RuntimeValue(static_cast<i64>(graph));
    members[kDelegateFunctionKey] = RuntimeValue(std::move(functionName), "String");
    return RuntimeValue(std::move(members), kDelegateType);
}

bool ExecutionContext::IsDelegate(const RuntimeValue& value) {
    return value.typeId == kDelegateType;
}

bool ExecutionContext::CallFunction(std::string_view functionName, const std::vector<RuntimeValue>& args,
                                    std::vector<RuntimeValue>& results) {
    if (functionName.empty()) {
        if (m_diagnostics) {
            m_diagnostics->Error("XG_FUNCTION_NAME", "CallFunction requires a function name.",
                                 {}, m_graph.Id(), kInvalidNodeId);
        }
        return false;
    }
    for (const GraphFunction& fn : m_graph.Functions()) {
        if (fn.name == functionName) {
            return InvokeFunction(m_graph, fn, args, results);
        }
    }
    if (m_diagnostics) {
        m_diagnostics->Error("XG_NO_FUNCTION",
                             "No function named '" + std::string(functionName) +
                                 "' is declared on this graph.",
                             {}, m_graph.Id(), kInvalidNodeId);
    }
    return false;
}

bool ExecutionContext::InvokeDelegate(const RuntimeValue& delegate, const std::vector<RuntimeValue>& args,
                                      std::vector<RuntimeValue>& results) {
    if (!IsDelegate(delegate)) {
        if (m_diagnostics) {
            m_diagnostics->Error("XG_NOT_DELEGATE", "Value is not a delegate reference.",
                                 {}, m_graph.Id(), kInvalidNodeId);
        }
        return false;
    }
    const auto* members = std::get_if<RuntimeStruct>(&delegate.data);
    if (!members) return false;

    auto fnIt = members->find(kDelegateFunctionKey);
    if (fnIt == members->end()) return false;
    std::string functionName = fnIt->second.AsString();

    GraphId targetId = m_graph.Id();
    if (auto graphIt = members->find(kDelegateGraphKey); graphIt != members->end()) {
        targetId = static_cast<GraphId>(graphIt->second.AsInt(targetId));
    }

    const Graph* target = &m_graph;
    if (targetId != m_graph.Id()) {
        target = m_graph.FindSubgraph(targetId);
        if (!target) {
            if (m_diagnostics) {
                m_diagnostics->Error("XG_NO_FUNCTION_GRAPH",
                                     "Delegate references graph " + std::to_string(targetId) +
                                         " which is not part of this graph.",
                                     {}, m_graph.Id(), kInvalidNodeId);
            }
            return false;
        }
    }

    for (const GraphFunction& fn : target->Functions()) {
        if (fn.name == functionName) {
            return InvokeFunction(*target, fn, args, results);
        }
    }
    if (m_diagnostics) {
        m_diagnostics->Error("XG_NO_FUNCTION",
                             "Delegate function '" + functionName + "' is not declared.",
                             {}, m_graph.Id(), kInvalidNodeId);
    }
    return false;
}

bool ExecutionContext::ReadVariable(const std::string& name, RuntimeValue& out) const {
    if (auto it = m_state.variables.find(name); it != m_state.variables.end()) {
        out = it->second;
        return true;
    }
    if (m_caller) return m_caller->ReadVariable(name, out);
    if (const GraphVariable* declared = m_graph.FindVariableByName(name)) {
        out = RuntimeValue::FromSerialValue(declared->defaultValue, declared->typeId);
        return true;
    }
    return false;
}

void ExecutionContext::WriteVariable(const std::string& name, RuntimeValue value) {
    // Locals (function inputs + body variables) are seeded into this frame.
    if (m_caller && !m_state.variables.contains(name)) {
        m_caller->WriteVariable(name, std::move(value));
        return;
    }
    m_state.variables[name] = std::move(value);
}

bool ExecutionContext::InvokeFunction(const Graph& target, const GraphFunction& fn,
                                      const std::vector<RuntimeValue>& args,
                                      std::vector<RuntimeValue>& results) {
    if (m_callDepth >= kMaxCallDepth) {
        if (m_diagnostics) {
            m_diagnostics->Error("XG_CALL_DEPTH",
                                 "Function '" + fn.name + "' exceeded the maximum call depth of " +
                                     std::to_string(kMaxCallDepth) + ".",
                                 "Check for recursive function/delegate calls.",
                                 m_graph.Id(), kInvalidNodeId);
        }
        return false;
    }

    const Graph* body = fn.subgraphId != kInvalidGraphId
                            ? target.FindSubgraph(fn.subgraphId)
                            : target.FindSubgraphByName(fn.name);
    if (!body) {
        if (m_diagnostics) {
            m_diagnostics->Error("XG_FUNCTION_NO_BODY",
                                 "Function '" + fn.name + "' has no subgraph body.",
                                 {}, m_graph.Id(), kInvalidNodeId);
        }
        return false;
    }

    const NodeInstance* entry = FindFirstNode(*body, &IsEntryNode);
    if (!entry) {
        if (m_diagnostics) {
            m_diagnostics->Error("XG_FUNCTION_NO_ENTRY",
                                 "Function body '" + body->Name() + "' has no FunctionEntry node.",
                                 {}, m_graph.Id(), kInvalidNodeId);
        }
        return false;
    }

    // Isolated call frame: its own variables, node state, timer table and log.
    GraphRuntimeState frame;
    for (const GraphVariable& var : body->Variables()) {
        frame.variables[var.name] = RuntimeValue::FromSerialValue(var.defaultValue, var.typeId);
    }
    for (usize i = 0; i < fn.inputs.size() && i < args.size(); ++i) {
        frame.variables[fn.inputs[i].name] = args[i];
    }

    ExecutionContext child(*body, frame, m_apiContext, m_diagnostics);
    child.m_callDepth = m_callDepth + 1;
    child.m_caller = this;
    child.m_ownerEntity = m_ownerEntity;
    child.m_deltaSeconds = m_deltaSeconds;

    if (!child.ExecuteFromNode(entry->nodeId, "Then")) {
        return false;
    }

    // Collect return values from the body's FunctionReturn node inputs.
    results.clear();
    if (const NodeInstance* ret = FindFirstNode(*body, &IsReturnNode)) {
        for (const PinInstance& pin : ret->inputs) {
            if (pin.isExec) continue;
            results.push_back(child.EvaluateInput(*ret, pin.name));
        }
    } else if (!fn.outputs.empty()) {
        if (m_diagnostics) {
            m_diagnostics->Warning("XG_FUNCTION_NO_RETURN",
                                   "Function '" + fn.name +
                                       "' declares outputs but its body has no FunctionReturn node.",
                                   {}, m_graph.Id(), kInvalidNodeId);
        }
    }
    return !frame.aborted;
}

}  // namespace Luma::XGraph
