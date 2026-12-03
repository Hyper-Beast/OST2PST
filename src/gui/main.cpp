#define NOMINMAX
// Windows extension headers require the base Windows types before include sorting.
// clang-format off
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
// clang-format on

#include "../cli/converter.h"
#include "wizard.h"

int wmain(int argc, wchar_t** argv) {
    if (argc > 1)
        return ost2pst::cli::run_converter(argc, argv);
    // Older Windows versions may allocate a console on Explorer launch. The wizard needs none.
    FreeConsole();
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    GetStartupInfoW(&startup);
    const int show = (startup.dwFlags & STARTF_USESHOWWINDOW) ? startup.wShowWindow : SW_SHOWNORMAL;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(com))
        return 1;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    int code = 1;
    {
        ost2pst::gui::Wizard wizard;
        if (wizard.create(GetModuleHandleW(nullptr), show)) {
            MSG message{};
            int result;
            while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
                if (message.message == WM_KEYDOWN &&
                    message.hwnd == GetDlgItem(wizard.window(), ost2pst::gui::kMore) &&
                    (message.wParam == VK_RETURN || message.wParam == VK_DOWN)) {
                    SendMessageW(message.hwnd, BM_CLICK, 0, 0);
                    continue;
                }
                if (message.message == WM_KEYDOWN && message.wParam == VK_RETURN &&
                    (message.hwnd == GetDlgItem(wizard.window(), ost2pst::gui::kPath) ||
                     message.hwnd == wizard.window())) {
                    const auto action = LOWORD(SendMessageW(wizard.window(), DM_GETDEFID, 0, 0));
                    SendMessageW(wizard.window(), WM_COMMAND, action, 0);
                    continue;
                }
                if (!IsDialogMessageW(wizard.window(), &message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            code = result == -1 ? 1 : static_cast<int>(message.wParam);
        }
    }
    CoUninitialize();
    return code;
}
