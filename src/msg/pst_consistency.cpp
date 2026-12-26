// Read-back checks independent of the writer's layout and reference plan.
#include "ost2pst/msg/pst_consistency.h"

#include <algorithm>
#include <array>
#include <optional>

#include "ost2pst/ltp/data_tree.h"
#include "ost2pst/ltp/hn_block.h"
#include "ost2pst/ltp/node_open.h"
#include "ost2pst/ltp/node_value.h"
#include "ost2pst/ltp/pc.h"
#include "ost2pst/ltp/prop_type.h"
#include "ost2pst/ltp/tc.h"
#include "ost2pst/ndb/probe.h"
#include "ost2pst/util/sha256.h"
#include "ost2pst/writer/nid.h"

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
    BlockSource& attachment_rows;
    ndb::FailureLog& failures;
    LtpHeapCounters heap;
    DataTreeCounters trees;
    std::map<std::string, uint64_t> errors;
    bool outlook_compatibility = false;

    Status open(const NodeRef& ref, NodeHeap& node, uint8_t signature) {
        if (open_node(blocks, ndb::FileProfile::kPst, ref.nid, ref.bid_data, node, heap, trees,
                      errors, nullptr, failures) != NodeOpen::kOk ||
            !node.page_map_ok || !node.source || node.header.b_client_sig != signature)
            return make_error(ErrorKind::kBadField, "PST.node", 0, ref.nid);
        return {};
    }

    // [MS-PST] 2.4.4.3-4. Compare the copied properties, including presence.
    // A variable-length cell and the child PC use different HNID namespaces.
    Status check_folder(const NodeRef& ref, const TcTable& table, ByteView row,
                        NodeValueSource& cells) {
        NodeHeap pc;
        auto opened = open(ref, pc, kClientSigPc);
        if (!opened.ok())
            return opened;
        std::map<uint32_t, uint32_t> values;
        BthStats stats;
        auto read = read_pc(
            pc.header, pc.profile, *pc.source,
            [&](const PcRecord& prop) {
                values.emplace((uint32_t{prop.prop_id} << 16) | prop.prop_type, prop.value_hnid);
                return true;
            },
            stats, failures);
        if (!read.ok())
            return read;
        SubnodeStats sub;
        NodeValueSource properties(*pc.source, ref.bid_sub, pc.profile, blocks, sub, trees,
                                   failures);
        for (const auto& col : table.columns) {
            if (col.tag != 0x0E300102 && col.tag != 0x0E330014 && col.tag != 0x0E340102 &&
                col.tag != 0x0E380003 && col.tag != 0x3001001F && col.tag != 0x36020003 &&
                col.tag != 0x36030003 && col.tag != 0x360A000B && col.tag != 0x3613001F &&
                col.tag != 0x66350003 && col.tag != 0x66360003)
                continue;
            auto cell = tc_column_cell(table, col, row);
            if (!cell.ok())
                return cell.error();
            auto mismatch = [&]() {
                return make_error(ErrorKind::kBadField, "TC.hierarchy_property",
                                  row.base() + col.ib_data, ref.nid,
                                  "property=" + std::to_string(col.tag >> 16));
            };
            const auto prop = values.find(col.tag);
            const bool expect_cell =
                prop != values.end() && !(col.tag == 0x0E330014 && prop->second == 0);
            if (cell.value().exists != expect_cell)
                return mismatch();
            if (!cell.value().exists)
                continue;
            const auto data = cell.value().value;
            if (col.tag == 0x360A000B) {
                if (data.size() != 1 || (data.data()[0] != 0) != (prop->second != 0))
                    return mismatch();
                continue;
            }
            if (col.tag == 0x0E330014) {
                if (data.size() != 8)
                    return mismatch();
                auto b = properties.value(prop->second);
                if (!b.ok())
                    return b.error();
                if (b.value().size() != 8 ||
                    !std::equal(data.data(), data.data() + 8, b.value().data()))
                    return mismatch();
                continue;
            }
            if (data.size() != 4)
                return mismatch();
            const auto raw = data.u32(0).value();
            const uint16_t type = static_cast<uint16_t>(col.tag & 0xffff);
            if ((type != 0x001F && type != 0x0102) || !raw || !prop->second) {
                if (raw != prop->second)
                    return mismatch();
                continue;
            }
            auto a = cells.value(raw);
            if (!a.ok())
                return a.error();
            auto b = properties.value(prop->second);
            if (!b.ok())
                return b.error();
            // [MS-PST] 2.4.4.4.1: the parent row mirrors the full folder property.
            const size_t expected_size = b.value().size();
            if (a.value().size() != expected_size ||
                (expected_size &&
                 !std::equal(a.value().data(), a.value().data() + expected_size,
                             b.value().data())))
                return mismatch();
        }
        return {};
    }

    // [MS-PST] 2.4.4.5.1 and 2.4.6.1. Resolve variable-length projections
    // independently in both nodes, without retaining their entire values.
    Status check_projection(const NodeRef& ref, NodeHeap& pc, std::optional<uint32_t> stored,
                            const TcTable& table, const TcColumn& column, ByteView row,
                            NodeValueSource& cells, uint64_t table_sub, bool generated) {
        const bool attachment = nid_type(ref.nid) == kNidTypeAttachment;
        auto mismatch = [&]() {
            if (attachment)
                return make_error(ErrorKind::kBadField, "attachment.row_metadata",
                                  row.base() + column.ib_data, ref.nid_parent,
                                  "attachment=" + std::to_string(ref.nid) +
                                      " property=" + std::to_string(column.tag >> 16));
            return make_error(ErrorKind::kBadField, "TC.conversation_index",
                              row.base() + column.ib_data, ref.nid);
        };
        auto cell = tc_column_cell(table, column, row);
        if (!cell.ok())
            return cell.error();
        if (cell.value().exists != stored.has_value())
            return mismatch();
        if (!stored)
            return {};
        if (cell.value().value.size() != 4)
            return mismatch();
        const auto hnid = cell.value().value.u32(0).value();
        if (!hnid || !*stored)
            return hnid == *stored ? Status{} : Status{mismatch()};
        SubnodeStats sub;
        NodeValueSource properties(*pc.source, ref.bid_sub, pc.profile, blocks, sub, trees,
                                   failures);
        util::Sha256 a, b;
        auto size = properties.stream(*stored, [&](ByteView bytes) { return a.update(bytes); });
        if (!size.ok())
            return size.error();
        auto projected = cells.stream(hnid, [&](ByteView bytes) { return b.update(bytes); });
        if (!projected.ok())
            return projected.error();
        if (size.value() != projected.value() || a.digest() != b.digest())
            return mismatch();
        // Check the actual block identity after assembly. Equal bytes in
        // separate heaps or under different XBLOCKs still triggered SCANPST.
        if (generated && outlook_compatibility && size.value() >= 2048 &&
            (attachment || size.value() <= 3580)) {
            if (hid_type(*stored) == kHidTypeHid || hid_type(hnid) == kHidTypeHid)
                return mismatch();
            auto object = find_subnode(ref.bid_sub, *stored, blocks, sub, failures);
            if (!object.ok())
                return object.error();
            auto index = find_subnode(table_sub, hnid, blocks, sub, failures);
            if (!index.ok())
                return index.error();
            if (object.value().bid_data != index.value().bid_data) {
                if (attachment)
                    return make_error(ErrorKind::kBadField, "attachment.metadata_storage",
                                      row.base() + column.ib_data, ref.nid_parent,
                                      "attachment=" + std::to_string(ref.nid) +
                                          " property=" + std::to_string(column.tag >> 16));
                return make_error(ErrorKind::kBadField, "TC.conversation_index_storage",
                                  row.base() + column.ib_data, ref.nid);
            }
        }
        return {};
    }

    // [MS-PST] 2.3.3.5. The heap holds the eight-byte descriptor. Resolve its
    // NID in this attachment and count the storage bytes without retaining them.
    Status check_ole(const NodeRef& object, NodeHeap& pc, const PcRecord& prop, bool generated) {
        if (!prop.value_in_heap)
            return make_error(ErrorKind::kBadField, "PtypObject.reference", prop.offset,
                              prop.value_hnid);
        auto descriptor = pc.source->heap(prop.value_hnid);
        if (!descriptor.ok())
            return descriptor.error();
        const auto reference = descriptor.value();
        const auto offset = reference.base();
        if (reference.size() != 8)
            return make_error(ErrorKind::kBadField, "PtypObject.reference_size", offset,
                              reference.size());
        const auto nid = reference.u32(0).value();
        const auto declared = reference.u32(4).value();
        if (!nid || nid_type(nid) == kNidTypeLtp ||
            (generated && nid_type(nid) != writer::kOleStorageNidType))
            return make_error(ErrorKind::kBadField, "attachment.ole_nid", offset, nid,
                              "incompatible OLE storage subnode type");
        SubnodeStats storage_stats;
        auto storage = find_subnode(object.bid_sub, nid, blocks, storage_stats, failures);
        if (!storage.ok()) {
            if (!object.bid_sub || storage_stats.not_found)
                return make_error(ErrorKind::kBadField, "attachment.ole_nid", offset, nid,
                                  "OLE storage subnode not found");
            return storage.error();
        }
        uint64_t actual = 0;
        if (const auto bid = storage.value().bid_data) {
            auto size = stream_data_tree(blocks, bid, pc.profile, trees, failures,
                                         [](ByteView) { return Status{}; });
            if (!size.ok())
                return size.error();
            actual = size.value();
        }
        if (actual != declared)
            return make_error(ErrorKind::kBadField, "PtypObject.ulSize", offset + 4, declared,
                              "measured=" + std::to_string(actual));
        return {};
    }

    // [MS-PST] 2.4.6.1.3. The RowIndex names attachment subnodes local to this message.
    Status check_attachments(const NodeRef& parent, const std::vector<SubnodeRef>& children,
                             bool generated) {
        NodeRef table_ref;
        std::map<uint32_t, NodeRef> objects;
        auto bad = [&](uint64_t at) {
            return make_error(ErrorKind::kBadField, "attachment.row_id", at, parent.nid);
        };
        for (const auto& child : children) {
            const auto id = static_cast<uint32_t>(subnode_nid_key(child.nid));
            NodeRef ref{id, child.bid_data, child.bid_sub, static_cast<uint32_t>(parent.nid)};
            if (nid_type(id) == kNidTypeAttachmentTable) {
                if (table_ref.nid)
                    return bad(child.entry_offset);
                table_ref = ref;
            } else if (nid_type(id) == kNidTypeAttachment && !objects.emplace(id, ref).second) {
                return bad(child.entry_offset);
            }
        }
        if (!table_ref.nid)
            return objects.empty() ? Status{} : Status{bad(0)};
        NodeHeap node;
        auto opened = open(table_ref, node, kClientSigTc);
        if (!opened.ok())
            return opened;
        auto decoded = read_tc(node.header, *node.source);
        if (!decoded.ok())
            return decoded.error();
        const auto& table = decoded.value();
        std::map<uint32_t, uint32_t> slots;
        BthStats stats;
        auto walked = walk_tc_row_index(
            table, node.profile, *node.source,
            [&](const TcRowId& r) {
                return objects.contains(r.row_id) && slots.size() < objects.size() &&
                       slots.emplace(r.row_index, r.row_id).second;
            },
            stats, failures);
        if (!walked.ok())
            return walked;
        if (stats.skipped_records || stats.stopped_early || stats.trailing_bytes ||
            slots.size() != objects.size())
            return bad(table.header_offset);
        if (slots.empty())
            return {};
        const auto width = tc_row_size(table.info);
        const auto capacity = tc_rows_per_block(ndb::block_max_size(node.profile), width,
                                                ndb::block_trailer_size(node.profile));
        if (!capacity || !table.info.hnid_rows)
            return bad(table.header_offset);
        SubnodeStats sub;
        NodeValueSource matrix(*node.source, table_ref.bid_sub, node.profile, attachment_rows, sub,
                               trees, failures);
        NodeValueSource cells(*node.source, table_ref.bid_sub, node.profile, blocks, sub, trees,
                              failures);
        uint64_t base = 0;
        auto next = slots.begin();
        auto result = matrix.stream(table.info.hnid_rows, [&](ByteView bytes) -> Status {
            while (next != slots.end() && next->first < base + capacity) {
                const auto [slot, id] = *next++;
                auto row = bytes.sub((slot - base) * width, width);
                auto object = objects.find(id);
                if (!row.ok() || object == objects.end())
                    return bad(bytes.base());
                NodeHeap pc;
                auto status = open(object->second, pc, kClientSigPc);
                if (!status.ok())
                    return status;
                std::map<uint16_t, PcRecord> props;
                BthStats pc_stats;
                status = read_pc(
                    pc.header, pc.profile, *pc.source,
                    [&](const PcRecord& p) { return props.emplace(p.prop_id, p).second; }, pc_stats,
                    failures,
                    [](uint16_t key) {
                        return key == 0x0E20 || key == 0x3701 || key == 0x3704 || key == 0x3705 ||
                               key == 0x3707 || key == 0x370E;
                    });
                if (!status.ok())
                    return status;
                if (pc_stats.skipped_records || pc_stats.stopped_early || pc_stats.trailing_bytes)
                    return bad(row.value().base());
                const auto data = props.find(0x3701);
                const auto method = props.find(0x3705);
                if (data != props.end() && data->second.prop_type == 0x000D &&
                    method != props.end() && method->second.prop_type == 0x0003 &&
                    method->second.value_hnid == 6) {
                    status = check_ole(object->second, pc, data->second, generated);
                    if (!status.ok())
                        return status;
                }
                bool row_id = false;
                for (const auto& col : table.columns) {
                    if (col.tag == 0x67F20003) {
                        auto cell = tc_column_cell(table, col, row.value());
                        row_id = cell.ok() && cell.value().exists &&
                                 cell.value().value.size() == 4 &&
                                 cell.value().value.u32(0).value() == id;
                    }
                    // [MS-PST] 2.4.6.1-2. Compare the two projections of each
                    // Integer32 directly. Neither value is a heap reference.
                    if (col.tag == 0x0E200003 || col.tag == 0x37050003) {
                        auto prop = props.find(static_cast<uint16_t>(col.tag >> 16));
                        auto cell = tc_column_cell(table, col, row.value());
                        if (!cell.ok())
                            return cell.error();
                        if (cell.value().exists != (prop != props.end()) ||
                            (cell.value().exists &&
                             (prop->second.prop_type != 0x0003 || cell.value().value.size() != 4 ||
                              cell.value().value.u32(0).value() != prop->second.value_hnid)))
                            return make_error(ErrorKind::kBadField, "attachment.row_metadata",
                                              row.value().base() + col.ib_data, parent.nid,
                                              "attachment=" + std::to_string(id) +
                                                  " property=" + std::to_string(col.tag >> 16));
                        continue;
                    }
                    if (col.tag != 0x3704001F && col.tag != 0x3707001F && col.tag != 0x370E001F)
                        continue;
                    auto prop = props.find(static_cast<uint16_t>(col.tag >> 16));
                    std::optional<uint32_t> stored;
                    if (prop != props.end()) {
                        if (prop->second.prop_type != 0x001F)
                            continue; // Do not reinterpret String8 as UTF-16.
                        stored = prop->second.value_hnid;
                    }
                    status = check_projection(object->second, pc, stored, table, col, row.value(),
                                              cells, table_ref.bid_sub, generated);
                    if (!status.ok())
                        return status;
                }
                if (!row_id)
                    return bad(row.value().base());
                objects.erase(object);
            }
            base += capacity;
            return {};
        });
        if (!result.ok())
            return result.error();
        return objects.empty() ? Status{} : Status{bad(table.header_offset)};
    }

    Status check_message(const NodeRef& ref, std::optional<uint32_t> flags,
                         std::optional<uint32_t> size, bool has_size_column, ByteView row,
                         const TcTable& table, const TcColumn* index, NodeValueSource& cells,
                         uint64_t table_sub, bool generated) {
        const auto offset = row.base();
        NodeHeap pc;
        auto opened = open(ref, pc, kClientSigPc);
        if (!opened.ok())
            return opened;
        BthStats stats;
        std::optional<uint32_t> stored;
        std::optional<uint32_t> stored_size;
        std::optional<uint32_t> conversation;
        auto read = read_pc(
            pc.header, pc.profile, *pc.source,
            [&](const PcRecord& prop) {
                if (prop.prop_id == 0x0E07 && prop.prop_type == 3)
                    stored = prop.value_hnid;
                if (prop.prop_id == 0x0E08 && prop.prop_type == 3)
                    stored_size = prop.value_hnid;
                if (prop.prop_id == 0x0071 && prop.prop_type == 0x0102)
                    conversation = prop.value_hnid;
                return true;
            },
            stats, failures, [](uint16_t id) {
                return id == 0x0E07 || id == 0x0E08 || id == 0x0071;
            });
        if (!read.ok())
            return read;
        if (index) {
            auto checked = check_projection(ref, pc, conversation, table, *index, row, cells,
                                            table_sub, generated);
            if (!checked.ok())
                return checked;
        }
        if (has_size_column && size != stored_size)
            return make_error(ErrorKind::kBadField, "TC.message_size", offset, ref.nid,
                              "contents row and message disagree");
        if (flags != stored)
            return make_error(ErrorKind::kBadField, "TC.message_flags", offset, ref.nid,
                              "contents row and message disagree");
        if (stored && ((*stored & 0x40) != 0) != (nid_type(ref.nid) == kNidTypeAssocMessage))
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
            bool has_table = false;
            for (const auto& child : children.value()) {
                attached |= nid_type(child.nid) == kNidTypeAttachment;
                has_table |= nid_type(child.nid) == kNidTypeAttachmentTable;
            }
            if (attached || has_table) {
                auto checked = check_attachments(ref, children.value(), generated);
                if (!checked.ok())
                    return checked;
            }
        }
        if (stored && attached != ((*stored & 0x10) != 0))
            return make_error(ErrorKind::kBadField, "PC.mfHasAttach", offset, ref.nid,
                              "attachment objects and message flags disagree");
        return {};
    }
};

