#pragma once

#include <cstdint>

namespace ost2pst::util::diagnostic_limits {
// Engineering limits for --dry-run and --verify on 50 GiB-class mailboxes.
inline constexpr uint64_t index_accounting = 2ull << 30;
inline constexpr uint64_t pages_per_tree = 1'000'000;
inline constexpr uint64_t blocks = 16'000'000;
inline constexpr uint64_t nodes = 1'000'000;
} // namespace ost2pst::util::diagnostic_limits
