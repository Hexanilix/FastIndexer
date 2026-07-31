#include "fidx_api.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main() {
    const fs::path root = fs::temp_directory_path() / "fastindexer-portability-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "space dir" / "nested", ec);
    assert(!ec);
    { std::ofstream(root / "space dir" / "unicodé file.txt") << "data"; }
    { std::ofstream(root / "space dir" / "nested" / "second.bin", std::ios::binary) << "\0\x01\x02"; }
    fs::create_directory_symlink(root / "space dir", root / "link", ec);

    const fs::path index = root.parent_path() / "fastindexer-portability-test.index";
    fidx::Options options;
    const std::string root_utf8 = fidx::pathToUtf8(root);
    const std::string index_utf8 = fidx::pathToUtf8(index);
    options.output = index_utf8.c_str();
    fidx::indexFolder(root_utf8.c_str(), options);

    fidx::IndexIterator iterator(index, 7);
    std::size_t count = 0;
    while (iterator.next()) {
        ++count;
        assert(iterator.file_name != nullptr);
        assert(iterator.file_size <= 4);
    }
    assert(count == 2);
    fs::remove_all(root, ec);
    fs::remove(index, ec);
    return 0;
}