// [MS-PST] 2.3.4.3-4, 2.4.4.5-6. RowIndex is sorted by NID, not by
// physical slot. Walk the matrix in physical order, discarding each block's tail.
Status check_table(const LtpReadReport& census, const LtpFolder& folder, uint32_t table_type,
                   bool generated, Reader& tables, Reader& messages) {
    const bool hierarchy = table_type == kNidTypeHierarchyTable;
    const bool associated = table_type == kNidTypeAssocContentsTable;
    const auto kind = hierarchy    ? kNidTypeNormalFolder
                      : associated ? kNidTypeAssocMessage
                                   : kNidTypeNormalMessage;
    const auto count = hierarchy    ? folder.children
                       : associated ? folder.parent_associated
                                    : folder.parent_messages;
    auto ref = census.nodes.sibling(folder.nid, table_type);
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
            const auto type = nid_type(row.row_id);
            if (slots.size() >= count || row.row_id <= last ||
                (type != kind && !(hierarchy && type == kNidTypeSearchFolder)))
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
    const TcColumn* index = nullptr;
    const TcColumn* id = nullptr;
    for (const auto& column : table.columns) {
        if (column.tag == 0x0E070003)
            flags = &column;
        if (column.tag == 0x0E080003)
            size = &column;
        if (column.tag == 0x00710102 && !associated && !hierarchy)
            index = &column;
        if (column.tag == 0x67F20003)
            id = &column;
    }
    if (!id || id->ib_data || id->i_bit || (!hierarchy && (!flags || (!associated && !size))))
        return make_error(ErrorKind::kBadField, "TC.columns", table.header_offset, folder.nid);
    SubnodeStats sub;
    NodeValueSource values(*node.source, ref.value().bid_sub, node.profile, tables.blocks, sub,
                           tables.trees, tables.failures);
    // Keep the streamed matrix block live while resolving variable-length row cells.
    NodeValueSource cells(*node.source, ref.value().bid_sub, node.profile, messages.blocks, sub,
                          messages.trees, messages.failures);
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
            if (hierarchy) {
                if (nid_type(nid) == kNidTypeNormalFolder) {
                    auto checked =
                        messages.check_folder(message.value(), table, row.value(), cells);
                    if (!checked.ok())
                        return checked;
                }
                ++next;
                continue;
            }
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
            auto checked = messages.check_message(message.value(), bits, length, size != nullptr,
                                                  row.value(), table, index, cells,
                                                  ref.value().bid_sub, generated);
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
                              bool generated, bool outlook_compatibility) {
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
    FileBlockSource attachment_rows(file, census.profile, census.bbt_index, counters, failures);
    Reader table_reader{tables, attachment_rows, failures, {}, {}, {}};
    Reader message_reader{messages, attachment_rows, failures, {}, {}, {}, outlook_compatibility};
    for (const auto& folder : census.folders) {
        if (nid_type(folder.nid) != kNidTypeNormalFolder)
            continue;
        for (auto type :
             {kNidTypeContentsTable, kNidTypeAssocContentsTable, kNidTypeHierarchyTable}) {
            auto checked =
                check_table(census, folder, type, generated, table_reader, message_reader);
            if (!checked.ok())
                return checked;
        }
    }
    if (failures.total())
        return make_error(ErrorKind::kBadField, "PST.readback", 0, failures.total());
    return {};
}

