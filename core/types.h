#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>

namespace bitfold {
using Frequencies = std::array<std::uint64_t, 256>;
enum class Status { Success, Cancelled, Failed };
enum class ErrorCode { None, Cancelled, InvalidPath, OutputExists, OpenFailed,
    ReadFailed, WriteFailed, FinalizeFailed, InvalidFormat, UnsupportedVersion,
    ChecksumMismatch, InputChanged, Overflow, CallbackFailed, InternalError };
enum class Stage { Scanning, Encoding, Decoding, Verifying, Finalizing, Complete };
struct Progress { Stage stage; std::uint64_t completed; std::uint64_t total; int percent; };
using ProgressCallback = std::function<void(const Progress&)>;
struct OperationResult {
    Status status = Status::Failed;
    ErrorCode error = ErrorCode::None;
    std::string message;
    std::uint64_t inputBytes = 0;
    std::uint64_t outputBytes = 0;
    double elapsedSeconds = 0;
    std::filesystem::path leftoverTemporary;
};
struct Error : std::runtime_error {
    ErrorCode code;
    Error(ErrorCode c, const std::string& message) : std::runtime_error(message), code(c) {}
};
std::uint64_t checkedAdd(std::uint64_t a, std::uint64_t b);
std::uint64_t checkedMultiply(std::uint64_t a, std::uint64_t b);
const char* stageName(Stage stage);
}
