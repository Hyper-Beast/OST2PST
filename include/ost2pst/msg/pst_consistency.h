#pragma once

#include "ost2pst/msg/subset.h"

namespace ost2pst::msg {
// Cross-check a completed PST census against physical blocks and folder row matrices.
// Generated stores additionally have dense matrices with no deleted slots.
util::Status verify_pst_consistency(const util::FileReader& file, const ltp::LtpReadReport& census,
                                    bool generated);

// The full conversion already rereads every item, including embedded messages.
util::Status verify_attachment_metadata(const SubsetMessage& message);
} // namespace ost2pst::msg
