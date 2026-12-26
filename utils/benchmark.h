#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>
// bug #33 fix: clock() measures CPU time, not wall time.
// I/O-heavy operations show near-zero CPU time even if they
// take 2 seconds. Use chrono for real wall-clock timing.
#include <chrono>

// ─────────────────────────────────────────────
//  Benchmark — measures time and memory usage
//  for compression and decompression operations
//
//  Uses clock() for cross-platform timing
//  Tracks multiple runs and computes averages
// ─────────────────────────────────────────────

// ── single benchmark result ────────────────────
struct BenchResult {
    char   label[64];           // e.g. "Huffman Compress"
    double time_ms;             // wall time in milliseconds
    long long input_size;       // input file size in bytes
    long long output_size;      // output file size in bytes
    double throughput_kbps;     // KB/s processed

    BenchResult() {
        memset(label, 0, sizeof(label));
        time_ms        = 0.0;
        input_size     = 0;
        output_size    = 0;
        throughput_kbps = 0.0;
    }
};


class Benchmark {
private:
    // store up to 16 results
    BenchResult results[16];
    int         result_count;

    // bug #33 fix: use chrono steady_clock for wall time
    // clock() only measures CPU time — useless for I/O benchmarks
    std::chrono::steady_clock::time_point start_time;
    bool        running;

    // ── file size helper ───────────────────────
    static long long file_size(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return 0;
        fseek(f, 0, SEEK_END);
        long long s = ftell(f);
        fclose(f);
        return s;
    }

public:
    Benchmark() : result_count(0), running(false) {}

    // ──────────────────────────────────────────
    //  START — begin timing
    // ──────────────────────────────────────────
    void start() {
        // bug #35 fix: warn if start() called twice without stop()
        // old code silently reset start_tick losing previous timing
        if (running)
            printf("  Benchmark warning: start() called while already running — resetting timer\n");
        running    = true;
        start_time = std::chrono::steady_clock::now();
    }

    // ──────────────────────────────────────────
    //  STOP — end timing, store result
    //  label      : name for this measurement
    //  input_file : file that was processed
    //  output_file: file that was produced
    // ──────────────────────────────────────────
    void stop(const char* label,
              const char* input_file,
              const char* output_file) {

        // capture time immediately before anything else
        auto end_time = std::chrono::steady_clock::now();

        if (!running)
            throw std::runtime_error("Benchmark: stop() called before start()");

        running = false;

        if (result_count >= 16)
            throw std::runtime_error("Benchmark: result buffer full");

        BenchResult& r = results[result_count++];

        // bug #34 fix: strncpy does not null-terminate if label is
        // exactly 63 chars — explicitly set last byte to '\0'
        strncpy(r.label, label, 63);
        r.label[63] = '\0';

        // bug #33 fix: wall time via chrono instead of clock()
        r.time_ms = std::chrono::duration<double, std::milli>(
                        end_time - start_time).count();

        r.input_size  = file_size(input_file);
        r.output_size = file_size(output_file);

        if (r.time_ms > 0.0)
            r.throughput_kbps = (double)r.input_size
                                / 1024.0
                                / (r.time_ms / 1000.0);
        else
            r.throughput_kbps = 0.0;
    }

    // ──────────────────────────────────────────
    //  GET RESULT — fetch by label
    //  returns nullptr if not found
    // ──────────────────────────────────────────
    const BenchResult* get(const char* label) const {
        for (int i = 0; i < result_count; i++)
            if (strncmp(results[i].label, label, 63) == 0)
                return &results[i];
        return nullptr;
    }

    // ──────────────────────────────────────────
    //  GET TIME MS — quick fetch by label
    //  returns -1.0 if label not found
    // ──────────────────────────────────────────
    double get_time_ms(const char* label) const {
        const BenchResult* r = get(label);
        return r ? r->time_ms : -1.0;
    }

    // ──────────────────────────────────────────
    //  RESET — clear all stored results
    // ──────────────────────────────────────────
    void reset() {
        result_count = 0;
        running      = false;
    }

    // ──────────────────────────────────────────
    //  PRINT ALL RESULTS — formatted table
    // ──────────────────────────────────────────
    void print_all() const {
        printf("\n  ── Benchmark Results ──────────────────────────────────\n");
        printf("  %-28s %10s %12s %12s %14s\n",
               "Operation", "Time(ms)", "Input(KB)", "Output(KB)", "Speed(KB/s)");
        printf("  %-28s %10s %12s %12s %14s\n",
               "─────────────────────────────",
               "─────────",
               "───────────",
               "───────────",
               "─────────────");

        for (int i = 0; i < result_count; i++) {
            const BenchResult& r = results[i];
            printf("  %-28s %10.2f %12.2f %12.2f %14.2f\n",
                   r.label,
                   r.time_ms,
                   (double)r.input_size  / 1024.0,
                   (double)r.output_size / 1024.0,
                   r.throughput_kbps);
        }
        printf("\n");
    }

    // ──────────────────────────────────────────
    //  COMPARE — compare two operations
    //  prints which was faster and by how much
    // ──────────────────────────────────────────
    void compare(const char* label1, const char* label2) const {
        const BenchResult* r1 = get(label1);
        const BenchResult* r2 = get(label2);

        if (!r1 || !r2) {
            printf("  Compare: one or both labels not found\n");
            return;
        }

        printf("\n  ── Comparison: %s vs %s ──\n", label1, label2);

        if (r1->time_ms < r2->time_ms) {
            double factor = r2->time_ms / r1->time_ms;
            printf("  %s is faster by %.2fx\n", label1, factor);
        } else if (r2->time_ms < r1->time_ms) {
            double factor = r1->time_ms / r2->time_ms;
            printf("  %s is faster by %.2fx\n", label2, factor);
        } else {
            printf("  Both operations took equal time\n");
        }

        printf("  %s : %.2f ms @ %.2f KB/s\n",
               label1, r1->time_ms, r1->throughput_kbps);
        printf("  %s : %.2f ms @ %.2f KB/s\n",
               label2, r2->time_ms, r2->throughput_kbps);
        printf("\n");
    }
};

#endif // BENCHMARK_H