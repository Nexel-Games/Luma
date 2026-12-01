#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <optional>
#include <string_view>

namespace Luma::CRXSH {

enum class ResultStatus : uint8_t {
    Success = 0,
    InvalidHandle,
    InvalidArgument,
    NotFound,
    AlreadyExists,
    OutOfMemory,
    SimulationLocked
};

[[nodiscard]] constexpr std::string_view statusToString(ResultStatus status) noexcept {
    switch (status) {
        case ResultStatus::Success: return "Success";
        case ResultStatus::InvalidHandle: return "InvalidHandle";
        case ResultStatus::InvalidArgument: return "InvalidArgument";
        case ResultStatus::NotFound: return "NotFound";
        case ResultStatus::AlreadyExists: return "AlreadyExists";
        case ResultStatus::OutOfMemory: return "OutOfMemory";
        case ResultStatus::SimulationLocked: return "SimulationLocked";
    }
    return "UnknownError";
}

template <typename T>
class Result {
public:
    constexpr Result(T value) noexcept : m_status(ResultStatus::Success), m_value(std::move(value)) {}
    constexpr Result(ResultStatus status) noexcept : m_status(status), m_value(std::nullopt) {}

    [[nodiscard]] constexpr bool isSuccess() const noexcept { return m_status == ResultStatus::Success; }
    [[nodiscard]] constexpr bool isError() const noexcept { return m_status != ResultStatus::Success; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return isSuccess(); }

    [[nodiscard]] constexpr ResultStatus status() const noexcept { return m_status; }

    [[nodiscard]] constexpr const T& value() const {
        return m_value.value();
    }

    [[nodiscard]] constexpr T& value() {
        return m_value.value();
    }

    [[nodiscard]] constexpr T valueOr(T defaultValue) const noexcept {
        return m_value.value_or(std::move(defaultValue));
    }

private:
    ResultStatus m_status;
    std::optional<T> m_value;
};

template <>
class Result<void> {
public:
    constexpr Result() noexcept : m_status(ResultStatus::Success) {}
    constexpr Result(ResultStatus status) noexcept : m_status(status) {}

    [[nodiscard]] constexpr bool isSuccess() const noexcept { return m_status == ResultStatus::Success; }
    [[nodiscard]] constexpr bool isError() const noexcept { return m_status != ResultStatus::Success; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return isSuccess(); }

    [[nodiscard]] constexpr ResultStatus status() const noexcept { return m_status; }

private:
    ResultStatus m_status;
};

} // namespace Luma::CRXSH
