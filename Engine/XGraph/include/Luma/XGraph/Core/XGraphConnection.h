#pragma once

#include <string>

#include "Luma/XGraph/Core/XGraphTypes.h"

namespace Luma::XGraph {

struct Connection {
    LinkId linkId = kInvalidLinkId;
    NodeId fromNodeId = kInvalidNodeId;
    PinId fromPinId = kInvalidPinId;
    NodeId toNodeId = kInvalidNodeId;
    PinId toPinId = kInvalidPinId;

    bool isAutoConverted = false;
    std::string conversionNodeTypeId;

    bool operator==(const Connection& o) const noexcept {
        return fromNodeId == o.fromNodeId && fromPinId == o.fromPinId &&
               toNodeId == o.toNodeId && toPinId == o.toPinId;
    }
};

}  // namespace Luma::XGraph
