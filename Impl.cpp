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

inline static bool endsWith(const char* str, u64 str_len, const char* end, u64 end_len) {
    if (str_len < end_len) return false;

    u64 off = str_len - end_len;
    for (u64 i = 0; i < end_len; i++) {
        if (str[off + i] != end[i]) {
            return false;
        }
    }

    return true;
}

static std::vector<IndxItRecord*> getIterators(const char* source, bool chunk_file = true) {
    std::vector<IndxItRecord*> its;

    if (!source) throw std::runtime_error("Invalid source path");
    const u64 fl = std::strlen(source);
    if (fl == 0) {
        throw std::runtime_error("Invalid source path");
    }

    u64 slash_last_index = std::string::npos;
    for (u64 index = fl; index > 0; --index) {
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

inline void dispose(const std::vector<IndxItRecord*>& records) {
    for (const IndxItRecord* r : records) {
        delete r->it;
        delete r;
    }
}

// SEARCH
template <bool WholePath, bool Regex>
static u64 searchAll(
    const Options &options,
    const std::vector<IndxItRecord*>& its,
    const char* pattern,
    const u64 ssize,
    const std::regex& regex_obj,
    const u64 wdlen,
    ostream& out
) {
    u64 matches = 0;

    const bool search_in_target_dir = options.index_directory != nullptr;

    for (const IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        if (search_in_target_dir) it->skipToFolder(options.index_directory);

        while (it->next(search_in_target_dir)) {

            if (search_in_target_dir &&
                fidx::find(it->file().folder, options.index_directory, wdlen) != 0) {
                return matches;
            }

            if (Regex
                ? std::regex_search(
                    WholePath ? it->file().path->src() : it->file().name->src(),
                    WholePath ? it->file().path->last() : it->file().name->last(),
                    regex_obj)
                : fidx::find(WholePath ? it->file().path : it->file().name, pattern, ssize) != - 1
            ) {
                if (options.limit >= 0 && matches >= static_cast<u64>(options.limit))
                    return matches;

                matches++;
                it->file().printF(&options, out);
            }
        }
    }

    return matches;
}

void searchIndex(const char* provided_pattern, const Options &options) {
    // Determine if regex mode is enabled (pattern starts with '>')
    u64 ssize;
    if (provided_pattern == nullptr || (ssize = strlen(provided_pattern)) == 0) {
        throw std::runtime_error("Invalid pattern");
    }

    std::ofstream file_out;
    std::ostream& out = options.output != nullptr
        ? static_cast<std::ostream&>(file_out)
        : std::cout;

    if (options.output != nullptr) {
        file_out.open(options.output);
        if (!file_out) {
            throw std::runtime_error("Cannot open output file");
        }
    }

    const char* pattern = provided_pattern;
    bool is_regex = false;

    if (provided_pattern[0] == '>') {
        pattern = &provided_pattern[1];
        ssize--;
        is_regex = true;
    }

    const std::vector<IndxItRecord*> its = getIterators(options.getInput());

    // Create regex object only if needed
    std::regex regex_obj;
    if (is_regex) {
        regex_obj = std::regex(pattern);
    }

    const u64 wd_path_len = options.index_directory == nullptr ? 0 : strlen(options.index_directory);

    // Dispatch once - compiler generates 4 fully specialized, branch-free loops
    u64 matches;
    if (options.search_whole_path) {
        matches = is_regex
            ? searchAll<true, true>(options, its, pattern, ssize, regex_obj, wd_path_len, out)
            : searchAll<true, false>(options, its, pattern, ssize, regex_obj, wd_path_len, out);
    }
    else {
        matches = is_regex
            ? searchAll<false, true>(options, its, pattern, ssize, regex_obj, wd_path_len, out)
            : searchAll<false, false>(options, its, pattern, ssize, regex_obj, wd_path_len, out);
    }

    dispose(its);

    std::cout << "Found " << matches << " match" << (matches == 1 ? "" : "es") << " across " << its.size()
        << (its.size() == 1 ? " file" : " files") << '\n';
}

void countFiles(const Options &options) {

    u64 file_count = 0;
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

void countFolders(const Options &options) {

    u64 folder_count = 0;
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

void displayInformation(const IndexIterator* it) {
    std::cout << "Flags: " << static_cast<int>(it->getFlags()) << " |";
    if (it->hasFlag(IndexFlag::FILESIZE))           std::cout << " FILESIZE";
    if (it->hasFlag(IndexFlag::FILE_CD))            std::cout << " DATE_OC";
    if (it->hasFlag(IndexFlag::PATH_OPTIMISATION))  std::cout << " PATH_OPTIMISATION";
    if (it->hasFlag(IndexFlag::SIZE_OPTIMISATION))  std::cout << " SIZE_OPTIMISATION";

    u64 size = it->getIndexFileSize();

    std::cout << "\nSize ";
    if (size > 1000) {
        if (size > 1000000000) std::cout << (std::ceil(((((double)size) / 1000000000) * 100)) / 100) << " GB ";
        else if (size > 1000000) std::cout << (std::ceil(((((double)size) / 1000000) * 100)) / 100) << " MB";
        else std::cout << (std::ceil(((static_cast<double>(it->getIndexFileSize()) / 1000) * 100)) / 100) << " KB";
        std::cout << " (" << size << " bytes)";
    } else std::cout << size << " Bytes";
    std::cout << "\n\n";
}

void probeHeader(const Options &options) {

    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (const IndxItRecord* r : its) {
        std::cout << r->path << ":\n";
        displayInformation(r->it);
    }

    dispose(its);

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

void findDuplicates(const Options &options) {

    std::vector<IndxItRecord*> its = getIterators(options.getInput());
    for (IndxItRecord* r : its) {
        IndexIterator* it = r->it;
        while (it->next()) {
            u64 pos = it->currentPos();
            char* file_name = it->file().name->copy();
            findDuplicatesInOf(its, file_name);
            it->setPos(pos);
        }
    }

}

static void getFSize(const fs::directory_entry dir, u64* size) {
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