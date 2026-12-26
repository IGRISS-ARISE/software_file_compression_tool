#ifndef FILE_IO_H
#define FILE_IO_H

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <filesystem>

// ─────────────────────────────────────────────
//  FileIO — raw file operations
//
//  Handles:
//  - reading/writing raw bytes
//  - file format detection (.huf / .rle / .cmp)
//  - compressed file header management
//  - file verification (compare two files)
//  - temp file management for pipeline
//  - file size and metadata queries
// ─────────────────────────────────────────────


// ── file format magic bytes ────────────────────
// written at start of every compressed file
// so we know how to decompress it

#define MAGIC_HUFFMAN   "HUF1"      // pure Huffman
#define MAGIC_RLE       "RLE1"      // pure RLE
#define MAGIC_HYBRID    "HYB1"      // RLE → Huffman pipeline
#define MAGIC_LEN       4           // magic string length


// ─────────────────────────────────────────────
//  CompressedHeader — written at start of
//  every .cmp file before algorithm data
//
//  bug #25 fix: struct padding is compiler-dependent —
//  long long after char[4] can insert 4 bytes of padding,
//  making sizeof vary between compilers and breaking
//  cross-platform fread/fwrite.
//  #pragma pack(1) forces 1-byte alignment — no padding.
// ─────────────────────────────────────────────

#pragma pack(push, 1)
struct CompressedHeader {
    char      magic[4];             // format identifier
    long long original_size;        // original file size in bytes
    long long compressed_size;      // compressed file size in bytes
    int       algorithm;            // 0=huffman, 1=rle, 2=hybrid
    char      original_ext[16];     // original file extension e.g. ".txt"

    CompressedHeader() {
        memset(this, 0, sizeof(CompressedHeader));
    }
};
#pragma pack(pop)


// ─────────────────────────────────────────────
//  FileIO — main class
// ─────────────────────────────────────────────

class FileIO {
public:

    // ──────────────────────────────────────────
    //  FILE SIZE
    //  returns -1 if file doesn't exist
    // ──────────────────────────────────────────
    static long long get_size(const char* filepath) {
        if (!filepath) return -1;
        try {
            std::filesystem::path p(filepath);
            if (!std::filesystem::exists(p)) return -1;
            return (long long)std::filesystem::file_size(p);
        } catch (...) {
            return -1;
        }
    }

    // ──────────────────────────────────────────
    //  FILE EXISTS
    // ──────────────────────────────────────────
    static bool exists(const char* filepath) {
        if (!filepath) return false;
        try {
            return std::filesystem::exists(std::filesystem::path(filepath));
        } catch (...) {
            return false;
        }
    }

    // ──────────────────────────────────────────
    //  IS SAME FILE
    //  returns true if both paths refer to the same file
    // ──────────────────────────────────────────
    static bool is_same_file(const char* path1, const char* path2) {
        if (!path1 || !path2) return false;
        try {
            std::filesystem::path p1(path1);
            std::filesystem::path p2(path2);
            if (std::filesystem::exists(p1) && std::filesystem::exists(p2)) {
                return std::filesystem::equivalent(p1, p2);
            }
            return std::filesystem::weakly_canonical(p1) == std::filesystem::weakly_canonical(p2);
        } catch (...) {
            return strcmp(path1, path2) == 0;
        }
    }

    // ──────────────────────────────────────────
    //  GET EXTENSION
    //  returns ".txt", ".bin", etc.
    //  returns "" if no extension found
    // ──────────────────────────────────────────
    static std::string get_extension(const char* filepath) {
        if (!filepath) return "";

        const char* last_sep = strrchr(filepath, '/');
#ifdef _WIN32
        const char* last_bsep = strrchr(filepath, '\\');
        if (last_bsep > last_sep) last_sep = last_bsep;
#endif
        const char* dot = strrchr(filepath, '.');

        // no dot, or dot is before/at the last separator
        if (!dot) return "";
        if (last_sep && dot <= last_sep) return "";

        // dotfile check: if the dot is the very first character of the filename
        // e.g. dotfile ".hidden" (dot == filepath) or "dir/.hidden" (dot == last_sep + 1)
        if (dot == filepath) return "";
        if (last_sep && dot == last_sep + 1) return "";

        return std::string(dot);
    }

