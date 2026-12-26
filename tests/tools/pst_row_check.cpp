// Offline diagnostic for SCANPST message/folder NIDs. No paths or mail values are printed.
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "ost2pst/ltp/node_open.h"
#include "ost2pst/ltp/node_value.h"
#include "ost2pst/ltp/pc.h"
#include "ost2pst/ltp/prop_type.h"
#include "ost2pst/ltp/tc.h"

using namespace ost2pst;
using namespace ost2pst::ltp;

namespace {

struct PropInfo {
    uint16_t prop_id = 0;
    uint16_t prop_type = 0;
    uint64_t bytes = 0;
    uint64_t hash = 0;
    bool absent = false;
    bool in_subnode = false;
    bool all_zero = false;
    bool bool_set = false;
    bool has_u32 = false;
    uint32_t u32 = 0;
    uint32_t hnid = 0;
};

constexpr uint64_t kFnvOffset = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

void hash_bytes(uint64_t& state, util::ByteView data, bool& all_zero) {
    for (size_t i = 0; i < data.size(); ++i) {
        const uint8_t b = data.data()[i];
        state = (state ^ b) * kFnvPrime;
        if (b != 0)
            all_zero = false;
    }
}

bool is_projected_contents_prop(uint16_t id) {
    // [MS-PST] 2.4.4.5.1 / Outlook Contents Table template tags.
    constexpr std::array<uint16_t, 26> fields{
        0x0017, 0x001A, 0x0036, 0x0037, 0x0039, 0x0042, 0x0057, 0x0058, 0x0070,
        0x0071, 0x0E03, 0x0E04, 0x0E06, 0x0E07, 0x0E08, 0x0E17, 0x0E30, 0x0E33,
        0x0E34, 0x0E38, 0x0E3C, 0x0E3D, 0x1097, 0x3008, 0x3013, 0x65C6};
    return std::find(fields.begin(), fields.end(), id) != fields.end();
}

bool read_pc_props(FileBlockSource& blocks, const LtpReadReport& census, uint32_t id,
                   const NodeRef& ref, std::vector<PropInfo>& out, bool attachment = false) {
    NodeHeap pc;
    LtpHeapCounters heaps;
    DataTreeCounters trees;
    std::map<std::string, uint64_t> errors;
    ndb::FailureLog failures;
    if (open_node(blocks, census.profile, id, ref.bid_data, pc, heaps, trees, errors, nullptr,
                  failures) != NodeOpen::kOk ||
        !pc.source || !pc.page_map_ok || pc.header.b_client_sig != kClientSigPc)
        return false;
    BthStats stats;
    SubnodeStats sub;
    NodeValueSource values(*pc.source, ref.bid_sub, census.profile, blocks, sub, trees, failures);
    bool ok = true;
    auto result = read_pc(
        pc.header, census.profile, *pc.source,
        [&](const PcRecord& p) {
            PropInfo info;
            info.prop_id = p.prop_id;
            info.prop_type = p.prop_type;
            info.absent = p.value_absent;
            info.hash = kFnvOffset;
            info.all_zero = true;
            // [MS-PST] 2.4.6.2.2. The table describes the attachment, not its payload.
            if (attachment && p.prop_id == 0x3701) {
                out.push_back(info);
                return true;
            }
            if (p.value_inline) {
                const auto width = prop_type_info(p.prop_type).fixed_size;
                info.bytes = width;
                info.bool_set = p.value_hnid != 0;
                uint8_t raw[4]{static_cast<uint8_t>(p.value_hnid & 0xFFu),
                               static_cast<uint8_t>((p.value_hnid >> 8) & 0xFFu),
                               static_cast<uint8_t>((p.value_hnid >> 16) & 0xFFu),
                               static_cast<uint8_t>((p.value_hnid >> 24) & 0xFFu)};
                hash_bytes(info.hash, util::ByteView(raw, static_cast<size_t>(width), 0),
                           info.all_zero);
                if (p.prop_type == 3) {
                    info.has_u32 = true;
                    info.u32 = p.value_hnid;
                }
            } else if (p.value_hnid) {
                info.hnid = p.value_hnid;
                info.in_subnode = hid_type(p.value_hnid) != kHidTypeHid;
                auto bytes = values.stream(p.value_hnid, [&](util::ByteView chunk) -> util::Status {
                    hash_bytes(info.hash, chunk, info.all_zero);
                    return {};
                });
                if (!bytes.ok()) {
                    ok = false;
                    return false;
                }
                info.bytes = bytes.value();
            }
            out.push_back(info);
            return true;
        },
        stats, failures);
    return result.ok() && ok && !stats.skipped_records && !stats.stopped_early &&
           !stats.trailing_bytes && !failures.total() && errors.empty();
}

bool inspect_table_row(const util::FileReader& file, const LtpReadReport& census,
                       uint32_t folder_nid, uint32_t table_type, uint32_t row_id,
                       const std::vector<PropInfo>& pc_props) {
    auto ref = census.nodes.sibling(folder_nid, table_type);
    if (!ref.ok() || !ref.value().bid_data) {
        std::printf("  parent_table type=0x%X missing\n", unsigned(table_type));
        return false;
    }
    ndb::BlockReadCounters counters_a, counters_b;
    ndb::FailureLog failures;
    FileBlockSource table_blocks(file, census.profile, census.bbt_index, counters_a, failures);
    FileBlockSource cell_blocks(file, census.profile, census.bbt_index, counters_b, failures);
    NodeHeap node;
    LtpHeapCounters heaps;
    DataTreeCounters trees;
    std::map<std::string, uint64_t> errors;
    if (open_node(table_blocks, census.profile, static_cast<uint32_t>(ref.value().nid),
                  ref.value().bid_data, node, heaps, trees, errors, nullptr,
                  failures) != NodeOpen::kOk ||
        !node.source || !node.page_map_ok || node.header.b_client_sig != kClientSigTc) {
        std::printf("  parent_table type=0x%X unreadable\n", unsigned(table_type));
        return false;
    }
    auto decoded = read_tc(node.header, *node.source);
    if (!decoded.ok()) {
        std::printf("  parent_table type=0x%X decode_failed\n", unsigned(table_type));
        return false;
    }
    const auto& table = decoded.value();
    BthStats bth;
    size_t matches = 0;
    uint32_t target_index = 0;
    uint64_t total_rows = 0;
    auto walked = walk_tc_row_index(
        table, node.profile, *node.source,
        [&](const TcRowId& entry) {
            ++total_rows;
            if (entry.row_id == row_id) {
                ++matches;
                target_index = entry.row_index;
            }
            return true;
        },
        bth, failures);
    if (!walked.ok() || matches != 1 || bth.skipped_records || bth.stopped_early ||
        bth.trailing_bytes) {
        std::printf("  parent_table type=0x%X rows=%llu row_present=%s\n", unsigned(table_type),
                    static_cast<unsigned long long>(total_rows), matches ? "yes" : "no");
        return false;
    }
    std::printf("  parent_table type=0x%X rows=%llu row_index=%u cols=%zu\n", unsigned(table_type),
                static_cast<unsigned long long>(total_rows), target_index, table.columns.size());
    if (!table.info.hnid_rows)
        return false;
    const auto width = tc_row_size(table.info);
    const auto capacity = tc_rows_per_block(ndb::block_max_size(census.profile), width,
                                            ndb::block_trailer_size(census.profile));
    if (!capacity)
        return false;
    std::map<uint32_t, PropInfo> by_tag;
    std::map<uint16_t, uint16_t> pc_type_of_id;
    for (const auto& p : pc_props) {
        by_tag[(uint32_t{p.prop_id} << 16) | p.prop_type] = p;
        pc_type_of_id.emplace(p.prop_id, p.prop_type);
    }
    SubnodeStats sub_a, sub_b;
    NodeValueSource matrix_values(*node.source, ref.value().bid_sub, node.profile, table_blocks,
                                  sub_a, trees, failures);
    NodeValueSource cell_values(*node.source, ref.value().bid_sub, node.profile, cell_blocks, sub_b,
                                trees, failures);
    uint64_t base = 0;
    bool compared = false;
    const auto inspect_rows = [&](util::ByteView bytes) -> util::Status {
        const auto rows = bytes.size() / width;
        if (!compared && target_index >= base && target_index - base < rows) {
            auto row = bytes.sub((target_index - base) * width, width);
            if (!row.ok())
                return row.error();
            for (const auto& col : table.columns) {
                const uint16_t id = static_cast<uint16_t>(col.tag >> 16);
                const uint16_t type = static_cast<uint16_t>(col.tag & 0xFFFFu);
                if (id == 0x67F2 || id == 0x67F3)
                    continue;
                auto cell = tc_column_cell(table, col, row.value());
                if (!cell.ok())
                    return cell.error();
                uint64_t tc_bytes = 0;
                uint64_t tc_hash = kFnvOffset;
                bool tc_all_zero = true;
                bool tc_subnode = false;
                bool tc_bool_set = false;
                bool tc_absent = !cell.value().exists;
                if (cell.value().exists) {
                    if (prop_type_is_tc_inline(type)) {
                        tc_bytes = cell.value().value.size();
                        hash_bytes(tc_hash, cell.value().value, tc_all_zero);
                        tc_bool_set = !tc_all_zero;
                    } else if (cell.value().value.size() == 4) {
                        const auto hnid = cell.value().value.u32(0).value();
                        if (hnid) {
                            tc_subnode = hid_type(hnid) != kHidTypeHid;
                            auto len =
                                cell_values.stream(hnid, [&](util::ByteView chunk) -> util::Status {
                                    hash_bytes(tc_hash, chunk, tc_all_zero);
                                    return {};
                                });
                            if (!len.ok())
                                return len.error();
                            tc_bytes = len.value();
                        }
                    }
                }
                const auto pc_it = by_tag.find(col.tag);
                const bool pc_exists = pc_it != by_tag.end();
                const auto any_id = pc_type_of_id.find(id);
                const bool size_diff =
                    pc_exists && pc_it->second.bytes != tc_bytes &&
                    !(type == 0x000B && pc_it->second.bytes == 4 && tc_bytes == 1);
                const bool value_diff = pc_exists && !tc_absent && !size_diff &&
                                        (type == 0x000B ? (pc_it->second.bool_set != tc_bool_set)
                                                        : (pc_it->second.hash != tc_hash));
                if (pc_exists != !tc_absent || size_diff || value_diff) {
                    std::printf(
                        "  tc_diff tag=%08X pc=%s(%llu) tc=%s(%llu)", col.tag,
                        pc_exists ? (pc_it->second.absent ? "empty" : "yes") : "no",
                        static_cast<unsigned long long>(pc_exists ? pc_it->second.bytes : 0),
                        tc_absent ? "no" : "yes", static_cast<unsigned long long>(tc_bytes));
                    if (value_diff)
                        std::printf(" value_diff=yes");
                    if (!pc_exists && any_id != pc_type_of_id.end())
                        std::printf(" pc_other_type=%04X", unsigned(any_id->second));
                    std::puts("");
                }
                if (pc_exists && !tc_absent &&
                    (pc_it->second.bytes >= 2048 || tc_bytes >= 2048 || pc_it->second.in_subnode ||
                     tc_subnode)) {
                    std::printf("  tc_large tag=%08X bytes=%llu pc_subnode=%s tc_subnode=%s\n",
                                col.tag, static_cast<unsigned long long>(pc_it->second.bytes),
                                pc_it->second.in_subnode ? "yes" : "no", tc_subnode ? "yes" : "no");
                }
            }
            compared = true;
        }
        base += capacity;
        return {};
    };
    const auto matrix = matrix_values.stream(table.info.hnid_rows, inspect_rows);
    return matrix.ok() && compared && !failures.total() && errors.empty();
}

void print_props(const std::vector<PropInfo>& props, bool mark_projected) {
    bool has_size = false;
    for (const auto& p : props) {
        if (p.prop_id == 0x0E08 && p.prop_type == 3)
            has_size = true;
        std::printf("  tag=%04X%04X bytes=%llu", unsigned(p.prop_id), unsigned(p.prop_type),
                    static_cast<unsigned long long>(p.bytes));
        if (p.absent)
            std::printf(" empty=yes");
        if (mark_projected && is_projected_contents_prop(p.prop_id))
            std::printf(" projected=yes");
        if (p.prop_type == 0x001F && p.bytes >= 2048)
            std::printf(" long_unicode=yes");
        if (p.in_subnode)
            std::printf(" subnode=yes");
        if (p.prop_type == 0x0040 && p.bytes == 8 && p.all_zero)
            std::printf(" zero_time=yes");
        if (p.has_u32 && (p.prop_id == 0x0E07 || p.prop_id == 0x0E08 || p.prop_id == 0x0E38 ||
                          p.prop_id == 0x3602 || p.prop_id == 0x3603 || p.prop_id == 0x6635 ||
                          p.prop_id == 0x6636))
            std::printf(" val=0x%X(%u)", p.u32, p.u32);
        std::puts("");
    }
    if (mark_projected)
        std::printf("  Message size field present=%s\n", has_size ? "yes" : "no");
}

void print_folder_siblings(const LtpReadReport& census, uint32_t folder_nid) {
    const auto idx = nid_index(folder_nid);
    std::printf("  folder_siblings index=0x%llX types=", static_cast<unsigned long long>(idx));
    bool first = true;
    for (const auto& entry : census.nodes.entries()) {
        if (nid_index(entry.nid) != idx)
            continue;
        if (!first)
            std::printf(",");
        first = false;
        std::printf("0x%02X", static_cast<unsigned>(nid_type(entry.nid)));
    }
    std::puts("");
}

// [MS-PST] 2.4.6.1.3: the attachment row ID is a local NID under the message.
// Read the requested row separately so cell lookups cannot invalidate matrix bytes.
bool inspect_attachment(const util::FileReader& file, const LtpReadReport& census, uint32_t message,
                        uint32_t row_id) {
    ndb::BlockReadCounters counters;
    ndb::FailureLog failures;
    FileBlockSource blocks(file, census.profile, census.bbt_index, counters, failures);
    auto parent = census.nodes.node(message);
    if (!parent.ok() ||
        (nid_type(message) != kNidTypeNormalMessage && nid_type(message) != kNidTypeAssocMessage) ||
        !parent.value().bid_sub)
        return false;
    SubnodeStats sub;
    auto children = walk_subnode_entries(parent.value().bid_sub, blocks, sub, failures);
    if (!children.ok())
        return false;
    NodeRef object, table_ref;
    size_t objects = 0, tables = 0, matches = 0;
    for (const auto& child : children.value()) {
        const auto id = static_cast<uint32_t>(subnode_nid_key(child.nid));
        if (nid_type(id) == kNidTypeAttachmentTable) {
            ++tables;
            table_ref = {id, child.bid_data, child.bid_sub, message};
        } else if (nid_type(id) == kNidTypeAttachment) {
            ++objects;
            if (id == row_id) {
                ++matches;
                object = {id, child.bid_data, child.bid_sub, message};
            }
        }
    }
    std::printf("attachment message=%X requested=%X tables=%zu objects=%zu matches=%zu\n", message,
                row_id, tables, objects, matches);
    if (tables != 1 || matches != 1)
        return false;
    std::vector<PropInfo> props;
    if (!read_pc_props(blocks, census, row_id, object, props, true))
        return false;
    const char* payload = "missing";
    std::map<uint16_t, const PropInfo*> pc;
    for (const auto& p : props) {
        if (!pc.emplace(p.prop_id, &p).second)
            return false;
        if (p.prop_id == 0x3701)
            payload = p.absent                ? "empty"
                      : p.prop_type == 0x000D ? "object"
                      : p.prop_type == 0x0102 ? "binary"
                                              : "other";
    }
    NodeHeap node;
    LtpHeapCounters heaps;
    DataTreeCounters trees;
    std::map<std::string, uint64_t> errors;
    if (open_node(blocks, census.profile, static_cast<uint32_t>(table_ref.nid), table_ref.bid_data,
                  node, heaps, trees, errors, nullptr, failures) != NodeOpen::kOk ||
        !node.source || !node.page_map_ok || node.header.b_client_sig != kClientSigTc)
        return false;
    auto decoded = read_tc(node.header, *node.source);
    if (!decoded.ok())
        return false;
    const auto& table = decoded.value();
    BthStats stats;
    uint32_t index = 0;
    size_t rows = 0, hits = 0;
    auto walked = walk_tc_row_index(
        table, census.profile, *node.source,
        [&](const TcRowId& entry) {
            ++rows;
            if (entry.row_id == row_id) {
                ++hits;
                index = entry.row_index;
            }
            return true;
        },
        stats, failures);
    if (!walked.ok() || hits != 1 || stats.skipped_records || stats.stopped_early ||
        stats.trailing_bytes || !table.info.hnid_rows)
        return false;
    const auto width = tc_row_size(table.info);
    const auto capacity = tc_rows_per_block(ndb::block_max_size(census.profile), width,
                                            ndb::block_trailer_size(census.profile));
    if (!capacity)
        return false;
    NodeValueSource values(*node.source, table_ref.bid_sub, census.profile, blocks, sub, trees,
                           failures);
    uint64_t base = 0;
    std::vector<uint8_t> copy;
    auto matrix = values.stream(table.info.hnid_rows, [&](util::ByteView bytes) -> util::Status {
        if (index >= base && index - base < bytes.size() / width) {
            auto part = bytes.sub((index - base) * width, width);
            if (!part.ok())
                return part.error();
            copy.assign(part.value().data(), part.value().data() + width);
        }
        base += capacity;
        return {};
    });
    if (!matrix.ok() || copy.empty())
        return false;
    util::ByteView row(copy.data(), copy.size(), 0);
    std::printf("row=%X index=%u rows=%zu columns=%zu payload=%s count_match=%s\n", row_id, index,
                rows, table.columns.size(), payload, rows == objects ? "yes" : "no");
    size_t differences = 0;
    bool row_matches = false;
    std::set<uint32_t> tags;
    for (const auto& col : table.columns) {
        const auto id = static_cast<uint16_t>(col.tag >> 16);
        const auto type = static_cast<uint16_t>(col.tag);
        tags.insert(col.tag);
        auto cell = tc_column_cell(table, col, row);
        if (!cell.ok())
            return false;
        const auto data = cell.value().value;
        const bool present = cell.value().exists;
        if (col.tag == 0x67F20003)
            row_matches = present && data.size() == 4 && data.u32(0).value() == row_id;
        if (id == 0x67F2 || id == 0x67F3 || id == 0x3701)
            continue;
        PropInfo tc;
        tc.hash = kFnvOffset;
        tc.all_zero = true;
        if (present && prop_type_is_tc_inline(type)) {
            tc.bytes = data.size();
            hash_bytes(tc.hash, data, tc.all_zero);
        } else if (present) {
            if (data.size() != 4)
                return false;
            tc.hnid = data.u32(0).value();
            if (tc.hnid) {
                tc.in_subnode = hid_type(tc.hnid) != kHidTypeHid;
                auto size = values.stream(tc.hnid, [&](util::ByteView chunk) -> util::Status {
                    hash_bytes(tc.hash, chunk, tc.all_zero);
                    return {};
                });
                if (!size.ok())
                    return false;
                tc.bytes = size.value();
            }
        }
        const auto* p = pc.contains(id) ? pc.at(id) : nullptr;
        const char* storage = "n/a";
        if (p && p->in_subnode && tc.in_subnode) {
            auto a = find_subnode(object.bid_sub, p->hnid, blocks, sub, failures);
            auto b = find_subnode(table_ref.bid_sub, tc.hnid, blocks, sub, failures);
            if (!a.ok() || !b.ok())
                return false;
            storage = a.value().bid_data == b.value().bid_data ? "shared" : "separate";
        }
        const char* result = "match";
        if (!p || !present)
            result = p ? "pc_only" : present ? "tc_only" : "neither";
        else if (p->prop_type != type)
            result = "type";
        else if (type == 0x000B && tc.bytes == 1)
            result = p->bool_set == !tc.all_zero ? "match" : "value";
        else if (p->bytes != tc.bytes)
            result = "length";
        else if (p->hash != tc.hash)
            result = "value";
        if (std::string_view(result) != "match" && std::string_view(result) != "neither")
            ++differences;
        std::printf("tag=%08X pc_type=%04X pc_bytes=%llu tc_bytes=%llu pc_sub=%s tc_sub=%s "
                    "block=%s result=%s\n",
                    col.tag, p ? unsigned(p->prop_type) : 0u,
                    static_cast<unsigned long long>(p ? p->bytes : 0),
                    static_cast<unsigned long long>(tc.bytes), p && p->in_subnode ? "yes" : "no",
                    tc.in_subnode ? "yes" : "no", storage, result);
    }
    if (!errors.empty() || failures.total())
        return false;
    // [MS-PST] 2.4.6.1.1 and 2.4.6.2.1.
    for (auto tag :
         {0x0E200003u, 0x3704001Fu, 0x37050003u, 0x370B0003u, 0x67F20003u, 0x67F30003u}) {
        if (!tags.contains(tag))
            std::printf("missing_column=%08X\n", tag);
        const auto id = static_cast<uint16_t>(tag >> 16);
        if ((id == 0x0E20 || id == 0x3705 || id == 0x370B) &&
            (!pc.contains(id) || pc.at(id)->prop_type != 3))
            std::printf("missing_pc_tag=%08X\n", tag);
    }
    std::printf("row_id_match=%s differences=%zu\n", row_matches ? "yes" : "no", differences);
    return true;
}

int inspect(const std::wstring& path, const std::vector<uint32_t>& ids, bool attachment) {
    auto file = util::FileReader::open_stable(path);
    if (!file.ok()) {
        std::puts("Cannot open the PST for stable reading. Close Outlook and use a local copy.");
        return 2;
    }
    LtpReadOptions options;
    options.scan_blocks = options.build_folders = false;
    options.strict_block_reads = true;
    auto read = read_ltp(file.value(), options);
    if (!read.ok() || read.value().refusal || read.value().profile != ndb::FileProfile::kPst) {
        std::puts("Cannot read a supported Unicode PST index.");
        return 3;
    }
    const auto& census = read.value();
    if (attachment)
        return inspect_attachment(file.value(), census, ids[0], ids[1]) ? 0 : 3;
    ndb::BlockReadCounters counters;
    ndb::FailureLog failures;
    FileBlockSource blocks(file.value(), census.profile, census.bbt_index, counters, failures);
    std::set<uint32_t> printed_parents;
    int status = 0;
    for (const uint32_t id : ids) {
        auto node = census.nodes.node(id);
        if (!node.ok()) {
            std::printf("NID=%X not found in PST.\n", id);
            status = 3;
            continue;
        }
        const auto& ref = node.value();
        const auto type = nid_type(id);
        if (type != kNidTypeNormalMessage && type != kNidTypeAssocMessage &&
            type != kNidTypeNormalFolder) {
            std::printf("NID=%X unsupported type=0x%X parent=%X\n", id,
                        static_cast<unsigned>(type), ref.nid_parent);
            status = 3;
            continue;
        }
        std::vector<PropInfo> props;
        if (!read_pc_props(blocks, census, id, ref, props)) {
            std::printf("NID=%X PC unreadable.\n", id);
            status = 3;
            continue;
        }
        const char* kind = type == kNidTypeNormalMessage  ? "normal_message"
                           : type == kNidTypeAssocMessage ? "assoc_message"
                                                          : "normal_folder";
        std::printf("RowID=%X type=%s parent=%X props=%zu\n", id, kind, ref.nid_parent,
                    props.size());
        if (type == kNidTypeNormalFolder) {
            print_folder_siblings(census, id);
            print_props(props, false);
            if (ref.nid_parent && ref.nid_parent != id &&
                !inspect_table_row(file.value(), census, ref.nid_parent, kNidTypeHierarchyTable, id,
                                   props))
                status = 3;
            continue;
        }
        print_props(props, true);
        if (ref.bid_sub) {
            SubnodeStats sub;
            auto children = walk_subnode_entries(ref.bid_sub, blocks, sub, failures);
            if (!children.ok() || sub.blocks_bad || sub.blocks_not_internal ||
                sub.entries_skipped || sub.stopped_early) {
                status = 3;
            } else {
                size_t att = 0, ltp_sub = 0;
                bool has_rt = false, has_at = false;
                for (const auto& c : children.value()) {
                    const auto ct = nid_type(c.nid);
                    if (ct == kNidTypeAttachment)
                        ++att;
                    else if (ct == kNidTypeRecipientTable)
                        has_rt = true;
                    else if (ct == kNidTypeAttachmentTable)
                        has_at = true;
                    else if (ct == kNidTypeLtp)
                        ++ltp_sub;
                }
                std::printf("  subnodes total=%zu recipient_table=%s attachment_table=%s "
                            "attachments=%zu ltp=%zu\n",
                            children.value().size(), has_rt ? "yes" : "no", has_at ? "yes" : "no",
                            att, ltp_sub);
            }
        }
        if (!inspect_table_row(file.value(), census, ref.nid_parent,
                               type == kNidTypeAssocMessage ? kNidTypeAssocContentsTable
                                                            : kNidTypeContentsTable,
                               id, props))
            status = 3;
        if (ref.nid_parent && printed_parents.insert(ref.nid_parent).second) {
            auto parent = census.nodes.node(ref.nid_parent);
            std::vector<PropInfo> fprops;
            if (!parent.ok() || nid_type(ref.nid_parent) != kNidTypeNormalFolder ||
                !read_pc_props(blocks, census, ref.nid_parent, parent.value(), fprops)) {
                status = 3;
                continue;
            }
            std::printf("ParentFolder=%X parent=%X props=%zu\n", ref.nid_parent,
                        parent.value().nid_parent, fprops.size());
            print_folder_siblings(census, ref.nid_parent);
            print_props(fprops, false);
        }
    }
    return failures.total() ? 3 : status;
}

bool parse_hex_ids(std::string_view input, std::vector<uint32_t>& out) {
    size_t pos = 0;
    while (pos < input.size()) {
        while (pos < input.size() &&
               (input[pos] == ' ' || input[pos] == '\t' || input[pos] == ',' ||
                input[pos] == ';' || input[pos] == '\r' || input[pos] == '\n'))
            ++pos;
        if (pos >= input.size())
            break;
        size_t end = pos;
        while (end < input.size() && input[end] != ' ' && input[end] != '\t' &&
               input[end] != ',' && input[end] != ';' && input[end] != '\r' &&
               input[end] != '\n')
            ++end;
        std::string_view token = input.substr(pos, end - pos);
        if (token.size() > 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X'))
            token.remove_prefix(2);
        uint32_t id = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), id, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size())
            return false;
        out.push_back(id);
        pos = end;
    }
    return !out.empty();
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    const bool prompt = argc == 2;
    const bool attachment = argc >= 3 && std::wstring_view(argv[2]) == L"--attachment";
    if (!prompt && argc < 3) {
        std::puts("Drag a copy of the PST onto PstRowCheck.exe or run PstRowCheck.exe file.pst "
                  "HEX_ROW_ID [HEX_ROW_ID ...]");
        std::puts("For one attachment: PstRowCheck.exe file.pst --attachment HEX_MESSAGE HEX_ROW");
        return 1;
    }
    std::string text;
    if (prompt) {
        std::cout << "Enter one or more hexadecimal RowIDs/Folder NIDs (space-separated): "
                  << std::flush;
        std::getline(std::cin, text);
    } else {
        const int first = attachment ? 3 : 2;
        for (int i = first; i < argc; ++i) {
            if (i > first)
                text.push_back(' ');
            for (wchar_t ch : std::wstring_view(argv[i])) {
                if (ch > 127)
                    return 1;
                text.push_back(static_cast<char>(ch));
            }
        }
    }
    std::vector<uint32_t> ids;
    int status = 1;
    if (parse_hex_ids(text, ids) && (!attachment || (argc == 5 && ids.size() == 2))) {
        std::puts("Reading the PST index locally. This may take a few minutes.");
        status = inspect(argv[1], ids, attachment);
    }
    std::puts(status == 0 ? "Selected property tags and lengths read. This is not a full PST "
                            "verification."
                          : "Check incomplete. Please confirm the file and RowID(s).");
    if (prompt) {
        std::cout << "Press Enter to exit." << std::flush;
        std::getline(std::cin, text);
    }
    return status;
}
