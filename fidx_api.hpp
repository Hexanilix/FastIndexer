#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using i8 = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

namespace fidx {

inline constexpr u64 DEFAULT_CHUNK_SIZE = 16777216;

enum IndexFlag : std::uint8_t {
    FILESIZE = 0b0000001,
    FILE_CD = 0b0000010,
    PATH_OPTIMISATION = 0b0000100,
    SIZE_OPTIMISATION = 0b0001000
};

struct Options {
    const char* work_dir = "";
    const char* file = nullptr;
    const char* input = nullptr;
    const char* output = nullptr;
    const char* index_directory = nullptr;
    i64 limit = -1;
    bool print_options = false;
    bool search_whole_path = false;
    bool case_sensitive = false;
    bool flag_filesize = true;
    bool flag_file_cd = true;
    bool flag_path_op = true;
    bool flag_size_op = true;
    bool yes = false;

    [[nodiscard]] const char* getInput() const { return input == nullptr ? file : input; }
    [[nodiscard]] const char* getOutput() const { return output == nullptr ? file : output; }
    [[nodiscard]] std::uint8_t buildIndexFlags() const {
        std::uint8_t result = 0;
        if (flag_filesize) result |= FILESIZE;
        if (flag_file_cd) result |= FILE_CD;
        if (flag_path_op) result |= PATH_OPTIMISATION;
        if (flag_size_op) result |= SIZE_OPTIMISATION;
        return result;
    }
};

// UTF-8 is the index and CLI text encoding. The wchar_t overload is retained
// for source compatibility; its implementation is portable and has no Win32 dependency.
char* wstr2c(const std::wstring& value, char* buffer);
std::string pathToUtf8(const std::filesystem::path& path);
inline std::filesystem::path pathFromUtf8(const std::string_view value) {
    return std::filesystem::path(std::string(value));
}

char* getBytes(const char* file, char* buffer, long long buffer_size, long long* size);
#ifdef _WIN32
char* getBytes(const wchar_t* file, char* buffer, long long buffer_size, long long* size);
#endif

struct CharArray {
private:
    char* _src = nullptr; u64 _size = 0, _str_size = 0;

public:

    CharArray() = default;
    explicit CharArray(const u64 size) { resize(size); }

    CharArray(const CharArray&) = delete;
    CharArray& operator=(const CharArray&) = delete;
    CharArray(CharArray&&) noexcept = default; // or hand-write as above
    CharArray& operator=(CharArray&&) noexcept = default;

    ~CharArray() {
        delete[] _src;
    }

    void resize(u64 size, bool copy = false) {
        delete[] _src;
        this->_src = new char[this->_size = size];
    }

    void ensure(u64 len) {
        if (_size < len)
            resize(std::max(_size * 2, len));
    }

    void set(char* src, u64 len) {
        ensure(len + 1);
        std::memcpy(this->_src, src, len);
        this->_src[len] = '\0';
        this->_str_size = len;
    }

    void setFoldNName(CharArray* fold, CharArray* name) {
        const u64 len = fold->_str_size + name->_str_size + 1;
        ensure(len + 1);
        std::memcpy(this->_src, fold->_src, fold->_str_size);
        this->_src[fold->_str_size] = '\\';
        std::memcpy(this->_src + fold->_str_size + 1, name->_src, name->_str_size);
        this->_src[len] = '\0';
        _str_size = len;
    }

    void copy(char* dest, u64 size = -1) const {
        std::memcpy(dest, _src, size == static_cast<u64>(-1) ? _size : size);
    }

    [[nodiscard]] char* copy() const {
        const auto arr = new char[_size];
        std::memcpy(arr, _src, _size);
        return arr;
    }

    [[nodiscard]] const char* src() const { return this->_src; }
    [[nodiscard]] u64 size() const { return this->_size; }
    [[nodiscard]] u64 strlen() const { return this->_str_size; }
    [[nodiscard]] const char* last() const { return static_cast<const char*>(this->_src + _size); }

};

struct IndexFile {

    CharArray* folder = new CharArray(512);
    CharArray* name = new CharArray(512);
    CharArray* path = new CharArray(1024);
    u64 size = 0;

    ~IndexFile() {
        delete folder;
        delete name;
        delete path;
    }

    void printF(const Options *options = nullptr, std::ostream &out = std::cout) const;

};

struct IndexIterator {

private:
    std::ifstream* file_stream = nullptr;
    IndexFile* _file = new IndexFile();
    char* buffer = nullptr;
    u64 i = 0, chunk_size = DEFAULT_CHUNK_SIZE, offset = 0, total_size = 0,
        size = 0, lastn = 0;
    unsigned char flags = 0;
    bool read_in_chunks = true;
    bool in_new_folder = false;

public:
    explicit IndexIterator(u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : chunk_size(chunk_size ? chunk_size : DEFAULT_CHUNK_SIZE) {}
    explicit IndexIterator(const char* file, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(pathFromUtf8(file ? file : ""), std::ios::binary), true, chunk_size) {}
    explicit IndexIterator(const std::string& file, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(file.c_str(), chunk_size) {}
    explicit IndexIterator(const std::filesystem::path& file, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
    IndexIterator(const char* file, bool chunks, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(pathFromUtf8(file ? file : ""), std::ios::binary), chunks, chunk_size) {}
#ifdef _WIN32
    explicit IndexIterator(const wchar_t* file, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(std::filesystem::path(file ? file : L""), chunk_size) {}
    IndexIterator(const wchar_t* file, bool chunks, u64 chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(std::filesystem::path(file ? file : L""), std::ios::binary), chunks, chunk_size) {}
#endif
    IndexIterator(std::ifstream* stream, bool chunks, u64 chunk_size = DEFAULT_CHUNK_SIZE) {
        open(stream, chunks, chunk_size);
    }
    IndexIterator(const IndexIterator&) = delete;
    IndexIterator& operator=(const IndexIterator&) = delete;
    ~IndexIterator() {
        delete file_stream;
        delete[] buffer;
        delete _file;
    }

    void open(std::ifstream* stream, bool chunks, u64 chunk_size = DEFAULT_CHUNK_SIZE);
    [[nodiscard]] bool eof() const { return i >= size; }

    [[nodiscard]] bool hasFlag(const IndexFlag flag) const { return (flags & flag) != 0; }

    bool next(bool return_on_new_folder = false);
    bool nextFolder();
    bool skipToFolder(const char* fold);

    [[nodiscard]] u64 currentPos() const;
    void setPos(u64 i);

    [[nodiscard]] unsigned char getFlags() const { return this->flags; }
    [[nodiscard]] u64 getIndexFileSize() const { return this->total_size; }

    [[nodiscard]] IndexFile& file() const { return *this->_file; }

private:

    bool scanField(CharArray* arr);
    bool readChunk(u64 cursor, u64 len = 0);
    bool ensureChunk(u64 len = 0);

};

    void indexFolder(const char* path, Options options, bool append = false);

    long long find(const char* haystack, u64 hay_size, const char* needle, u64 needle_size);
    long long find(CharArray* haystack, const char* needle, u64 needle_size);

}
