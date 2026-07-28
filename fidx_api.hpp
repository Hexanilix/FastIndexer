#pragma once

#include <iostream>
#include <fstream>
#include <filesystem>

namespace fidx {

    inline const size_t DEFAULT_CHUNK_SIZE = 1048576;

    enum IndexFlag {
                 FILESIZE = 0b0000001,
                  FILE_CD = 0b0000010,
        PATH_OPTIMISATION = 0b0000100,
        SIZE_OPTIMISATION = 0b0001000
    };

    struct Options {
        const char* work_dir = "";

        const char* file = nullptr;
        const char* input = nullptr;
        const char* output = nullptr;
        bool search_whole_path = false;
        bool flag_filesize = true;
        bool flag_file_cd = true;
        bool flag_path_op = true;
        bool flag_size_op = true;
        bool yes = false;

        inline const char* getInput() const { return input == nullptr ? file : input; }
        inline const char* getOutput() const { return output == nullptr ? file : output; }

        inline uint8_t buildIndexFlags() const {
            uint8_t r = 0;
            if (flag_filesize) r |= FILESIZE;
            if (flag_file_cd) r |= FILE_CD;
            if (flag_path_op) r |= PATH_OPTIMISATION;
            if (flag_size_op) r |= SIZE_OPTIMISATION;
            return r;
        }
    };

    struct cifstream {

        std::ifstream* stream;
        size_t chunk_size;
        size_t offset;
        size_t total_size;
        char* buffer;
        cifstream(const char* file, size_t chunk_size) {
            stream = new std::ifstream(file);
            
            if (!file) {
                std::cerr << "Failed to open file: " << file << '\n';
                return;
            }
            
            this->chunk_size = chunk_size;
            this->buffer = new char[chunk_size];

            (*stream).seekg(0, std::ios::end);
            total_size = (*stream).tellg();
        }
        ~cifstream() {
            stream->close();
            delete stream;
        }

        const char& operator[] (size_t index) const {
            size_t chunk = index / chunk_size;
            if (chunk == offset) return buffer[index];
            else {
                /*if (offset >= total_size) return false;*/

                size_t read_len = chunk_size;
                if (offset + read_len > total_size) read_len = total_size - offset;

                (*stream).seekg(offset, std::ios::beg);
                (*stream).read(buffer, read_len);

                return buffer[index % chunk_size];
            }
        }

    };

    char* wstr2c(const std::wstring ws, char* buf);

    char* getBytes(const char* file, char* buffer, long long buffer_size, long long* size);
#ifdef _WIN32
    char* getBytes(const wchar_t* file, char* buffer, long long buffer_size, long long* size);
#endif

    long long find(const char* haystack, const size_t hay_size, const char* needle, const size_t needle_size);

    size_t setFolder(char* dest, char* buffer, long long size, long long& i);

    struct IndexedFile {
        const char* path;
        const char* name;
        size_t size;
    };