namespace {
// The two copies can be independently spooled. Never print either value.
Status check_projected_value(const SubsetValue& pc, const SubsetValue& cell, uint64_t nid,
                             uint32_t row_id) {
    auto mismatch = [&]() {
        const bool is_name = pc.tag == 0x3704001F || pc.tag == 0x3707001F;
        return make_error(ErrorKind::kBadField,
                          is_name ? "attachment.filename" : "attachment.row_metadata", 0, nid,
                          is_name ? ("property=" + std::to_string(pc.prop_id))
                                  : ("attachment=" + std::to_string(row_id) +
                                     " property=" + std::to_string(pc.prop_id)));
    };
    if (pc.prop_type == 0x000B) {
        if (!pc.readable || !cell.readable || cell.bytes.size() != 1)
            return mismatch();
        const bool pc_set = std::any_of(pc.bytes.begin(), pc.bytes.end(),
                                        [](uint8_t b) { return b != 0; });
        return (cell.bytes[0] != 0) == pc_set ? Status{} : mismatch();
    }
    const uint64_t expected_bytes = pc.byte_count();
    if (pc.absent != cell.absent || pc.readable != cell.readable ||
        expected_bytes != cell.byte_count())
        return mismatch();
    std::array<uint8_t, 4096> left, right;
    for (uint64_t at = 0; at < expected_bytes;) {
        const auto n = static_cast<size_t>(std::min<uint64_t>(left.size(), expected_bytes - at));
        const auto read = [&](const SubsetValue& v, uint8_t* buffer) -> Status {
            if (v.source)
                return v.source->read_at(at, buffer, n);
            std::copy_n(v.bytes.data() + at, n, buffer);
            return {};
        };
        auto a = read(pc, left.data());
        if (!a.ok())
            return a;
        auto b = read(cell, right.data());
        if (!b.ok())
            return b;
        if (!std::equal(left.data(), left.data() + n, right.data()))
            return mismatch();
        at += n;
    }
    return {};
}
} // namespace

