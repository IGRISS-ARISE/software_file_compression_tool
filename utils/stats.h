#ifndef STATS_H
#define STATS_H

#include <cstdio>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <filesystem>

// ─────────────────────────────────────────────
//  Stats — compression statistics & analysis
//
//  Computes:
//  - Compression ratio
//  - Space savings
//  - Shannon entropy of input file
//  - Byte frequency distribution
//  - Average bits per byte (theoretical minimum)
//  - Huffman efficiency vs theoretical minimum
// ─────────────────────────────────────────────

class Stats {
private:
    // frequency of each byte (0–255)
    long long freq[256];
    long long total_bytes;
    bool      computed;

    // ── compute freq array from file ───────────
    void compute_frequencies(const char* filepath) {
        memset(freq,  0, sizeof(freq));
        total_bytes = 0;
        computed    = true;

        FILE* f = fopen(filepath, "rb");
        if (!f)
            throw std::runtime_error("Stats: Cannot open file");

        unsigned char byte;
        while (fread(&byte, 1, 1, f) == 1) {
            freq[(int)byte]++;
            total_bytes++;
        }
        fclose(f);
    }

public:
    Stats() : total_bytes(0), computed(false) {
        memset(freq, 0, sizeof(freq));
    }

    // ──────────────────────────────────────────
    //  ENTROPY
    //  Shannon entropy in bits per byte
    //  H = -sum(p * log2(p))
    //  Lower entropy = more compressible
    //  Max entropy = 8.0 (perfectly random data)
    // ──────────────────────────────────────────
    double compute_entropy(const char* filepath) {
        compute_frequencies(filepath);

        if (total_bytes == 0) return 0.0;

        double entropy = 0.0;
        for (int i = 0; i < 256; i++) {
            if (freq[i] == 0) continue;
            double p = (double)freq[i] / (double)total_bytes;
            entropy -= p * log2(p);
        }
        return entropy;
    }

    // ──────────────────────────────────────────
    //  COMPRESSION RATIO
    //  ratio < 1.0 = compressed smaller (good)
    //  ratio > 1.0 = compressed larger  (bad)
    // ──────────────────────────────────────────
    static double compression_ratio(long long original, long long compressed) {
        if (original == 0) return 0.0;
        return (double)compressed / (double)original;
    }

    // ──────────────────────────────────────────
    //  SPACE SAVINGS (percentage)
    //  positive = file got smaller
    //  negative = file got larger
    // ──────────────────────────────────────────
    static double space_savings(long long original, long long compressed) {
        if (original == 0) return 0.0;
        return (1.0 - (double)compressed / (double)original) * 100.0;
    }

    // ──────────────────────────────────────────
    //  UNIQUE BYTES
    //  how many distinct byte values exist
    //  fewer unique bytes = better Huffman efficiency
    // ──────────────────────────────────────────
    int unique_bytes() {
        // bug #31 fix: silently returned 0 if called before compute_entropy()
        // Now throws clearly so caller knows they called in wrong order
        if (!computed)
            throw std::runtime_error("Stats: call compute_entropy() before unique_bytes()");
        int count = 0;
        for (int i = 0; i < 256; i++)
            if (freq[i] > 0) count++;
        return count;
    }

    // ──────────────────────────────────────────
    //  MOST FREQUENT BYTE
    //  returns byte value and its count
    // ──────────────────────────────────────────
    void most_frequent_byte(unsigned char& byte_out, long long& count_out) {
        // bug #31 fix: silently returned byte 0 with count 0 if called
        // before compute_entropy() — now throws clearly
        if (!computed)
            throw std::runtime_error("Stats: call compute_entropy() before most_frequent_byte()");
        byte_out  = 0;
        count_out = 0;
        for (int i = 0; i < 256; i++) {
            if (freq[i] > count_out) {
                count_out = freq[i];
                byte_out  = (unsigned char)i;
            }
        }
    }

