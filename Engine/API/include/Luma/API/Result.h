#pragma once

#include <string>
#include <utility>

#include "Luma/Core/Types.h"

// Unified result / error contracts for the Engine API. Every fallible API
// operation returns a Result<T> (value or error) or VoidResult. Errors are
// observable (a Status code plus a diagnostic message) so language bindings can
// translate them without exceptions crossing the boundary.

namespace Luma::API {

enum class Status : u8 {
    Ok = 0,
    InvalidEntity,
    InvalidComponent,
    InvalidAsset,
    InvalidParameter,
    InvalidContext,
    InvalidOperation,
    UnsupportedOperation,
    MissingDependency,
    ResourceUnavailable,
    PermissionDenied,
    WrongThread,
    ExecutionFailure,
    NotFound,
    AlreadyExists,
};

const char* ToString(Status status) noexcept;

struct Error {
    Status status = Status::Ok;
    std::string message;

    bool Ok() const noexcept { return status == Status::Ok; }
};

inline Error MakeError(Status status, std::string message) {
    return Error{status, std::move(message)};
}

// Result carrying a value when Ok(), otherwise an Error. The value is
// default-constructed (not meaningful) on the error path.
template <typename T>
class Result {
public:
    Result(T value) : m_value(std::move(value)) {}                // NOLINT(*-explicit)
    Result(Error error) : m_error(std::move(error)) {}            // NOLINT(*-explicit)

    static Result Fail(Status status, std::string message) {
        return Result(Error{status, std::move(message)});
    }

    bool Ok() const noexcept { return m_error.status == Status::Ok; }
    explicit operator bool() const noexcept { return Ok(); }

    const Error& GetError() const noexcept { return m_error; }
    Status GetStatus() const noexcept { return m_error.status; }

    T& Value() noexcept { return m_value; }
    const T& Value() const noexcept { return m_value; }
    T ValueOr(T fallback) const { return Ok() ? m_value : std::move(fallback); }

private:
    T m_value{};
    Error m_error{Status::Ok, {}};
};

// A fallible operation with no return value.
class VoidResult {
public:
    VoidResult() = default;
    VoidResult(Error error) : m_error(std::move(error)) {}        // NOLINT(*-explicit)

    static VoidResult Fail(Status status, std::string message) {
        return VoidResult(Error{status, std::move(message)});
    }

    bool Ok() const noexcept { return m_error.status == Status::Ok; }
    explicit operator bool() const noexcept { return Ok(); }

    const Error& GetError() const noexcept { return m_error; }
    Status GetStatus() const noexcept { return m_error.status; }

private:
    Error m_error{Status::Ok, {}};
};

}  // namespace Luma::API