util::Result<ltp::LtpReadReport> verify_generated_pst(const util::FileReader& file,
                                                      uint64_t expected_size, uint64_t index_budget,
                                                      bool outlook_compatibility) {
    if (file.size() != expected_size)
        return make_error(ErrorKind::kBadField, "size", 0, file.size(), "candidate length changed");
    {
        ndb::ProbeOptions options;
        options.workspace_budget = index_budget;
        options.verify_pst_allocation = true;
        options.generated_pst = true;
        auto probe = ndb::probe_file(file, options);
        if (!probe.ok())
            return probe.error();
        if (!probe.value().clean && !probe.value().failures.empty()) {
            const auto& first = probe.value().failures.front();
            return make_error(ErrorKind::kBadField, first.field, first.offset, first.value,
                              first.detail);
        }
        if (probe.value().refusal || !probe.value().clean)
            return make_error(ErrorKind::kBadField, "ndb", 0, probe.value().failure_total);
    }
    ltp::LtpReadOptions options;
    options.index_workspace_budget = index_budget;
    options.scan_blocks = false; // NDB already checked the blocks above.
    auto read = ltp::read_ltp(file, options);
    if (!read.ok())
        return read.error();
    if (read.value().refusal || !read.value().clean)
        return make_error(ErrorKind::kBadField, "ltp", 0, read.value().failure_total);
    auto consistent = verify_pst_consistency(file, read.value(), true, outlook_compatibility);
    if (!consistent.ok())
        return consistent.error();
    return read.take();
}

