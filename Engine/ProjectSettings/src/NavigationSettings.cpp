#include "Luma/Settings/NavigationSettings.h"

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

void Sanitize(NavigationSettings& s) {
    const NavigationSettings d;
    s.agentRadius = ClampFinite(s.agentRadius, 0.0f, 100.0f, d.agentRadius);
    s.agentHeight = ClampFinite(s.agentHeight, 0.01f, 100.0f, d.agentHeight);
    s.agentMaxSlope = ClampFinite(s.agentMaxSlope, 0.0f, 90.0f, d.agentMaxSlope);
    s.agentMaxClimb = ClampFinite(s.agentMaxClimb, 0.0f, 100.0f, d.agentMaxClimb);
    s.cellSize = ClampFinite(s.cellSize, 0.01f, 10.0f, d.cellSize);
    s.cellHeight = ClampFinite(s.cellHeight, 0.01f, 10.0f, d.cellHeight);
    s.minRegionArea = ClampFinite(s.minRegionArea, 0.0f, 1.0e6f, d.minRegionArea);
    s.mergeRegionArea = ClampFinite(s.mergeRegionArea, 0.0f, 1.0e6f, d.mergeRegionArea);
    s.maxEdgeLength = ClampFinite(s.maxEdgeLength, 0.0f, 1.0e4f, d.maxEdgeLength);
    s.maxEdgeError = ClampFinite(s.maxEdgeError, 0.1f, 3.0f, d.maxEdgeError);
    s.detailSampleDistance = ClampFinite(s.detailSampleDistance, 0.0f, 100.0f, d.detailSampleDistance);
    s.detailSampleMaxError = ClampFinite(s.detailSampleMaxError, 0.0f, 100.0f, d.detailSampleMaxError);
}

SerialValue SaveNavigation(const NavigationSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["agentRadius"] = static_cast<f64>(s.agentRadius);
    out["agentHeight"] = static_cast<f64>(s.agentHeight);
    out["agentMaxSlope"] = static_cast<f64>(s.agentMaxSlope);
    out["agentMaxClimb"] = static_cast<f64>(s.agentMaxClimb);
    out["cellSize"] = static_cast<f64>(s.cellSize);
    out["cellHeight"] = static_cast<f64>(s.cellHeight);
    out["minRegionArea"] = static_cast<f64>(s.minRegionArea);
    out["mergeRegionArea"] = static_cast<f64>(s.mergeRegionArea);
    out["maxEdgeLength"] = static_cast<f64>(s.maxEdgeLength);
    out["maxEdgeError"] = static_cast<f64>(s.maxEdgeError);
    out["detailSampleDistance"] = static_cast<f64>(s.detailSampleDistance);
    out["detailSampleMaxError"] = static_cast<f64>(s.detailSampleMaxError);
    return out;
}

NavigationSettings LoadNavigation(const SerialValue& section) {
    NavigationSettings s;
    s.agentRadius = ReadFloat(section, "agentRadius", s.agentRadius);
    s.agentHeight = ReadFloat(section, "agentHeight", s.agentHeight);
    s.agentMaxSlope = ReadFloat(section, "agentMaxSlope", s.agentMaxSlope);
    s.agentMaxClimb = ReadFloat(section, "agentMaxClimb", s.agentMaxClimb);
    s.cellSize = ReadFloat(section, "cellSize", s.cellSize);
    s.cellHeight = ReadFloat(section, "cellHeight", s.cellHeight);
    s.minRegionArea = ReadFloat(section, "minRegionArea", s.minRegionArea);
    s.mergeRegionArea = ReadFloat(section, "mergeRegionArea", s.mergeRegionArea);
    s.maxEdgeLength = ReadFloat(section, "maxEdgeLength", s.maxEdgeLength);
    s.maxEdgeError = ReadFloat(section, "maxEdgeError", s.maxEdgeError);
    s.detailSampleDistance = ReadFloat(section, "detailSampleDistance", s.detailSampleDistance);
    s.detailSampleMaxError = ReadFloat(section, "detailSampleMaxError", s.detailSampleMaxError);
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
