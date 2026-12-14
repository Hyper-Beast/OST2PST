// Read-back checks independent of the writer's layout and reference plan.
#include "ost2pst/msg/pst_consistency.h"

#include <algorithm>
#include <optional>

#include "ost2pst/ltp/hn_block.h"
#include "ost2pst/ltp/node_open.h"
#include "ost2pst/ltp/node_value.h"
#include "ost2pst/ltp/pc.h"
#include "ost2pst/ltp/prop_type.h"
#include "ost2pst/ltp/tc.h"

namespace ost2pst::msg {
namespace {
using namespace ltp;
using util::ByteView;
using util::ErrorKind;
using util::make_error;
using util::Status;

// [MS-PST] 2.2.2.7.7.3.1. Count each stored parent once, even when shared.
// Repeated slots within the same parent each contribute a reference.
Status check_references(const LtpReadReport& census, BlockSource& blocks) {
    const auto& index = census.bbt_index;
    const auto& entries = index.entries_sorted();
    std::vector<uint32_t> counts(entries.size(), 1); // BBT itself
    Status status;
    auto add = [&](uint64_t bid, uint64_t offset) {
        if (!bid || !status.ok())
            return;
        const auto* child = index.lookup(bid);
        if (!child) {
            status = make_error(ErrorKind::kBadField, "BBTENTRY.bid", offset, bid,
                                "referenced BID is absent");
            return;
        }
        auto& count = counts[static_cast<size_t>(child - entries.data())];
        if (++count > UINT16_MAX)
            status = make_error(ErrorKind::kBadField, "BBTENTRY.cRef", child->ib, bid);
    };
    for (const auto& node : census.nodes.entries()) {
        add(node.bid_data, 0);
        add(node.bid_sub, 0);
    }
    for (const auto& entry : entries) {
        if (!status.ok())
            return status;
        if (!ndb::bid_is_internal(entry.bid))
            continue;
        auto raw = blocks.block(entry.bid);
        if (!raw.ok())
            return raw.error();
        const auto bytes = raw.value().view;
        auto type = bytes.u8(0);
        if (!type.ok())
            return type.error();
        if (type.value() == 1) {
            auto jump = decode_block_jump_table(bytes);
            if (!jump.ok())
                return jump.error();
            for (auto bid : jump.value().bids)
                add(bid, entry.ib);
        } else {
            auto header = decode_subnode_block_header(bytes);
            if (!header.ok())
                return header.error();
            const auto& h = header.value();
            for (uint64_t i = 0; i < h.c_ent; ++i) {
                auto view = bytes.sub(h.entries_ib + i * h.entry_size, h.entry_size);
                if (!view.ok())
                    return view.error();
                if (h.c_level == 0) {
                    auto leaf = decode_sl_entry(view.value());
                    if (!leaf.ok())
                        return leaf.error();
                    add(leaf.value().bid_data, view.value().base());
                    add(leaf.value().bid_sub, view.value().base());
                } else {
                    auto branch = decode_si_entry(view.value());
                    if (!branch.ok())
                        return branch.error();
                    add(branch.value().bid, view.value().base());
                }
            }
        }
    }
    if (!status.ok())
        return status;
    for (size_t i = 0; i < counts.size(); ++i) {
        const auto& entry = entries[i];
        if (counts[i] < 2 || counts[i] != entry.c_ref)
            return make_error(ErrorKind::kBadField, "BBTENTRY.cRef", entry.ib, entry.bid,
                              "stored=" + std::to_string(entry.c_ref) +
                                  " counted=" + std::to_string(counts[i]));
    }
    return {};
}

struct Reader {
    BlockSource& blocks;
    ndb::FailureLog& failures;
    LtpHeapCounters heap;
    DataTreeCounters trees;
    std::map<std::string, uint64_t> errors;

    Status open(const NodeRef& ref, NodeHeap& node, uint8_t signature) {
        if (open_node(blocks, ndb::FileProfile::kPst, ref.nid, ref.bid_data, node, heap, trees,
                      errors, nullptr, failures) != NodeOpen::kOk ||
            !node.page_map_ok || !node.source || node.header.b_client_sig != signature)
            return make_error(ErrorKind::kBadField, "PST.node", 0, ref.nid);
        return {};
    }

