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
    auto st = open(0, [&](auto& file) -> util::Status {
        auto source = archive::inspect(file, std::filesystem::path(argv[2]).parent_path().wstring(),
                                       false, check, 0);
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
    for (auto& item : plan.sources.front().items)
        pick.items.insert(item.nid);
    auto result =
        archive::write(plan, 0, argv[2], step == L"resume" || step == L"changed", open, check);
    if (!result.ok()) {
        std::fprintf(stderr, "%s\n", util::format_error(result.error()).c_str());
        return 1;
    }
    return result.value();
}
