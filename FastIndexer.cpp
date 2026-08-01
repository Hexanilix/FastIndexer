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
#include <cstring>

#include "Impl.hpp"

static long long time() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

using namespace fidx;
namespace fs = std::filesystem;
using namespace std;

const char* VERSION = "0.1.0";

inline const char* HELP_MSG = R"(
[] - Represent a user provided value

IO:
  -o [path]   Output index file. If -i and -f are not specified stdout is used 
  -i [path]   Input/Source index file(s)
  -f [path]   Global working index file. Used as default for -i and -o
    Wildcards (-i and -f only):
    | *         All files
    | *i        All .index files
    | >[value]  Treat [value] as regex


Indexing and search:
  index [path]  Index all files under [path] and write results to the output file.
  |               If output is 'cout' or is not specified, results are printed to stdout. 

  find [value]     Search indexed files for matches in the file name
  | options:
  |   >[value]  Treat [value] as regex
  |   -sp       Searches whole path (includes slashes)
  |   -dir      Search in this folder

Operations
| [src] (honors -swp):
|   *           Everything
|   >[value]    Files matching regex
|   [value]     Standard match
|
| [dest]    an existing folder or index file
\:
  duplicates [src] [dest]   Finds duplicate src files in dest (includes subfolders) 
  | options:
  |   -nosf     No subfolders

  copy [src] [dest]     Copies src files to the destination folder (includes subfolders)
  | options:
  |   -nosf     No subfolders
  |   -ovcp     (overwrites existing files)
        
Misc:
  out       Print the indexed contents of the selected index file(s).
  | options:
  |   -o    Output file ('stdout' to output to the console)
)";


inline fidx::Options options;
enum class HookType {
    String,
    Boolean,
    RBoolean
};

struct Hook {
    void* ptr;
    const char* name;
    HookType type = HookType::Boolean;
};

inline Hook FLAGS[] = {
    { &options.yes, "--yes" }, { &options.yes, "-y" },

    { &options.file, "--file", HookType::String }, { &options.file, "-f", HookType::String },
    { &options.input, "--input", HookType::String }, { &options.input, "-i", HookType::String },
    { &options.output, "--output", HookType::String }, { &options.output, "-o", HookType::String },
    { &options.index_directory, "--directory", HookType::String }, { &options.index_directory, "-dir", HookType::String },

    { &options.search_whole_path, "--search-path" }, { &options.search_whole_path, "-sp" },
    { &options.case_sensitive, "--case-sensitive" }, { &options.case_sensitive, "-cs" },

    { &options.flag_filesize, "--no-filesize", HookType::RBoolean }, { &options.flag_filesize, "-nfsize", HookType::RBoolean },
    { &options.flag_file_cd, "--no-file-creation-date", HookType::RBoolean }, { &options.flag_file_cd, "-nfcd", HookType::RBoolean },
    { &options.flag_path_op, "--no-path-optimisation", HookType::RBoolean }, { &options.flag_path_op, "-npop", HookType::RBoolean },
    { &options.flag_size_op, "--no-size-optimisation", HookType::RBoolean }, { &options.flag_size_op, "-nsop", HookType::RBoolean }
};
inline size_t FLAG_LEN = sizeof(FLAGS) / sizeof(Hook);

int main(int argc, const char* argv[]) {

    Options o{};
    o.file = "/home/hex/Projects/FastIndexer/.index";

    // IndexIterator it(o.file);

    // while (it.next()) {
    //  if (fidx::find(it.file().name, "FastIndexer", 11) != -1) it.file().printF();
    // }

    searchIndex("FastIndexer", o);

    return 0;

    // TODO: maybe interactive cli
    if (argc <= 1) {
        std::cout << "FastIndexer v" << VERSION << '\n' << HELP_MSG << '\n';
        return 0;
    }

    static std::string application_directory;
    std::error_code application_ec;
    application_directory = fs::absolute(pathFromUtf8(argv[0]), application_ec).parent_path().string();
    if (application_ec) application_directory = fs::current_path().string();
    options.work_dir = application_directory.c_str();

    // parse falgs
    for (int i = 1; i < argc; i++) {
        const char* arg = argv[i];
        const size_t argl = strlen(arg);
        if (argl == 0 || arg[0] != '-') continue;

        bool not_found = true;
        for (size_t j = 0; j < FLAG_LEN; j++) {
            Hook hook = FLAGS[j];

            if (strcmp(arg, hook.name) == 0) {
                not_found = false;
                if (hook.type == HookType::String) {
                    if (i + 1 < argc) *((const char**) hook.ptr) = argv[++i];
                    else {
                        std::cerr << "Flag " << hook.name << " expects a value\n";
                        return 1;
                    }
                }
                else *((bool*)hook.ptr) = hook.type == HookType::Boolean;
                break;
            }
        }
        if (not_found && !fs::exists(pathFromUtf8(arg))) {
            std::cerr << "Unknown flag " << arg << '\n';
            return 1;
        }
    }

    for (int i = 1; i < argc; i++) {
        const char* arg = argv[i];
        const size_t argl = strlen(arg);
        if (argl == 0) continue;
        if (arg[0] == '-') {
            for (size_t j = 0; j < FLAG_LEN; j++) {
                Hook hook = FLAGS[j];
                if (strcmp(arg, hook.name) == 0) {
                    if (hook.type == HookType::String) i++;
                    break;
                }
            }
            continue;
        }

        const size_t start = time();
        if (!strcmp(argv[i], "index")) {
            if (++i >= argc) {
                std::cerr << "No path to index provided";
                return 1;
            }
            if (options.getOutput() == nullptr) {
                std::cerr << "No output file provided";
                return 1;
            }

            bool indexed = false;
            for (; i < argc; i++) {
                size_t argl = strlen(argv[i]);
                if (argl > 0 && (argv[i][0] != '-' || fs::exists(pathFromUtf8(argv[i])))) {
                    cout << "Indexing " << argv[i] << " to " << options.getOutput() << "...\n";
                    indexFolder(argv[i], options, indexed);
                    indexed = true;
                }
            }
        }
        else if (!strcmp(argv[i], "find")) {
            if (i + 1 >= argc) {
                cout << "No pattern provided\n";
                return 1;
            }

            const char* pattern = argv[++i];
            if (strlen(pattern) == 0) {
                std::cerr << "Invalid patter provided\n";
                return 1;
            }
            if (options.getInput() == nullptr) {
                std::cerr << "No input file(s) provided\n";
                return 1;
            }
            cout << "Searching " << options.getInput() << "...\n";

            searchIndex(pattern, options);
        }
        else if (!strcmp(argv[i], "count") || !strcmp(argv[i], "file-count")) countFiles(options);
        else if (!strcmp(argv[i], "folder-count")) countFolders(options);
        else if (!strcmp(argv[i], "info")) probeHeader(options);
        else if (!strcmp(argv[i], "duplicates")) findDuplicates(options);
        else {
            cout << "Unknown command " << argv[i] << '\n';
            return 1;
        }
        cout << "Took " << (time() - start) << "ms\n";
    }
}
