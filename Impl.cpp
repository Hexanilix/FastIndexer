#pragma once

#include <windows.h>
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
}

static void copyIfMissing(const char* source, const char* indexes, const char* destination) {

    std::vector<IndexIterator*> its = {};
    if (indexes[strlen(indexes) - 1] == '*') {
        char* sub = new char[strlen(indexes)];
        memcpy(sub, indexes, strlen(indexes) - 1);
        sub[strlen(indexes) - 1] = '\0';
        for (const fs::directory_entry& e : fs::directory_iterator(sub))
            if (e.is_regular_file() && e.path().extension() == ".index")
                its.push_back(new IndexIterator(e.path().c_str(), false));
        delete[] sub;
    }

    size_t total = 0, init = 0;

    IndexIterator it(source);
    while (it.next()) {
        init++;
        bool copy = true;
        for (IndexIterator* iterator : its) {
            while ((*iterator).next()) {
                if ((*iterator).file_size == it.file_size) {
                    total++;
                    cout << "Found ";
                    cout.write(it.file_name, it.filel);
                    cout.put('\n');
                    copy = false;
                    goto pass_copy;
                }
            }
        }
        //cout << "Copying ";
        //cout.write(it.file, it.filel);
        //cout.put('\n');
        //if (fs::exists(it.path) &&
        //    fs::is_directory(destination))
        //{
        //    std::thread(
        //        [p = std::string(it.path),
        //        d = std::string(destination),
        //        f = std::string(it.file)]() noexcept  // noexcept optional, but signals intent
        //        {
        //            try {
        //                fs::path src(p);
        //                fs::path dstDir(d);
        //                fs::path dst = dstDir / f;

        //                // Make sure destination folder exists
        //                fs::create_directories(dstDir);

        //                // Attempt copy with skip_existing
        //                if (!fs::exists(dst))
        //                    fs::copy_file(
        //                        src, dst,
        //                        fs::copy_options::skip_existing
        //                    );
        //            } catch (const fs::filesystem_error& e) {
        //                std::cerr << "Copy error (" << e.code()
        //                    << "): " << e.what() << '\n';
        //            } catch (const std::exception& e) {
        //                std::cerr << "Unexpected error: " << e.what() << '\n';
        //            }
        //        }
        //    ).detach();
        //}

    pass_copy:;
    }

    for (IndexIterator* i : its) delete i;

    cout << total << "\\" << init << '\n';

}

static void removeDuplicates(const char* sources) {
    namespace fs = fs;
    std::vector<IndexIterator*> its;

    // Collect all .index files
    if (sources[strlen(sources) - 1] == '*') {
        char* sub = new char[strlen(sources)];
        memcpy(sub, sources, strlen(sources) - 1);
        sub[strlen(sources) - 1] = '\0';

        for (const fs::directory_entry& e : fs::directory_iterator(sub)) {
            if (e.is_regular_file() && e.path().extension() == ".index")
                its.push_back(new IndexIterator(e.path().c_str(), false));
        }

        delete[] sub;
    }

    std::unordered_map<std::string, size_t> seen; // key: filename, value: size
    std::vector<std::string> duplicates;

    for (IndexIterator* it : its) {
        while (it->next()) {
            std::string name(it->file_name, it->filel);
            size_t size = it->file_size;

            auto found = seen.find(name);
            if (found == seen.end()) {
                // First time seeing this file name
                seen[name] = size;
            }
            else if (found->second == size) {
                // Duplicate (same name, same size)
                std::cout << "Duplicate found: " << it->full_path << '\n';
                duplicates.push_back(std::string(it->full_path, it->pathl));
            }
        }
    }

    // Now delete duplicates
    for (const std::string& dup : duplicates) {
        try {
            fs::remove(dup);
            std::cout << "Removed: " << dup << '\n';
        }
        catch (const fs::filesystem_error& e) {
            std::cerr << "Failed to remove " << dup << ": " << e.what() << '\n';
        }
    }

    // Cleanup
    for (IndexIterator* it : its)
        delete it;
}

