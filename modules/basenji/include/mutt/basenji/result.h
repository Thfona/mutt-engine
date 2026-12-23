#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "mutt/basenji/assert.h"

// Expected failures are returned, not thrown. See docs/specs/mutt.md §5.2.

namespace mutt::basenji {

enum class ErrorCode {
    InvalidArgument,
    InvalidData,         // a file or value has the wrong content
    NotFound,
    AlreadyExists,
    UnsupportedVersion,  // a file is newer than this engine
    Unsupported,
    Io,
    Unavailable,         // a device or service is missing, such as a GPU
    Script,
};

// A failure with a code, a message, and the context it passed through.
class Error {
public:
    Error(ErrorCode code, std::string message) : code_(code), message_(std::move(message)) {}

    ErrorCode code() const { return code_; }
    const std::string& message() const { return message_; }
    // Innermost first.
    const std::vector<std::string>& contexts() const { return contexts_; }

    // Describes what was being done, such as "could not load res://hero.png".
    Error& addContext(std::string context) {
        contexts_.push_back(std::move(context));
        return *this;
    }
    Error withContext(std::string context) && {
        addContext(std::move(context));
        return std::move(*this);
    }

    // The contexts from the outermost in, then the message: "could not load res://hero.png: file not found".
    std::string text() const {
        std::string result;
        for (auto it = contexts_.rbegin(); it != contexts_.rend(); ++it) {
            result += *it;
            result += ": ";
        }
        return result + message_;
    }

private:
    ErrorCode code_;
    std::string message_;
    std::vector<std::string> contexts_;
};

template <class T>
class [[nodiscard]] Result {
public:
    using ValueType = T;

    template <class U = T>
        requires(std::is_constructible_v<T, U &&> && !std::is_same_v<std::remove_cvref_t<U>, Result> &&
                 !std::is_same_v<std::remove_cvref_t<U>, Error>)
    Result(U&& value) : data_(std::in_place_index<0>, std::forward<U>(value)) {}
    Result(Error error) : data_(std::in_place_index<1>, std::move(error)) {}

    bool ok() const { return data_.index() == 0; }
    explicit operator bool() const { return ok(); }

    T& value() & {
        MUTT_ASSERT_MSG(ok(), "value() called on a failed Result");
        return *std::get_if<0>(&data_);
    }
    const T& value() const& {
        MUTT_ASSERT_MSG(ok(), "value() called on a failed Result");
        return *std::get_if<0>(&data_);
    }
    T&& value() && {
        MUTT_ASSERT_MSG(ok(), "value() called on a failed Result");
        return std::move(*std::get_if<0>(&data_));
    }
    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }
    T&& operator*() && { return std::move(*this).value(); }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }

    Error& error() & {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return *std::get_if<1>(&data_);
    }
    const Error& error() const& {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return *std::get_if<1>(&data_);
    }
    Error&& error() && {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return std::move(*std::get_if<1>(&data_));
    }

private:
    std::variant<T, Error> data_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    using ValueType = void;

    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    bool ok() const { return !error_.has_value(); }
    explicit operator bool() const { return ok(); }

    Error& error() & {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return *error_;
    }
    const Error& error() const& {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return *error_;
    }
    Error&& error() && {
        MUTT_ASSERT_MSG(!ok(), "error() called on a successful Result");
        return std::move(*error_);
    }

private:
    std::optional<Error> error_;
};

}  // namespace mutt::basenji

namespace mutt {
using namespace basenji;
}

// Returns the error of a Result from the calling function, if it has one.
#define MUTT_TRY(expression)                                     \
    do {                                                         \
        if (auto muttResult = (expression); !muttResult.ok()) {  \
            return std::move(muttResult).error();                \
        }                                                        \
    } while (false)

#define MUTT_CONCAT_IMPL(a, b) a##b
#define MUTT_CONCAT(a, b) MUTT_CONCAT_IMPL(a, b)
#define MUTT_TRY_ASSIGN_IMPL(temporary, target, expression) \
    auto temporary = (expression);                          \
    if (!temporary.ok()) {                                  \
        return std::move(temporary).error();                \
    }                                                       \
    target = std::move(temporary).value()

// MUTT_TRY_ASSIGN(auto bytes, files.read(path)); declares bytes, or returns the error.
#define MUTT_TRY_ASSIGN(target, expression) \
    MUTT_TRY_ASSIGN_IMPL(MUTT_CONCAT(muttResult, __LINE__), target, expression)
