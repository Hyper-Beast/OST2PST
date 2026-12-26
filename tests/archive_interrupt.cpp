#define NOMINMAX
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <windows.h>

#include "ost2pst/archive.h"

using namespace ost2pst;
int wmain(int argc, wchar_t** argv) {
    if (argc != 4 && argc != 5)
        return 2;
    std::wstring step = argv[3];
    const bool multiple = step == L"retain-other" || step == L"combine";
    if (multiple != (argc == 5))
        return 2;
    const bool compare = step == L"duplicate" || step == L"retain-first" ||
                         step == L"retain-later" || step == L"mismatch" || step == L"damaged" ||
                         multiple;
    archive::Plan plan;
    plan.options = step == L"changed" ? "different" : "all";
    archive::Access open = [&](size_t ordinal, const archive::Visitor& visitor) -> util::Status {
        auto file = util::FileReader::open_stable(argv[ordinal == 0 ? 1 : 4]);
        if (!file.ok())
            return file.error();
        return visitor(file.value());
    };
    archive::Check check = [&](const char* phase, size_t, uint64_t count) -> util::Status {
        std::string p = phase;
        if (step == std::wstring(p.begin(), p.end()) && (p != "item" || count == 1))
            ExitProcess(37);
        return {};
    };
    // Exercise the disk path even for a tiny corpus, including crash/restart.
    auto workspace = std::make_shared<util::Workspace>(
        std::filesystem::path(argv[2]).parent_path().wstring(), 0);
    for (size_t ordinal = 0; ordinal < (multiple ? 2u : 1u); ++ordinal) {
        auto st = open(ordinal, [&](auto& file) -> util::Status {
            auto source =
                archive::inspect(file, std::filesystem::path(argv[2]).parent_path().wstring(),
                                 compare, check, ordinal, workspace);
            if (!source.ok())
                return source.error();
            plan.sources.push_back(source.take());
            return {};
        });
        if (!st.ok()) {
            std::fprintf(stderr, "%s\n", util::format_error(st.error()).c_str());
            return 2;
        }
    }
    auto& volume = plan.volumes.emplace_back();
    volume.selections.resize(plan.sources.size());
    auto& pick = volume.selections.front();
    auto& list = plan.sources.front().items;
    if (!workspace->spilled_bytes || workspace->memory->used())
        return 2;
    uint64_t cursor = 0;
    std::vector<std::string> keys;
    for (size_t i = 0; i < list.size(); ++i) {
        auto item = list.next(cursor);
        if (!item.ok() || !pick.items.insert(item.value().nid).second)
            return 2;
        if (compare)
            keys.push_back(item.value().fingerprint);
    }
    if (list.next(cursor).ok())
        return 2;
    if (step == L"duplicate") {
        archive::ItemList metadata(workspace);
        archive::Item invalid{1, 1, false};
        invalid.fingerprint = "short";
        if (metadata.append(invalid).ok() || metadata.size())
            return 2;
        if (keys.size() != 3 || keys[0].empty() || keys[2].empty())
            return 3;
        if (keys[0] != keys[1])
            return 4;
        if (keys[0] == keys[2])
            return 5;
        return 0;
    }
    if (multiple) {
        volume.combine = step == L"combine";
        auto& second = volume.selections[1];
        const auto& other = plan.sources[1].items;
        cursor = 0;
        for (size_t i = 0; i < other.size(); ++i) {
            auto item = other.next(cursor);
            if (!item.ok() || !second.items.insert(item.value().nid).second)
                return 2;
        }
        if (pick.items.size() != 3 || second.items.size() != 4)
            return 2;
        const auto nid = *pick.items.begin();
        pick.items.erase(nid);
        pick.duplicates[nid] = {1, *second.items.begin()};
    }
    if (step == L"damaged" &&
        (keys.size() != 3 || !keys[0].empty() || keys[1].empty() || keys[2].empty()))
        return 6;
    if (step == L"retain-first" || step == L"retain-later" || step == L"mismatch") {
        if (pick.items.size() != 3)
            return 2;
        const auto first = *pick.items.begin(), second = *std::next(pick.items.begin());
        const auto remove = step == L"retain-first" ? second : first;
        const auto retain = step == L"retain-first" ? first
                            : step == L"mismatch"   ? *pick.items.rbegin()
                                                    : second;
        pick.items.erase(remove);
        pick.duplicates[remove] = {0, retain};
    }
    if (step == L"other-invalid" || step == L"other-sparse" || step == L"split") {
        uint32_t nid = 0xffffffffu;
        if (step == L"other-sparse")
            pick.items.erase(pick.items.begin());
        if (step == L"split") {
            nid = *pick.items.rbegin();
            pick.items.erase(nid);
        }
        auto& other = plan.volumes.emplace_back();
        other.number = 2;
        other.selections.emplace_back().items.insert(nid);
    }
    uint64_t measured = 0;
    const bool measure = step == L"measure";
    auto result =
        archive::write(plan, 0, argv[2], step == L"resume" || step == L"changed" || measure, open,
                       check, measure ? &measured : nullptr);
    if (!result.ok()) {
        std::fprintf(stderr, "%s\n", util::format_error(result.error()).c_str());
        return 1;
    }
    if (measure)
        std::printf("%llu\n", static_cast<unsigned long long>(measured));
    return result.value();
}
