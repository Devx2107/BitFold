#pragma once
#include <cstddef>
#include <filesystem>

namespace bitfold {
// Counts UTF-16 code units, as reported by the destination volume.
std::size_t outputNameLimit(const std::filesystem::path& directory);
}
