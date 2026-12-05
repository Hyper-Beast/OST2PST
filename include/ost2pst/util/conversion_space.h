#pragma once

#include <filesystem>
#include <limits>
#include "ost2pst/util/status.h"

namespace ost2pst::util {
struct ConversionSpace {
    uint64_t suggested;
    uint64_t available;
};

// A fresh conversion holds the staged payload and candidate PST on the output
// volume at the same time. Estimate before reading the whole input; compressed
// content, unused source pages and shared blocks can all affect actual usage.
inline Result<ConversionSpace> conversion_space(uint64_t source_bytes,
                                                const std::filesystem::path& output) {
    constexpr uint64_t overhead = 16ull << 20;
    constexpr uint64_t maximum = std::numeric_limits<uint64_t>::max();
    const auto extra = source_bytes / 4;
    const auto suggested = source_bytes > (maximum - overhead - extra) / 2
                               ? maximum : source_bytes * 2 + extra + overhead;
    std::error_code ec;
    const auto dir = output.parent_path();
    const auto space = std::filesystem::space(dir.empty() ? std::filesystem::path(L".") : dir, ec);
    if (ec || space.available == maximum)
        return make_error(ErrorKind::kIo, "full.space_query", 0, ec.value(),
                          "cannot check available space on the destination volume");
    return ConversionSpace{suggested, space.available};
}
} // namespace ost2pst::util
