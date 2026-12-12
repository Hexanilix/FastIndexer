#include <chrono>
#include <thread>
#include <regex>
#include <mutex>
#include <cstring>

#include "Impl.hpp"

static long long time() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

using namespace fidx;
namespace fs = std::filesystem;
using namespace std;

static auto VERSION = "0.1.4";

static inline auto HELP_MSG = R"(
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


static inline Options options;

namespace {
    enum class HookType {
        String,
        INT32,
        UINT32,
        INT64,
        UINT64,
        Double,
        Boolean,
        RBoolean
    };

    struct Hook {
        void* ptr{};
        const char* name{};
        const char* alias = nullptr;
        HookType type = HookType::Boolean;
    };
}

static inline Hook HOOKS[] = {
    { &options.print_options, "--print-options" },

    { &options.yes, "--yes", "-y" },

    { &options.limit, "--limit", nullptr, HookType::INT64 },

    { &options.file, "--file", "-f", HookType::String },
    { &options.input, "--input", "-i", HookType::String },
    { &options.output, "--output", "-o", HookType::String },
    { &options.index_directory, "--directory", "-dir", HookType::String },

    { &options.search_whole_path, "--search-path", "-sp" },
    { &options.case_sensitive, "--case-sensitive", "-cs" },

    { &options.flag_filesize, "--no-filesize", "-nfsize", HookType::RBoolean },
    { &options.flag_file_cd, "--no-file-creation-date", "-nfcd", HookType::RBoolean },
    { &options.flag_path_op, "--no-path-optimisation", "-npop", HookType::RBoolean },
    { &options.flag_size_op, "--no-size-optimisation", "-nsop", HookType::RBoolean }
};

static inline u64 FLAG_LEN = sizeof(HOOKS) / sizeof(Hook);

int main(const int argc, const char* argv[]) {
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

    // parse flags
    for (int i = 1; i < argc; i++) {
        const char* arg = argv[i];
        const u64 argl = strlen(arg);
        if (argl == 0 || arg[0] != '-') continue;

        bool not_found = true;

        const char* eq = strchr(arg, '=');
        const bool has_value = eq != nullptr;
        const u64 len = has_value ? static_cast<u64>(eq - arg) : argl;

        for (u64 j = 0; j < FLAG_LEN; j++) {
            const Hook& hook = HOOKS[j];
            const HookType type = hook.type;

            const bool matches_name =
                strlen(hook.name) == len &&
                strncmp(arg, hook.name, len) == 0;

            const bool matches_alias =
                hook.alias != nullptr &&
                strlen(hook.alias) == len &&
                strncmp(arg, hook.alias, len) == 0;

            if (matches_name || matches_alias) {
                not_found = false;

                if (type == HookType::String) {
                    if (!has_value) {
                        std::cerr << "Flag " << hook.name
                                  << " expects a string value\n";
                        return 1;
                    }

                    *static_cast<const char**>(hook.ptr) = eq + 1;
                }
                else if (type == HookType::INT64) {
                    if (!has_value) {
                        std::cerr << "Flag " << hook.name << " expects a natural number value\n";
                        return 1;
                    }

                    char* end = nullptr;
                    const i64 value = strtoll(eq + 1, &end, 10);

                    if (end == eq + 1 || *end != '\0') {
                        cerr << "Invalid value '";
                        cerr.write(eq + 1, argl - len);
                        cerr << "' for " << hook.name << ". Expected unsigned long value";
                        return 1;
                    }
                    *static_cast<i64*>(hook.ptr) = value;
                }
                else {
                    *static_cast<bool*>(hook.ptr) =
                        type == HookType::Boolean;
                }

                break;
            }
        }

        if (not_found) {
            std::cerr << "Unknown flag " << arg << '\n';
            return 1;
        }
    }

    // if (options.print_options)
        // print_options(std::cout);

    for (int i = 1; i < argc; i++) {
        const char* arg = argv[i];
        u64 argl = strlen(arg);
        if (argl == 0) continue;
        if (arg[0] == '-') {
            for (u64 j = 0; j < FLAG_LEN; j++) {
                Hook hook = HOOKS[j];
                if (strcmp(arg, hook.name) == 0) {
                    if (hook.type == HookType::String) i++;
                    break;
                }
            }
            continue;
        }

        const u64 start = time();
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
                argl = strlen(argv[i]);
                // if (argl > 0 && (argv[i][0] != '-' || fs::exists(pathFromUtf8(argv[i])))) {
                if (argl > 0) {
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