//static void findDups(const char* file) {
//    std::vector<IndexIterator*> its = getIterators(file);
//    const size_t n = its.size();
//    if (n == 0) {
//        std::cout << "No index files found for: " << (file ? file : "") << '\n';
//        return;
//    }
//
//    // Determine number of worker threads
//    unsigned int hc = std::thread::hardware_concurrency();
//    size_t workers = (hc == 0) ? 1u : std::min<size_t>(n, static_cast<size_t>(hc));
//
//    // Per-worker local storage to avoid synchronization during iteration
//    std::vector<std::vector<std::pair<size_t, std::string>>> workerResults(workers);
//
//    std::atomic_size_t nextIndex{ 0 };
//    std::vector<std::thread> threads;
//    threads.reserve(workers);
//
//    for (size_t w = 0; w < workers; ++w) {
//        threads.emplace_back([w, &nextIndex, &its, &workerResults]() {
//            std::vector<std::pair<size_t, std::string>>& local = workerResults[w];
//            size_t i;
//            while ((i = nextIndex.fetch_add(1, std::memory_order_relaxed)) < its.size()) {
//                IndexIterator* it = its[i];
//                if (!it) continue;
//                it->seekp(0);
//                while (it->next()) {
//                    size_t sz = it->file_size;
//                    // Make a safe copy of the path/name
//                    local.emplace_back(sz, std::string(it->path, it->pathl));
//                }
//            }
//            });
//    }
//
//    for (auto& t : threads) {
//        if (t.joinable()) t.join();
//    }
//
//    // Merge into map grouped by file size
//    std::unordered_map<size_t, std::vector<std::string>> groups;
//    // Heuristic reserve: sum of all local vectors sizes
//    size_t totalEntries = 0;
//    for (auto& vec : workerResults) totalEntries += vec.size();
//    groups.reserve(std::min<size_t>(totalEntries, 1 << 16)); // avoid huge reserves but optimize a bit
//
//    for (auto& local : workerResults) {
//        for (auto& pr : local) {
//            groups[pr.first].push_back(std::move(pr.second));
//        }
//    }
//
//    // Print duplicates (same size groups with more than one entry)
//    size_t duplicateFiles = 0;
//    for (auto& kv : groups) {
//        auto& vec = kv.second;
//        if (vec.size() > 1) {
//            bool first = false;
//            for (auto& pathStr : vec) {
//                if (first) {
//                    std::cout << pathStr << '\n';
//                    ++duplicateFiles;
//                }
//                else first = true;
//            }
//        }
//    }
//
//    std::cout << "Found " << duplicateFiles << " potential duplicates grouped by size across "
//        << n << " index files.\n";
//
//    // Cleanup
//    for (IndexIterator* it : its)
//        delete it;
//}
//
//static void deleteMatching(const char* source, const char* location) {
//    IndexIterator main_it(source);
//    vector<IndexIterator*> its = getIterators(location);
//
//    while (main_it.next()) {
//        for (IndexIterator* it : its) {
//            if (it->file_size == main_it.file_size && strcmp(it->file_name, main_it.file_name) == 0) {
//                fs::remove(it->path);
//                /*std::thread([it]() {
//
//                });*/
//            }
//        }
//    }
//
//    for (IndexIterator* iter : its)
//        delete iter;
//}

static void copyFolder(const fs::path& src, const fs::path& dst, bool recursive) {
    fs::create_directories(dst); // create target dir if missing

    for (const auto& entry : fs::directory_iterator(src)) {
        const auto& path = entry.path();
        auto target = dst / path.filename();

        if (entry.is_directory()) {
            if (recursive) copyFolder(path, target, recursive);
        }
        else if (entry.is_regular_file()) {
            cout << "Copying" << entry << " from " << src << " to " << dst << '\n';
            std::thread([p = path, t = target]() {
                fs::copy_file(p, t, fs::copy_options::overwrite_existing);
                }).detach();
        }
    }
}

static void moveFolder(const fs::path& src, const fs::path& dst, bool recursive) {
    fs::create_directories(dst);

    std::vector<std::thread> workers;

    for (const auto& entry : fs::directory_iterator(src)) {
        const auto& path = entry.path();
        auto target = dst / path.filename();

        if (entry.is_directory()) {
            if (recursive) {
                moveFolder(path, target, recursive);
            }
        }
        else if (entry.is_regular_file()) {
            std::cout << "Moving " << path << " -> " << target << '\n';

            workers.emplace_back([p = path, t = target]() {
                std::error_code ec;

                // Try fast rename first
                fs::rename(p, t, ec);

                if (ec) {
                    ec.clear();

                    // Cross-volume or rename error fallback to copy + remove
                    fs::copy_file(p, t, fs::copy_options::overwrite_existing, ec);
                    if (!ec) fs::remove(p, ec);
                }
                });
        }
    }

    // --- Wait for all threads to finish ---
    for (auto& th : workers)
        if (th.joinable())
            th.join();
}

