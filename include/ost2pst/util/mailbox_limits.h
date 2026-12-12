#pragma once
#include <cstdint>

namespace ost2pst::util::mailbox_limits {
// Whole-store engineering envelopes. A file's byte length does not determine its
// node or block density. Keep per-item, preview, cache and wire limits separate.
inline constexpr uint64_t blocks = 16'000'000;
inline constexpr uint64_t pages = 1'000'000;
inline constexpr uint64_t nodes = 1'000'000;
inline constexpr uint64_t folders = 16'384;
inline constexpr uint64_t index_accounting = 2ull << 30;
inline constexpr uint64_t pst_output = 100ull << 30;
} // namespace ost2pst::util::mailbox_limits
