#include "ost2pst/util/directory_pin.h"
#include "ost2pst/util/windows_filename.h"

#include <algorithm>
#include <filesystem>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace ost2pst::util {
namespace {
DataError bad_path(const char* field) {
    return make_error(ErrorKind::kBadField, field, 0, 0, "invalid output or work path");
}
#ifdef _WIN32
// Only allow filesystem paths in the extended Win32 namespace.
bool disk_path(std::wstring_view path) {
    if (path.starts_with(L"\\\\.\\") || path.starts_with(L"\\??\\")) return false;
    if (!path.starts_with(L"\\\\?\\")) return true;
    path.remove_prefix(4);
    if (path.size() > 4 && _wcsnicmp(path.data(), L"UNC\\", 4) == 0)
        return path[4] != L'\\' && path.find(L'\\', 4) != path.npos;
    return path.size() >= 3 && path[1] == L':' && path[2] == L'\\' &&
           ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z'));
}
DataError io(const char* field) {
    return make_error(ErrorKind::kIo, field, 0, GetLastError(), "Windows path operation failed");
}
#else
DataError unsupported() {
    return make_error(ErrorKind::kUnsupported, "DirectoryPin.platform", 0);
}
#endif
} // namespace

DirectoryPin::DirectoryPin(DirectoryPin&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)), path_(std::move(other.path_)),
      identity_(other.identity_) {}
DirectoryPin& DirectoryPin::operator=(DirectoryPin&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = std::exchange(other.handle_, nullptr);
        path_ = std::move(other.path_);
        identity_ = other.identity_;
    }
    return *this;
}
DirectoryPin::~DirectoryPin() {
    close();
}
void DirectoryPin::close() {
#ifdef _WIN32
    if (handle_)
        CloseHandle(handle_);
#endif
    handle_ = nullptr;
}

Result<DirectoryPin> DirectoryPin::open(const std::wstring& path, bool resolve_link) {
#ifdef _WIN32
    std::wstring native = path;
    std::replace(native.begin(), native.end(), L'/', L'\\');
    if (native.find(L'\0') != native.npos || !disk_path(native))
        return bad_path("DirectoryPin.path");
    if (native.size() >= MAX_PATH && !native.starts_with(L"\\\\?\\")) {
        std::error_code error;
        auto full = std::filesystem::absolute(native, error).lexically_normal().wstring();
        if (error || !disk_path(full)) return bad_path("DirectoryPin.path");
        native = full.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + full.substr(2)
                                           : L"\\\\?\\" + full;
        if (!disk_path(native)) return bad_path("DirectoryPin.path");
    }
    const DWORD flags =
        FILE_FLAG_BACKUP_SEMANTICS | (resolve_link ? 0 : FILE_FLAG_OPEN_REPARSE_POINT);
    HANDLE handle =
        CreateFileW(native.c_str(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                    OPEN_EXISTING, flags, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return io("DirectoryPin.open");
    DirectoryPin result;
    result.handle_ = handle;
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info))
        return io("DirectoryPin.identity");
    if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return bad_path("DirectoryPin.type");
    result.identity_ =
        FileIdentity{info.dwVolumeSerialNumber,
                     (uint64_t{info.nFileIndexHigh} << 32) | info.nFileIndexLow, 0, 0};
    const DWORD needed = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED);
    if (needed == 0)
        return io("DirectoryPin.path");
    std::vector<wchar_t> buffer(static_cast<size_t>(needed) + 1);
    const DWORD length = GetFinalPathNameByHandleW(
        handle, buffer.data(), static_cast<DWORD>(buffer.size()), FILE_NAME_NORMALIZED);
    if (length == 0 || length >= buffer.size())
        return io("DirectoryPin.path");
    result.path_.assign(buffer.data(), length);
    return result;
#else
    (void)path;
    (void)resolve_link;
    return unsupported();
#endif
}

Result<DirectoryPin> DirectoryPin::create_new(const std::wstring& path) {
#ifdef _WIN32
    if (!CreateDirectoryW(path.c_str(), nullptr))
        return io("DirectoryPin.create");
    // Leave failed initialization evidence in place; never delete an unverified directory.
    return open(path);
#else
    (void)path;
    return unsupported();
#endif
}

Status require_absent(const std::wstring& path) {
#ifdef _WIN32
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        return make_error(ErrorKind::kIo, "output.exists", 0, ERROR_ALREADY_EXISTS,
                          "output artifact exists");
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        return {};
    return io("output.inspect");
#else
    (void)path;
    return unsupported();
#endif
}

Result<OutputLocation> output_location(const std::wstring& output) {
#ifdef _WIN32
    if (output.empty() || output.find(L'\0') != std::wstring::npos)
        return bad_path("output.path");
    // MSVC absolute() applies Win32 normalization, including stripping a terminal dot/space.
    // Validate the caller's leaf first so an invalid name cannot become a different output.
    const std::filesystem::path requested(output);
    const std::wstring leaf = requested.filename().wstring();
    if (leaf.empty() || leaf.back() == L'.' || leaf.back() == L' ' ||
        leaf.find_first_of(L":<>\"/\\|?*") != std::wstring::npos ||
        std::any_of(leaf.begin(), leaf.end(), [](wchar_t c) { return c < 32 || c == 127; }))
        return bad_path("output.filename");
    std::error_code error;
    auto absolute = std::filesystem::absolute(requested, error);
    if (error)
        return make_error(ErrorKind::kIo, "output.absolute", 0, error.value(), error.message());
    if (windows_device_name(leaf))
        return bad_path("output.filename");
    auto directory = absolute.parent_path().wstring();
    // MSVC treats the drive in an extended path as a component. For a file
    // directly under a drive root, parent_path() therefore drops the required
    // separator after the colon. Preserve it only for an absolute disk path.
    const auto& native = absolute.native();
    if (directory.size() == 6 && directory.starts_with(L"\\\\?\\") &&
        native.size() > 6 && native[6] == L'\\' && disk_path(native))
        directory.push_back(L'\\');
    auto parent = DirectoryPin::open(directory, true);
    if (!parent.ok())
        return parent.error();
    OutputLocation result;
    result.parent = parent.take();
    result.path = (std::filesystem::path(result.parent.path()) / leaf).wstring();
    const int count =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, result.path.data(),
                            static_cast<int>(result.path.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0)
        return io("output.utf8");
    result.binding.resize(count);
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, result.path.data(),
                            static_cast<int>(result.path.size()), result.binding.data(), count,
                            nullptr, nullptr) != count)
        return io("output.utf8");
    return result;
#else
    (void)output;
    return unsupported();
#endif
}
} // namespace ost2pst::util
