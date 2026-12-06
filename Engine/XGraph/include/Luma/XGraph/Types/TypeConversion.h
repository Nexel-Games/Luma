#pragma once

#include <string>
#include <string_view>

#include "Luma/XGraph/Runtime/RuntimeValues.h"

namespace Luma::XGraph {

class TypeConversion {
public:
    // True when an implicit lossless/unambiguous conversion is permitted on wire connection.
    static bool CanAutoConvert(std::string_view fromType, std::string_view toType) noexcept;

    // True when an explicit conversion function exists.
    static bool CanExplicitConvert(std::string_view fromType, std::string_view toType) noexcept;

    // Converts a runtime value to `targetType`. Returns true on success.
    static bool Convert(const RuntimeValue& input, std::string_view targetType,
                        RuntimeValue& outResult, std::string* outError = nullptr);
};

}  // namespace Luma::XGraph