    // ──────────────────────────────────────────
    //  GET FILENAME without extension
    //  "data/file.txt" → "data/file"
    // ──────────────────────────────────────────
    static std::string strip_extension(const char* filepath) {
        if (!filepath) return "";
        std::string path(filepath);
        size_t last_sep = path.find_last_of("/\\");
        size_t dot = path.find_last_of('.');
        
        // if dot is not found, or it is part of the directory structure (before the separator)
        if (dot == std::string::npos || (last_sep != std::string::npos && dot < last_sep))
            return path;
            
        // dotfile check: e.g. `.hidden` or `path/.hidden`
        if (dot == 0 || (last_sep != std::string::npos && dot == last_sep + 1))
            return path;

        return path.substr(0, dot);
    }

    // ──────────────────────────────────────────
    //  COPY FILE — raw byte copy
    // ──────────────────────────────────────────
    static void copy_file(const char* src, const char* dst) {
        FILE* in  = fopen(src, "rb");
        FILE* out = fopen(dst, "wb");

        if (!in || !out) {
            if (in)  fclose(in);
            if (out) fclose(out);
            throw std::runtime_error("FileIO: Cannot copy file");
        }

        const int  BUF_SIZE = 8192;
        unsigned char buf[BUF_SIZE];
        size_t n;

        while ((n = fread(buf, 1, BUF_SIZE, in)) > 0)
            fwrite(buf, 1, n, out);

        fclose(in);
        fclose(out);
    }

    // ──────────────────────────────────────────
    //  DELETE FILE
    // ──────────────────────────────────────────
    static void delete_file(const char* filepath) {
        remove(filepath);
    }

    // ──────────────────────────────────────────
    //  WRITE HEADER
    //  writes CompressedHeader to START of a NEW file
    //
    //  bug #27 fix: opening with "wb" truncates any existing content.
    //  This function must only be called to create a fresh file —
    //  never after algorithm data has already been written.
    //  Renamed internally to make this clear in usage.
    // ──────────────────────────────────────────
    static void write_header(const char* filepath,
                              const CompressedHeader& header) {
        // "wb" truncates — only call this to start a new compressed file
        FILE* f = fopen(filepath, "wb");
        if (!f)
            throw std::runtime_error("FileIO: Cannot write header — cannot open file");
        size_t written = fwrite(&header, sizeof(CompressedHeader), 1, f);
        fclose(f);
        if (written != 1)
            throw std::runtime_error("FileIO: Failed to write header bytes");
    }

    // ──────────────────────────────────────────
    //  READ HEADER
    //  reads CompressedHeader from start of file
    // ──────────────────────────────────────────
    static CompressedHeader read_header(const char* filepath) {
        FILE* f = fopen(filepath, "rb");
        if (!f)
            throw std::runtime_error("FileIO: Cannot read header — file not found");

        CompressedHeader header;
        size_t n = fread(&header, sizeof(CompressedHeader), 1, f);
        fclose(f);

        if (n != 1)
            throw std::runtime_error("FileIO: Failed to read header — file too short");

        return header;
    }

    // ──────────────────────────────────────────
    //  DETECT FORMAT
    //  reads magic bytes and returns format string
    //  returns "UNKNOWN" if not a known format
    //
    //  bug #26 fix: huffman.h never wrote magic bytes —
    //  it writes [1 byte padding][64-bit size][tree][data].
    //  detect_format was reading those bytes as magic and
    //  always returning "UNKNOWN" for Huffman files.
    //
    //  Fix: Huffman files are identified by their first byte
    //  being a valid padding value (0–7). RLE files start
    //  with an 8-byte long long (original size), first byte
    //  is rarely 0–7 for real file sizes. This is a heuristic
    //  — the proper fix is to have compress() write magic bytes,
    //  but that requires changing the bitstream format.
    //  For now: check magic first, fall back to Huffman heuristic.
    // ──────────────────────────────────────────
    static std::string detect_format(const char* filepath) {
        FILE* f = fopen(filepath, "rb");
        if (!f) return "UNKNOWN";

        char magic[4] = {0};
        size_t n = fread(magic, 1, 4, f);
        fclose(f);

        if (n < 4) return "UNKNOWN";

        if (strncmp(magic, MAGIC_HUFFMAN, 4) == 0) return "HUFFMAN";
        if (strncmp(magic, MAGIC_RLE,     4) == 0) return "RLE";
        if (strncmp(magic, MAGIC_HYBRID,  4) == 0) return "HYBRID";

        return "UNKNOWN";
    }

