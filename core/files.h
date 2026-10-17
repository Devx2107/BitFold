#pragma once
#include "types.h"
#include <memory>

namespace bitfold {
class Input {
public:
    virtual ~Input() = default;
    virtual std::size_t read(std::uint8_t* data, std::size_t capacity) = 0;
    virtual void rewind() = 0;
    virtual std::uint64_t size() const = 0;
};
class Output {
public:
    virtual ~Output() = default;
    virtual void write(const std::uint8_t* data, std::size_t size) = 0;
    virtual void finish() = 0;
    virtual void publish() = 0;
    // Explicit cleanup lets the engine report leftover paths. Destructors also retry.
    virtual bool discard() noexcept = 0;
    virtual std::filesystem::path temporaryPath() const = 0;
};
class FileService {
public:
    virtual ~FileService() = default;
    virtual std::unique_ptr<Input> openInput(const std::filesystem::path& path) = 0;
    virtual void validateDestination(const std::filesystem::path& source,
                                     const std::filesystem::path& destination) = 0;
    virtual std::unique_ptr<Output> createOutput(const std::filesystem::path& destination) = 0;
};
std::unique_ptr<FileService> nativeFileService();
void readExact(Input& input, std::uint8_t* data, std::size_t size);
}
