#pragma once
#include <functional>
#include <set>

#include "ost2pst/msg/mailbox.h"
#include "ost2pst/util/sha256.h"
#include "ost2pst/util/workspace.h"

namespace ost2pst::archive {
// Reader and index never escape the synchronous visit. Ordinals refer to the ordered
// snapshot list, not to runtime worker or GUI identifiers.
using Visitor = std::function<util::Status(const util::FileReader&)>;
using Access = std::function<util::Status(size_t, const Visitor&)>;
using Check = std::function<util::Status(const char*, size_t, uint64_t)>;
struct Folder {
    uint32_t nid, parent;
    std::u16string name;
    std::string type;
};
struct Item {
    uint32_t nid, parent;
    bool associated;
    uint64_t delivery = 0, bytes = 0;
    std::u16string sender;
    std::string fingerprint;
    bool readable = false;
};
// Sequential, private to this invocation. All sources can use the same resident pool.
class ItemList {
    std::shared_ptr<util::SpillBuffer> records;
    size_t count = 0;

  public:
    explicit ItemList(std::shared_ptr<util::Workspace> pool)
        : records(std::make_shared<util::SpillBuffer>(std::move(pool))) {}
    util::Status append(const Item&);
    size_t size() const { return count; }
    util::Result<Item> next(uint64_t& cursor) const;
};
struct Source {
    explicit Source(std::shared_ptr<util::Workspace> pool) : items(std::move(pool)) {}
    util::Sha256Digest hash{};
    uint64_t bytes = 0, unsupported = 0, search = 0, unknown = 0;
    ndb::FileProfile profile{};
    std::vector<writer::NamedProperty> names;
    std::vector<Folder> folders;
    ItemList items;
};
struct Selection {
    std::set<uint32_t> folders, items;
    // Original NID -> retained (source ordinal, original NID).
    std::map<uint32_t, std::pair<size_t, uint32_t>> duplicates;
};
struct Volume {
    std::vector<Selection> selections;
    bool combine = false;
    uint64_t limit = 0;
    uint32_t number = 1;
};
struct Plan {
    std::vector<Source> sources;
    std::vector<Volume> volumes;
    std::string options;
};
util::Result<Source> inspect(const util::FileReader&, const std::wstring& scratch, bool compare,
                             const Check&, size_t ordinal,
                             std::shared_ptr<util::Workspace> pool = {});
util::Result<util::Sha256Digest> identity(const Plan&);
util::Result<int> write(const Plan&, size_t, const std::wstring& output, bool resume, const Access&,
                        const Check&, uint64_t* measured = nullptr);
} // namespace ost2pst::archive
