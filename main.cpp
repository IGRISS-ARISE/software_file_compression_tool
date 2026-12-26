#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <windows.h>
#include "ds/min_heap.h"
#include "ds/hash_map.h"
#include "core/bitstream.h"
#include "core/huffman.h"
#include "core/rle.h"
#include "utils/file_io.h"
#include "utils/benchmark.h"
#include "utils/stats.h"

// Usage:
//  ./compressor compress   huffman  <input>  <output>
//  ./compressor compress   rle      <input>  <output>
//  ./compressor compress   hybrid   <input>  <output>
//  ./compressor decompress huffman  <input>  <output>
//  ./compressor decompress rle      <input>  <output>
//  ./compressor decompress hybrid   <input>  <output>
//  ./compressor info                <file>
//  ./compressor verify              <file1>  <file2>
//  ./compressor benchmark           <input>

void print_usage() {
    printf("\n  File Compression Tool\n");
    printf("  =================================================\n");
    printf("  compress   huffman  <input> <output>\n");
    printf("  compress   rle      <input> <output>\n");
    printf("  compress   hybrid   <input> <output>   (RLE then Huffman)\n");
    printf("  decompress huffman  <input> <output>\n");
    printf("  decompress rle      <input> <output>\n");
    printf("  decompress hybrid   <input> <output>\n");
    printf("  info                <file>\n");
    printf("  verify              <file1> <file2>\n");
    printf("  benchmark           <input>            (runs all algorithms)\n");
    printf("\n");
}

// COMPRESS
void do_compress(const char* algorithm,
                 const char* input,
                 const char* output) {

    if (FileIO::is_same_file(input, output)) {
        throw std::runtime_error("Input and output files must be different");
    }

    Huffman   huffman;
    RLE       rle;
    Benchmark bench;
    Stats     stats;

    if (strcmp(algorithm, "huffman") == 0) {

        printf("  Compressing with Huffman...\n");
        bench.start();
        huffman.compress(input, output, MAGIC_HUFFMAN);
        bench.stop("Huffman Compress", input, output);
        FileIO::print_compression_result(input, output, "Huffman");
        huffman.print_encode_table();

    } else if (strcmp(algorithm, "rle") == 0) {

        printf("  Compressing with RLE...\n");

        if (!rle.should_use_rle(input))
            printf("  Warning: RLE may not help on this file (low repetition)\n");

        bench.start();
        rle.encode(input, output);
        bench.stop("RLE Compress", input, output);
        rle.print_stats(input, output);

    } else if (strcmp(algorithm, "hybrid") == 0) {

        printf("  Compressing with Hybrid (RLE + Huffman)...\n");

        std::string tmp = FileIO::temp_name(input);

        try {
            bench.start();
            rle.encode(input, tmp.c_str());
            bench.stop("RLE pass", input, tmp.c_str());

            bench.start();
            huffman.compress(tmp.c_str(), output, MAGIC_HYBRID);
            bench.stop("Huffman pass", tmp.c_str(), output);
        } catch (...) {
            FileIO::delete_file(tmp.c_str());
            throw;
        }

        FileIO::delete_file(tmp.c_str());
        FileIO::print_compression_result(input, output, "Hybrid");

    } else {
        printf("  Unknown algorithm: %s\n", algorithm);
        print_usage();
        return;
    }

    double compress_ms = 0.0;
    if (strcmp(algorithm, "huffman") == 0) {
        compress_ms = bench.get_time_ms("Huffman Compress");
    } else if (strcmp(algorithm, "rle") == 0) {
        compress_ms = bench.get_time_ms("RLE Compress");
    } else if (strcmp(algorithm, "hybrid") == 0) {
        double rle_ms = bench.get_time_ms("RLE pass");
        double huf_ms = bench.get_time_ms("Huffman pass");
        compress_ms   = (rle_ms  > 0.0 ? rle_ms  : 0.0)
                      + (huf_ms  > 0.0 ? huf_ms  : 0.0);
    }
    if (compress_ms < 0.0) compress_ms = 0.0;

    stats.print_report(input, output, algorithm, compress_ms, 0.0);
    bench.print_all();
}