static void compare(const char* source, const char* dest) {
    size_t matches = 0, total = 0;
    //if (!strcmp(source, ".index")) {
    IndexIterator sit(source);
    IndexIterator dit(dest, false);
    while (sit.next()) {
        total++;
        while (dit.next())
            if (!strcmp(sit.file_name, dit.file_name) && sit.file_size == dit.file_size)
                matches++;
    }
    //} else {

    //}
    cout << "Found " << matches << '/' << total << " matches" << '\n';
}

static void ascii_lower_inplace(std::string& s) {
    for (char& c : s) if ((unsigned char)c < 128) c = (char)std::tolower((unsigned char)c);
}

void removeVideosPresentInIndex_safe(
    const char* indexFile,
    const std::vector<std::string>& folders
) {
    std::unordered_set<std::string> indexedNames;
    indexedNames.reserve(50000);

    {   // load names from index (same as before)
        fidx::IndexIterator it(indexFile);
        while (it.next()) {
            std::string name = it.file_name; // this read comes from your index buffer; OK
            ascii_lower_inplace(name);
            indexedNames.insert(std::move(name));
        }
    }

    std::vector<char> tmpbuf(1024);

    for (const auto& root : folders) {
        std::error_code ec;
        if (!fs::exists(root, ec) || ec) {
            std::cerr << "Skipping missing root: " << root << " (" << ec.message() << ")\n";
            continue;
        }

        fs::recursive_directory_iterator it(root,
            fs::directory_options::skip_permission_denied, ec);
        if (ec) {
            std::cerr << "Failed to open iterator for " << root << ": " << ec.message() << "\n";
            continue;
        }

        for (; it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) { // error advancing iterator, report and continue
                std::cerr << "Iterator error: " << ec.message() << '\n';
                ec.clear();
                continue;
            }

            const fs::directory_entry& entry = *it;
            if (!entry.is_regular_file(ec)) { ec.clear(); continue; }

            // --- safely obtain filename as UTF-8 ---
            std::string filename_utf8;
            try {
                // use wide string then convert via your helper to avoid locale conversion exceptions
                std::wstring wfn = entry.path().filename().wstring();
                // ensure buffer big enough
                if (tmpbuf.size() < wfn.size() * 4 + 16) tmpbuf.resize(wfn.size() * 4 + 16);
                char* out = fidx::wstr2c(wfn, tmpbuf.data());
                filename_utf8.assign(out);
            }
            catch (const std::exception& e) {
                std::cerr << "Skipping file (conversion error): " << entry.path() << " (" << e.what() << ")\n";
                continue;
            }

            ascii_lower_inplace(filename_utf8);

            bool matched = indexedNames.find(filename_utf8) != indexedNames.end();
            if (!matched) {
                // fallback: if indexed names are weird, try case-insensitive full search (expensive)
                // omitted here unless requested
            }

            if (matched) {
                std::error_code rem_ec;
                fs::remove(entry.path(), rem_ec);
                if (rem_ec) std::cerr << "Failed to delete: " << entry.path() << " (" << rem_ec.message() << ")\n";
                else std::cout << "Deleted: " << entry.path() << "\n";
            }
        } // for iterator
    } // for roots
}

struct CopyTask {
    std::string src;
    std::string dstFolder;
};

class ThreadPool {
public:
    ThreadPool(size_t n) : stop(false) {
        for (size_t i = 0; i < n; i++) {
            workers.emplace_back([this]() { worker(); });
        }
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(mu);
            stop = true;
        }
        cv.notify_all();

        for (auto& t : workers)
            if (t.joinable())
                t.join();
    }

    void push(CopyTask t) {
        {
            std::lock_guard<std::mutex> lock(mu);
            tasks.push(std::move(t));
        }
        cv.notify_one();
    }

