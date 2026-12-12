#include "ost2pst/util/crc32.h"

namespace ost2pst::util {
namespace {
// Each slice advances a byte's CRC by one additional zero byte (same PST polynomial).
constexpr auto slices=[] {
    std::array<std::array<uint32_t,256>,8> t{};
    t[0]=kCrc32Table;
    for(size_t n=1;n<t.size();++n) for(size_t i=0;i<256;++i) {
        auto c=t[n-1][i];t[n][i]=t[0][c&255]^(c>>8);
    }
    return t;
}();
}

uint32_t crc32_update(uint32_t crc, ByteView data) {
    const uint8_t *bytes = data.data();
    size_t i=0;
    for(;data.size()-i>=8;i+=8) {
        const auto* p=bytes+i;
        crc=slices[7][(crc^p[0])&255]^slices[6][((crc>>8)^p[1])&255]^
            slices[5][((crc>>16)^p[2])&255]^slices[4][(crc>>24)^p[3]]^
            slices[3][p[4]]^slices[2][p[5]]^slices[1][p[6]]^slices[0][p[7]];
    }
    for (; i < data.size(); ++i) {
        // [MS-PST] 5.3: dwCRC = CrcTableOffset32[(dwCRC ^ *pbBuffer++) & 0xFF] ^ (dwCRC >> 8).
        crc = kCrc32Table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

uint32_t crc32(ByteView data) {
    return crc32_variant(data, CrcSeed::kZero, false);
}

uint32_t crc32_variant(ByteView data, CrcSeed seed, bool final_complement) {
    uint32_t crc = (seed == CrcSeed::kZero) ? 0u : 0xFFFFFFFFu;
    crc = crc32_update(crc, data);
    return final_complement ? ~crc : crc;
}

} // namespace ost2pst::util
