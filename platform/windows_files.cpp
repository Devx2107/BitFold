#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "core/files.h"
#include "windows_files.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <system_error>

namespace bitfold {
namespace {
[[noreturn]] void fail(ErrorCode code, const char* action, DWORD error = GetLastError()) {
    throw Error(code, std::string(action) + " (Windows error " + std::to_string(error) + ").");
}
std::filesystem::path nativePath(const std::filesystem::path& path) {
    auto text = std::filesystem::absolute(path).lexically_normal().native();
    if (text.rfind(L"\\\\?\\", 0) == 0) return text;
    if (text.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + text.substr(2);
    return L"\\\\?\\" + text;
}
class WindowsInput final : public Input {
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    std::uint64_t size_ = 0;
public:
    explicit WindowsInput(const std::filesystem::path& path) {
        handle_ = CreateFileW(nativePath(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) fail(ErrorCode::OpenFailed, "Cannot open input; it may be missing or in use");
        LARGE_INTEGER size{};
        if (GetFileType(handle_) != FILE_TYPE_DISK || !GetFileSizeEx(handle_, &size) || size.QuadPart < 0) {
            const auto error = GetLastError(); CloseHandle(handle_); handle_ = INVALID_HANDLE_VALUE;
            fail(ErrorCode::OpenFailed, "Input must be a readable regular disk file", error);
        }
        size_ = static_cast<std::uint64_t>(size.QuadPart);
    }
    ~WindowsInput() override { if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_); }
    std::size_t read(std::uint8_t* data, std::size_t capacity) override {
        DWORD count = 0;
        const auto request = static_cast<DWORD>((std::min)(capacity, std::size_t(MAXDWORD)));
        if (!ReadFile(handle_, data, request, &count, nullptr)) fail(ErrorCode::ReadFailed, "Cannot read input");
        return count;
    }
    void rewind() override {
        LARGE_INTEGER zero{};
        if (!SetFilePointerEx(handle_, zero, nullptr, FILE_BEGIN)) fail(ErrorCode::ReadFailed, "Cannot rewind input");
    }
    std::uint64_t size() const override { return size_; }
};
class WindowsOutput final : public Output {
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    std::filesystem::path temporary_, destination_;
    bool published_ = false;
public:
    explicit WindowsOutput(const std::filesystem::path& destination) : destination_(nativePath(destination)) {
        static std::atomic_uint64_t serial{0};
        for (int attempt = 0; attempt < 128; ++attempt) {
            const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
            temporary_ = destination_.parent_path() / (L".bitfold-" + std::to_wstring(GetCurrentProcessId()) +
                L"-" + std::to_wstring(tick) + L"-" + std::to_wstring(serial++) + L".tmp");
            handle_ = CreateFileW(temporary_.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (handle_ != INVALID_HANDLE_VALUE) return;
            const auto error = GetLastError();
            if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
                fail(ErrorCode::WriteFailed, "Cannot create temporary output in the selected directory", error);
        }
        throw Error(ErrorCode::WriteFailed, "Could not allocate a unique temporary filename.");
    }
    ~WindowsOutput() override { discard(); }
    void write(const std::uint8_t* data, std::size_t size) override {
        while (size) {
            DWORD count = 0;
            const auto request = static_cast<DWORD>((std::min)(size, std::size_t(MAXDWORD)));
            if (!WriteFile(handle_, data, request, &count, nullptr)) fail(ErrorCode::WriteFailed, "Cannot write output; check free disk space");
            if (!count) throw Error(ErrorCode::WriteFailed, "Output write made no progress.");
            data += count; size -= count;
        }
    }
    void finish() override {
        if (!FlushFileBuffers(handle_)) fail(ErrorCode::WriteFailed, "Cannot flush output");
        if (!CloseHandle(handle_)) fail(ErrorCode::WriteFailed, "Cannot close output");
        handle_ = INVALID_HANDLE_VALUE;
    }
    void publish() override {
        if (handle_ != INVALID_HANDLE_VALUE) throw Error(ErrorCode::InternalError, "Output must be closed before publication.");
        if (!MoveFileExW(temporary_.c_str(), destination_.c_str(), 0)) {
            const auto error = GetLastError();
            fail(error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS ? ErrorCode::OutputExists : ErrorCode::FinalizeFailed,
                 "Cannot publish output; the destination may now exist", error);
        }
        published_ = true;
    }
    bool discard() noexcept override {
        if (published_) return true;
        if (handle_ != INVALID_HANDLE_VALUE) {
            if (!CloseHandle(handle_)) return false;
            handle_ = INVALID_HANDLE_VALUE;
        }
        if (temporary_.empty()) return true;
        return DeleteFileW(temporary_.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    std::filesystem::path temporaryPath() const override { return temporary_; }
};
class WindowsFiles final : public FileService {
public:
    std::unique_ptr<Input> openInput(const std::filesystem::path& path) override {
        return std::make_unique<WindowsInput>(path);
    }
    void validateDestination(const std::filesystem::path& source, const std::filesystem::path& destination) override {
        if (source.empty() || destination.empty() || destination.filename().empty())
            throw Error(ErrorCode::InvalidPath, "Select an input file and a new output filename.");
        // Restrict to normal files: reject devices and NTFS alternate data streams.
        for (const auto* p : {&source, &destination}) {
            const auto text = std::filesystem::absolute(*p).native();
            if (text.rfind(L"\\\\.\\", 0) == 0 || text.find(L':', 2) != std::wstring::npos)
                throw Error(ErrorCode::InvalidPath, "Device paths and alternate data streams are not supported.");
        }
        const auto name = destination.filename().native();
        if (name.back() == L' ' || name.back() == L'.')
            throw Error(ErrorCode::InvalidPath, "Output filenames cannot end with a space or a period. Edit the filename and retry.");
        const auto limit = outputNameLimit(std::filesystem::absolute(destination).parent_path());
        if (name.size() > limit)
            throw Error(ErrorCode::InvalidPath, "Output filename is too long. Use at most " + std::to_string(limit) +
                " UTF-16 characters, or choose a shorter filename.");
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(destination, ec);
        if (ec && ec != std::errc::no_such_file_or_directory) throw Error(ErrorCode::InvalidPath, "Cannot inspect the output path: " + ec.message());
        if (std::filesystem::exists(status)) throw Error(ErrorCode::OutputExists, "Output already exists. Choose a new filename.");
        ec.clear();
        auto parent = std::filesystem::absolute(destination).parent_path();
        if (!std::filesystem::is_directory(parent, ec) || ec) throw Error(ErrorCode::InvalidPath, "The output directory does not exist or is inaccessible.");
    }
    std::unique_ptr<Output> createOutput(const std::filesystem::path& destination) override {
        return std::make_unique<WindowsOutput>(destination);
    }
};
}
std::size_t outputNameLimit(const std::filesystem::path& directory) {
    std::wstring volume(32768, L'\0');
    if (!GetVolumePathNameW(nativePath(directory).c_str(), volume.data(), static_cast<DWORD>(volume.size())))
        fail(ErrorCode::InvalidPath, "Cannot inspect the output volume; choose an existing output directory");
    DWORD limit = 0;
    if (!GetVolumeInformationW(volume.c_str(), nullptr, 0, nullptr, &limit, nullptr, nullptr, 0) || !limit)
        fail(ErrorCode::InvalidPath, "Cannot determine the output volume's filename limit");
    return limit;
}
std::unique_ptr<FileService> nativeFileService() { return std::make_unique<WindowsFiles>(); }
}