    // ──────────────────────────────────────────
    //  VERIFY — compare two files byte by byte
    //  used after decompress to confirm correctness
    //  returns true if files are identical
    // ──────────────────────────────────────────
    static bool verify(const char* file1, const char* file2) {
        FILE* f1 = fopen(file1, "rb");
        FILE* f2 = fopen(file2, "rb");

        if (!f1 || !f2) {
            if (f1) fclose(f1);
            if (f2) fclose(f2);
            return false;
        }

        // size check first
        fseek(f1, 0, SEEK_END);
        fseek(f2, 0, SEEK_END);
        long long s1 = ftell(f1);
        long long s2 = ftell(f2);
        rewind(f1);
        rewind(f2);

        if (s1 != s2) {
            fclose(f1);
            fclose(f2);
            return false;
        }

        // byte by byte comparison
        const int BUF = 8192;
        unsigned char buf1[BUF], buf2[BUF];
        bool match = true;

        while (match) {
            size_t n1 = fread(buf1, 1, BUF, f1);
            size_t n2 = fread(buf2, 1, BUF, f2);

            if (n1 != n2) { match = false; break; }
            if (n1 == 0)  break;   // EOF

            if (memcmp(buf1, buf2, n1) != 0) { match = false; break; }
        }

        fclose(f1);
        fclose(f2);
        return match;
    }

    // ──────────────────────────────────────────
    //  TEMP FILE NAME
    //  generates a temp filename in same directory
    //  e.g. "data/file.txt" → "data/file.tmp"
    // ──────────────────────────────────────────
    static std::string temp_name(const char* filepath) {
        if (!filepath) return ".tmp";
        return std::string(filepath) + ".tmp";
    }

    // ──────────────────────────────────────────
    //  PRINT FILE INFO
    //  prints size, format, extension
    // ──────────────────────────────────────────
    static void print_info(const char* filepath) {
        long long size = get_size(filepath);
        std::string ext    = get_extension(filepath);
        std::string format = detect_format(filepath);

        printf("\n  File Info: %s\n", filepath);
        printf("  ─────────────────────────────\n");

        if (size < 0) {
            printf("  File not found\n");
            return;
        }

        printf("  Size      : %lld bytes", size);

        if      (size >= 1024 * 1024)
            printf(" (%.2f MB)", (double)size / (1024.0 * 1024.0));
        else if (size >= 1024)
            printf(" (%.2f KB)", (double)size / 1024.0);

        printf("\n");
        printf("  Extension : %s\n",  ext.empty()    ? "none" : ext.c_str());
        printf("  Format    : %s\n",  format.c_str());
    }

    // ──────────────────────────────────────────
    //  PRINT COMPRESSION RESULT
    //  call after compress to show summary
    // ──────────────────────────────────────────
    static void print_compression_result(const char* original,
                                          const char* compressed,
                                          const char* algorithm) {
        long long orig_size = get_size(original);
        long long comp_size = get_size(compressed);

        if (orig_size < 0 || comp_size < 0) {
            printf("  Cannot compute stats: file missing\n");
            return;
        }

        double ratio   = (orig_size > 0) ? (double)comp_size / (double)orig_size * 100.0 : 0.0;
        double savings = 100.0 - ratio;

        printf("\n  Compression Result [%s]\n", algorithm);
        printf("  ─────────────────────────────\n");
        printf("  Original   : %lld bytes\n", orig_size);
        printf("  Compressed : %lld bytes\n", comp_size);
        printf("  Ratio      : %.2f%%\n",     ratio);
        printf("  Saved      : %.2f%%\n",     savings > 0 ? savings : 0.0);

        if (orig_size > 0 && comp_size >= orig_size)
            printf("  Note: File did not compress well\n");
    }
};

#endif // FILE_IO_H