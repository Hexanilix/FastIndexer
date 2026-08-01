#include "fidx_api.hpp"

#include <bit>

namespace fs = std::filesystem;

namespace fidx {

inline const unsigned char DIR_BYTE = '|';

std::string pathToUtf8(const fs::path& path) {
#ifdef _WIN32
    const auto value = path.u8string();
    return {value.begin(), value.end()};
#else
    return path->string();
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

void IndexFile::printF() const {
    if (path->src()) std::cout.write(path->src(), path->strlen());
    if (size != static_cast<size_t>(-1)) std::cout << '\t' << size << " bytes";
    std::cout.put('\n');
}


void IndexIterator::open(std::ifstream* stream, bool read_in_chunks, size_t chunk_size) {
    if (!(stream && (*stream).good())) {
        throw std::runtime_error("Invalid stream provided");
    }

    this->read_in_chunks = read_in_chunks;
    this->file_stream = stream;
    this->chunk_size = chunk_size;

    (*file_stream).seekg(0, std::ios::end);
    total_size = (*file_stream).tellg();

    if (!total_size) return;

    this->buffer = new char[read_in_chunks ? chunk_size : total_size];

    if (read_in_chunks) readChunk(0);
    else {
        (*file_stream).seekg(offset, std::ios::beg);
        (*file_stream).read(this->buffer, total_size);
        (*file_stream).close();
        size = total_size;
        delete file_stream;
        file_stream = nullptr;
    }

    flags = buffer[0];

    i++;
}

bool IndexIterator::readChunk(size_t cursor, size_t len) {
    if (!read_in_chunks) return false;
    if (cursor >= total_size) return false;

    size_t read_len = len == 0 ? chunk_size : len;
    if (cursor + read_len > total_size) read_len = total_size - cursor;
    (*file_stream).seekg(cursor, std::ios::beg);
    (*file_stream).read(this->buffer, read_len);

    size = read_len;
    i = 0;
    offset = cursor;

    return true;
}
bool IndexIterator::ensureChunk(size_t len) {
    return i + len < size || readChunk(offset + i);
}
bool IndexIterator::scanField(CharArray* arr) {

    std::size_t len = 0;
    for (;;) {
        if (!ensureChunk()) return false;

        const char* nl = static_cast<const char*>(
            std::memchr(buffer + i, '\n', size - i));

        if (nl) {
            const std::size_t chunk_len = static_cast<std::size_t>(nl - (buffer + i));
            arr->set(buffer + i, chunk_len);
            len += chunk_len;
            i += chunk_len + 1;   // skip past the '\n'
            return true;
        }

        // No '\n' in the rest of this chunk — copy what's here and refill.
        const std::size_t chunk_len = size - i;
        arr->set(buffer + i, chunk_len);
        len += chunk_len;
        i = size;   // exhausted; next ensureChunk() call triggers a refill
    }
}

bool IndexIterator::next(bool return_on_new_folder) {
    in_new_folder = false;
    if (!total_size) return false;

    while (ensureChunk() && buffer[i] == DIR_BYTE) {
        if (!nextFolder()) return false;
        else if (return_on_new_folder) return true;
    }

    if (hasFlag(FILESIZE)) {
        if (hasFlag(SIZE_OPTIMISATION)) {
            if (!ensureChunk()) return false;
            const auto width = static_cast<unsigned char>(buffer[i++]);
            if (width > 8) return false;
            _file->size = 0;
            for (std::size_t j = 0; j < width; ++j) {
                if (!ensureChunk()) return false;
                _file->size |= static_cast<std::size_t>(static_cast<unsigned char>(buffer[i++])) << (8 * j);
            }
        }
        else {
            _file->size = 0;
            for (int j = 0; j < 8; ++j) {
                if (!ensureChunk()) return false;
                _file->size = (_file->size << 8) | static_cast<unsigned char>(buffer[i++]);
            }
        }
    }

    if (!scanField(_file->name)) return false;
    _file->path->setFoldNName(_file->folder, _file->name);

    return true;
}

bool IndexIterator::nextFolder() {
    bool ensc;
    while ((ensc = ensureChunk()) && buffer[i] != DIR_BYTE) i++;
    if (!ensc || eof()) return false;

    ++i; // skip the folder byte
    if (!scanField(_file->folder)) return false;

    in_new_folder = true;
    return true;
}

bool IndexIterator::skipToFolder(const char* fold) {
    if (!fold) return false;
    while (nextFolder()) {
        if (!std::strcmp(_file->folder->src(), fold)) return true;
    }
    return false;
}

std::size_t IndexIterator::currentPos() { return i; }

void IndexIterator::setPos(std::size_t index) { i = index; }

static void writeSize(std::ostream& out, std::uintmax_t value, std::uint8_t flags) {
    if (!(flags & FILESIZE)) return;
    if (flags & SIZE_OPTIMISATION) {
        const auto width = value ? static_cast<std::uint8_t>((std::bit_width(value) + 7) / 8) : 0;
        out.put(static_cast<char>(width));
        for (std::uint8_t i = 0; i < width; ++i) out.put(static_cast<char>((value >> (8 * i)) & 0xff));
    } else for (int i = 7; i >= 0; --i) out.put(static_cast<char>((value >> (8 * i)) & 0xff));
}

static void indexDirectory(std::ostream& out, const fs::path& directory, std::uint8_t flags) {
    out.put(DIR_BYTE) << pathToUtf8(directory) << '\n';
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
    if (!path || !*path) { std::cerr << "Invalid directory path->\n"; return; }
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

#include <cstring>
#include <cctype>
#include <cstddef>

long long find(const char* haystack, std::size_t hay_size, const char* needle, std::size_t needle_size) {
    if (!haystack || !needle || needle_size == 0 || needle_size > hay_size) return -1;

    const char first = needle[0];
    const char* pos = haystack;
    std::size_t remaining = hay_size;

    while (remaining >= needle_size) {
        const char* candidate = static_cast<const char*>(
            std::memchr(pos, first, remaining - needle_size + 1)
            );
        if (!candidate) return -1;

        if (std::memcmp(candidate, needle, needle_size) == 0)
            return static_cast<long long>(candidate - haystack);

        remaining -= (candidate - pos) + 1;
        pos = candidate + 1;
    }
    return -1;
}
long long find(CharArray* haystack, const char* needle, std::size_t needle_size) {
    return find(haystack->src(), haystack->size(), needle, needle_size);
}

}
