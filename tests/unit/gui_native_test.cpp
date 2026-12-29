#define NOMINMAX
// clang-format off
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shlobj.h>
// clang-format on
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <thread>

#include "../../src/cli/converter.h"
#include "../../src/gui/wizard.h"

using namespace ost2pst::gui;
namespace {
void check(bool b, const char* why) {
    if (!b)
        throw std::runtime_error(why);
}
void pump() {
    MSG m{};
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message != WM_QUIT) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}
bool until(const std::function<bool()>& predicate, DWORD timeout = 30000) {
    const auto started = GetTickCount64();
    while (GetTickCount64() - started < timeout) {
        pump();
        if (predicate())
            return true;
        Sleep(10);
    }
    return false;
}
void screenshot(HWND w, const std::filesystem::path& path, bool dispatch_pending = true) {
    RECT r;
    GetClientRect(w, &r);
    HDC dc = GetDC(w), memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, r.right, r.bottom);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = r.right;
    info.bmiHeader.biHeight = -r.bottom;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    std::vector<unsigned char> data(static_cast<size_t>(r.right) * r.bottom * 4);
    bool captured = false;
    for (int attempt = 0; attempt < 20 && !captured; ++attempt) {
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        if (dispatch_pending)
            pump();
        Sleep(20); // Let the compositor commit newly shown/relayouted child controls.
        auto old = SelectObject(memory, bitmap);
        PatBlt(memory, 0, 0, r.right, r.bottom, BLACKNESS);
        bool printed = PrintWindow(w, memory, PW_CLIENTONLY | 2) != FALSE;
        SelectObject(memory, old);
        if (!printed || !GetDIBits(memory, bitmap, 0, r.bottom, data.data(), &info, DIB_RGB_COLORS))
            continue;
        for (size_t i = 0; i < data.size(); i += 4)
            if (data[i] || data[i + 1] || data[i + 2]) {
                captured = true;
                break;
            }
    }
    check(captured, "native capture contains rendered pixels");
    BITMAPFILEHEADER header{};
    header.bfType = 0x4D42;
    header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);
    header.bfSize = header.bfOffBits + static_cast<DWORD>(data.size());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(&info.bmiHeader), sizeof(info.bmiHeader));
    out.write(reinterpret_cast<const char*>(data.data()), data.size());
    out.close();
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(w, dc);
    check(out.good(), "write native screenshot");
}
std::wstring caption(HWND w) {
    std::wstring s(2048, L'\0');
    s.resize(GetWindowTextW(w, s.data(), static_cast<int>(s.size())));
    return s;
}
void click(HWND w, int id) {
    SendMessageW(w, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED),
                 reinterpret_cast<LPARAM>(GetDlgItem(w, id)));
    pump();
}
void choose_file(HWND owner, const std::filesystem::path& path) {
    PostMessageW(owner, WM_COMMAND, MAKEWPARAM(kBrowse, BN_CLICKED), 0);
    HWND dialog = nullptr, input = nullptr;
    check(until(
              [&] {
                  dialog = GetLastActivePopup(owner);
                  if (!dialog || dialog == owner || GetWindow(dialog, GW_OWNER) != owner ||
                      !IsWindowVisible(dialog))
                      return false;
                  // The Windows file picker hosts a filename edit in its dropdown combo.
                  EnumChildWindows(
                      dialog,
                      [](HWND w, LPARAM data) -> BOOL {
                          wchar_t cls[64]{};
                          GetClassNameW(w, cls, 64);
                          if (std::wstring_view(cls) == L"Edit" && IsWindowVisible(w)) {
                              GetClassNameW(GetParent(w), cls, 64);
                              if (std::wstring_view(cls) == L"ComboBox") {
                                  *reinterpret_cast<HWND*>(data) = w;
                                  return FALSE;
                              }
                          }
                          return TRUE;
                      },
                      reinterpret_cast<LPARAM>(&input));
                  return input != nullptr;
              },
              10000),
          "standalone source picker");
    SendMessageW(input, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(path.c_str()));
    PostMessageW(dialog, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED),
                 reinterpret_cast<LPARAM>(GetDlgItem(dialog, IDOK)));
    check(
        until(
            [&] { return IsWindowEnabled(GetDlgItem(owner, kPrimary)) && IsWindowEnabled(owner); },
            10000),
        "selected file enables Next");
}
void drop_file(HWND w, const std::wstring& path) {
    const size_t bytes = (path.size() + 1) * sizeof(wchar_t);
    auto block = GlobalAlloc(GHND, sizeof(DROPFILES) + bytes + sizeof(wchar_t));
    check(block != nullptr, "allocate dropped file list");
    auto* drop = static_cast<DROPFILES*>(GlobalLock(block));
    check(drop != nullptr, "lock dropped file list");
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    memcpy(drop + 1, path.c_str(), bytes);
    GlobalUnlock(block);
    SendMessageW(w, WM_DROPFILES, reinterpret_cast<WPARAM>(block), 0);
    pump();
}
void switch_language(HWND w, int index) {
    SendMessageW(w, WM_COMMAND, kFirstLanguage + index, 0);
    pump();
    check(caption(GetDlgItem(w, kClose)) ==
              kCatalogs[index].strings[static_cast<size_t>(Text::close)],
          "current page immediately localized");
}
void check_more_menu(HWND w, int selected) {
    struct Probe {
        int selected;
        bool valid = false;
    } probe{selected};
    const SUBCLASSPROC inspect = [](HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR,
                                    DWORD_PTR data) -> LRESULT {
        if (message == WM_INITMENUPOPUP) {
            auto& p = *reinterpret_cast<Probe*>(data);
            HMENU menu = reinterpret_cast<HMENU>(wp), languages = GetSubMenu(menu, 0);
            p.valid = GetMenuItemID(menu, 1) == kGithub &&
                      GetMenuItemCount(languages) == static_cast<int>(std::size(kCatalogs));
            for (int i = 0; p.valid && i < GetMenuItemCount(languages); ++i) {
                wchar_t label[80]{};
                GetMenuStringW(languages, i, label, 80, MF_BYPOSITION);
                p.valid = GetMenuItemID(languages, i) == static_cast<UINT>(kFirstLanguage + i) &&
                          kCatalogs[i].strings[static_cast<size_t>(Text::language_name)] == label &&
                          ((GetMenuState(languages, i, MF_BYPOSITION) & MF_CHECKED) != 0) ==
                              (i == p.selected);
            }
            PostMessageW(window, WM_CANCELMODE, 0, 0);
        }
        return DefSubclassProc(window, message, wp, lp);
    };
    check(SetWindowSubclass(w, inspect, 1, reinterpret_cast<DWORD_PTR>(&probe)) != FALSE,
          "observe native menu");
    SendMessageW(GetDlgItem(w, kMore), BM_CLICK, 0, 0);
    RemoveWindowSubclass(w, inspect, 1);
    check(probe.valid, "More menu offers GitHub and every language with the current one checked");
}
void footer_aligned(HWND w) {
    RECT reference;
    GetWindowRect(GetDlgItem(w, kPrimary), &reference);
    for (int id : {kDetails, kReport, kFolder, kResume, kClose}) {
        HWND button = GetDlgItem(w, id);
        if (!IsWindowVisible(button))
            continue;
        RECT r;
        GetWindowRect(button, &r);
        check(r.top == reference.top && r.bottom == reference.bottom, "result footer one baseline");
    }
}
void check_links(HWND w) {
    auto url = [](HWND link) -> std::wstring {
        LITEM item{};
        item.mask = LIF_ITEMINDEX | LIF_URL;
        check(SendMessageW(link, LM_GETITEM, 0, reinterpret_cast<LPARAM>(&item)) != 0,
              "native hyperlink target is readable");
        return item.szUrl;
    };
    HWND promo = GetDlgItem(w, kOpenMailStudio);
    check(IsWindowVisible(GetDlgItem(w, kMore)), "More menu stays available on every page");
    check(promo && IsWindowVisible(promo), "promo stays visible on every page");
    check(url(promo) == L"https://github.com/Hyper-Beast/OpenMailStudio", "OpenMailStudio project");
    check(url(GetDlgItem(w, kViewerGuide)) ==
              L"https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/usage.md",
          "OpenMailStudio user guide");
    for (int id : {kViewerGuide, kPromoAuthor, kPromoViewer, kPromoDescription}) {
        auto child = GetDlgItem(w, id);
        check(IsWindowVisible(child) && !caption(child).empty(), "localized promotion content");
    }
    const auto viewer = GetDlgItem(w, kPromoViewer);
    const auto headline = caption(viewer);
    check(headline.find(L"OST") != std::wstring::npos &&
              headline.find(L"PST") != std::wstring::npos,
          "viewer headline identifies both file formats");
    LOGFONTW font{};
    const auto face = reinterpret_cast<HFONT>(SendMessageW(viewer, WM_GETFONT, 0, 0));
    check(GetObjectW(face, sizeof(font), &font) && font.lfWeight >= FW_BOLD,
          "viewer headline uses a bold font");
    RECT link;
    GetWindowRect(promo, &link);
    for (HWND child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (child == promo || !IsWindowVisible(child))
            continue;
        RECT bounds, overlap;
        GetWindowRect(child, &bounds);
        check(!IntersectRect(&overlap, &link, &bounds), "promo does not overlap page controls");
    }
}
struct ProgressMessages {
    unsigned marquee = 0, range = 0;
};
LRESULT CALLBACK progress_messages(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto& seen = *reinterpret_cast<ProgressMessages*>(data);
    if (m == PBM_SETMARQUEE)
        ++seen.marquee;
    if (m == PBM_SETRANGE32)
        ++seen.range;
    return DefSubclassProc(w, m, wp, lp);
}
HWND progress_control(HWND w) {
    for (HWND child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        wchar_t name[64]{};
        GetClassNameW(child, name, 64);
        if (std::wstring(name) == PROGRESS_CLASSW)
            return child;
    }
    throw std::runtime_error("native progress control missing");
}
void modal_action(HWND owner, int answer, const std::function<void()>& action,
                  bool task_dialog = false) {
    struct Match {
        HWND owner;
        HWND found = nullptr;
    } match{owner};
    const DWORD ui_thread = GetCurrentThreadId();
    std::atomic<bool> handled = false;
    std::thread helper([&] {
        const auto start = GetTickCount64();
        while (GetTickCount64() - start < 5000) {
            EnumThreadWindows(
                ui_thread,
                [](HWND w, LPARAM lp) -> BOOL {
                    auto* m = reinterpret_cast<Match*>(lp);
                    wchar_t cls[64];
                    GetClassNameW(w, cls, 64);
                    if (GetWindow(w, GW_OWNER) == m->owner && std::wstring(cls) == L"#32770" &&
                        IsWindowVisible(w)) {
                        m->found = w;
                        return FALSE;
                    }
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(&match));
            if (match.found) {
                if (task_dialog && answer)
                    SendMessageW(match.found, TDM_CLICK_BUTTON, answer, 0);
                else if (answer)
                    SendMessageW(match.found, WM_COMMAND, MAKEWPARAM(answer, BN_CLICKED),
                                 reinterpret_cast<LPARAM>(GetDlgItem(match.found, answer)));
                else
                    SendMessageW(match.found, WM_CLOSE, 0, 0);
                handled = true;
                return;
            }
            Sleep(10);
        }
    });
    action();
    helper.join();
    check(handled, "native modal dialog handled");
}
Snapshot run(ProcessHost& host, uint64_t id, const std::wstring& worker,
             const std::filesystem::path& source, const std::filesystem::path& output,
             bool resume = false, bool stop = false) {
    host.start(nullptr, id, worker, source.wstring(), output.wstring(), resume);
    if (stop) {
        check(until([&] {
                  auto s = host.snapshot();
                  return s.finished || s.session.phase == "items";
              }),
              "worker reaches items");
        host.stop();
    }
    check(until([&] { return host.snapshot().finished; }, 90000), "worker finishes");
    auto state = host.snapshot();
    check(state.run == id, "run identity");
    return state;
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    // The wizard under test starts a copy of its own executable in conversion mode.
    if (argc > 1 && std::wstring_view(argv[1]) == L"--events-json")
        return ost2pst::cli::run_converter(argc, argv);
    if (argc != 8)
        return 1;
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&controls);
        const std::wstring worker = argv[1], failure_worker = argv[2];
        const std::filesystem::path source = argv[3], incomplete = argv[4], long_source = argv[5],
                                    root = argv[6];
        std::filesystem::create_directories(root);
        // Drive the actual renamed release executable before opening any in-process test wizards.
        HWND packaged = nullptr;
        const auto app_pid = std::stoul(argv[7]);
        check(until([&] {
                  for (HWND w = nullptr;
                       (w = FindWindowExW(nullptr, w, L"OST2PST.Wizard", nullptr));) {
                      DWORD pid = 0;
                      GetWindowThreadProcessId(w, &pid);
                      if (pid == app_pid && IsWindowVisible(w)) {
                          packaged = w;
                          return true;
                      }
                  }
                  return false;
              }),
              "standalone executable opens the wizard without arguments");
        check(!IsWindowVisible(GetDlgItem(packaged, kPath)), "source has no path input");
        choose_file(packaged, source);
        click(packaged, kPrimary);
        // The save dialog and a typed path must show the same recovery warning.
        SendMessageW(packaged, WM_COMMAND, kFirstLanguage, 0);
        const Strings english({L"en"});
        const auto recovery_path = root / L"recovery.pst";
        std::filesystem::create_directory(recovery_path.wstring() + L".work");
        choose_file(packaged, recovery_path);
        // Windows can re-enable the owner before IFileDialog::GetResult returns.
        check(until(
                  [&] {
                      wchar_t selected[2048]{};
                      SendMessageW(GetDlgItem(packaged, kPath), WM_GETTEXT, std::size(selected),
                                   reinterpret_cast<LPARAM>(selected));
                      return recovery_path == selected;
                  },
                  5000),
              "save dialog updated the destination path");
        const auto shows_recovery = [&] {
            for (HWND child = GetWindow(packaged, GW_CHILD); child;
                 child = GetWindow(child, GW_HWNDNEXT)) {
                if (!IsWindowVisible(child))
                    continue;
                wchar_t value[1024]{};
                SendMessageW(child, WM_GETTEXT, std::size(value), reinterpret_cast<LPARAM>(value));
                if (english.get(Text::recovery) == value)
                    return true;
            }
            return false;
        };
        check(shows_recovery(), "save dialog preserves recovery warning");
        const auto standalone_output = root / L"standalone.pst";
        auto set_output = [&](const std::filesystem::path& target) {
            SendMessageW(GetDlgItem(packaged, kPath), WM_SETTEXT, 0,
                         reinterpret_cast<LPARAM>(target.c_str()));
        };
        set_output(standalone_output);
        check(!shows_recovery(), "clearing the recovery path hides the warning");
        set_output(recovery_path);
        check(shows_recovery(), "typed workspace path shows a recovery warning");
        const auto occupied = root / L"occupied.pst";
        std::ofstream(occupied.wstring() + L".work") << "keep";
        set_output(occupied);
        check(!shows_recovery(), "regular work file must not offer recovery");
        click(packaged, kPrimary);
        check(IsWindowVisible(GetDlgItem(packaged, kBack)) && !std::filesystem::exists(occupied),
              "occupied workspace refused before starting a worker");
        std::string retained;
        std::ifstream(occupied.wstring() + L".work") >> retained;
        check(retained == "keep", "refused workspace file preserved");
        set_output(standalone_output);
        click(packaged, kPrimary);
        check(until([&] { return IsWindowVisible(GetDlgItem(packaged, kReport)) != FALSE; }),
              "standalone wizard converts without a companion executable");
        SendMessageW(packaged, WM_CLOSE, 0, 0);
        ProcessHost host;
        auto good = run(host, 1, worker, source, root / L"complete.pst");
        check(good.verdict == Verdict::kComplete, "real complete result");
        auto resumed = run(host, 2, worker, source, root / L"complete.pst", true);
        check(resumed.verdict == Verdict::kComplete, "completed resume");
        check(resumed.session.result->document == good.session.result->document,
              "same completed report");
        check(run(host, 3, worker, incomplete, root / L"incomplete.pst").verdict ==
                  Verdict::kIncomplete,
              "real incomplete result");
        check(run(host, 4, worker, source, root / L"complete.pst").verdict == Verdict::kFailed,
              "collision fails");
        auto missing = run(host, 5, worker + L".missing", source, root / L"missing.pst");
        check(missing.launch_error != 0 && missing.verdict == Verdict::kFailed, "missing worker");
        auto stopped = run(host, 6, worker, long_source, root / L"stopped.pst", false, true);
        check(stopped.verdict == Verdict::kStopped && stopped.stop_observed, "real stop observed");
        check(std::filesystem::exists(root / L"stopped.pst.work"), "stop retains work");
        std::ofstream(root / L"stopped.pst.work" / L"neighbor.txt") << "keep";
        auto recovered = run(host, 7, worker, long_source, root / L"stopped.pst", true);
        check(recovered.verdict == Verdict::kComplete, "interruption resume");
        check(std::filesystem::exists(root / L"stopped.pst.work" / L"neighbor.txt"),
              "resume retains neighbor");
        // A stop request after the terminal result cannot reverse successful completion.
        host.stop();
        check(host.snapshot().verdict == Verdict::kComplete, "completion wins late stop");
        uint64_t failure_id = 10;
        for (auto mode : {L"verification", L"late-pst", L"late-report"}) {
            const auto damaged_source = root / (std::wstring(mode) + L".ost");
            std::filesystem::copy_file(source, damaged_source);
            const auto output = root / (std::wstring(mode) + L".pst");
            const auto state = run(host, ++failure_id, failure_worker, damaged_source, output);
            check(state.verdict == Verdict::kFailed && state.session.terminal &&
                      state.session.error_seen && !state.session.broken,
                  "late operation failure is a typed failed result");
            if (std::wstring(mode) == L"late-report")
                check(std::filesystem::exists(output),
                      "published PST alone cannot establish success");
        }
        {
            Wizard ui(Strings({L"unsupported"}));
            check(ui.create(GetModuleHandleW(nullptr), SW_SHOWNOACTIVATE), "interactive controls");
            HWND w = ui.window();
            pump();
            check_more_menu(w, 0); // Unsupported UI language falls back to English.
            modal_action(w, 0, [&] { click(w, kBrowse); });
            check(!IsWindowEnabled(GetDlgItem(w, kPrimary)),
                  "cancelled picker keeps Next inactive");
            check_links(w);
            drop_file(w, long_source.wstring());
            check(IsWindowEnabled(GetDlgItem(w, kPrimary)) &&
                      LOWORD(SendMessageW(w, DM_GETDEFID, 0, 0)) == kPrimary,
                  "a dropped file activates Next without starting");
            for (int lang = 0; lang < static_cast<int>(std::size(kCatalogs)); ++lang) {
                switch_language(w, lang);
                check(!IsWindowVisible(GetDlgItem(w, kPath)) &&
                          IsWindowEnabled(GetDlgItem(w, kPrimary)),
                      "source selection survives switch");
                check_links(w);
            }
            click(w, kPrimary);
            check(IsWindowVisible(GetDlgItem(w, kPath)), "destination path remains editable");
            const auto destination = root / L"ui-stop.pst";
            auto checked = [&] { return IsDlgButtonChecked(w, kCompatibility) == BST_CHECKED; };
            check(IsWindowVisible(GetDlgItem(w, kCompatibility)) && !checked(),
                  "compatibility defaults off");
            modal_action(w, 0, [&] { click(w, kCompatibility); }, true);
            check(!checked(), "closing warning keeps mode off");
            modal_action(w, IDYES, [&] { click(w, kCompatibility); }, true);
            check(checked(), "explicit opt in");
            click(w, kCompatibility);
            check(!checked(), "turn off without dialog");
            modal_action(w, IDYES, [&] { click(w, kCompatibility); }, true);
            check_links(w);
            SetWindowTextW(GetDlgItem(w, kPath), (root / L"CON.pst").c_str());
            click(w, kPrimary);
            check(IsWindowVisible(GetDlgItem(w, kBack)) != FALSE,
                  "reserved destination refused before worker");
            SetWindowTextW(GetDlgItem(w, kPath), source.c_str());
            click(w, kPrimary);
            check(IsWindowVisible(GetDlgItem(w, kBack)) != FALSE,
                  "existing source destination refused");
            SetWindowTextW(GetDlgItem(w, kPath), destination.c_str());
            for (int lang = 0; lang < static_cast<int>(std::size(kCatalogs)); ++lang) {
                switch_language(w, lang);
                check(caption(GetDlgItem(w, kPath)) == destination.wstring(),
                      "destination survives switch");
                check(checked(), "opt in survives language change");
            }
            click(w, kPrimary);
            ProgressMessages progress_seen;
            check_links(w);
            HWND progress = progress_control(w);
            SetWindowSubclass(progress, progress_messages, 1,
                              reinterpret_cast<DWORD_PTR>(&progress_seen));
            for (int lang = 0; lang < static_cast<int>(std::size(kCatalogs)); ++lang)
                switch_language(w, lang);
            check(progress_seen.marquee <= 1 && progress_seen.range <= 1,
                  "language/snapshot refresh must not restart progress animation");
            RemoveWindowSubclass(progress, progress_messages, 1);
            check(until([&] { return std::filesystem::exists(destination.wstring() + L".work"); }),
                  "UI initialized work");
            modal_action(w, IDNO, [&] { SendMessageW(w, WM_CLOSE, 0, 0); });
            check(IsWindow(w), "declined close retains window");
            click(w, kPrimary);
            check(until([&] { return IsWindowVisible(GetDlgItem(w, kResume)) != FALSE; }),
                  "UI stop exposes resume after drain");
            check(!IsWindowVisible(GetDlgItem(w, kReport)), "stopped output is not successful");
            check_links(w);
            for (int lang = 0; lang < static_cast<int>(std::size(kCatalogs)); ++lang) {
                switch_language(w, lang);
                check(IsWindowVisible(GetDlgItem(w, kResume)), "recovery survives language switch");
                check(ui.layout_valid(), "stopped localized footer layout");
                footer_aligned(w);
            }
            click(w, kResume);
            check(until([&] { return IsWindowVisible(GetDlgItem(w, kReport)) != FALSE; }, 90000),
                  "UI resumes to authoritative success");
            std::ifstream report(destination.wstring() + L".report.json");
            std::string json;
            std::getline(report, json);
            check(json.find("\"outlook_compatibility\":true") != std::string::npos,
                  "worker resumes same mode");
            check_links(w);
            const auto bad = root / L"bad.ost";
            std::ofstream(bad) << "not an OST";
            for (const auto& input : {incomplete, bad}) {
                click(w, kPrimary);
                check_links(w);
                drop_file(w, input.wstring());
                click(w, kPrimary);
                check(!checked(), "new conversion resets experimental option");
                SetWindowTextW(GetDlgItem(w, kPath),
                               (root / (L"ui-" + input.stem().wstring() + L".pst")).c_str());
                click(w, kPrimary);
                check(until([&] { return IsWindowVisible(GetDlgItem(w, kDetails)) != FALSE; }),
                      "incomplete or failed UI result");
                check((IsWindowVisible(GetDlgItem(w, kReport)) != FALSE) == (input == incomplete),
                      "partial report distinct from failure");
                check(!IsWindowVisible(GetDlgItem(w, kResume)),
                      "a published incomplete report cannot be improved by resuming the same run");
                check_links(w);
            }
            click(w, kPrimary);
            drop_file(w, long_source.wstring());
            click(w, kPrimary);
            SetWindowTextW(GetDlgItem(w, kPath), (root / L"ui-close.pst").c_str());
            click(w, kPrimary);
            modal_action(w, IDYES, [&] { SendMessageW(w, WM_CLOSE, 0, 0); });
            check(until([&] { return !IsWindow(w); }), "confirmed close waits for owned worker");
        }
        unsigned id = 0;
        for (const auto& catalog : kCatalogs) {
            const auto lang = from_utf8(std::string(catalog.locale));
            for (UINT dpi : {96, 144, 192}) {
                Wizard ui(Strings({lang}), dpi);
                check(ui.create(GetModuleHandleW(nullptr), SW_SHOWNOACTIVATE),
                      "create native wizard");
                HWND w = ui.window();
                pump();
                if (dpi == 96)
                    check_more_menu(w, static_cast<int>(&catalog - kCatalogs));
                const auto stem = std::filesystem::path(lang).string() + "-" + std::to_string(dpi);
                check(ui.layout_valid(), "source layout");
                check_links(w);
                const Strings localized({lang});
                check(caption(GetDlgItem(w, kOpenMailStudio))
                              .find(localized.format(Text::promo_site, L"OpenMailStudio")) !=
                          std::wstring::npos,
                      "website link includes its localized destination");
                check(
                    caption(GetDlgItem(w, kViewerGuide)).find(localized.get(Text::viewer_guide)) !=
                        std::wstring::npos,
                    "guide link includes its localized destination");
                screenshot(w, root / (stem + "-source.bmp"));
                check(GetNextDlgTabItem(w, nullptr, FALSE) == GetDlgItem(w, kBrowse) &&
                          LOWORD(SendMessageW(w, DM_GETDEFID, 0, 0)) == kBrowse,
                      "source picker is first and default on an empty page");
                check(!IsWindowVisible(GetDlgItem(w, kPath)),
                      "only picker and drop on source page");
                drop_file(w, source.wstring());
                check(IsWindowEnabled(GetDlgItem(w, kPrimary)), "dropped file enables Next");
                if (dpi == 96 && lang == L"zh-Hans")
                    screenshot(w, root / (stem + "-selected.bmp"));
                click(w, kPrimary);
                check(IsWindowVisible(GetDlgItem(w, kBack)), "source to destination");
                check(ui.layout_valid(), "destination layout");
                check_links(w);
                screenshot(w, root / (stem + "-destination.bmp"));
                auto output = root / (L"ui-" + std::to_wstring(++id) + L".pst");
                SetWindowTextW(GetDlgItem(w, kPath), output.c_str());
                // A small fixture can finish during the resize checks. Keep the worker's
                // posted updates queued until the synchronous progress capture is complete.
                SendMessageW(w, WM_COMMAND, MAKEWPARAM(kPrimary, BN_CLICKED),
                             reinterpret_cast<LPARAM>(GetDlgItem(w, kPrimary)));
                SendMessageW(w, WM_TIMER, 1, 0);
                check(IsWindowVisible(progress_control(w)), "progress page shown");
                check(ui.layout_valid(), "progress layout");
                check_links(w);
                RECT outer{}, client{};
                GetWindowRect(w, &outer);
                GetClientRect(w, &client);
                const int width = outer.right - outer.left, height = outer.bottom - outer.top;
                const auto resize = [&](int cy) {
                    SetWindowPos(w, nullptr, 0, 0, width, cy, SWP_NOMOVE | SWP_NOZORDER);
                };
                resize(MulDiv(540, dpi, 96));
                check(ui.layout_valid(), "minimum height progress layout");
                resize(height - client.bottom + MulDiv(560, dpi, 96));
                check(ui.layout_valid(), "progress layout at the compact breakpoint");
                resize(height);
                screenshot(w, root / (stem + "-progress.bmp"), false);
                check(IsWindowVisible(progress_control(w)), "captured progress before result");
                check(until([&] { return IsWindowVisible(GetDlgItem(w, kDetails)) != FALSE; }),
                      "native UI result");
                check(IsWindowVisible(GetDlgItem(w, kReport)) != FALSE,
                      "UI success requires report");
                screenshot(w, root / (stem + "-result.bmp"));
                if (!ui.layout_valid())
                    std::fprintf(stderr, "Layout case %s\n", stem.c_str());
                check(ui.layout_valid(), "result layout");
                check_links(w);
                footer_aligned(w);
                SetWindowPos(w, nullptr, 0, 0, MulDiv(900, dpi, 96), MulDiv(540, dpi, 96),
                             SWP_NOMOVE | SWP_NOZORDER);
                for (int selected = 0; selected < static_cast<int>(std::size(kCatalogs));
                     ++selected) {
                    switch_language(w, selected);
                    check(IsWindowVisible(GetDlgItem(w, kReport)),
                          "verified result survives switch");
                    check_links(w);
                    check(ui.layout_valid(), "compact result with language switch");
                    footer_aligned(w);
                }
                click(w, kPrimary);
                check(!IsWindowVisible(GetDlgItem(w, kPath)) &&
                          IsWindowVisible(GetDlgItem(w, kBrowse)) &&
                          !IsWindowEnabled(GetDlgItem(w, kPrimary)),
                      "another run resets wizard");
                switch_language(w, static_cast<int>(&catalog - kCatalogs));
                check_links(w);
                check(ui.layout_valid(), "compact source promo fits");
                drop_file(w, source.wstring());
                click(w, kPrimary);
                SetWindowTextW(GetDlgItem(w, kPath), (root / L"previous.pst").c_str());
                click(w, kBack);
                drop_file(w, incomplete.wstring());
                click(w, kPrimary);
                check(caption(GetDlgItem(w, kPath)).find(L"previous.pst") == std::wstring::npos,
                      "changing input resets prior output");
                check(ui.layout_valid(), "compact destination promo fits");
                check_links(w);
                if (lang == L"en") {
                    const auto partial = root / (stem + "-partial.pst");
                    SetWindowTextW(GetDlgItem(w, kPath), partial.c_str());
                    click(w, kPrimary);
                    check(until([&] { return IsWindowVisible(GetDlgItem(w, kReport)) != FALSE; }),
                          "incomplete result at minimum height");
                    for (int selected = 0; selected < static_cast<int>(std::size(kCatalogs));
                         ++selected) {
                        switch_language(w, selected);
                        check(ui.layout_valid(), "compact incomplete result layout");
                        check(!IsWindowVisible(GetDlgItem(w, kResume)),
                              "published partial result stays final after language change");
                    }
                }
                DestroyWindow(w);
                pump();
            }
        }
        {
            Wizard contrast(Strings({L"en"}), 96, true);
            check(contrast.create(GetModuleHandleW(nullptr), SW_SHOWNOACTIVATE),
                  "high contrast native branch");
            pump();
            check(contrast.layout_valid(), "high contrast layout");
            screenshot(contrast.window(), root / L"system-palette-source.bmp");
            DestroyWindow(contrast.window());
            pump();
        }
        std::puts("Native process, recovery and localized/system-palette page captures passed");
        CoUninitialize();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
