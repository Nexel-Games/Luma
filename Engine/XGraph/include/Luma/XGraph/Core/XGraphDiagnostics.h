#pragma once

#include <string>
#include <vector>

#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

enum class DiagnosticSeverity : u8 {
    Info = 0,
    Warning,
    Error,
    Fatal,
};

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    std::string code;
    std::string message;
    std::string suggestion;
    GraphId graphId = kInvalidGraphId;
    NodeId nodeId = kInvalidNodeId;
    PinId pinId = kInvalidPinId;
    LinkId linkId = kInvalidLinkId;
    std::string expectedType;
    std::string actualType;
};

class DiagnosticLog {
public:
    void Add(Diagnostic diag);
    void Info(std::string code, std::string message, GraphId g = kInvalidGraphId,
              NodeId n = kInvalidNodeId, PinId p = kInvalidPinId);
    void Warning(std::string code, std::string message, std::string suggestion = {},
                 GraphId g = kInvalidGraphId, NodeId n = kInvalidNodeId, PinId p = kInvalidPinId);
    void Error(std::string code, std::string message, std::string suggestion = {},
               GraphId g = kInvalidGraphId, NodeId n = kInvalidNodeId, PinId p = kInvalidPinId);
    void Fatal(std::string code, std::string message, std::string suggestion = {},
               GraphId g = kInvalidGraphId, NodeId n = kInvalidNodeId, PinId p = kInvalidPinId);

    void Clear() noexcept { m_items.clear(); }
    bool Empty() const noexcept { return m_items.empty(); }
    usize Size() const noexcept { return m_items.size(); }

    bool HasErrors() const noexcept;
    bool HasFatal() const noexcept;
    usize Count(DiagnosticSeverity sev) const noexcept;

    const std::vector<Diagnostic>& Items() const noexcept { return m_items; }
    std::vector<Diagnostic> ForNode(NodeId nodeId) const;
    std::string FormatAll() const;

private:
    std::vector<Diagnostic> m_items;
};

const char* ToString(DiagnosticSeverity sev) noexcept;

}  // namespace Luma::XGraph
