#ifndef HUFFMAN_H
#define HUFFMAN_H

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include "../ds/min_heap.h"
#include "../ds/hash_map.h"
#include "bitstream.h"
#include "../utils/file_io.h"

// ─────────────────────────────────────────────
//  Huffman Compression & Decompression
//
//  Flow:
//  1. Count byte frequencies  (frequency array)
//  2. Build min heap of nodes (min_heap.h)
//  3. Build Huffman tree      (binary tree)
//  4. Generate encode table   (hash_map.h)
//  5. Write header + encoded  (bitstream.h)
//  6. Decompress via tree traversal
// ─────────────────────────────────────────────


// ─────────────────────────────────────────────
//  HuffNode — node in the Huffman binary tree
// ─────────────────────────────────────────────

struct HuffNode {
    unsigned char byte;         // the byte this node represents
    long long     freq;         // bug #20 fix: long long to handle files > ~2GB
    HuffNode*     left;
    HuffNode*     right;
    bool          is_leaf;

    // leaf node (actual byte)
    HuffNode(unsigned char b, long long f)
        : byte(b), freq(f), left(nullptr), right(nullptr), is_leaf(true) {}

    // internal node (merged)
    HuffNode(long long f, HuffNode* l, HuffNode* r)
        : byte(0), freq(f), left(l), right(r), is_leaf(false) {}

    bool operator<(const HuffNode& other) const {
        return freq < other.freq;
    }
};

// pointer wrapper so MinHeap can compare by frequency
struct HuffNodePtr {
    HuffNode* ptr;
    HuffNodePtr(HuffNode* p = nullptr) : ptr(p) {}
    bool operator<(const HuffNodePtr& other) const {
        return ptr->freq < other.ptr->freq;
    }
};


// ─────────────────────────────────────────────
//  Huffman — main class
// ─────────────────────────────────────────────

class Huffman {
private:
    HuffNode* root;             // root of Huffman tree
    HashMap   encode_table;     // byte → bitstring
    long long freq[256];        // bug #20 fix: int overflows for files > ~2GB, use long long

    // ── step 1: count frequencies ──────────────
    void count_frequencies(FILE* file) {
        memset(freq, 0, sizeof(freq));
        unsigned char byte;
        while (fread(&byte, 1, 1, file) == 1)
            freq[(int)byte]++;
        rewind(file);
    }

    // ── step 2 & 3: build tree via min heap ────
    HuffNode* build_tree() {
        MinHeap<HuffNodePtr> heap(256);

        try {
            // push leaf node for every byte with freq > 0
            for (int i = 0; i < 256; i++) {
                if (freq[i] > 0) {
                    HuffNode* node = new HuffNode((unsigned char)i, freq[i]);
                    heap.push(HuffNodePtr(node));
                }
            }

            // edge case: only one unique byte in entire file
            // bug #16 fix: old dummy node had byte=0 which caused wrong decode
            // when traversal went right (bit=1) — decoded a zero byte instead.
            // Fix: make dummy a copy of the real node so both left (0) and
            // right (1) paths reach the correct byte. Code is always "0".
            if (heap.get_size() == 1) {
                HuffNode* only  = heap.pop().ptr;
                HuffNode* dummy = new HuffNode(only->byte, only->freq);
                return new HuffNode(only->freq * 2, only, dummy);
            }

            // merge two lowest freq nodes until one remains
            while (heap.get_size() > 1) {
                HuffNode* left  = heap.pop().ptr;
                HuffNode* right = heap.pop().ptr;
                HuffNode* merged = new HuffNode(
                    left->freq + right->freq, left, right
                );
                heap.push(HuffNodePtr(merged));
            }

            return heap.pop().ptr;
        } catch (...) {
            while (!heap.is_empty()) {
                delete heap.pop().ptr;
            }
            throw;
        }
    }

    // ── step 4: generate encode table via DFS ──
    // bug #17 fix: was passing std::string code by value — O(depth^2) copies
    // on deep trees (up to 255 levels). Now pass by reference and
    // append/pop one char per level — O(depth) total string work.
    void generate_codes(HuffNode* node, std::string& code) {
        if (!node) return;

        if (node->is_leaf) {
            encode_table.insert(node->byte, code.empty() ? "0" : code);
            return;
        }

        code.push_back('0');
        generate_codes(node->left, code);
        code.pop_back();

        code.push_back('1');
        generate_codes(node->right, code);
        code.pop_back();
    }

    // ── write tree to file (for decoder) ───────
    // format: 1 bit = internal, 0 bit + 8 bits byte = leaf
    void write_tree(HuffNode* node, BitWriter& writer) {
        if (!node) return;

        if (node->is_leaf) {
            writer.write_bit(0);                // 0 = leaf
            writer.write_byte(node->byte);      // actual byte
            return;
        }

        writer.write_bit(1);                    // 1 = internal
        write_tree(node->left,  writer);
        write_tree(node->right, writer);
    }

    // ── read tree from file (for decoder) ──────
    HuffNode* read_tree(BitReader& reader, int depth = 0) {
        if (depth > 256)
            throw std::runtime_error("Unexpectedly deep Huffman tree — possible stack overflow / corrupt file");

        int bit = reader.read_bit();
        if (bit == -1)
            throw std::runtime_error("Unexpected end of file while reading tree");

        if (bit == 0) {
            // leaf node: read 8 bits for byte
            int byte = reader.read_byte();
            if (byte == -1)
                throw std::runtime_error("Unexpected end reading leaf byte");
            return new HuffNode((unsigned char)byte, 0);
        }

        HuffNode* left  = nullptr;
        HuffNode* right = nullptr;
        try {
            left  = read_tree(reader, depth + 1);
            right = read_tree(reader, depth + 1);
            return new HuffNode(0, left, right);
        } catch (...) {
            if (left) free_tree(left);
            if (right) free_tree(right);
            throw;
        }
    }

