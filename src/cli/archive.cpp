#include <algorithm>
#include <cstring>
#include <sstream>
#include <tuple>

#include "ost2pst/ltp/layout.h"
#include "ost2pst/ltp/node_open.h"

#include "archive_internal.h"
#include "full_conversion.h"
#include "read_only.h"

namespace ost2pst::archive {
using namespace util;
namespace {
DataError bad(const char* field, uint64_t n = 0) {
    return make_error(ErrorKind::kBadField, field, 0, n);
}
Result<ltp::LtpReadReport> index_source(const FileReader& file) {
    auto valid = cli::validate_input(file);
    if (!valid.ok())
        return valid.error();
    ltp::LtpReadOptions options;
    options.scan_blocks = false;
    options.build_folders = false;
    options.index_workspace_budget = cli::kFullIndexWorkspaceBudget;
    options.strict_block_reads = true;
    auto read = ltp::read_ltp(file, options);
    if (read.ok() && read.value().refusal)
        return *read.value().refusal;
    return read;
}
// Prefix variable-width fields with their length. Numeric fields are little endian on Windows.
struct Digest {
    Sha256 h;
    Status status;
    void feed(const void* p, size_t n) {
        if (status.ok() && n)
            status = h.update({static_cast<const uint8_t*>(p), n});
    }
    void number(uint64_t v) { feed(&v, sizeof v); }
    template <class S> void data(const S& v) {
        auto n = v.size() * sizeof(*v.data());
        number(n);
        feed(v.data(), n);
    }
    void values(const std::vector<msg::SubsetValue>& props) {
        number(props.size());
        for (const auto& p : props) {
            number(p.tag);
            number(p.absent);
            number(p.named);
            if (p.named) {
                data(p.guid);
                number(p.name_is_string);
                data(p.name);
                number(p.numeric_name);
            }
            number(p.byte_count());
            // [MS-PST] 2.4.3.2: the object's 24-byte EntryID is assigned
            // by its store and changes when the message is renumbered.
            // Recipient-table EntryIDs are address-book data, never writer_assigned.
            // Row ID/version in [MS-PST] 2.3.4.3 are also local to the table.
            if (p.writer_assigned && ((p.tag == 0x0fff0102 && p.byte_count() == 24) ||
                                      p.tag == 0x67f20003 || p.tag == 0x67f30003))
                continue;
            if (!p.source) {
                feed(p.bytes.data(), p.bytes.size());
                continue;
            }
            uint8_t buf[32768];
            for (uint64_t off = 0; status.ok() && off < p.byte_count();) {
                auto n = std::min<uint64_t>(sizeof buf, p.byte_count() - off);
                status = p.source->read_at(off, buf, n);
                feed(buf, n);
                off += n;
            }
        }
    }
};
bool complete(const msg::SubsetReport& r) {
    return !r.block_error && r.messages_read == 1 && r.messages.size() == 1 &&
           r.messages.front().pc_read && r.messages.front().subnodes_complete &&
           !r.unreadable_values && !r.named_unresolved && !r.recipient_table_failures &&
           !r.attachment_table_failures && !r.attachment_pc_failures && !r.rows_without_cells &&
           !r.subnode_walk_failures && !r.subnode_walks_incomplete &&
           !r.row_index_walks_incomplete && !r.matrix_short_blocks && !r.capped &&
           !r.attachments_with_unread_object && !r.unsupported_values;
}
Result<std::string> fingerprint(const msg::SubsetReport& r) {
    // No inference from subject, message ID or name. Unknown object forms and
    // incomplete recipients/payloads are never eligible for suppression.
    if (!complete(r) || r.body_none || r.object_values || r.messages_without_recipient_table ||
        !(r.body_plain || r.body_html || r.body_rtf))
        return std::string{};
    const auto& m = r.messages.front();
    if (!m.recipient_table_read)
        return std::string{};
    Digest d;
    d.values(m.values);
    d.values(m.recipient_columns);
    d.number(m.recipients.size());
    for (auto& row : m.recipients) {
        d.values(row.values);
    }
    d.number(m.attachment_table);
    d.values(m.attachment_columns);
    d.number(m.attachments.size());
    for (auto& a : m.attachments) {
        if (!a.payload_read || !a.pc_read || a.object_form)
            return std::string{};
        d.number(a.row_id);
        d.values(a.row_values);
        d.values(a.values);
    }
    if (!d.status.ok())
        return d.status.error();
    return sha256_hex(d.h.digest());
}
Result<std::vector<uint8_t>> materialize(const msg::SubsetValue& v) {
    if (v.byte_count() > 65536)
        return bad("archive.metadata_limit", v.tag);
    if (!v.source)
        return v.bytes;
    std::vector<uint8_t> result(v.source->size());
    auto s = v.source->read_at(0, result.data(), result.size());
    if (!s.ok())
        return s.error();
    return result;
}
Status describe(Item& item, const msg::SubsetReport& r, bool compare) {
    item.readable = complete(r);
    if (!item.readable)
        return {};
    item.bytes = r.payload_bytes;
    std::u16string address, display;
    // MS-OXPROPS PidTagMessageDeliveryTime, ClientSubmitTime, SenderSmtpAddress,
    // SenderEmailAddress, SenderName, Subject. Only decode exact typed values.
    for (auto& v : r.messages.front().values) {
        item.bytes += v.byte_count();
        if (v.absent)
            continue;
        if (v.tag == 0x0e060040 || v.tag == 0x00390040) {
            auto raw = materialize(v);
            if (!raw.ok())
                return raw.error();
            if (raw.value().size() != 8)
                return bad("archive.delivery", item.nid);
            if (!item.delivery || v.tag == 0x0e060040)
                std::memcpy(&item.delivery, raw.value().data(), 8);
        }
        if (v.prop_id != 0x5d01 && v.prop_id != 0x0c1f && v.prop_id != 0x0c1a)
            continue;
        auto raw = materialize(v);
        if (!raw.ok())
            return raw.error();
        const auto& b = raw.value();
        std::u16string text;
        if (v.prop_type == 0x001f && b.size() % 2 == 0) {
            text.resize(b.size() / 2);
            if (!b.empty())
                std::memcpy(text.data(), b.data(), b.size());
        } else if (v.prop_type == 0x001e &&
                   std::all_of(b.begin(), b.end(), [](auto c) { return c < 128; }))
            text.assign(b.begin(), b.end());
        else
            continue;
        while (!text.empty() && !text.back())
            text.pop_back();
        if (v.prop_id == 0x5d01)
            item.sender = text;
        if (v.prop_id == 0x0c1f)
            address = text;
        if (v.prop_id == 0x0c1a)
            display = text;
    }
    if (item.sender.empty())
        item.sender = address;
    if (!display.empty())
        item.sender += u"\n" + display;
    if (compare && !item.associated) {
        auto hash = fingerprint(r);
        if (!hash.ok())
            return hash.error();
        item.fingerprint = hash.take();
    }
    return {};
}
// Temporary within a single binary. No addresses, paths or durable state.
struct ItemHeader {
    uint64_t delivery, bytes;
    uint32_t nid, parent, senderUnits, digestBytes;
    uint32_t associated, readable;
};
} // namespace
Status ItemList::append(const Item& m) {
    if (m.sender.size() > 131073 || (!m.fingerprint.empty() && m.fingerprint.size() != 64))
        return bad("archive.metadata_limit", m.nid);
    ItemHeader h{m.delivery,
                 m.bytes,
                 m.nid,
                 m.parent,
                 uint32_t(m.sender.size()),
                 uint32_t(m.fingerprint.size()),
                 m.associated,
                 m.readable};
    auto st = records->append({reinterpret_cast<const uint8_t*>(&h), sizeof h});
    if (st.ok() && h.senderUnits)
        st = records->append(
            {reinterpret_cast<const uint8_t*>(m.sender.data()), h.senderUnits * sizeof(char16_t)});
    if (st.ok() && h.digestBytes)
        st = records->append(
            {reinterpret_cast<const uint8_t*>(m.fingerprint.data()), h.digestBytes});
    if (st.ok())
        ++count;
    return st;
}
Result<Item> ItemList::next(uint64_t& cursor) const {
    if (cursor >= records->size())
        return bad("archive.cursor", cursor);
    ItemHeader h{};
    auto read = [&](void* target, size_t n) {
        auto status = records->read_at(cursor, static_cast<uint8_t*>(target), n);
        if (status.ok())
            cursor += n;
        return status;
    };
    auto st = read(&h, sizeof h);
    if (!st.ok())
        return st.error();
    if (h.senderUnits > 131073 || (h.digestBytes && h.digestBytes != 64))
        return bad("archive.metadata_limit", h.nid);
    Item item{h.nid, h.parent, h.associated != 0, h.delivery, h.bytes};
    item.readable = h.readable != 0;
    item.sender.resize(h.senderUnits);
    item.fingerprint.resize(h.digestBytes);
    if (h.senderUnits)
        st = read(item.sender.data(), h.senderUnits * sizeof(char16_t));
    if (st.ok() && h.digestBytes)
        st = read(item.fingerprint.data(), h.digestBytes);
    if (!st.ok())
        return st.error();
    return item;
}
Result<Source> inspect(const FileReader& file, const std::wstring& scratch, bool compare,
                       const Check& check, size_t ordinal, std::shared_ptr<Workspace> pool) {
    auto read = index_source(file);
    if (!read.ok())
        return read.error();
    auto& c = read.value();
    auto built = msg::build_mailbox_manifest(c);
    if (!built.ok())
        return built.error();
    auto& m = built.value();
    Source result(pool ? std::move(pool) : std::make_shared<Workspace>(scratch, 32ull << 20));
    auto hash = sha256_file(file, [&](auto n, auto) { return check("hash", ordinal, n); });
    if (!hash.ok())
        return hash.error();
    result.hash = hash.take();
    result.bytes = file.size();
    result.profile = c.profile;
    result.names = m.registry.entries();
    for (auto& node : m.coverage) {
        result.search += node.kind == msg::CoverageKind::kExcludedSearch;
        result.unknown += node.kind == msg::CoverageKind::kUnknown;
        result.unsupported += node.kind == msg::CoverageKind::kUnsupportedContent;
    }
    ndb::BlockReadCounters counters;
    ndb::FailureLog failures(20);
    ltp::FileBlockSource blocks(file, c.profile, c.bbt_index, counters, failures);
    auto resources = std::make_shared<Workspace>(scratch, 128ull << 20);
    msg::SubsetOptions opts;
    opts.workspace = resources;
    for (auto& f : m.folders) {
        auto tick = check("folder", ordinal, f.source_nid);
        if (!tick.ok())
            return tick.error();
        ValueSpool spool(resources);
        opts.spool = &spool;
        auto read_folder = msg::extract_folder(c, blocks, f.source_nid, opts);
        if (!read_folder.ok())
            return read_folder.error();
        auto& r = read_folder.value();
        if (r.fatal_io)
            return *r.fatal_io;
        if (r.workspace_error)
            return *r.workspace_error;
        if (r.block_error)
            return *r.block_error;
        if (!r.folder.pc_read || r.unreadable_values || r.named_unresolved)
            return bad("archive.folder", f.source_nid);
        auto emitted = msg::build_emit_folder(r.folder, m.registry);
        if (!emitted.ok())
            return emitted.error();
        Folder folder{f.source_nid, f.source_parent, emitted.value().folder.name, {}};
        for (auto& v : r.folder.values)
            if (v.prop_id == 0x3613) {
                auto raw = materialize(v);
                if (!raw.ok())
                    return raw.error();
                folder.type = std::to_string(v.tag) + ":" +
                              std::string(raw.value().begin(), raw.value().end());
            }
        result.folders.push_back(std::move(folder));
    }
    for (auto& i : m.items) {
        auto tick = check("scan", ordinal, result.items.size());
        if (!tick.ok())
            return tick.error();
        ValueSpool spool(resources);
        opts.spool = &spool;
        auto read_item = msg::extract_item(c, blocks, i.source_nid, opts);
        if (!read_item.ok())
            return read_item.error();
        auto& r = read_item.value();
        if (r.fatal_io)
            return *r.fatal_io;
        if (r.workspace_error)
            return *r.workspace_error;
        if (spool.io_error())
            return *spool.io_error();
        Item item{i.source_nid, i.source_parent, i.associated};
        auto done = describe(item, r, compare);
        if (!done.ok())
            return done.error();
        auto added = result.items.append(item);
        if (!added.ok())
            return added.error();
    }
    return result;
}

namespace {
using ItemKey = std::pair<size_t, uint32_t>;
struct Selections {
    std::vector<std::set<uint32_t>> pending;
    std::map<ItemKey, std::string> fingerprints;
};

Result<Sha256Digest> plan_identity(const Plan& p, Selections& selected) {
    Digest d;
    d.number(1);
    d.data(p.options);
    d.number(p.sources.size());
    for (auto& src : p.sources) {
        d.data(src.hash);
        d.number(src.bytes);
        d.number(static_cast<uint32_t>(src.profile));
    }
    d.number(p.volumes.size());
    selected.pending.resize(p.sources.size());
    for (auto& v : p.volumes) {
        d.number(v.number);
        d.number(v.combine);
        d.number(v.limit);
        if (v.selections.size() != p.sources.size())
            return bad("archive.selection");
        for (size_t i = 0; i < v.selections.size(); ++i) {
            auto& s = v.selections[i];
            auto& assigned = selected.pending[i];
            for (auto n : s.items)
                if (!assigned.insert(n).second)
                    return bad("archive.overlap", n);
            for (auto& [n, to] : s.duplicates) {
                if (!assigned.insert(n).second)
                    return bad("archive.overlap", n);
                if (to.first >= v.selections.size() ||
                    !v.selections[to.first].items.contains(to.second))
                    return bad("archive.duplicate", n);
                selected.fingerprints.try_emplace({i, n});
                selected.fingerprints.try_emplace(to);
            }
            for (auto* list : {&s.folders, &s.items}) {
                d.number(list->size());
                for (auto n : *list)
                    d.number(n);
            }
            d.number(s.duplicates.size());
            for (auto& [n, to] : s.duplicates) {
                d.number(n);
                d.number(to.first);
                d.number(to.second);
            }
        }
    }
    if (!d.status.ok())
        return d.status.error();
    return d.h.digest();
}
} // namespace

Result<Sha256Digest> identity(const Plan& p) {
    Selections selected;
    return plan_identity(p, selected);
}

Status Projection::build() {
    Selections selected;
    auto id = plan_identity(plan, selected);
    if (!id.ok())
        return id.error();
    digest = id.take();
    if (index >= plan.volumes.size() || plan.sources.empty())
        return bad("archive.volume");
    auto& volume = plan.volumes[index];
    using Named = std::tuple<std::vector<uint8_t>, bool, std::u16string, uint32_t>;
    std::map<Named, writer::NamedProperty> names;
    for (auto& src : plan.sources)
        for (auto& n : src.names)
            names[{n.guid, n.name_is_string, n.name, n.numeric_name}] = n;
    std::vector<writer::NamedProperty> registry;
    for (auto& [key, value] : names)
        registry.push_back(std::move(value));
    if (registry.size() > 4096)
        return make_error(ErrorKind::kUnsupported, "archive.named_capacity", 0, registry.size());
    auto merged = msg::EmitRegistry::build(std::move(registry));
    if (!merged.ok())
        return merged.error();
    manifest.registry = merged.take();
    folders.resize(plan.sources.size());
    items.resize(plan.sources.size());
    using Path = std::tuple<uint32_t, std::u16string, std::string>;
    std::map<Path, std::pair<uint32_t, std::set<size_t>>> paths;
    for (size_t i = 0; i < plan.sources.size(); ++i) {
        auto& src = plan.sources[i];
        auto& s = volume.selections[i];
        std::map<uint32_t, const Folder*> by_id;
        for (auto& f : src.folders)
            by_id[f.nid] = &f;
        for (const auto& part : plan.volumes)
            for (auto n : part.selections[i].folders)
                if (!by_id.contains(n))
                    return bad("archive.parent", n);
        std::function<Status(uint32_t, unsigned)> include = [&](uint32_t n,
                                                                unsigned depth) -> Status {
            if (folders[i].contains(n))
                return {};
            if (depth > 64 || !by_id.contains(n))
                return bad("archive.parent", n);
            auto& f = *by_id.at(n);
            uint32_t parent = writer::kNidIpmsubtree;
            auto name = f.name;
            if (n != ltp::kNidRootFolder) {
                auto status = include(f.parent, depth + 1);
                if (!status.ok())
                    return status;
                parent = folders[i].at(f.parent);
            } else {
                auto suffix = std::to_string(i + 1);
                name = volume.combine ? u"Merged"
                       : src.profile == ndb::FileProfile::kOst
                           ? u"Imported OST"
                           : u"PST " + std::u16string(suffix.begin(), suffix.end());
            }
            auto& existing = paths[{parent, name, f.type}];
            if (volume.combine && existing.first && !name.empty() && !existing.second.contains(i)) {
                folders[i][n] = existing.first;
                existing.second.insert(i);
                return {};
            }
            uint32_t out = static_cast<uint32_t>(
                ltp::make_nid(++manifest.last_folder_index, ltp::kNidTypeNormalFolder));
            if (!existing.first)
                existing = {out, {i}};
            folders[i][n] = out;
            origins[out] = {i, n, f.parent};
            labels[out] = std::move(name);
            manifest.folders.push_back({out, parent, out, parent});
            return {};
        };
        for (auto n : s.folders) {
            auto st = include(n, 0);
            if (!st.ok())
                return st;
        }
        uint64_t cursor = 0;
        for (size_t j = 0; j < src.items.size(); ++j) {
            auto entry = src.items.next(cursor);
            if (!entry.ok())
                return entry.error();
            auto item = entry.take();
            // The report counts selections across all volumes. Reconcile every NID in
            // the same pass over the spillable list, before creating any work files.
            selected.pending[i].erase(item.nid);
            auto key = selected.fingerprints.find({i, item.nid});
            if (key != selected.fingerprints.end()) {
                if (!item.readable || item.associated || item.fingerprint.empty())
                    return bad("archive.duplicate", item.nid);
                key->second = std::move(item.fingerprint);
            }
            if (!s.items.contains(item.nid))
                continue;
            auto st = include(item.parent, 0);
            if (!st.ok())
                return st;
            auto& last =
                item.associated ? manifest.last_associated_index : manifest.last_normal_index;
            uint32_t out = static_cast<uint32_t>(ltp::make_nid(++last, ltp::nid_type(item.nid)));
            items[i][item.nid] = out;
            origins[out] = {i, item.nid, item.parent};
            auto parent = folders[i].at(item.parent);
            manifest.items.push_back({out, parent, out, parent, item.associated});
        }
        if (!selected.pending[i].empty() || items[i].size() != s.items.size())
            return bad("archive.selection", i);
        if (src.unsupported)
            manifest.coverage.push_back({0, 0, 0, msg::CoverageKind::kUnsupportedContent});
    }
    // The retained message can follow its duplicate, including in a later source.
    for (const auto& part : plan.volumes) {
        for (size_t i = 0; i < part.selections.size(); ++i) {
            for (const auto& [n, to] : part.selections[i].duplicates) {
                if (selected.fingerprints.at({i, n}) != selected.fingerprints.at(to))
                    return bad("archive.duplicate", n);
            }
        }
    }
    if (manifest.folders.empty())
        return bad("archive.empty");
    return {};
}
Status Projection::visit(
    size_t i, const std::function<Status(const ltp::LtpReadReport&, ltp::BlockSource&)>& fn) const {
    auto st = check("source", i, 0);
    if (!st.ok())
        return st;
    return access(i, [&](const FileReader& file) -> Status {
        auto& source = plan.sources.at(i);
        auto hash = sha256_file(file, [&](auto n, auto) { return check("hash", i, n); });
        if (!hash.ok())
            return hash.error();
        if (file.size() != source.bytes || hash.value() != source.hash)
            return bad("archive.changed", i);
        auto read = index_source(file);
        if (!read.ok())
            return read.error();
        auto& c = read.value();
        if (c.profile != source.profile)
            return bad("archive.profile", i);
        ndb::BlockReadCounters counters;
        ndb::FailureLog failures(20);
        ltp::FileBlockSource blocks(file, c.profile, c.bbt_index, counters, failures);
        return fn(c, blocks);
    });
}
Status Projection::report(RandomAccessFile& file, const msg::OutcomeLedger& ledger) const {
    auto& v = plan.volumes[index];
    for (size_t i = 0; i < plan.sources.size(); ++i) {
        auto& s = plan.sources[i];
        std::ostringstream out;
        auto flush = [&]() {
            auto text = out.str();
            out.str({});
            return write_all(file, file.size(),
                             {reinterpret_cast<const uint8_t*>(text.data()), text.size()});
        };
        uint64_t failed = 0, associated = 0;
        for (auto& [original, dest] : folders[i]) {
            out << "{\"kind\":\"folder_map\",\"source\":" << i << ",\"nid\":" << original
                << ",\"output\":" << dest << "}\n";
            if (out.tellp() > 65536) {
                auto st = flush();
                if (!st.ok())
                    return st;
            }
        }
        for (auto& [original, dest] : items[i]) {
            auto& o = ledger.items().at(dest).outcome;
            failed += o.status != msg::ItemStatus::kConverted;
            associated += o.item.associated;
            out << "{\"kind\":\"item_map\",\"source\":" << i
                << ",\"folder\":" << origins.at(dest).parent << ",\"nid\":" << original
                << ",\"output\":" << dest << ",\"status\":\"" << msg::item_status_name(o.status)
                << "\"}\n";
            if (out.tellp() > 65536) {
                auto st = flush();
                if (!st.ok())
                    return st;
            }
        }
        auto& dup = v.selections[i].duplicates;
        for (auto& [nid, to] : dup) {
            out << "{\"kind\":\"duplicate\",\"source\":" << i << ",\"nid\":" << nid
                << ",\"retained_source\":" << to.first << ",\"retained_nid\":" << to.second
                << ",\"output\":" << items[to.first].at(to.second) << "}\n";
            if (out.tellp() > 65536) {
                auto st = flush();
                if (!st.ok())
                    return st;
            }
        }
        size_t selected = 0;
        for (auto& part : plan.volumes)
            selected += part.selections[i].items.size() + part.selections[i].duplicates.size();
        out << "{\"kind\":\"source\",\"source\":" << i << ",\"sha256\":\"" << sha256_hex(s.hash)
            << "\",\"volume\":" << v.number << ",\"folders\":" << folders[i].size()
            << ",\"enumerated\":" << s.items.size() << ",\"excluded\":" << s.items.size() - selected
            << ",\"other_volumes\":" << selected - items[i].size() - dup.size()
            << ",\"associated\":" << associated << ",\"written\":" << items[i].size() - failed
            << ",\"failed\":" << failed << ",\"duplicates\":" << dup.size()
            << ",\"unsupported\":" << s.unsupported << ",\"unknown_nodes\":" << s.unknown
            << ",\"excluded_search_nodes\":" << s.search << "}\n";
        auto st = flush();
        if (!st.ok())
            return st;
    }
    return {};
}
} // namespace ost2pst::archive
