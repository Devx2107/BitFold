#pragma once
#include "files.h"
namespace bitfold {
OperationResult compress(const std::filesystem::path& input, const std::filesystem::path& output,
                         ProgressCallback progress, const std::atomic_bool& cancel);
OperationResult decompress(const std::filesystem::path& input, const std::filesystem::path& output,
                           ProgressCallback progress, const std::atomic_bool& cancel);
// Injectable file services support deterministic I/O and publication-failure tests.
OperationResult runOperation(bool decode, const std::filesystem::path& input,
                             const std::filesystem::path& output, ProgressCallback progress,
                             const std::atomic_bool& cancel, FileService& files);
}
