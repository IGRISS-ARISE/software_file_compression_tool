#ifndef RLE_H
#define RLE_H

#include <cstdio>
#include <stdexcept>
#include "../utils/file_io.h"

// ─────────────────────────────────────────────
//  RLE — Run Length Encoding
//
//  Encoding format per run:
//  [1 byte: count] [1 byte: value]
//
//  count = 1–255 (how many times byte repeats)
//  value = the repeated byte
//
//  Example:
//  Input : AAABBBBBCC
//  Output: 03 41 05 42 02 43   (hex)
//           ^  ^   ^  ^   ^  ^
//           3  'A' 5  'B' 2  'C'
//
//  Works best as preprocessor before Huffman
//  on files with long repeated byte runs
//  (BMP images, log files, binary data)
// ─────────────────────────────────────────────

class RLE {
private:

    // ── write one run to output file ───────────
    void write_run(FILE* out, unsigned char byte, long long count) {
        // split runs longer than 255 into chunks
        while (count > 0) {
            long long chunk = (count > 255) ? 255 : count;
            unsigned char c = (unsigned char)chunk;
            fwrite(&c,    1, 1, out);   // count byte
            fwrite(&byte, 1, 1, out);   // value byte
            count -= chunk;
        }
    }

public:

    // ──────────────────────────────────────────
    //  ENCODE
    //  input_file  → raw file
    //  output_file → RLE encoded file
    //
    //  Output format:
    //  [4 bytes: magic] [8 bytes: original size] [count|byte pairs...]
    // ──────────────────────────────────────────
    void encode(const char* input_file, const char* output_file) {
        FILE* in = fopen(input_file, "rb");
        if (!in)
            throw std::runtime_error("RLE: Cannot open input file");

        // get original size via FileIO to handle >2GB files
        long long original_size = FileIO::get_size(input_file);

        if (original_size == 0) {
            fclose(in);
            FILE* out = fopen(output_file, "wb");
            if (!out)
                throw std::runtime_error("RLE: Cannot open output file");
            fwrite("RLE1", 1, 4, out);
            long long zero = 0;
            fwrite(&zero, sizeof(long long), 1, out);
            fclose(out);
            return;
        }

        FILE* out = fopen(output_file, "wb");
        if (!out) {
            fclose(in);
            throw std::runtime_error("RLE: Cannot open output file");
        }

        // write magic bytes first (4 bytes)
        fwrite("RLE1", 1, 4, out);

        // write original size header (8 bytes)
        fwrite(&original_size, sizeof(long long), 1, out);

        // read first byte to start
        unsigned char curr, prev;
        long long count = 0;

        // bug #22 fix: if fread fails here, out is already open with header written.
        // Must close both files cleanly before returning and delete the partial output.
        if (fread(&prev, 1, 1, in) != 1) {
            fclose(in);
            fclose(out);
            remove(output_file);
            throw std::runtime_error("RLE: Failed to read first byte of input");
        }
        count = 1;

        // scan through file building runs
        while (fread(&curr, 1, 1, in) == 1) {
            if (curr == prev) {
                count++;
            } else {
                write_run(out, prev, count);
                prev  = curr;
                count = 1;
            }
        }

        // flush last run
        write_run(out, prev, count);

        fclose(in);
        fclose(out);
    }

    // ──────────────────────────────────────────
    //  DECODE
    //  input_file  → RLE encoded file
    //  output_file → restored original file
    // ──────────────────────────────────────────
    void decode(const char* input_file, const char* output_file) {
        FILE* in = fopen(input_file, "rb");
        if (!in)
            throw std::runtime_error("RLE: Cannot open input file for decoding");

        // read and verify magic bytes
        char magic[4] = {0};
        if (fread(magic, 1, 4, in) != 4 || strncmp(magic, "RLE1", 4) != 0) {
            fclose(in);
            throw std::runtime_error("RLE: Cannot read magic header or invalid magic bytes");
        }

        // check fread return
        long long original_size = 0;
        if (fread(&original_size, sizeof(long long), 1, in) != 1) {
            fclose(in);
            throw std::runtime_error("RLE: Cannot read header — file is corrupt or too short");
        }

        if (original_size < 0) {
            fclose(in);
            throw std::runtime_error("RLE: Invalid original size in header");
        }

        FILE* out = fopen(output_file, "wb");
        if (!out) {
            fclose(in);
            throw std::runtime_error("RLE: Cannot open output file for decoding");
        }

        if (original_size == 0) {
            fclose(in);
            fclose(out);
            return;
        }

        long long decoded  = 0;
        unsigned char count_byte, value_byte;

        // read count|value pairs and expand them
        while (decoded < original_size &&
               fread(&count_byte, 1, 1, in) == 1 &&
               fread(&value_byte, 1, 1, in) == 1) {

            int count = (int)count_byte;
            for (int i = 0; i < count && decoded < original_size; i++) {
                fwrite(&value_byte, 1, 1, out);
                decoded++;
            }
        }

        fclose(in);
        fclose(out);

        // delete partial output before throwing
        if (decoded != original_size) {
            remove(output_file);
            throw std::runtime_error("RLE: Decoded size mismatch — file may be corrupt");
        }
    }

    // ──────────────────────────────────────────
    //  STATS
    //  prints compression ratio for RLE pass
    // ──────────────────────────────────────────
    void print_stats(const char* input_file, const char* output_file) {
        long long in_size  = FileIO::get_size(input_file);
        long long out_size = FileIO::get_size(output_file);

        if (in_size < 0 || out_size < 0) {
            throw std::runtime_error("RLE stats: Cannot open files");
        }

        double ratio   = (double)out_size / (double)in_size * 100.0;
        double savings = 100.0 - ratio;

        printf("\n  RLE Compression Stats\n");
        printf("  ─────────────────────────────\n");
        printf("  Original size   : %lld bytes\n", in_size);
        printf("  Compressed size : %lld bytes\n", out_size);
        printf("  Ratio           : %.2f%%\n",     ratio);
        printf("  Space saved     : %.2f%%\n",     savings > 0 ? savings : 0.0);

        if (out_size > in_size)
            printf("  Warning: RLE expanded file (low repetition input)\n");
    }

    // ──────────────────────────────────────────
    //  CHECK — is RLE worth running on this file?
    //  samples first 4KB and estimates run density
    //  returns true if RLE likely helps
    // ──────────────────────────────────────────
    bool should_use_rle(const char* input_file) {
        FILE* in = fopen(input_file, "rb");
        if (!in) return false;

        // bug #24 note: 4096 bytes on stack — safe on all desktop/server targets.
        // Made static const so size is a compile-time constant, not a VLA.
        static const int SAMPLE = 4096;
        unsigned char buf[SAMPLE];
        int n = (int)fread(buf, 1, SAMPLE, in);
        fclose(in);

        if (n < 2) return false;

        int runs        = 1;
        int total_bytes = n;

        for (int i = 1; i < n; i++)
            if (buf[i] != buf[i - 1])
                runs++;

        // avg run length > 2 means RLE is likely beneficial
        double avg_run = (double)total_bytes / (double)runs;
        return avg_run > 2.0;
    }
};

#endif // RLE_H