// DECOMPRESS
void do_decompress(const char* algorithm,
                   const char* input,
                   const char* output) {

    if (FileIO::is_same_file(input, output)) {
        throw std::runtime_error("Input and output files must be different");
    }

    Huffman   huffman;
    RLE       rle;
    Benchmark bench;

    if (strcmp(algorithm, "huffman") == 0) {

        printf("  Decompressing Huffman file...\n");
        bench.start();
        huffman.decompress(input, output, MAGIC_HUFFMAN);
        bench.stop("Huffman Decompress", input, output);

    } else if (strcmp(algorithm, "rle") == 0) {

        printf("  Decompressing RLE file...\n");
        bench.start();
        rle.decode(input, output);
        bench.stop("RLE Decompress", input, output);

    } else if (strcmp(algorithm, "hybrid") == 0) {

        printf("  Decompressing Hybrid file (Huffman then RLE)...\n");

        std::string tmp = FileIO::temp_name(output);

        try {
            bench.start();
            huffman.decompress(input, tmp.c_str(), MAGIC_HYBRID);
            bench.stop("Huffman decompress pass", input, tmp.c_str());

            bench.start();
            rle.decode(tmp.c_str(), output);
            bench.stop("RLE decode pass", tmp.c_str(), output);
        } catch (...) {
            FileIO::delete_file(tmp.c_str());
            throw;
        }

        FileIO::delete_file(tmp.c_str());

    } else {
        printf("  Unknown algorithm: %s\n", algorithm);
        print_usage();
        return;
    }

    bench.print_all();
    printf("  Decompression complete -> %s\n", output);
}

// BENCHMARK - run all algorithms and compare
void do_benchmark(const char* input) {
    Huffman   huffman;
    RLE       rle;
    Benchmark bench;
    Stats     stats;

    const char* huf_out = "bench_huffman.huf";
    const char* huf_dec = "bench_huffman_decoded.bin";
    const char* rle_out = "bench_rle.rle";
    const char* rle_dec = "bench_rle_decoded.bin";
    const char* hyb_out = "bench_hybrid.cmp";
    const char* hyb_dec = "bench_hybrid_decoded.bin";
    const char* hyb_tmp = "bench_hybrid.tmp";

    auto cleanup = [&]() {
        FileIO::delete_file(huf_out);
        FileIO::delete_file(huf_dec);
        FileIO::delete_file(rle_out);
        FileIO::delete_file(rle_dec);
        FileIO::delete_file(hyb_out);
        FileIO::delete_file(hyb_dec);
        FileIO::delete_file(hyb_tmp);
    };

    try {
        printf("\n  Running full benchmark on: %s\n", input);
        FileIO::print_info(input);

        double entropy = stats.compute_entropy(input);
        printf("  Shannon entropy: %.4f bits/byte\n\n", entropy);
        stats.print_frequency_table(input, 10);

        // Huffman
        bench.start();
        huffman.compress(input, huf_out, MAGIC_HUFFMAN);
        bench.stop("Huffman Compress", input, huf_out);

        bench.start();
        huffman.decompress(huf_out, huf_dec, MAGIC_HUFFMAN);
        bench.stop("Huffman Decompress", huf_out, huf_dec);

        printf("  Huffman verify  : %s\n",
               FileIO::verify(input, huf_dec) ? "PASS" : "FAIL");

        // RLE
        bench.start();
        rle.encode(input, rle_out);
        bench.stop("RLE Compress", input, rle_out);

        bench.start();
        rle.decode(rle_out, rle_dec);
        bench.stop("RLE Decompress", rle_out, rle_dec);

        printf("  RLE verify      : %s\n",
               FileIO::verify(input, rle_dec) ? "PASS" : "FAIL");

        // Hybrid
        bench.start();
        rle.encode(input, hyb_tmp);
        bench.stop("Hybrid RLE pass", input, hyb_tmp);

        bench.start();
        huffman.compress(hyb_tmp, hyb_out, MAGIC_HYBRID);
        bench.stop("Hybrid Huffman pass", hyb_tmp, hyb_out);

        bench.start();
        huffman.decompress(hyb_out, hyb_tmp, MAGIC_HYBRID);
        bench.stop("Hybrid Huffman decomp", hyb_out, hyb_tmp);

        bench.start();
        rle.decode(hyb_tmp, hyb_dec);
        bench.stop("Hybrid RLE decomp", hyb_tmp, hyb_dec);

        printf("  Hybrid verify   : %s\n",
               FileIO::verify(input, hyb_dec) ? "PASS" : "FAIL");

        // Results
        bench.print_all();
        bench.compare("Huffman Compress", "RLE Compress");
        bench.compare("Huffman Compress", "Hybrid Huffman pass");

        long long orig = FileIO::get_size(input);
        printf("  == Compression Ratios ==\n");
        printf("  Huffman : %.4f  (%.2f%% saved)\n",
               Stats::compression_ratio(orig, FileIO::get_size(huf_out)),
               Stats::space_savings(orig,    FileIO::get_size(huf_out)));
        printf("  RLE     : %.4f  (%.2f%% saved)\n",
               Stats::compression_ratio(orig, FileIO::get_size(rle_out)),
               Stats::space_savings(orig,    FileIO::get_size(rle_out)));
        printf("  Hybrid  : %.4f  (%.2f%% saved)\n",
               Stats::compression_ratio(orig, FileIO::get_size(hyb_out)),
               Stats::space_savings(orig,    FileIO::get_size(hyb_out)));

    } catch (...) {
        cleanup();
        throw;
    }

    cleanup();
}

