#include "fidx_api.hpp"

#include <bit>

namespace fs = std::filesystem;

namespace fidx {

std::string pathToUtf8(const fs::path& path) {
#ifdef _WIN32
    const auto value = path.u8string();
    return {value.begin(), value.end()};
#else
    return path.string();
#endif
}

char* wstr2c(const std::wstring& value, char* buffer) {
    if (!buffer) return nullptr;
    std::string converted;
    for (std::size_t i = 0; i < value.size(); ++i) {
        std::uint32_t codepoint = static_cast<std::uint32_t>(value[i]);
#ifdef _WIN32
        if (codepoint >= 0xd800 && codepoint <= 0xdbff && i + 1 < value.size()) {
            const auto low = static_cast<std::uint32_t>(value[++i]);
            if (low >= 0xdc00 && low <= 0xdfff)
                codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
        }
#endif
        if (codepoint <= 0x7f) converted.push_back(static_cast<char>(codepoint));
        else if (codepoint <= 0x7ff) {
            converted.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
            converted.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else if (codepoint <= 0xffff) {
            converted.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
            converted.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            converted.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else if (codepoint <= 0x10ffff) {
            converted.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
            converted.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
            converted.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            converted.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
    }
    std::memcpy(buffer, converted.c_str(), converted.size() + 1);
    return buffer;
}

char* getBytes(const char* file, char* buffer, long long buffer_size, long long* size) {
    if (!file || !buffer || buffer_size < 0 || !size) return nullptr;
    std::ifstream input(pathFromUtf8(file), std::ios::binary);
    if (!input) return nullptr;
    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    if (end < 0) return nullptr;
    const auto available = static_cast<long long>(end);
    *size = std::min(available, buffer_size);
    input.seekg(0, std::ios::beg);
    input.read(buffer, *size);
    return buffer;
}

#ifdef _WIN32
char* getBytes(const wchar_t* file, char* buffer, long long buffer_size, long long* size) {
    if (!file) return nullptr;
    return getBytes(pathToUtf8(fs::path(file)).c_str(), buffer, buffer_size, size);
}
#endif

long long find(const char* haystack, std::size_t hay_size, const char* needle, std::size_t needle_size) {
    if (!haystack || !needle || needle_size == 0 || needle_size > hay_size) return -1;
    for (std::size_t i = 0; i + needle_size <= hay_size; ++i)
        if (std::memcmp(haystack + i, needle, needle_size) == 0) return static_cast<long long>(i);
    return -1;
}

std::size_t setFolder(char* dest, char* buffer, long long length, long long& cursor) {
    if (!dest || !buffer || cursor < 0 || cursor >= length) return 0;
    const long long start = cursor++;
    while (cursor < length && buffer[cursor] != '\n' && buffer[cursor] != '\r' && buffer[cursor] != '|') ++cursor;
    if (cursor >= length) return 0;
    const std::size_t result = static_cast<std::size_t>(cursor - start - 1);
    std::memcpy(dest, buffer + start + 1, result);
    dest[result] = '\0';
    return result;
}

IndexIterator::IndexIterator(std::size_t length, char* data, bool copy)
    : total_size(length), size(length), read_in_chunks(false) {
    (void)copy; // the legacy view constructor now always takes an owned snapshot
    if (length && data) data_.assign(data, data + length);
    buffer = data_.data();
    if (length) { flags = static_cast<unsigned char>(buffer[0]); i = 1; }
}

IndexIterator::~IndexIterator() {
    delete file_stream;
    file_stream = nullptr;
}

void IndexIterator::open(std::ifstream* stream, bool chunks, std::size_t requested_chunk) {
    if (!stream || !stream->is_open()) { delete stream; throw std::runtime_error("Invalid stream provided"); }
    file_stream = stream;
    read_in_chunks = chunks;
    chunk_size = requested_chunk ? requested_chunk : DEFAULT_CHUNK_SIZE;
    file_stream->seekg(0, std::ios::end);
    const auto end = file_stream->tellg();
    if (end < 0) { delete file_stream; file_stream = nullptr; throw std::runtime_error("Could not determine index size"); }
    total_size = static_cast<std::size_t>(end);
    data_.resize(total_size);
    file_stream->seekg(0, std::ios::beg);
    if (total_size) file_stream->read(data_.data(), static_cast<std::streamsize>(total_size));
    if (!*file_stream && total_size) { delete file_stream; file_stream = nullptr; throw std::runtime_error("Could not read index"); }
    delete file_stream;
    file_stream = nullptr;
    buffer = data_.data();
    size = total_size;
    i = total_size ? 1 : 0;
    if (total_size) flags = static_cast<unsigned char>(buffer[0]);
}

bool IndexIterator::readChunk(std::size_t cursor, std::size_t len) {
    if (cursor >= total_size) return false;
    offset = cursor;
    i = cursor;
    size = len ? std::min(len, total_size) : total_size;
    return true;
}

void IndexIterator::exposeStrings() {
    folder = folder_.empty() ? nullptr : folder_.data();
    file_name = file_name_.empty() ? nullptr : file_name_.data();
    full_path = full_path_.empty() ? nullptr : full_path_.data();
    foldl = folder_.size(); filel = file_name_.size(); pathl = full_path_.size();
}

void IndexIterator::printF() const {
    if (full_path) std::cout.write(full_path, static_cast<std::streamsize>(pathl));
    if (hasFlag(FILESIZE)) std::cout << '\t' << file_size << " bytes";
    std::cout.put('\n');
}

bool IndexIterator::next(bool return_on_new_folder) {
    in_new_folder = false;
    if (!total_size) return false;
    while (i < total_size && data_[i] == '|') {
        ++i;
        const auto start = i;
        while (i < total_size && data_[i] != '\n') ++i;
        if (i >= total_size) return false;
        folder_.assign(data_.data() + start, i - start);
        full_path_ = folder_;
        full_path_ += fs::path::preferred_separator;
        ++i;
        in_new_folder = true;
        exposeStrings();
        if (return_on_new_folder) return true;
    }
    if (i >= total_size) return false;
    if (hasFlag(FILESIZE)) {
        if (hasFlag(SIZE_OPTIMISATION)) {
            if (i >= total_size) return false;
            const auto width = static_cast<unsigned char>(data_[i++]);
            if (width > sizeof(file_size) || i + width > total_size) return false;
            file_size = 0;
            for (std::size_t j = 0; j < width; ++j) file_size |= static_cast<std::size_t>(static_cast<unsigned char>(data_[i++])) << (8 * j);
        } else {
            if (i + sizeof(std::uint64_t) > total_size) return false;
            file_size = 0;
            for (int j = 0; j < 8; ++j) file_size = (file_size << 8) | static_cast<unsigned char>(data_[i++]);
        }
    }
    const auto start = i;
    while (i < total_size && data_[i] != '\n') ++i;
    if (i >= total_size) return false;
    file_name_.assign(data_.data() + start, i - start);
    ++i;
    full_path_ = folder_;
    if (!full_path_.empty()) full_path_ += fs::path::preferred_separator;
    full_path_ += file_name_;
    exposeStrings();
    return true;
}

bool IndexIterator::skipToFolder(const char* fold) {
    if (!fold) return false;
    while (next(true)) if (folder_ == fold) return true;
    return false;
}

char* IndexIterator::fileNameCopy() const {
    char* result = new char[file_name_.size() + 1];
    std::memcpy(result, file_name_.c_str(), file_name_.size() + 1);
    return result;
}

static void writeSize(std::ostream& out, std::uintmax_t value, std::uint8_t flags) {
    if (!(flags & FILESIZE)) return;
    if (flags & SIZE_OPTIMISATION) {
        const auto width = value ? static_cast<std::uint8_t>((std::bit_width(value) + 7) / 8) : 0;
        out.put(static_cast<char>(width));
        for (std::uint8_t i = 0; i < width; ++i) out.put(static_cast<char>((value >> (8 * i)) & 0xff));
    } else for (int i = 7; i >= 0; --i) out.put(static_cast<char>((value >> (8 * i)) & 0xff));
}

static void indexDirectory(std::ostream& out, const fs::path& directory, std::uint8_t flags) {
    out.put('|') << pathToUtf8(directory) << '\n';
    std::error_code ec;
    fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) { std::cerr << "Error during iteration: " << ec.message() << '\n'; return; }
    std::vector<fs::path> directories;
    for (; it != end; it.increment(ec)) {
        if (ec) { std::cerr << "Skipping entry due to error: " << ec.message() << '\n'; ec.clear(); continue; }
        const fs::directory_entry entry = *it;
        std::error_code status_ec;
        if (entry.is_symlink(status_ec)) continue;
        if (entry.is_regular_file(status_ec)) {
            const auto filename = pathToUtf8(entry.path().filename());
            writeSize(out, entry.file_size(status_ec), flags);
            if (!status_ec) out << filename << '\n';
        } else if (entry.is_directory(status_ec) && !status_ec) directories.push_back(entry.path());
    }
    for (const auto& child : directories) indexDirectory(out, child, flags);
}

void indexFolder(const char* path, Options options, bool append) {
    if (!path || !*path) { std::cerr << "Invalid directory path.\n"; return; }
    std::ofstream file;
    std::ostream* output = &std::cout;
    if (options.getOutput() && std::strcmp(options.getOutput(), "cout") != 0) {
        file.open(pathFromUtf8(options.getOutput()), std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        if (!file) { std::cerr << "Failed to open output file.\n"; return; }
        output = &file;
    }
    const auto flags = options.buildIndexFlags();
    if (!append) output->put(static_cast<char>(flags));
    std::error_code ec;
    const fs::path directory = pathFromUtf8(path);
    if (!fs::is_directory(directory, ec)) { std::cerr << "Error during start: " << ec.message() << '\n'; return; }
    indexDirectory(*output, directory, flags);
    output->flush();
}
}