    // free tree memory recursively
    void free_tree(HuffNode* node) {
        if (!node) return;
        free_tree(node->left);
        free_tree(node->right);
        delete node;
    }

public:
    Huffman() : root(nullptr), encode_table(256) {
        memset(freq, 0, sizeof(freq));
    }

    ~Huffman() {
        free_tree(root);
    }

    // bug #19 fix: disable copy — Huffman owns a raw pointer tree.
    // Copying would shallow-copy root → double free on destruction.
    // Use by reference or pointer if you need to pass Huffman around.
    Huffman(const Huffman&)            = delete;
    Huffman& operator=(const Huffman&) = delete;

    // ──────────────────────────────────────────
    //  COMPRESS
    //  input_file  → raw file
    //  output_file → compressed .huf file
    //
    //  Output format:
    //  [8 bytes: original size]
    //  [1 byte: padding] [tree bits] [encoded data bits]
    // ──────────────────────────────────────────
    void compress(const char* input_file, const char* output_file, const char* magic = "HUF1") {
        FILE* in = fopen(input_file, "rb");
        if (!in)
            throw std::runtime_error("Cannot open input file");

        // get original file size via FileIO to support >2GB files
        long long original_size = FileIO::get_size(input_file);

        if (original_size == 0) {
            fclose(in);
            BitWriter writer(output_file, magic);
            for (int i = 63; i >= 0; i--)
                writer.write_bit(0);
            return;
        }

        // step 1: frequencies
        count_frequencies(in);

        // step 2 & 3: build tree
        free_tree(root);
        root = build_tree();

        // step 4: generate encoding table
        encode_table.clear();
        std::string code_buf;
        generate_codes(root, code_buf);

        // bug #14 fix: was opening output_file twice with "wb" —
        // second open (BitWriter) truncated and wiped the first write.
        // Now everything goes through BitWriter only — one open, one write.
        {
            BitWriter writer(output_file, magic);

            // write original size as 64 bits (MSB first)
            for (int i = 63; i >= 0; i--)
                writer.write_bit((int)((original_size >> i) & 1LL));

            // write tree structure (self-delimiting)
            write_tree(root, writer);

            // encode and write input file bytes
            rewind(in);
            unsigned char byte;
            while (fread(&byte, 1, 1, in) == 1) {
                std::string code = encode_table.get(byte);
                if (code.empty()) {
                    fclose(in);
                    throw std::runtime_error("Encoding table missing byte");
                }
                writer.write_bits(code);
            }
            // writer destructor calls close() — flushes + writes padding
        }

        fclose(in);
    }

    // ──────────────────────────────────────────
    //  DECOMPRESS
    //  input_file  → compressed .huf file
    //  output_file → restored original file
    // ──────────────────────────────────────────
    void decompress(const char* input_file, const char* output_file, const char* magic = "HUF1") {
        BitReader reader(input_file, magic);

        // read original size (64 bits)
        long long original_size = 0;
        for (int i = 63; i >= 0; i--) {
            int bit = reader.read_bit();
            if (bit == -1)
                throw std::runtime_error("Unexpected end reading original size");
            original_size |= ((long long)bit << i);
        }

        // read tree
        free_tree(root);
        root = nullptr;
        if (original_size > 0) {
            root = read_tree(reader, 0);
        }

        // open output file
        FILE* out = fopen(output_file, "wb");
        if (!out)
            throw std::runtime_error("Cannot open output file for decompression");

        if (original_size == 0) {
            fclose(out);
            return;
        }

        // traverse tree bit by bit to decode bytes
        long long decoded = 0;
        HuffNode* curr    = root;

        while (decoded < original_size) {
            int bit = reader.read_bit();
            if (bit == -1) break;

            curr = (bit == 0) ? curr->left : curr->right;

            if (!curr) {
                fclose(out);
                remove(output_file);    // bug #18 fix: delete partial output
                throw std::runtime_error("Invalid compressed data — tree traversal went null");
            }

            if (curr->is_leaf) {
                fwrite(&curr->byte, 1, 1, out);
                decoded++;
                curr = root;
            }
        }

        fclose(out);

        // bug #18 fix: delete partial output before throwing
        if (decoded != original_size) {
            remove(output_file);
            throw std::runtime_error("Decompression size mismatch — file may be corrupt");
        }
    }

    // ──────────────────────────────────────────
    //  STATS — print encoding table + freq info
    // ──────────────────────────────────────────
    void print_encode_table() {
        printf("\n  Byte | Freq            | Code\n");
        printf("  -----|-----------------|---------------------\n");
        for (int i = 0; i < 256; i++) {
            if (freq[i] > 0) {
                std::string code = encode_table.get((unsigned char)i);
                if (i >= 32 && i < 127)
                    printf("  '%c'  | %-15lld | %s\n", i, freq[i], code.c_str());
                else
                    printf("  %3d  | %-15lld | %s\n", i, freq[i], code.c_str());
            }
        }
    }
};

#endif // HUFFMAN_H