    Status check_message(const NodeRef& ref, std::optional<uint32_t> flags,
                         std::optional<uint32_t> size, bool has_size_column, uint64_t offset) {
        NodeHeap pc;
        auto opened = open(ref, pc, kClientSigPc);
        if (!opened.ok())
            return opened;
        BthStats stats;
        std::optional<uint32_t> stored;
        std::optional<uint32_t> stored_size;
        auto read = read_pc(
            pc.header, pc.profile, *pc.source,
            [&](const PcRecord& prop) {
                if (prop.prop_id == 0x0E07 && prop.prop_type == 3)
                    stored = prop.value_hnid;
                if (prop.prop_id == 0x0E08 && prop.prop_type == 3)
                    stored_size = prop.value_hnid;
                return true;
            },
            stats, failures, [](uint16_t id) { return id == 0x0E07 || id == 0x0E08; });
        if (!read.ok())
            return read;
        if (has_size_column && size != stored_size)
            return make_error(ErrorKind::kBadField, "TC.message_size", offset, ref.nid,
                              "contents row and message disagree");
        if (flags != stored)
            return make_error(ErrorKind::kBadField, "TC.message_flags", offset, ref.nid,
                              "contents row and message disagree");
        if (!stored)
            return {}; // Missing source flags are recorded by the conversion ledger.
        if (((*stored & 0x40) != 0) != (nid_type(ref.nid) == kNidTypeAssocMessage))
            return make_error(ErrorKind::kBadField, "PC.mfAssociated", offset, ref.nid,
                              "message flags disagree with NID type");
        bool attached = false;
        if (ref.bid_sub) {
            SubnodeStats sub;
            auto children = walk_subnode_entries(ref.bid_sub, blocks, sub, failures);
            if (!children.ok())
                return children.error();
            if (sub.stopped_early)
                return make_error(ErrorKind::kBadField, "PST.subnodes", offset, ref.nid);
            for (const auto& child : children.value())
                attached |= nid_type(child.nid) == kNidTypeAttachment;
        }
        if (attached != ((*stored & 0x10) != 0))
            return make_error(ErrorKind::kBadField, "PC.mfHasAttach", offset, ref.nid,
                              "attachment objects and message flags disagree");
        return {};
    }
};

// [MS-PST] 2.3.4.3-4, 2.4.4.5-6. RowIndex is sorted by NID, not by
// physical slot. Walk the matrix in physical order, discarding each block's tail.
Status check_table(const LtpReadReport& census, const LtpFolder& folder, bool associated,
                   bool generated, Reader& tables, Reader& messages) {
    const auto kind = associated ? kNidTypeAssocMessage : kNidTypeNormalMessage;
    const auto count = associated ? folder.parent_associated : folder.parent_messages;
    auto ref = census.nodes.sibling(folder.nid, associated ? kNidTypeAssocContentsTable
                                                           : kNidTypeContentsTable);
    if (!ref.ok() || !ref.value().bid_data) {
        if (count || generated)
            return make_error(ErrorKind::kBadField, "TC.missing", 0, folder.nid);
        return {};
    }
    NodeHeap node;
    auto opened = tables.open(ref.value(), node, kClientSigTc);
    if (!opened.ok())
        return opened;
    auto decoded = read_tc(node.header, *node.source);
    if (!decoded.ok())
        return decoded.error();
    const auto& table = decoded.value();
    const auto width = tc_row_size(table.info);
    const auto capacity = tc_rows_per_block(ndb::block_max_size(census.profile), width,
                                            ndb::block_trailer_size(census.profile));
    if (!capacity)
        return make_error(ErrorKind::kBadField, "TC.row_width", table.header_offset, width);
    std::vector<std::pair<uint32_t, uint32_t>> slots;
    slots.reserve(static_cast<size_t>(count));
    BthStats stats;
    uint32_t last = 0;
    auto walked = walk_tc_row_index(
        table, node.profile, *node.source,
        [&](const TcRowId& row) {
            if (slots.size() >= count || row.row_id <= last || nid_type(row.row_id) != kind)
                return false;
            last = row.row_id;
            slots.emplace_back(row.row_index, row.row_id);
            return true;
        },
        stats, tables.failures);
    if (!walked.ok())
        return walked;
    if (stats.skipped_records || stats.stopped_early || stats.trailing_bytes ||
        slots.size() != count || (count && !table.info.hnid_rows))
        return make_error(ErrorKind::kBadField, "TC.row_index", table.header_offset, folder.nid,
                          "RowIndex and NBT ownership disagree");
    if (!table.info.hnid_rows)
        return {};
    std::sort(slots.begin(), slots.end());
    const TcColumn* flags = nullptr;
    const TcColumn* size = nullptr;
    const TcColumn* id = nullptr;
    for (const auto& column : table.columns) {
        if (column.tag == 0x0E070003)
            flags = &column;
        if (column.tag == 0x0E080003)
            size = &column;
        if (column.tag == 0x67F20003)
            id = &column;
    }
    if (!id || id->ib_data || id->i_bit || !flags || (!associated && !size))
        return make_error(ErrorKind::kBadField, "TC.columns", table.header_offset, folder.nid);
    SubnodeStats sub;
    NodeValueSource values(*node.source, ref.value().bid_sub, node.profile, tables.blocks, sub,
                           tables.trees, tables.failures);
    uint64_t base = 0, physical = 0;
    size_t next = 0;
    auto matrix = values.stream(table.info.hnid_rows, [&](ByteView bytes) -> Status {
        const auto rows = bytes.size() / width;
        physical += rows;
        while (next < slots.size() && slots[next].first < base + capacity) {
            const auto [slot, nid] = slots[next];
            if (slot < base || slot - base >= rows || (next && slot == slots[next - 1].first) ||
                (generated && slot != next))
                return make_error(ErrorKind::kBadField, "TC.row_index", bytes.base(), slot);
            auto row = bytes.sub((slot - base) * width, width);
            if (!row.ok())
                return row.error();
            const auto offset = row.value().base();
            auto cell = tc_column_cell(table, *id, row.value());
            if (!cell.ok() || !cell.value().exists || cell.value().value.size() != 4 ||
                cell.value().value.u32(0).value() != nid)
                return make_error(ErrorKind::kBadField, "TC.row_id", offset, nid,
                                  "folder=" + std::to_string(folder.nid) +
                                      " row=" + std::to_string(slot));
            auto message = census.nodes.node(nid);
            if (!message.ok() || message.value().nid_parent != folder.nid)
                return make_error(ErrorKind::kBadField, "TC.row_parent", offset, nid);
            auto f = tc_column_cell(table, *flags, row.value());
            if (!f.ok() || (f.value().exists && f.value().value.size() != 4))
                return make_error(ErrorKind::kBadField, "TC.message_flags", offset, nid);
            std::optional<uint32_t> bits;
            if (f.value().exists)
                bits = f.value().value.u32(0).value();
            std::optional<uint32_t> length;
            if (size) {
                auto s = tc_column_cell(table, *size, row.value());
                if (!s.ok() || (s.value().exists && s.value().value.size() != 4))
                    return make_error(ErrorKind::kBadField, "TC.message_size", offset, nid);
                if (s.value().exists)
                    length = s.value().value.u32(0).value();
            }
            auto checked =
                messages.check_message(message.value(), bits, length, size != nullptr, offset);
            if (!checked.ok())
                return checked;
            ++next;
        }
        base += capacity;
        return {};
    });
    if (!matrix.ok())
        return matrix.error();
    if (next != count || (generated && physical != count))
        return make_error(ErrorKind::kBadField, "TC.row_count", table.header_offset, folder.nid);
    return {};
}
} // namespace

Status verify_pst_consistency(const util::FileReader& file, const ltp::LtpReadReport& census,
                              bool generated) {
    using namespace ltp;
    if (census.profile != ndb::FileProfile::kPst)
        return make_error(ErrorKind::kBadField, "PST.profile", 0);
    ndb::BlockReadCounters counters;
    ndb::FailureLog failures;
    // A BlockSource's view expires on its next read. Do not invalidate matrix
    // bytes when fetching the corresponding message PC and subnodes.
    FileBlockSource tables(file, census.profile, census.bbt_index, counters, failures);
    FileBlockSource messages(file, census.profile, census.bbt_index, counters, failures);
    auto refs = check_references(census, tables);
    if (!refs.ok())
        return refs;
    Reader table_reader{tables, failures, {}, {}, {}};
    Reader message_reader{messages, failures, {}, {}, {}};
    for (const auto& folder : census.folders) {
        if (nid_type(folder.nid) != kNidTypeNormalFolder)
            continue;
        for (bool associated : {false, true}) {
            auto checked =
                check_table(census, folder, associated, generated, table_reader, message_reader);
            if (!checked.ok())
                return checked;
        }
    }
    if (failures.total())
        return make_error(ErrorKind::kBadField, "PST.readback", 0, failures.total());
    return {};
}

Status verify_attachment_metadata(const SubsetMessage& message) {
    for (const auto& part : message.attachments) {
        if (!part.pc_read || part.row_id != part.subnode_nid)
            return make_error(ErrorKind::kBadField, "attachment.row_id", 0, message.nid);
        uint64_t bytes = 0;
        for (const auto& value : part.values) {
            const auto size = ltp::prop_type_is_inline(value.prop_type)
                                  ? ltp::prop_type_info(value.prop_type).fixed_size
                                  : value.byte_count();
            if (size > UINT64_MAX - bytes)
                return make_error(ErrorKind::kBadField, "attachment.size", 0, message.nid);
            bytes += size;
            if (value.prop_type != 3 ||
                (value.prop_id != 0x0E20 && value.prop_id != 0x3705 && value.prop_id != 0x370B))
                continue;
            auto cell = std::find_if(part.row_values.begin(), part.row_values.end(),
                                     [&](const auto& v) { return v.tag == value.tag; });
            if (cell == part.row_values.end() || !cell->readable || cell->bytes != value.bytes)
                return make_error(ErrorKind::kBadField, "attachment.row_metadata", 0, message.nid,
                                  "attachment=" + std::to_string(part.row_id) +
                                      " property=" + std::to_string(value.prop_id));
        }
        if (part.payload_read && !part.object_form && bytes != part.declared_bytes)
            return make_error(ErrorKind::kBadField, "attachment.size", 0, message.nid,
                              "attachment=" + std::to_string(part.row_id) +
                                  " measured=" + std::to_string(bytes));
        if (part.embedded_read) {
            auto nested = verify_attachment_metadata(part.embedded);
            if (!nested.ok())
                return nested;
        }
    }
    return {};
}
} // namespace ost2pst::msg
