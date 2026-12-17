#pragma once

#include "ost2pst/msg/subset.h"

#define OST2PST_HAS_GENERATED_PST_READBACK 1

namespace ost2pst::msg {
// Cross-check a completed PST census against physical blocks and folder row matrices.
// Generated stores additionally have dense matrices with no deleted slots.
util::Status verify_pst_consistency(const util::FileReader& file, const ltp::LtpReadReport& census,
                                    bool generated, bool outlook_compatibility = false);

// Structural read-back on the exact unpublished file. The caller can then reconcile
// this census with its own item ledger before authorizing publication.
util::Result<ltp::LtpReadReport> verify_generated_pst(const util::FileReader& file,
                                                      uint64_t expected_size, uint64_t index_budget,
                                                      bool outlook_compatibility = false);

// The full conversion already rereads every item, including embedded messages.
util::Status verify_attachment_metadata(const SubsetMessage& message);
} // namespace ost2pst::msg
