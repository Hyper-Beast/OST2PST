#pragma once

#include <filesystem>
#include <random>
#include <stdexcept>

#include "test_support.h"

namespace ost2pst::test {

// Concurrent test executables can use the same fixture names. Only write inside a
// directory this process created, and never remove unrelated or retained files.
inline std::filesystem::path temp_path(const char* name) {
    struct Directory {
        std::filesystem::path path;
        Directory() {
            const auto base = std::filesystem::temp_directory_path();
            std::random_device random;
            for (int i = 0; i < 32; ++i) {
                path = base / ("ost2pst-test-" + std::to_string(random()));
                if (std::filesystem::create_directory(path))
                    return;
            }
            throw std::runtime_error("Cannot reserve a test directory");
        }
        ~Directory() {
            std::error_code ignored;
            if (!std::filesystem::remove(path, ignored) && keep_candidate())
                std::fprintf(stderr, "Test candidates retained in %ls\n", path.wstring().c_str());
        }
    };
    static const Directory directory;
    return directory.path / name;
}

} // namespace ost2pst::test
