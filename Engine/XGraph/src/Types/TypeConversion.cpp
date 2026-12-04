#include "Luma/XGraph/Types/TypeConversion.h"

#include <sstream>

namespace Luma::XGraph {

bool TypeConversion::CanAutoConvert(std::string_view fromType, std::string_view toType) noexcept {
    if (fromType == toType) return true;
    // Lossless widening numeric conversions
    if (fromType == "Byte" && (toType == "Int32" || toType == "Int64" || toType == "Float" || toType == "Double")) return true;
    if (fromType == "Int32" && (toType == "Int64" || toType == "Float" || toType == "Double")) return true;
    if (fromType == "Float" && (toType == "Double" || toType == "Seconds" || toType == "Degrees" || toType == "Radians" || toType == "Hz")) return true;
    // "Number" pins resolve to Double (the widest numeric), so they may feed the
    // unit types too — otherwise every scalar math output would be rejected by a
    // Degrees / Seconds / Radians input.
    if (fromType == "Double" && (toType == "Seconds" || toType == "Degrees" || toType == "Radians" || toType == "Hz")) return true;
    if ((fromType == "Seconds" || fromType == "Degrees" || fromType == "Radians" || fromType == "Hz") &&
        (toType == "Float" || toType == "Double")) return true;
    if (fromType == "Double" && toType == "Float") return true; // allowed for editor ergonomics when connecting Double literal to Float
    // Text/Name -> String
    if ((fromType == "Name" || fromType == "Text") && toType == "String") return true;
    return false;
}

bool TypeConversion::CanExplicitConvert(std::string_view fromType, std::string_view toType) noexcept {
    if (CanAutoConvert(fromType, toType)) return true;
    if (toType == "String") return true;
    if (fromType == "String" && (toType == "Int32" || toType == "Int64" || toType == "Float" || toType == "Double" || toType == "Bool" || toType == "Name" || toType == "Text")) return true;
    if ((fromType == "Float" || fromType == "Double" || fromType == "Int32" || fromType == "Int64") &&
        (toType == "Int32" || toType == "Int64" || toType == "Float" || toType == "Double" || toType == "Bool")) return true;
    return false;
}

bool TypeConversion::Convert(const RuntimeValue& input, std::string_view targetType,
                             RuntimeValue& outResult, std::string* outError) {
    if (targetType == "String") {
        outResult = RuntimeValue(input.AsString(), "String");
        return true;
    }
    if (targetType == "Name") {
        outResult = RuntimeValue(input.AsString(), "Name");
        return true;
    }
    if (targetType == "Text") {
        outResult = RuntimeValue(input.AsString(), "Text");
        return true;
    }
    if (targetType == "Bool") {
        outResult = RuntimeValue(input.AsBool());
        return true;
    }
    if (targetType == "Int32") {
        outResult = RuntimeValue(static_cast<i32>(input.AsInt()));
        return true;
    }
    if (targetType == "Int64") {
        outResult = RuntimeValue(input.AsInt());
        return true;
    }
    if (targetType == "Float" || targetType == "Seconds" || targetType == "Degrees" ||
        targetType == "Radians" || targetType == "Hz") {
        outResult = RuntimeValue(static_cast<f32>(input.AsFloat()));
        outResult.typeId = std::string(targetType);
        return true;
    }
    if (targetType == "Double") {
        outResult = RuntimeValue(input.AsFloat());
        return true;
    }
    if (outError) {
        *outError = "Unsupported conversion from '" + input.typeId + "' to '" + std::string(targetType) + "'";
    }
    return false;
}

}  // namespace Luma::XGraph
