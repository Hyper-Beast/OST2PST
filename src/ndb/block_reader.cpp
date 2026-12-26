#include "ost2pst/ndb/block_reader.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "ost2pst/ndb/trailer.h"
#include "ost2pst/util/crc32.h"
#include "ost2pst/util/sig.h"

namespace ost2pst::ndb {

using util::ByteView;
using util::ErrorKind;
using util::make_error;
using util::Result;
using util::Status;

// [MS-PST] 5.1 CryptPermute(FALSE): mpbbI, the inverse substitution at mpbbCrypt + 512.
constexpr std::array<uint8_t, 256> kPermuteDecode{
    71,  241, 180, 230, 11,  106, 114, 72,  133, 78,  158, 235, 226, 248, 148, 83,  224, 187, 160,
    2,   232, 90,  9,   171, 219, 227, 186, 198, 124, 195, 16,  221, 57,  5,   150, 48,  245, 55,
    96,  130, 140, 201, 19,  74,  107, 29,  243, 251, 143, 38,  151, 202, 145, 23,  1,   196, 50,
    45,  110, 49,  149, 255, 217, 35,  209, 0,   94,  121, 220, 68,  59,  26,  40,  197, 97,  87,
    32,  144, 61,  131, 185, 67,  190, 103, 210, 70,  66,  118, 192, 109, 91,  126, 178, 15,  22,
    41,  60,  169, 3,   84,  13,  218, 93,  223, 246, 183, 199, 98,  205, 141, 6,   211, 105, 92,
    134, 214, 20,  247, 165, 102, 117, 172, 177, 233, 69,  33,  112, 12,  135, 159, 116, 164, 34,
    76,  111, 191, 31,  86,  170, 46,  179, 120, 51,  80,  176, 163, 146, 188, 207, 25,  28,  167,
    99,  203, 30,  77,  62,  75,  27,  155, 79,  231, 240, 238, 173, 58,  181, 89,  4,   234, 64,
    85,  37,  81,  229, 122, 137, 56,  104, 82,  123, 252, 39,  174, 215, 189, 250, 7,   244, 204,
    142, 95,  239, 53,  156, 132, 43,  21,  213, 119, 52,  73,  182, 18,  10,  127, 113, 136, 253,
    157, 24,  65,  125, 147, 216, 88,  44,  206, 254, 36,  175, 222, 184, 54,  200, 161, 128, 166,
    153, 152, 168, 47,  14,  129, 101, 115, 228, 194, 162, 138, 212, 225, 17,  208, 8,   139, 42,
    242, 237, 154, 100, 63,  193, 108, 249, 236};

uint64_t block_footprint(FileProfile profile, uint16_t cb) {
    // [MS-PST] 2.2.2.8: rounded up to the granularity, trailer included.
    return align_allocation(profile, static_cast<uint64_t>(cb) + block_trailer_size(profile));
}

Result<BlockData> read_block(const util::FileReader& file, FileProfile profile,
                             const BbtIndex& index, uint64_t bid, BlockReadCounters& counters,
                             FailureLog& failures) {
    const BbtEntry* entry = index.lookup(bid);
    if (entry == nullptr) {
        ++counters.requested;
        // The caller knows which record asked for this BID, so it reports the finding with the
        // offset that actually points at it. Counting it here is enough for the walk to keep going.
        ++counters.not_indexed;
        return make_error(ErrorKind::kBadField, "BBTENTRY.bid", 0, bid,
                          "the BBT does not index this BID");
    }

    return read_indexed_block(file, profile, *entry, index.permuted(), counters, failures,
                              index.strict_reads());
}

Result<BlockData> read_indexed_block(const util::FileReader& file, FileProfile profile,
                                     const BbtEntry& record, bool permuted,
                                     BlockReadCounters& counters, FailureLog& failures,
                                     bool strict_reads) {
    ++counters.requested;
    const auto* entry = &record;
    const uint64_t footprint = block_footprint(profile, entry->cb);
    if (footprint > block_max_size(profile) || entry->ib % block_granularity(profile) != 0 ||
        entry->ib > file.size() || file.size() - entry->ib < footprint) {
        ++counters.out_of_range;
        failures.add(entry->ib, "BBTENTRY.ib", entry->ib,
                     "block footprint of " + std::to_string(footprint) +
                         " bytes is misaligned or runs past the file");
        return make_error(ErrorKind::kBadField, "BBTENTRY.ib", entry->ib, footprint,
                          "block footprint is misaligned or past the end of the file");
    }

    std::vector<uint8_t> buffer(static_cast<size_t>(footprint));
    Status io = file.read_at(entry->ib, buffer.data(), buffer.size());
    if (!io) {
        return io.error();
    }

    const uint64_t trailer_at = entry->ib + footprint - block_trailer_size(profile);
    Result<ByteView> window =
        ByteView(buffer.data(), buffer.size(), entry->ib)
            .sub(footprint - block_trailer_size(profile), block_trailer_size(profile));
    if (!window.ok()) {
        return window.error();
    }
    Result<BlockTrailer> decoded = decode_block_trailer(window.value(), profile);
    if (!decoded.ok()) {
        failures.add(decoded.error());
        return decoded.error();
    }
    ++counters.decoded;
    const BlockTrailer& trailer = decoded.value();
    std::optional<util::DataError> first_error;
    const auto mismatch = [&](util::DataError error) {
        failures.add(error);
        if (!first_error)
            first_error = std::move(error);
    };

    // [MS-PST] 2.2.2.7.7.3 and 2.2.2.8.1 describe the same block from the index side and the block
    // side, so the two must agree on the BID and the raw size.
    if (trailer.cb == entry->cb) {
        ++counters.cb_matches;
    } else {
        ++counters.cb_mismatches;
        mismatch(make_error(ErrorKind::kBadField, "BLOCKTRAILER.cb", trailer_at, trailer.cb,
                            "BBTENTRY.cb is " + std::to_string(entry->cb)));
    }
    if (trailer.bid == entry->bid) {
        ++counters.bid_matches;
    } else {
        ++counters.bid_mismatches;
        mismatch(make_error(ErrorKind::kBadField, "BLOCKTRAILER.bid",
                            trailer_at + kBlockTrailerBidOffset, trailer.bid,
                            "BBTENTRY.bid is " + std::to_string(entry->bid)));
    }

    const uint16_t expected_sig = util::compute_sig(entry->ib, trailer.bid);
    if (expected_sig == trailer.w_sig) {
        ++counters.sig_ok;
    } else {
        ++counters.sig_failed;
        mismatch(make_error(ErrorKind::kBadSignature, "BLOCKTRAILER.wSig",
                            trailer_at + kBlockTrailerWSigOffset, trailer.w_sig,
                            "expected " + std::to_string(expected_sig)));
    }

    // [MS-PST] 2.2.2.8.1: dwCRC covers only the cb raw data bytes.
    if (trailer.cb > footprint - block_trailer_size(profile))
        return make_error(ErrorKind::kBadField, "BLOCKTRAILER.cb", trailer_at, trailer.cb,
                          "declared payload overlaps or exceeds the trailer");
    const ByteView data(buffer.data(), trailer.cb, entry->ib);
    const bool crc_ok = util::crc32(data) == trailer.dw_crc;
    if (crc_ok) {
        ++counters.crc_ok;
    } else {
        ++counters.crc_failed;
        mismatch(
            make_error(ErrorKind::kBadCrc, "BLOCKTRAILER.dwCRC",
                       trailer_at + kBlockTrailerCrcOffset, trailer.dw_crc,
                       "block CRC over " + std::to_string(trailer.cb) + " bytes does not match"));
    }

    if ((strict_reads || permuted) && first_error)
        return *first_error;

    BlockData block;
    block.bid = entry->bid;
    block.ib = entry->ib;
    block.cb = trailer.cb;
    block.footprint = footprint;
    // [MS-PST] 2.2.2.2 bit B, read off the BBTENTRY that names this block: the index side is what
    // says whether the block holds data or names other blocks ([MS-PST] 2.2.2.8.3).
    block.internal = bid_is_internal(entry->bid);
    // The OST trailer's uncompressed length is the compression answer, and it agrees with the
    // BBTENTRY slot -- probe.cpp compares the two on every block. MS-PST describes no block
    // compression at all, so a PST-profile block has no such slot and is read as its own bytes.
    block.uncompressed_cb = trailer.ost_uncompressed_cb;
    if (profile == FileProfile::kOst &&
        (!block.uncompressed_cb || block.uncompressed_cb > block_max_cb(profile)))
        return make_error(ErrorKind::kBadField, "BLOCKTRAILER.ostUncompressedCb",
                          trailer_at + kOstBlockTrailerUncompressedCbOffset, block.uncompressed_cb);
    block.compressed = profile == FileProfile::kOst && trailer.ost_uncompressed_cb != trailer.cb;
    buffer.resize(trailer.cb);
    if (permuted) {
        // [MS-PST] 2.2.2.8.1, 2.2.2.8.3.1.1: validate the stored bytes before
        // decoding the payload. Internal blocks, padding and trailers are never encoded.
        if (!block.internal)
            for (auto& byte : buffer)
                byte = kPermuteDecode[byte];
    }
    block.data = std::move(buffer);
    counters.data_bytes += block.data.size();
    return block;
}

} // namespace ost2pst::ndb