private:
    void worker() {
        while (true) {
            CopyTask job;
            {
                std::unique_lock<std::mutex> lock(mu);
                cv.wait(lock, [&]() { return stop || !tasks.empty(); });

                if (stop && tasks.empty())
                    return;

                job = std::move(tasks.front());
                tasks.pop();
            }

            // Perform the copy
            std::error_code ec;

            fs::path src(job.src);
            fs::path dst = fs::path(job.dstFolder) / src.filename();

            // copy file only
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);

            if (ec) {
                std::cerr << "[ERROR] Copy failed: " << job.src
                    << " -> " << dst.string()
                    << " (" << ec.message() << ")\n";
            }
            else {
                std::cout << "Copied " << job.src << " -> " << dst.string() << "\n";
            }
        }
    }

    std::vector<std::thread> workers;
    std::queue<CopyTask> tasks;

    std::mutex mu;
    std::condition_variable cv;
    bool stop;
};

static void outIndx(const char* file) {
    IndexIterator it(file);
    while (it.next())
        it.printF();
}

static size_t getSpace(LPCWSTR drive) {
    ULARGE_INTEGER freeBytesAvailable, totalBytes, totalFreeBytes;
    if (GetDiskFreeSpaceExW(drive,
        &freeBytesAvailable,
        &totalBytes,
        &totalFreeBytes))
    {
        return freeBytesAvailable.QuadPart;
    }
    else {
        std::cout << "Error: " << GetLastError() << "\n";
        return 0;
    }
}

static size_t convertToSize(size_t bytes) {
    return bytes / 1000000000;
}

#include <wincrypt.h>
#include <string>

#pragma comment(lib, "Advapi32.lib")

namespace fs = std::filesystem;