// MAIN
int main(int argc, char* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    std::ios::sync_with_stdio(false);
    if (argc < 3) {
        print_usage();
        return 1;
    }

    const char* command = argv[1];

    try {
        if (strcmp(command, "compress") == 0) {
            if (argc < 5) { print_usage(); return 1; }
            do_compress(argv[2], argv[3], argv[4]);
        }

        else if (strcmp(command, "decompress") == 0) {
            if (argc < 5) { print_usage(); return 1; }
            do_decompress(argv[2], argv[3], argv[4]);
        }

        else if (strcmp(command, "info") == 0) {
            if (!FileIO::exists(argv[2])) {
                printf("\n  Error: File '%s' not found.\n\n", argv[2]);
                return 1;
            }

            FileIO::print_info(argv[2]);

            Stats s;
            double entropy = s.compute_entropy(argv[2]);
            printf("  Entropy : %.4f bits/byte\n", entropy);
            s.print_frequency_table(argv[2], 10);
        }

        else if (strcmp(command, "verify") == 0) {
            if (argc < 4) { print_usage(); return 1; }
            bool match = FileIO::verify(argv[2], argv[3]);
            printf("\n  Verify: %s\n\n",
                   match ? "FILES MATCH - decompression correct"
                         : "FILES DIFFER - decompression error");
            return match ? 0 : 1;
        }

        else if (strcmp(command, "compress-image") == 0) {
            if (argc < 5) {
                printf("\n  Usage: ./compressor compress-image <input> <output> <quality> [scale]\n\n");
                return 1;
            }
            int quality = std::atoi(argv[4]);
            float scale = 1.0f;
            if (argc >= 6) {
                scale = (float)std::atof(argv[5]);
            }
        }

        else if (strcmp(command, "benchmark") == 0) {
            if (argc < 3) { print_usage(); return 1; }
            do_benchmark(argv[2]);
        }

        else {
            printf("  Unknown command: %s\n", command);
            print_usage();
            return 1;
        }

    } catch (const std::exception& e) {
        printf("\n  Error: %s\n\n", e.what());
        return 1;
    }

    return 0;
}