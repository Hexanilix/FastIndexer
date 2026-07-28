#pragma once

#include <chrono>
#include <vector>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <regex>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <fstream>

#include "Impl.hpp"

using namespace fidx;
using namespace std;
namespace fs = std::filesystem;

struct IndxItRecord {
    IndexIterator* it;
    std::string path;

    IndxItRecord(IndexIterator* it, std::string path)
        : it(it), path(std::move(path)) {
    }
};

inline static bool endsWith(const char* str, size_t str_len, const char* end, size_t end_len) {
    if (str_len < end_len) return false;

    size_t off = str_len - end_len;
    for (size_t i = 0; i < end_len; i++) {
        if (str[off + i] != end[i]) {
            return false;
        }
    }

    return true;
}

static inline long long lastIndexOf(const char* str, long long str_len, char c) {
    for (long long i = str_len - 1; i >= 0; i--)
        if (str[i] == c) return i;
    return -1;
}

static std::vector<IndxItRecord*> getIterators(const char* source, bool chunk_file = true) {
    std::vector<IndxItRecord*> its;

    size_t fl = std::strlen(source);
    if (fl == 0) {
        throw std::runtime_error("Invalid source path");
    }

    long long slash_last_index = lastIndexOf(source, fl, '\\');
    if (slash_last_index == -1) lastIndexOf(source, fl, '/');

    const bool last_is_slash = slash_last_index != -1 && slash_last_index == fl - 1;
    const bool all = slash_last_index == -1 ? (fl > 0 && source[0] == '*') : (slash_last_index + 1 < fl && source[slash_last_index + 1] == '*');
    bool all_files = all && (source[fl - 1] == 'a');

    if (last_is_slash || all) {
        std::string dir;

        if (all && fl <= 2) dir = ".";
        else dir.assign(source, all ? fl - (all_files ? 2 : 1) : fl);

        for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
            std::string path = e.path().string();

            if (e.is_regular_file() && (all_files || endsWith(path.c_str(), path.size(), ".index", 6))) {
                std::ifstream* in = new std::ifstream(e.path(), std::ios::binary);

                if (!in->good() || !in->is_open() || in->fail()) {
                    std::cout << "Failed to open " << e.path() << '\n';
                }

                IndexIterator* it = new IndexIterator(in, chunk_file);
                IndxItRecord* r = new IndxItRecord(it, path);
                its.push_back(r);
            }
        }
    }
    else {
        its.push_back(new IndxItRecord(new IndexIterator(source, chunk_file), source));
    }

    return its;
}

// SEARCH
void searchIndex(const char* pattern, Options options) {

    size_t matches = 0;
    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    const size_t ssize = strlen(pattern);
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        if (options.search_whole_path) while (it->next()) {
            if (find(it->full_path, it->pathl, pattern, ssize) != -1) {
                matches++;
                it->printF();
            }
        }
        else while (it->next()) {
            if (find(it->file_name, it->filel, pattern, ssize) != -1) {
                matches++;
                it->printF();
            }
        }
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }

    std::cout << "Found " << matches << " matches in " << its.size() << (its.size() == 1 ? " file" : " files") << '\n';
}

void searchIndexRegex(const char* regex, Options options) {

    std::regex regex_obj = std::regex(regex);

    size_t matches = 0;
    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        if (options.search_whole_path) while (it->next()) {
            if (std::regex_search(it->full_path, regex_obj)) {
                matches++;
                it->printF();
            }
        }
        else while (it->next()) {
            if (std::regex_search(it->file_name, regex_obj)) {
                matches++;
                it->printF();
            }
        }
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }

    std::cout << "Found " << matches << " matches in " << its.size() << (its.size() == 1 ? " file" : " files") << '\n';
}

void countFiles(fidx::Options options) {

    size_t file_count = 0;
    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        while (it->next())
            file_count++;
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }
    
    std::cout << "Counted " << file_count << " files in " << its.size() << (its.size() == 1 ? " file" : " files") << '\n';
}

void probeHeader(fidx::Options options) {

    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;

        std::cout << r->path << ":\n"
            << "Flags: " << static_cast<int>(it->flags) << " |";
        if (it->hasFlag(IndexFlag::FILESIZE))           std::cout << " FILESIZE";
        if (it->hasFlag(IndexFlag::FILE_CD))            std::cout << " DATE_OC";
        if (it->hasFlag(IndexFlag::PATH_OPTIMISATION))  std::cout << " PATH_OPTIMISATION";
        if (it->hasFlag(IndexFlag::SIZE_OPTIMISATION))  std::cout << " SIZE_OPTIMISATION";

        std::cout << "\nSize ";
        if (it->total_size > 1000) {
            if (it->total_size > 1000000000) std::cout << (std::ceil(((((double)it->total_size) / 1000000000) * 100)) / 100) << " GB ";
            else if (it->total_size > 1000000) std::cout << (std::ceil(((((double)it->total_size) / 1000000) * 100)) / 100) << " MB";
            else std::cout << (std::ceil(((((double)it->total_size) / 1000) * 100)) / 100) << " KB";
            std::cout << " (" << it->total_size << " bytes)";
        } else std::cout << it->total_size << " Bytes";
        std::cout << "\n\n";
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }

}

static void getFSize(const fs::directory_entry dir, size_t* size) {
    try {
        fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied), end;
        std::error_code ec;
        while (it != end) {
            fs::directory_entry entry;
            try {
                entry = *it;
                if (entry.is_symlink() || entry.is_other()) {
                    it.increment(ec);
                    continue;
                }
                if (entry.is_regular_file()) *size += entry.file_size();
                else if (entry.is_directory()) getFSize(entry, size);
                ec.clear();  // reset error before increment
                it.increment(ec);  // safely move to next entry, even if current path is missing
                if (ec) {
                    std::cerr << "Skipping entry due to error: " << ec.message() << '\n';
                    ec.clear();
                }
            }
            catch (const std::exception& e) {
                std::cerr << "Error @ " << entry.path().string() << ": " << e.what() << '\n';
                ec.clear();
                it.increment(ec);
            }
        }
    }
    catch (const std::exception&) {
        std::cerr << "Failed to open dir: " << dir << '\n';
    }
}//
//    return 0;
//}
