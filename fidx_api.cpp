#pragma once
#include <windows.h>
#include <string>
#include <thread>
#include <regex>
#include <bit>

#include "fidx_api.hpp"

namespace fs = std::filesystem;
namespace fidx {

    char* wstr2c(const std::wstring ws, char* buf) {
        int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
        WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, buf, len, nullptr, nullptr);
        return buf;
    }

    long long find(const char* haystack, const size_t hay_size, const char* needle, const size_t needle_size) {
        if (needle_size == 0 || needle_size > hay_size) return -1;

        size_t j = 0;
        for (size_t i = 0; i < hay_size; i++)
            if (haystack[i] == needle[j]) {
                ++j;
                if (j == needle_size)
                    return (i + 1) - needle_size;
            } else j = 0;

        return -1;
    }


    size_t setFolder(char* dest, char* buffer, long long size, long long& i) {
        long long j = i++;
        while (i < size && buffer[i] != '\n' && buffer[i] != '\r' && buffer[i] != '|') i++;
        if (i >= size) return 0;
        size_t len = i - j - 1;
        std::memcpy(dest, &buffer[j + 1], len);
        return len;
    }

    static void worker(std::ostream& out, const fs::directory_entry dir, uint8_t options, char* buf) {
        wstr2c(dir.path().wstring(), buf);
        out.put('|');
        out.write(buf, strlen(buf));
        out.put('\n');
        try {
            fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied), end;
            std::error_code ec;
            std::vector<fs::directory_entry> directories;
            while (it != end) {
                fs::directory_entry entry;
                try {
                    entry = *it;
                    if (entry._Is_symlink_or_junction()) {
                        it.increment(ec);
                        continue;
                    }
                    if (entry.is_regular_file()) {
                        wstr2c(entry.path().filename().wstring(), buf);
                        if (options & FILESIZE) {
                            size_t size = entry.file_size();
                            if (options & SIZE_OPTIMISATION) {
                                if (size == 0) out.put(0);
                                else {
                                    const uint8_t byte_count = (std::bit_width(size) + 7) / 8;
                                    out.put(byte_count);
                                    for (uint8_t i = 0; i < byte_count; ++i) {
                                        out.put(static_cast<char>((size >> (8 * i)) & 0xFF));
                                    }
                                }
                            }
                            else {
                                out.put((size >> 56) & 0xFF);
                                out.put((size >> 48) & 0xFF);
                                out.put((size >> 40) & 0xFF);
                                out.put((size >> 32) & 0xFF);
                                out.put((size >> 24) & 0xFF);
                                out.put((size >> 16) & 0xFF);
                                out.put((size >> 8) & 0xFF);
                                out.put(size & 0xFF);
                            }
                        }
                        out.write(buf, strlen(buf));
                        out.put('\n');
                    } else if (entry.is_directory())
                        directories.push_back(entry);
                    ec.clear();  // reset error before increment
                    it.increment(ec);  // safely move to next entry, even if current path is missing
                    if (ec) {
                        std::cerr << "Skipping entry due to error: " << ec.message() << '\n' << "Done? " << (it == end) << '\n';
                        ec.clear();
                    }
                } catch (const std::exception& e) {
                    std::cerr << "Error @ " << entry.path().string() << ": " << e.what() << '\n';
                    ec.clear();
                    it.increment(ec);
                }
            }
            for (const fs::directory_entry de : directories) worker(out, de, options, buf);
        } catch (const std::exception& e) {
            std::cerr << "Error during iteration: " << e.what() << '\n';
        }
    }

    void indexFolder(const char* path, Options options, bool append) {
        std::ofstream fout;
        std::ostream* outp = nullptr;

        if (!options.getOutput() || !strcmp(options.getOutput(), "cout")) {
            outp = &std::cout;
        }
        else {
            std::ios::openmode mode = std::ios::binary;

            if (append)
                mode |= std::ios::app;   // append to existing file
            else
                mode |= std::ios::trunc; // create/overwrite file

            fout.open(options.getOutput(), mode);
            fout.rdbuf()->pubsetbuf(new char[1 << 24], 1 << 24);

            if (!fout) {
                std::cerr << "Failed to open output file.\n";
                return;
            }

            outp = &fout;
        }

        char modif = options.buildIndexFlags();
        std::ostream& out = *outp;

        try {
            fs::directory_entry dir_entry(path);

            if (!append) out.put(modif);

            char buf[256]{};
            worker(out, dir_entry, modif, buf);

            if (!append) out.flush();
        }
        catch (const std::exception& e) {
            std::cerr << "Error during start: " << e.what() << '\n';
        }
    }

}
