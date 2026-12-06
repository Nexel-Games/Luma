#include "Luma/XGraph/Core/XGraphDiagnostics.h"

#include <sstream>

namespace Luma::XGraph {

const char* ToString(DiagnosticSeverity sev) noexcept {
    switch (sev) {
        case DiagnosticSeverity::Info:    return "Info";
        case DiagnosticSeverity::Warning: return "Warning";
        case DiagnosticSeverity::Error:   return "Error";
        case DiagnosticSeverity::Fatal:   return "Fatal";
    }
    return "Error";
}

void DiagnosticLog::Add(Diagnostic diag) {
    m_items.push_back(std::move(diag));
}

void DiagnosticLog::Info(std::string code, std::string message, GraphId g, NodeId n, PinId p) {
    m_items.push_back({DiagnosticSeverity::Info, std::move(code), std::move(message), {}, g, n, p, kInvalidLinkId, {}, {}});
}

void DiagnosticLog::Warning(std::string code, std::string message, std::string suggestion,
                            GraphId g, NodeId n, PinId p) {
    m_items.push_back({DiagnosticSeverity::Warning, std::move(code), std::move(message),
                       std::move(suggestion), g, n, p, kInvalidLinkId, {}, {}});
}

void DiagnosticLog::Error(std::string code, std::string message, std::string suggestion,
                          GraphId g, NodeId n, PinId p) {
    m_items.push_back({DiagnosticSeverity::Error, std::move(code), std::move(message),
                       std::move(suggestion), g, n, p, kInvalidLinkId, {}, {}});
}

void DiagnosticLog::Fatal(std::string code, std::string message, std::string suggestion,
                          GraphId g, NodeId n, PinId p) {
    m_items.push_back({DiagnosticSeverity::Fatal, std::move(code), std::move(message),
                       std::move(suggestion), g, n, p, kInvalidLinkId, {}, {}});
}

bool DiagnosticLog::HasErrors() const noexcept {
    for (const auto& d : m_items) {
        if (d.severity == DiagnosticSeverity::Error || d.severity == DiagnosticSeverity::Fatal)
            return true;
    }
    return false;
}

bool DiagnosticLog::HasFatal() const noexcept {
    for (const auto& d : m_items) {
        if (d.severity == DiagnosticSeverity::Fatal)
            return true;
    }
    return false;
}

usize DiagnosticLog::Count(DiagnosticSeverity sev) const noexcept {
    usize c = 0;
    for (const auto& d : m_items) {
        if (d.severity == sev) ++c;
    }
    return c;
}

std::vector<Diagnostic> DiagnosticLog::ForNode(NodeId nodeId) const {
    std::vector<Diagnostic> out;
    for (const auto& d : m_items) {
        if (d.nodeId == nodeId) out.push_back(d);
    }
    return out;
}

std::string DiagnosticLog::FormatAll() const {
    std::ostringstream oss;
    for (const auto& d : m_items) {
        oss << "[" << ToString(d.severity) << "] " << d.code << ": " << d.message;
        if (d.nodeId != kInvalidNodeId) oss << " (node=" << d.nodeId << ")";
        if (d.pinId != kInvalidPinId) oss << " (pin=" << d.pinId << ")";
        if (!d.suggestion.empty()) oss << " -> " << d.suggestion;
        oss << "\n";
    }
    return oss.str();
}

}  // namespace Luma::XGraph
