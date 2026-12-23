#define NOMINMAX
#include <cstdio>
#include <filesystem>
#include <windows.h>

#include "ost2pst/archive.h"

using namespace ost2pst;
int wmain(int argc, wchar_t** argv) {
    if (argc != 4)
        return 2;
    std::wstring step = argv[3];
    archive::Plan plan;
    plan.options = step == L"changed" ? "different" : "all";
    archive::Access open = [&](size_t, const archive::Visitor& visitor) -> util::Status {
        auto file = util::FileReader::open_stable(argv[1]);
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
    auto st = open(0, [&](auto& file) -> util::Status {
        auto source = archive::inspect(file, std::filesystem::path(argv[2]).parent_path().wstring(),
                                       step == L"duplicate", check, 0, workspace);
        if (!source.ok())
            return source.error();
        plan.sources.push_back(source.take());
        return {};
    });
    if (!st.ok()) {
        std::fprintf(stderr, "%s\n", util::format_error(st.error()).c_str());
        return 2;
    }
    auto& volume = plan.volumes.emplace_back();
    auto& pick = volume.selections.emplace_back();
    auto& list = plan.sources.front().items;
    if (!workspace->spilled_bytes || workspace->memory->used())
        return 2;
    uint64_t cursor = 0;
    std::vector<std::string> keys;
    for (size_t i = 0; i < list.size(); ++i) {
        auto item = list.next(cursor);
        if (!item.ok() || !pick.items.insert(item.value().nid).second)
            return 2;
        if (step == L"duplicate")
            keys.push_back(item.value().fingerprint);
    }
    if (list.next(cursor).ok())
        return 2;
    if (step == L"duplicate") {
        if (keys.size() != 3 || keys[0].empty() || keys[2].empty())
            return 3;
        if (keys[0] != keys[1])
            return 4;
        if (keys[0] == keys[2])
            return 5;
        return 0;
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
