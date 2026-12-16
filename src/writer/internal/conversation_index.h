#pragma once

#include <cstdint>

namespace ost2pst::writer::internal {
// [MS-PST] 2.4.4.5.1 PidTagConversationIndex. The default follows 2.3.3.3
// and 2.3.4.4.2 (heap through 3580 bytes). This opt-in experiment uses
// subnodes earlier so both copies can reference the same physical block.
// The boundary is a SCANPST observation, not a PST validity constraint.
constexpr bool separate_index(uint32_t tag, uint64_t size) {
#ifdef OST2PST_EXPERIMENTAL_CONVERSATION_INDEX
    return tag == 0x00710102 && size >= 2048 && size <= 3580;
#else
    (void)tag;
    (void)size;
    return false;
#endif
}
} // namespace ost2pst::writer::internal
