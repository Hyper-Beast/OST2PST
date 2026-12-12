#pragma once

#include "ost2pst/util/mailbox_limits.h"

namespace ost2pst::util::diagnostic_limits {
// Engineering limits for --dry-run and --verify on 50 GiB-class mailboxes.
inline constexpr uint64_t index_accounting = mailbox_limits::index_accounting;
inline constexpr uint64_t pages_per_tree = mailbox_limits::pages;
inline constexpr uint64_t blocks = mailbox_limits::blocks;
inline constexpr uint64_t nodes = mailbox_limits::nodes;
} // namespace ost2pst::util::diagnostic_limits
