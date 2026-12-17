#pragma once

#include <cstdint>

namespace ost2pst::writer::internal {
constexpr bool attachment_metadata_tag(uint32_t tag) {
    return tag == 0x3704001F || tag == 0x3707001F || tag == 0x370E001F;
}

// MS-PST 2.3.3.3 and 2.3.4.4.2 normally use the heap through 3580 bytes.
// The 2048 threshold comes from SCANPST tests with projected metadata.
constexpr bool shared_projection(bool enabled, uint32_t tag, uint64_t size) {
    return enabled && size >= 2048 && (tag == 0x00710102 || attachment_metadata_tag(tag));
}
} // namespace ost2pst::writer::internal