    // ──────────────────────────────────────────
    //  PRINT FULL REPORT
    //  call after compression is complete
    // ──────────────────────────────────────────
    void print_report(const char* original_file,
                       const char* compressed_file,
                       const char* algorithm,
                       double      compress_time_ms,
                       double      decompress_time_ms) {

        // file sizes via C++17 filesystem
        long long orig_size = 0;
        long long comp_size = 0;
        try {
            orig_size = (long long)std::filesystem::file_size(original_file);
            comp_size = (long long)std::filesystem::file_size(compressed_file);
        } catch (...) {
            throw std::runtime_error("Stats: Cannot get file sizes for report");
        }

        // entropy of original
        double entropy  = compute_entropy(original_file);
        int    unique   = unique_bytes();

        unsigned char top_byte;
        long long     top_count;
        most_frequent_byte(top_byte, top_count);

        double ratio    = compression_ratio(orig_size, comp_size);
        double savings  = space_savings(orig_size, comp_size);

        // theoretical minimum: entropy * total_bytes / 8
        long long theoretical_min = (long long)ceil(entropy * total_bytes / 8.0);
        double    efficiency      = (theoretical_min > 0)
                                  ? (double)theoretical_min / (double)comp_size * 100.0
                                  : 0.0;

        // ── print ──────────────────────────────
        printf("\n");
        printf("  ╔══════════════════════════════════════╗\n");
        printf("  ║       COMPRESSION REPORT             ║\n");
        printf("  ╚══════════════════════════════════════╝\n");
        printf("\n");
        printf("  Algorithm         : %s\n",   algorithm);
        printf("\n");
        printf("  ── File Sizes ─────────────────────────\n");
        printf("  Original          : %lld bytes",  orig_size);
        print_human(orig_size);
        printf("  Compressed        : %lld bytes",  comp_size);
        print_human(comp_size);
        printf("  Theoretical min   : %lld bytes",  theoretical_min);
        print_human(theoretical_min);
        printf("\n");
        printf("  ── Compression ────────────────────────\n");
        printf("  Ratio             : %.4f\n",   ratio);
        printf("  Space saved       : %.2f%%\n", savings);
        printf("  Huffman efficiency: %.2f%%\n", efficiency);
        printf("\n");
        printf("  ── Input Analysis ─────────────────────\n");
        printf("  Total bytes       : %lld\n",  total_bytes);
        printf("  Unique bytes      : %d / 256\n", unique);
        printf("  Shannon entropy   : %.4f bits/byte\n", entropy);
        printf("  Most frequent     : byte %d", (int)top_byte);
        if (top_byte >= 32 && top_byte < 127)
            printf(" ('%c')", top_byte);
        printf(" — %lld times", top_count);
        if (total_bytes > 0) {
            printf(" (%.1f%%)\n", (double)top_count / (double)total_bytes * 100.0);
        } else {
            printf(" (0.0%%)\n");
        }
        printf("\n");
        printf("  ── Performance ────────────────────────\n");
        printf("  Compress time     : %.2f ms\n",   compress_time_ms);
        printf("  Decompress time   : %.2f ms\n",   decompress_time_ms);

        if (orig_size > 0) {
            // bug #29 fix: decompress_time_ms passed as 0.0 from main → div by zero
            // bug #30 fix: compress_time_ms rounds to 0.0 on tiny files → div by zero
            // guard both with epsilon check before dividing
            if (compress_time_ms > 0.0) {
                double comp_speed = (double)orig_size / 1024.0
                                    / (compress_time_ms / 1000.0);
                printf("  Compress speed    : %.2f KB/s\n", comp_speed);
            } else {
                printf("  Compress speed    : N/A (time too small to measure)\n");
            }

            if (decompress_time_ms > 0.0) {
                double decomp_speed = (double)orig_size / 1024.0
                                      / (decompress_time_ms / 1000.0);
                printf("  Decompress speed  : %.2f KB/s\n", decomp_speed);
            } else {
                printf("  Decompress speed  : N/A (not measured)\n");
            }
        }

        printf("\n");
        printf("  ── Verdict ────────────────────────────\n");
        if (savings >= 50.0)
            printf("  Excellent compression (>= 50%% saved)\n");
        else if (savings >= 20.0)
            printf("  Good compression (>= 20%% saved)\n");
        else if (savings > 0.0)
            printf("  Mild compression (< 20%% saved)\n");
        else
            printf("  No compression benefit on this file\n");

        if (entropy > 7.5)
            printf("  Note: High entropy input — hard to compress further\n");
        else if (entropy < 4.0)
            printf("  Note: Low entropy input — highly compressible\n");

        printf("\n");
    }

    // ──────────────────────────────────────────
    //  PRINT BYTE FREQUENCY TABLE
    //  top N most frequent bytes
    // ──────────────────────────────────────────
    void print_frequency_table(const char* filepath, int top_n = 10) {
        compute_frequencies(filepath);

        // simple selection sort for top_n (256 items max, no need for heap)
        bool printed[256] = {false};

        printf("\n  Top %d Byte Frequencies\n", top_n);
        printf("  ──────────────────────────────────────\n");
        printf("  Rank | Byte | Char | Count      | %%\n");
        printf("  -----|------|------|------------|-------\n");

        for (int rank = 1; rank <= top_n; rank++) {
            long long max_count = -1;
            int       max_idx   = -1;

            for (int i = 0; i < 256; i++) {
                if (!printed[i] && freq[i] > max_count) {
                    max_count = freq[i];
                    max_idx   = i;
                }
            }

            // bug #32 fix: old condition was max_count == 0 which never
            // triggered because max_count starts at -1, not 0.
            // Correct check: max_idx == -1 means no bytes found at all,
            // max_count <= 0 means remaining bytes all have zero frequency.
            if (max_idx == -1 || max_count <= 0) break;

            printed[max_idx] = true;
            double pct = (double)max_count / (double)total_bytes * 100.0;
            char   ch  = (max_idx >= 32 && max_idx < 127)
                       ? (char)max_idx : '.';

            printf("  %4d | %4d |  '%c'  | %-10lld | %.2f%%\n",
                   rank, max_idx, ch, max_count, pct);
        }
        printf("\n");
    }

private:
    // ── helper: print size in KB or MB ─────────
    static void print_human(long long size) {
        if      (size >= 1024 * 1024)
            printf(" (%.2f MB)\n", (double)size / (1024.0 * 1024.0));
        else if (size >= 1024)
            printf(" (%.2f KB)\n", (double)size / 1024.0);
        else
            printf("\n");
    }
};

#endif // STATS_H