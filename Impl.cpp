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
#include <cmath>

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

static std::vector<IndxItRecord*> getIterators(const char* source, bool chunk_file = true) {
    std::vector<IndxItRecord*> its;

    if (!source) throw std::runtime_error("Invalid source path");
    size_t fl = std::strlen(source);
    if (fl == 0) {
        throw std::runtime_error("Invalid source path");
    }

    std::size_t slash_last_index = std::string::npos;
    for (std::size_t index = fl; index > 0; --index) {
        if (source[index - 1] == '/' || source[index - 1] == '\\') { slash_last_index = index - 1; break; }
    }

    const bool last_is_slash = slash_last_index != std::string::npos && slash_last_index == fl - 1;
    const bool all = slash_last_index == std::string::npos ? (fl > 0 && source[0] == '*') : (slash_last_index + 1 < fl && source[slash_last_index + 1] == '*');
    bool all_files = all && (source[fl - 1] == 'a');

    if (last_is_slash || all) {
        std::string dir;

        if (all && fl <= 2) dir = ".";
        else dir.assign(source, all ? fl - (all_files ? 2 : 1) : fl);

        std::error_code ec;
        for (fs::directory_iterator it(pathFromUtf8(dir), fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { std::cerr << "Skipping entry due to error: " << ec.message() << '\n'; ec.clear(); continue; }
            const auto& entry = *it;
            const std::string path = pathToUtf8(entry.path());
            if (!entry.is_regular_file(ec) || (!all_files && !endsWith(path.c_str(), path.size(), ".index", 6))) continue;
            auto* input = new std::ifstream(entry.path(), std::ios::binary);
            if (!*input) { std::cerr << "Failed to open " << path << '\n'; delete input; continue; }
            its.push_back(new IndxItRecord(new IndexIterator(input, chunk_file), path));
        }
    }
    else {
        its.push_back(new IndxItRecord(new IndexIterator(source, chunk_file), source));
    }

    return its;
}

inline void dispose(std::vector<IndxItRecord*> records) {
    for (IndxItRecord* r : records) {
        delete r->it;
        delete r;
    }
}

// SEARCH
template <bool WholePath, bool Regex>
static size_t searchAll(
    const std::vector<IndxItRecord*>& its,
    const char* pattern,
    std::size_t ssize,
    const std::regex& regex_obj,
    const char* working_directory,
    std::size_t wdlen,
    bool case_sensitive
) {
    std::size_t matches = 0;

    const bool wd = working_directory != nullptr;

    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        if (wd) it->skipToFolder(working_directory);

        while (it->next(wd)) {

            if (working_directory != nullptr &&
                fidx::find(it->file().folder, working_directory, wdlen) != 0) {
                return matches;
            }

            bool found;
            if constexpr (Regex) {
                if constexpr (WholePath)
                    found = std::regex_search(it->file().path->src(), it->file().path->last(), regex_obj);
                else
                    found = std::regex_search(it->file().path->src(), it->file().path->last(), regex_obj);
            }
            else {
                found = WholePath
                    ? (fidx::find(it->file().path, pattern, ssize) != -1, case_sensitive)
                    : (fidx::find(it->file().name, pattern, ssize) != -1, case_sensitive);
            }

            if (found) {
                matches++;
                it->file().printF();
            }
        }
    }

    return matches;
}

void searchIndex(const char* provided_pattern, Options options) {
    // Determine if regex mode is enabled (pattern starts with '>')
    size_t ssize;
    if (provided_pattern == nullptr || (ssize = strlen(provided_pattern)) == 0) {
        throw new std::runtime_error("Invalid pattern");
    }

    const char* pattern = provided_pattern;
    bool is_regex = false;

    if (provided_pattern[0] == '>') {
        pattern = &provided_pattern[1];
        is_regex = true;
    }

    std::vector<IndxItRecord*> its = getIterators(options.getInput());

    // Create regex object only if needed
    std::regex regex_obj;
    if (is_regex) {
        regex_obj = std::regex(pattern);
    }

    const char* working_directory = options.index_directory;
    const size_t wdlen = working_directory == nullptr ? 0 : strlen(working_directory);
    const bool cs = options.case_sensitive;

    // Dispatch once - compiler generates 4 fully specialized, branch-free loops
    size_t matches;
    if (options.search_whole_path) {
        matches = is_regex
            ? searchAll<true, true>(its, pattern, ssize, regex_obj, working_directory, wdlen, cs)
            : searchAll<true, false>(its, pattern, ssize, regex_obj, working_directory, wdlen, cs);
    }
    else {
        matches = is_regex
            ? searchAll<false, true>(its, pattern, ssize, regex_obj, working_directory, wdlen, cs)
            : searchAll<false, false>(its, pattern, ssize, regex_obj, working_directory, wdlen, cs);
    }

    dispose(its);

    std::cout << "Found " << matches << " match" << (matches == 1 ? "" : "es") << " accross " << its.size()
        << (its.size() == 1 ? " file" : " files") << '\n';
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

void countFolders(fidx::Options options) {

    size_t folder_count = 0;
    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        while (it->nextFolder())
            folder_count++;
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }
    
    std::cout << "Counted " << folder_count << " folders in " << its.size() << (its.size() == 1 ? " file" : " files") << '\n';
}

void probeHeader(fidx::Options options) {

    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;

        std::cout << r->path << ":\n"
            << "Flags: " << static_cast<int>(it->getFlags()) << " |";
        if (it->hasFlag(IndexFlag::FILESIZE))           std::cout << " FILESIZE";
        if (it->hasFlag(IndexFlag::FILE_CD))            std::cout << " DATE_OC";
        if (it->hasFlag(IndexFlag::PATH_OPTIMISATION))  std::cout << " PATH_OPTIMISATION";
        if (it->hasFlag(IndexFlag::SIZE_OPTIMISATION))  std::cout << " SIZE_OPTIMISATION";

        std::size_t size = it->getIndexFileSize();

        std::cout << "\nSize ";
        if (size > 1000) {
            if (size > 1000000000) std::cout << (std::ceil(((((double)size) / 1000000000) * 100)) / 100) << " GB ";
            else if (size > 1000000) std::cout << (std::ceil(((((double)size) / 1000000) * 100)) / 100) << " MB";
            else std::cout << (std::ceil(((((double)it->getIndexFileSize()) / 1000) * 100)) / 100) << " KB";
            std::cout << " (" << size << " bytes)";
        } else std::cout << size << " Bytes";
        std::cout << "\n\n";
    }

    for (IndxItRecord* r : its) {
        delete r->it;
        delete r;
    }

}

void findDuplicatesInOf(std::vector<IndxItRecord*> its, const char* file) {

    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        it->setPos(0);
        while (it->next()) {
            //if () {

            //}
        }
    }

}

void findDuplicates(fidx::Options options) {

    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        while (it->next()) {
            size_t pos = it->currentPos();
            char* file_name = it->file().name->copy();
            findDuplicatesInOf(its, file_name);
            it->setPos(pos);
        }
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
}