Status verify_attachment_metadata(const SubsetMessage& message) {
    auto has_column = [&](uint32_t tag) {
        return std::any_of(message.attachment_columns.begin(), message.attachment_columns.end(),
                           [&](const auto& c) { return c.tag == tag; });
    };
    for (const auto& part : message.attachments) {
        if (!part.pc_read || part.row_id != part.subnode_nid)
            return make_error(ErrorKind::kBadField, "attachment.row_id", 0, message.nid);
        // Checking only from PC to row misses metadata present solely in the row.
        for (const auto& cell : part.row_values) {
            if (cell.tag != 0x3704001F && cell.tag != 0x3707001F && cell.tag != 0x370E001F)
                continue;
            if (std::none_of(part.values.begin(), part.values.end(),
                             [&](const auto& v) { return v.prop_id == cell.prop_id; }))
                return make_error(ErrorKind::kBadField, "attachment.row_metadata", 0, message.nid,
                                  "attachment=" + std::to_string(part.row_id) +
                                      " property=" + std::to_string(cell.prop_id));
        }
        if (part.object_data_read && ltp::nid_type(part.object_nid) != writer::kOleStorageNidType)
            return make_error(ErrorKind::kBadField, "attachment.ole_nid", 0, part.object_nid);
        if (part.object_data_read && part.object_ul_size != part.payload_bytes)
            return make_error(ErrorKind::kBadField, "PtypObject.ulSize", 0, part.object_ul_size);
        const bool has_object = part.embedded_read || part.object_data_read;
        uint64_t bytes = has_object ? part.object_ul_size : 0;
        for (const auto& value : part.values) {
            if (has_object && value.prop_id == 0x3701)
                continue;
            const auto size = ltp::prop_type_is_inline(value.prop_type)
                                  ? ltp::prop_type_info(value.prop_type).fixed_size
                                  : value.byte_count();
            if (size > UINT64_MAX - bytes)
                return make_error(ErrorKind::kBadField, "attachment.size", 0, message.nid);
            bytes += size;
            if (value.prop_id == 0x67F2 || value.prop_id == 0x67F3 || value.prop_id == 0x3701)
                continue;
            if (!has_column(value.tag))
                continue;
            if (value.absent && !ltp::prop_type_is_inline(value.prop_type) &&
                ltp::prop_type_is_tc_inline(value.prop_type))
                continue;
            auto cell = std::find_if(part.row_values.begin(), part.row_values.end(),
                                     [&](const auto& v) { return v.tag == value.tag; });
            if (cell == part.row_values.end())
                return make_error(ErrorKind::kBadField, "attachment.row_metadata", 0, message.nid,
                                  "attachment=" + std::to_string(part.row_id) +
                                      " property=" + std::to_string(value.prop_id));
            auto checked = check_projected_value(value, *cell, message.nid, part.row_id);
            if (!checked.ok())
                return checked;
        }
        if ((!part.object_form || has_object) && bytes != part.declared_bytes)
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