    struct IndexIterator {
        std::ifstream* file_stream = nullptr;
        char* buffer = nullptr;
        char* folder = new char[512];
        char* file_name = new char[512];
        char* full_path = new char[1024];
        size_t i = 0;
        size_t chunk_size = DEFAULT_CHUNK_SIZE;
        size_t offset = 0;
        size_t total_size = 0;
        size_t size = 0;
        size_t foldl = 0;
        size_t filel = 0;
        size_t pathl = 0;
        size_t file_size = 0;
        unsigned char flags = 0;
        bool read_in_chunks = true;
        bool in_new_folder = false;
        IndexIterator(size_t chunk_size = DEFAULT_CHUNK_SIZE) {
            this->chunk_size = chunk_size > 0 ? chunk_size : DEFAULT_CHUNK_SIZE;
        }
        IndexIterator(const char* file, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
        IndexIterator(std::string file, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
        IndexIterator(std::filesystem::path file, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
        IndexIterator(const char* file, bool read_in_chunks, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), read_in_chunks, chunk_size) {}
#ifdef _WIN32
        IndexIterator(const wchar_t* file, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), true, chunk_size) {}
        IndexIterator(const wchar_t* file, bool read_in_chunks, size_t chunk_size = DEFAULT_CHUNK_SIZE) : IndexIterator(new std::ifstream(file, std::ios::binary), read_in_chunks, chunk_size) {}
#endif
        IndexIterator(std::ifstream* stream, bool read_in_chunks, size_t chunk_size = DEFAULT_CHUNK_SIZE) { open(stream, read_in_chunks, chunk_size); }
        IndexIterator(const IndexIterator&) = delete;
        IndexIterator& operator=(const IndexIterator&) = delete;

        IndexIterator(size_t size, char* buffer, bool copy_buffer = true) {
            read_in_chunks = false;
            if (copy_buffer) {
                this->buffer = new char[size];
                std::memcpy(this->buffer, buffer, size);
            }
            else {
                this->buffer = buffer;
            }
            total_size = this->size = size;
            flags = this->buffer[0];
            i = size > 0 ? 1 : 0;
        }
        void open(std::ifstream* stream, bool read_in_chunks, size_t chunk_size = DEFAULT_CHUNK_SIZE) {
            if (!(stream && (*stream).good())) {
                throw std::exception("Invalid stream provided");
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
                (*file_stream).seekg(offset, 0);
                (*file_stream).read(this->buffer, total_size);
                (*file_stream).close();
                size = total_size;
                delete file_stream;
                file_stream = nullptr;
            }

            flags = buffer[0];

            i++;
        }
        ~IndexIterator() {
            if (buffer != nullptr) delete[] buffer;
            delete[] folder;
            delete[] file_name;
            delete[] full_path;
            if (file_stream != nullptr) {
                (*file_stream).close();
                delete file_stream;
            }
        }
        // Flags
        inline bool hasFlag(IndexFlag flag) const { return (flags & flag) != 0; }

        // Index
        bool readChunk(size_t cursor, size_t len = 0) {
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
        bool ensureChunk(size_t len = 0) {
            return i + len < size || readChunk(offset + i);
        }
        inline bool eof() const {
            return offset + i >= total_size;
        }

        void printF() const {
            std::cout.write(full_path, pathl);
            if (hasFlag(FILESIZE)) std::cout << '\t' << (file_size) << " bytes";
            std::cout.put('\n');
        }
        size_t lastn = 0;
        bool next(const bool return_on_new_folder = false) {
            
            in_new_folder = false;
            while (ensureChunk() && buffer[i] == '|') {
                foldl = 0;
                i++;
                while (ensureChunk() && buffer[i] != '\n') {
                    folder[foldl++] = buffer[i++];
                }
                if (eof()) return false;
                lastn = offset + i;

                folder[foldl] = '\0';
                std::memcpy(full_path, folder, foldl);
                full_path[foldl] = '\\';
                in_new_folder = true;
                i++;
                if (return_on_new_folder) return true;
            }
            if (eof()) return false;

            if (hasFlag(FILESIZE)) {
                if (!ensureChunk(8)) return false;
                if (hasFlag(SIZE_OPTIMISATION)) {
                    const unsigned char sl = buffer[i++];
                    if (sl > sizeof(file_size)) {
                        // malformed/corrupt size width byte
                        // throw std::runtime_error("Invalid encoded file size at byte " + (i-1));
                        std::cerr << "Invalid encoded file size (" << ((int)sl) << ") at byte " << (offset+i) << ", which is " << (i - (lastn - offset)) << " bytes after \\n" << '\n';
                        return 0;
                    }
                    file_size = 0;
                    for (size_t j = 0; j < sl; ++j) {
                        file_size |= static_cast<size_t>(
                            static_cast<unsigned char>(buffer[i++])
                        ) << (8 * j);
                    }
                }
                else if (i + 8 < size) {
                    file_size =
                        (((size_t)(unsigned char)buffer[i++]) << 56) |
                        (((size_t)(unsigned char)buffer[i++]) << 48) |
                        (((size_t)(unsigned char)buffer[i++]) << 40) |
                        (((size_t)(unsigned char)buffer[i++]) << 32) |
                        (((size_t)(unsigned char)buffer[i++]) << 24) |
                        (((size_t)(unsigned char)buffer[i++]) << 16) |
                        (((size_t)(unsigned char)buffer[i++]) << 8) |
                        ((size_t)(unsigned char)buffer[i++]);
                }
            }
            
            filel = 0;
            while (ensureChunk() && buffer[i] != '\n') {
                file_name[filel++] = buffer[i++];
            }
            if (eof()) return false;
            lastn = offset + i;
            i++;

            file_name[filel] = '\0';
            std::memcpy(&full_path[foldl+1], file_name, filel);
            full_path[pathl = foldl + filel + 1] = '\0';
            return true;
        }
        long long lf = 0;
        bool skipToFolder(const char* fold) {
            size_t l = strlen(fold);
            bool f = 0;
            long long nf = 0;
            while (i < size && (nf = find(folder, foldl, fold, l)) == -1 || nf == lf) {
                while (buffer[i++] != '|');
                long long j = i;
                while (i < size && buffer[i] != '\n' && buffer[i] != '\r' && buffer[i] != '|') i++;
                if (i >= size) return 0;
                foldl = (i++) - j;
                std::memcpy(folder, &buffer[j], foldl);
            }
            lf = nf;
            return f;
        }
        char* fileNameCopy() const {
            char* fnc = new char[filel];
            memcpy(fnc, file_name, filel+1);
            return fnc;
        }
    };

    void indexFolder(const char* path, Options options, bool append = false);
}
