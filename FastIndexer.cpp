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

#include "Impl.hpp"

static long long time() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

using namespace fidx;
namespace fs = std::filesystem;
using namespace std;

static void printHelp() {
    cout << R"(
Note: User-supplied values are shown in []. Do not include brackets.

Global options:
  -f [file]     Working index file.
                Special values:
                  *        All files
                  *i       All .index files
                  *r/[re]  Files matching regex

Commands:
  out
      Print the contents of the selected index file(s).

    index [path]
      Index all files under [path] and write results to the output file.
      If output is 'cout', results are printed to stdout.

    query [value]
      Search indexed files.
      By default, matches file name only.

    Query options:
      -r            Treat [value] as regex
      -a            Match against full file path
)
)";
}
//static void printHelp() {
//    cout << 
//        "Note that user values are represented in [], don't add brakets in your params.\n"
//        "Options:\n"
//        "\t-f\tDefining the working file. Additionally:\n"
//        "\t'*' all .index files\n"
//        "\t'*a' all files\n"
//        "\t'*r/[regex]' filters by regex\n"
//        "\n"
//        "\tout\tPrints out the content of the index file (or files fitting the wildcard)\n"
//        "\tindex [path]\tSaves the paths and sizes of all files in the path into a file. If the file is defines as 'cout', the result will be printed to console.\n"
//        "\n"
//        "\tquery [value]\tSearch the file name for some string. By default, only the file name is queried\n"
//        "\t-r\tQuery via regex\n"
//        "\t-a\tQuery the whole file path\n";
//}


inline fidx::Options options;
struct Hook {
    void* ptr;
    const char* name;
    bool expect_value = false;
};

inline Hook FLAGS[] = {
    { &options.file, "--file", true }, { &options.file, "-f", true },
    { &options.input, "--input", true }, { &options.input, "-i", true },
    { &options.output, "--output", true }, { &options.output, "-o", true },
    { &options.search_whole_path, "--search-path" }, { &options.search_whole_path, "-sp" },

    { &options.flag_size_op, "--size-optimisation" }, { &options.search_whole_path, "-sizeop" }
};
inline size_t FLAG_LEN = sizeof(FLAGS) / sizeof(Hook);

int main(int argc, const char* argv[]) {

    //fidx::IndexIterator it("C:\\.index");
    //while (it.next()) {}
    //return 0;

    // TODO: maybe interactive cli
    if (argc <= 1) {
        printHelp();
        return 0;
    }

    options.work_dir = argv[0];
    // parse falgs
    for (size_t i = 1; i < argc; i++) {
        const char* arg = argv[i];
        const size_t argl = strlen(arg);
        if (argl == 0 || arg[0] != '-') continue;

        bool not_found = true;
        for (size_t j = 0; j < FLAG_LEN; j++) {
            Hook hook = FLAGS[j];

            if (strcmp(arg, hook.name) == 0) {
                not_found = false;
                if (hook.expect_value) {
                    if (i + 1 < argc) *((const char**) hook.ptr) = argv[++i];
                    else {
                        std::cerr << "Flag " << hook.name << " expects a value\n";
                        return 1;
                    }
                }
                else *((bool*)hook.ptr) = true;
                break;
            }
        }
        if (not_found) {
            std::cerr << "Unknown flag " << arg << '\n';
            return 1;
        }
    }

    for (size_t i = 1; i < argc; i++) {
        const char* arg = argv[i];
        const size_t argl = strlen(arg);
        if (argl == 0) continue;
        if (arg[0] == '-') {
            for (size_t j = 0; j < FLAG_LEN; j++) {
                Hook hook = FLAGS[j];
                if (strcmp(arg, hook.name) == 0) {
                    if (hook.expect_value) i++;
                    break;
                }
            }
            continue;
        }

        const size_t start = time();
        if (!strcmp(argv[i], "index")) {
            if (++i >= argc) {
                cout << "No path to index provided";
                return 1;
            }
            bool indexed = false;
            for (i; i < argc; i++) {
                size_t argl = strlen(argv[i]);
                if (argl > 0 && argv[i][0] != '-') {
                    cout << "Indexing " << argv[i] << " to " << options.getOutput() << "...\n";
                    indexFolder(argv[i], options, indexed);
                    indexed = true;
                }
            }
        }
        else if (!strcmp(argv[i], "find")) {
            if (i + 1 >= argc) {
                cout << "No pattern provided";
                return 1;
            }

            const char* pattern = argv[++i];
            if (strlen(pattern) == 0) {
                std::cerr << "Invalid patter provided";
                return 1;
            }
            cout << "Searching " << options.getInput() << "...\n";

            if (pattern[0] == '>') searchIndexRegex(&pattern[1], options);
            else searchIndex(pattern, options);
        }
        else if (!strcmp(argv[i], "count")) countFiles(options);
        else if (!strcmp(argv[i], "info")) probeHeader(options);
        else {
            cout << "Unknown command " << argv[i] << '\n';
            return 1;
        }
        cout << "Took " << (time() - start) << "ms\n";
    }
}