// --- Hash a file (SHA256) ---
static std::string hashFileSHA256(const fs::path& file) {
    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;

    if (!CryptAcquireContext(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return "";

    if (!CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
        CryptReleaseContext(hProv, 0);
        return "";
    }

    HANDLE hFile = CreateFileW(file.wstring().c_str(), GENERIC_READ, FILE_SHARE_READ,
        NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);

    if (hFile == INVALID_HANDLE_VALUE) {
        CryptDestroyHash(hHash);
        CryptReleaseContext(hProv, 0);
        return "";
    }

    BYTE buffer[1 << 15];
    DWORD bytesRead = 0;

    while (ReadFile(hFile, buffer, sizeof(buffer), &bytesRead, NULL) && bytesRead > 0)
        CryptHashData(hHash, buffer, bytesRead, 0);

    BYTE hash[32];
    DWORD hashLen = 32;
    CryptGetHashParam(hHash, HP_HASHVAL, hash, &hashLen, 0);

    CloseHandle(hFile);
    CryptDestroyHash(hHash);
    CryptReleaseContext(hProv, 0);

    // convert to hex
    static const char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 32; ++i) {
        out.push_back(hex[hash[i] >> 4]);
        out.push_back(hex[hash[i] & 0xF]);
    }
    return out;
}

// --- MAIN DUPLICATE SCANNER ---
void removeDuplicateVideos(const std::vector<std::string>& roots) {
    std::unordered_map<uintmax_t, std::vector<fs::path>> bySize;

    // --- Phase 1: Group by file-size ---
    for (const auto& root : roots) {
        for (auto& p : fs::recursive_directory_iterator(root)) {
            if (!p.is_regular_file()) continue;

            auto ext = p.path().extension().wstring();
            for (auto& c : ext) c = towlower(c);

            // Only treat common video formats
            if (ext == L".mp4" || ext == L".mkv" || ext == L".mov" ||
                ext == L".avi" || ext == L".wmv" || ext == L".flv" ||
                ext == L".webm")
            {
                try {
                    auto sz = p.file_size();
                    bySize[sz].push_back(p.path());
                }
                catch (...) {}
            }
        }
    }

    // --- Phase 2: For any size-group with >1 file, hash them ---
    size_t removed = 0;

    for (auto& [size, files] : bySize) {
        if (files.size() < 2) continue;

        std::unordered_map<std::string, fs::path> seen;

        for (auto& file : files) {
            std::string h = hashFileSHA256(file);

            if (h.empty()) continue;

            if (seen.count(h)) {
                // Duplicate  remove
                std::error_code ec;
                fs::remove(file, ec);
                if (!ec) {
                    std::cout << "Removed duplicate: " << file << "\n";
                    removed++;
                }
                else {
                    std::cerr << "Failed removing " << file << ": " << ec.message() << "\n";
                }
            }
            else {
                seen[h] = file;
            }
        }
    }

    std::cout << "\nFinished. Removed duplicates: " << removed << "\n";
}

//vector<string> duplicates(string indexes) {
//    vector<string> out;
//    out.reserve(1000000);
//    for (IndexIterator* it : getIterators(indexes, false)) {
//        while (it->next()) {
//
//            size_t files = it->file_size;
//            size_t fns = it->filel;
//            const char* fnc = it->file_name;
//
//            bool seen = false;
//            for (IndexIterator* it : getIterators(indexes, false)) {
//                while (it->next()) {
//                    if (it->file_size && fidx::find(it->file_name, it->filel, fnc, fns) != -1) {
//                        if (seen) {
//                            for (string s : out)
//                                if (fidx::find(s.c_str(), s.length(), it->file_name, it->filel)) {
//                                    seen = false;
//                                    break;
//                                }
//                            if (seen) out.push_back(string(it->path));
//                        }
//                        seen = true;
//                    }
//                }
//                delete it;
//            }
//
//        }
//
//        delete it;
//    }
//
//    return out;
//}
//
//struct FileInfo {
//    std::string path;
//    size_t size;
//};
//
//std::vector<std::string> findDuplicates(const std::string& indexPath) {
//    // map: (filename + size) -> list of paths
//    std::unordered_map<std::string, std::vector<std::string>> groups;
//    groups.reserve(200000);
//
//    for (fidx::IndexIterator* it : getIterators(indexPath, false)) {
//
//        while (it->next()) {
//            if (it->filel == 0) continue;
//
//            // key = filename + ':' + size
//            std::string key;
//            key.reserve(it->filel + 20);
//            key.append(it->file_name, it->filel);
//            key.push_back(':');
//            key.append(std::to_string(it->file_size));
//
//            groups[key].push_back(std::string(it->path));
//        }
//
//        delete it;
//    }
//
//    std::vector<std::string> duplicates;
//    duplicates.reserve(200000);
//
//    for (auto& [key, paths] : groups) {
//        if (paths.size() > 1) {
//            // add all but first as duplicates
//            duplicates.insert(duplicates.end(),
//                paths.begin() + 1,
//                paths.end());
//        }
//    }
//
//    return duplicates;
//}

//#pragma comment(lib, "Advapi32.lib")

std::string sha256_file(const std::string& path) {
    HANDLE hFile = CreateFileA(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        std::cerr << "Failed to open file: " << path << "\n";
        return "";
    }

    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;

    if (!CryptAcquireContext(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        CloseHandle(hFile);
        return "";
    }

    if (!CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash)) {
        CryptReleaseContext(hProv, 0);
        CloseHandle(hFile);
        return "";
    }

    const DWORD BUF_SIZE = 1 << 16;
    std::vector<BYTE> buffer(BUF_SIZE);
    DWORD bytesRead = 0;

    while (ReadFile(hFile, buffer.data(), BUF_SIZE, &bytesRead, NULL) && bytesRead > 0) {
        if (!CryptHashData(hHash, buffer.data(), bytesRead, 0)) {
            CryptDestroyHash(hHash);
            CryptReleaseContext(hProv, 0);
            CloseHandle(hFile);
            return "";
        }
    }

    BYTE hash[32];
    DWORD hashLen = 32;

    if (!CryptGetHashParam(hHash, HP_HASHVAL, hash, &hashLen, 0)) {
        CryptDestroyHash(hHash);
        CryptReleaseContext(hProv, 0);
        CloseHandle(hFile);
        return "";
    }

    CryptDestroyHash(hHash);
    CryptReleaseContext(hProv, 0);
    CloseHandle(hFile);

    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (DWORD i = 0; i < hashLen; i++) {
        out.push_back(hex[hash[i] >> 4]);
        out.push_back(hex[hash[i] & 0x0F]);
    }
    return out;
}

//int oldmain() {
//    const vector<string> vids = {
//        "D:\\Videos",
//        "E:\\Videos",
//        "F:\\Videos",
//        "G:\\Videos",
//        "H:\\Videos",
//        "I:\\Videos",
//        "J:\\Videos"
//    };
//    //findDups(".\\indexes\\vids\\*");
//    //deleteMatching();
//    /*removeVideosPresentInIndex_safe(
//        "indexes\\ZV.index",
//        vids
//    );*/
//    //indexFolder("Z:\\Videos", "indexes\\ZV.index", fidx::FILESIZE);
//
//    /*removeDuplicateVideos(vids);*/
//
//    //for (string s : duplicates("indexes\\vids\\*")) {
//    //    //fs::remove(s);
//    //    cout << s << '\n';
//    //}
//
//    //return 0;
//
//    //cout << sha256_file("Z:\\Videos\\Random shit\\2023-02-04 10-36-36.mkv");
//    //return 0;
//
//    vector<string> files;
//    files.reserve(10000);
//
//    size_t tsp = 0;
//    size_t tsz = 0;
//    size_t cped = 0;
//    size_t rest = 0;
//
//    for (IndexIterator* it : getIterators("indexes\\vids\\*")) {
//        while (it->next()) {
//            files.push_back(string(it->file_name));
//            tsp += it->file_size;
//        }
//        delete it;
//    }
//
//    IndexIterator ita("indexes\\ZV.index");
//
//    std::string drives[3] = { "H:\\", "I:\\", "J:\\" };
//    size_t idx = 0;
//    vector<string> cpfiles[3] = { vector<string>(), vector<string>(), vector<string>() };
//    size_t drivs_data[3] = { getSpace(L"H:\\"), getSpace(L"I:\\"), getSpace(L"J:\\") };
//
//    cout << "H: " << drivs_data[0] << '\n';
//    cout << "I: " << drivs_data[1] << '\n';
//    cout << "J: " << drivs_data[2] << '\n';
//
//    while (ita.next()) {
//
//        tsz += ita.file_size;
//        bool none = true;
//        for (string s : files)
//            if (fidx::find(s.c_str(), s.size(), ita.file_name, ita.filel) != -1) {
//                cped += ita.file_size;
//                none = false;
//                break;
//            }
//        if (none) {
//            rest += ita.file_size;
//            std::string sourcePath = ita.path;
//            string d = drives[idx++ % 3];
//            int dl = 0;
//            cout << "F: " << ita.path << '\n';
//            while (drivs_data[dl] < ita.file_size && ++dl < 3) {
//                d = drives[idx++ % 3];
//            }
//            if (dl == 3) {
//                /*cout << "No more space.\n";
//                return 1;*/
//                continue;
//            }
//            drivs_data[dl] -= ita.file_size;
//            cpfiles[dl].push_back(sourcePath);
//            /*auto filename = fs::path(sourcePath).filename();
//            auto destPath = fs::path(d + "Videos") / filename;
//            std::error_code ec;
//            fs::copy(sourcePath, destPath,
//                fs::copy_options::overwrite_existing,
//                ec);
//
//            if (ec) {
//                std::cerr << "[ERROR] Copy failed: " << sourcePath
//                    << " -> " << d
//                    << " (" << ec.message() << ")\n";
//            } else {
//                std::cout << "Copied " << sourcePath << " -> " << d << "\n";
//            }*/
//        }
//    }
//
//    //cout << tsp << '\n';
//    cout << tsz << '\n';
//    cout << cped << '\n';
//    //cout << rest << '\n';
//
//    return 0;
//
//    string vidf[3] = { "H:\\Videos", "I:\\Videos", "J:\\Videos" };
//    thread threads[3];
//    for (size_t i = 0; i < 3; i++) {
//        threads[i] = thread([
//            fils = cpfiles[i],
//            dst = vidf[i]
//        ]() {
//                for (const string& src : fils) {
//
//                    auto filename = fs::path(src).filename();
//                    auto destPath = fs::path(dst) / filename;
//
//                    std::error_code ec;
//                    fs::copy(src, destPath,
//                        fs::copy_options::overwrite_existing,
//                        ec);
//
//                    if (ec) {
//                        std::cerr << "[ERROR] Copy failed: " << src
//                            << " -> " << destPath
//                            << " (" << ec.message() << ")\n";
//                    }
//                    else {
//                        std::cout << "Copied " << src << " -> " << destPath << "\n";
//                    }
//                }
//            });
//    }
//
//    for (thread& t : threads) {
//        if (t.joinable())
//            t.join();
//    }
//
//    //cout << "mi: " << duplicates("indexes\\vids\\*").size() << '\n';
//    //cout << "cgpt: " << findDuplicates("indexes\\vids\\*").size();
//
//    return 0;
//}
