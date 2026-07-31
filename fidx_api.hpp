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

namespace fidx {

inline constexpr std::size_t DEFAULT_CHUNK_SIZE = 16777216;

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
    bool search_whole_path = false;
    bool flag_filesize = true;
    bool flag_file_cd = true;
    bool flag_path_op = true;
    bool flag_size_op = true;
    bool yes = false;

    const char* getInput() const { return input == nullptr ? file : input; }
    const char* getOutput() const { return output == nullptr ? file : output; }
    std::uint8_t buildIndexFlags() const {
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
inline std::filesystem::path pathFromUtf8(std::string_view value) {
    return std::filesystem::path(std::string(value));
}

char* getBytes(const char* file, char* buffer, long long buffer_size, long long* size);
#ifdef _WIN32
char* getBytes(const wchar_t* file, char* buffer, long long buffer_size, long long* size);
#endif

std::size_t setFolder(char* dest, char* buffer, long long size, long long& i);

struct IndexedFile { const char* path; const char* name; std::size_t size; };

struct IndexIterator {
    std::ifstream* file_stream = nullptr;
    char* buffer = nullptr;
    char* folder = new char[512];
    char* file_name = new char[512];
    char* full_path = new char[1024];
    std::size_t i = 0, chunk_size = DEFAULT_CHUNK_SIZE, offset = 0, total_size = 0,
        size = 0,foldl = 0, filel = 0, pathl = 0, file_size = 0, lastn = 0;
    unsigned char flags = 0;
    bool read_in_chunks = true;
    bool in_new_folder = false;

    IndexIterator(std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : chunk_size(chunk_size ? chunk_size : DEFAULT_CHUNK_SIZE) {}
    explicit IndexIterator(const char* file, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(pathFromUtf8(file ? file : ""), std::ios::binary), true, chunk_size) {}
    explicit IndexIterator(std::string file, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(file.c_str(), chunk_size) {}
    explicit IndexIterator(std::filesystem::path file, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
    IndexIterator(const char* file, bool chunks, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(pathFromUtf8(file ? file : ""), std::ios::binary), chunks, chunk_size) {}
#ifdef _WIN32
    explicit IndexIterator(const wchar_t* file, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(std::filesystem::path(file ? file : L""), chunk_size) {}
    IndexIterator(const wchar_t* file, bool chunks, std::size_t chunk_size = DEFAULT_CHUNK_SIZE)
        : IndexIterator(new std::ifstream(std::filesystem::path(file ? file : L""), std::ios::binary), chunks, chunk_size) {}
#endif
    IndexIterator(std::ifstream* stream, bool chunks, std::size_t chunk_size = DEFAULT_CHUNK_SIZE) {
        open(stream, chunks, chunk_size);
    }
    IndexIterator(const IndexIterator&) = delete;
    IndexIterator& operator=(const IndexIterator&) = delete;
    ~IndexIterator();

    void open(std::ifstream* stream, bool chunks, std::size_t chunk_size = DEFAULT_CHUNK_SIZE);
    bool eof() const { return i >= size; }
    bool hasFlag(IndexFlag flag) const { return (flags & flag) != 0; }
    void printF() const;
    bool next(bool return_on_new_folder = false);
    bool skipToFolder(const char* fold);
    char* fileNameCopy() const;
    std::size_t currentPos();
    void setPos(std::size_t i);

private:
    std::size_t scanField(char* dest);
    bool readChunk(std::size_t cursor, std::size_t len = 0);
    bool ensureChunk(std::size_t len = 0);

};

    void indexFolder(const char* path, Options options, bool append = false);

}