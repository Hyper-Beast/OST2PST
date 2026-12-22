#pragma once
#include <string_view>

namespace ost2pst::util {
// Win32 matches device names before the first extension, ignoring trailing spaces.
inline bool windows_device_name(std::wstring_view leaf) {
    auto stem = leaf.substr(0, leaf.find(L'.'));
    while (!stem.empty() && stem.back() == L' ')
        stem.remove_suffix(1);
    if (stem.size() < 3 || stem.size() > 7)
        return false;
    wchar_t upper[7]{};
    for (size_t i = 0; i < stem.size(); ++i) {
        auto ch = stem[i];
        upper[i] = ch >= L'a' && ch <= L'z' ? wchar_t(ch - L'a' + L'A') : ch;
    }
    const std::wstring_view name(upper, stem.size());
    return name == L"CON" || name == L"PRN" || name == L"NUL" || name == L"AUX" ||
           name == L"CONIN$" || name == L"CONOUT$" ||
           (name.size() == 4 && (name.starts_with(L"COM") || name.starts_with(L"LPT")) &&
            std::wstring_view(L"0123456789¹²³").find(name.back()) != name.npos);
}
} // namespace ost2pst::util
