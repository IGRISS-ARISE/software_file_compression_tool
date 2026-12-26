#ifndef BITSTREAM_H
#define BITSTREAM_H

#include <cstdio>
#include <stdexcept>
#include <filesystem>

// ─────────────────────────────────────────────
//  BitWriter — writes individual bits to file
//  Packs 8 bits into 1 byte before writing
//  Last byte is padded with zeros if needed
//  padding count stored so decoder knows
// ─────────────────────────────────────────────

class BitWriter {
private:
    FILE*         file;
    unsigned char buffer;       // current byte being filled
    int           bit_count;    // how many bits filled in buffer
    long          padding_pos;  // file position of padding byte

public:
    BitWriter(const char* filename, const char* magic = nullptr) {
        file = fopen(filename, "wb");
        if (!file)
            throw std::runtime_error("Cannot open file for writing");

        buffer    = 0;
        bit_count = 0;

        if (magic) {
            fwrite(magic, 1, 4, file);
        }

        // reserve padding byte (written correctly on close)
        unsigned char placeholder = 0;
        padding_pos = ftell(file);
        fwrite(&placeholder, 1, 1, file);
    }

    ~BitWriter() {
        try {
            close();
        } catch (...) {
            // suppress exceptions in destructor to prevent std::terminate
        }
    }

    // ── write single bit (0 or 1) ──────────────
    void write_bit(int bit) {
        // shift buffer left, place bit at LSB side
        buffer = (buffer << 1) | (bit & 1);
        bit_count++;

        if (bit_count == 8) {
            fwrite(&buffer, 1, 1, file);
            buffer    = 0;
            bit_count = 0;
        }
    }

    // ── write a bitstring like "0110101" ────────
    // bug #13 fix: validate each character is '0' or '1'
    // silently writing 0 for garbage chars causes corrupt output
    void write_bits(const char* bitstring) {
        for (int i = 0; bitstring[i] != '\0'; i++) {
            if (bitstring[i] != '0' && bitstring[i] != '1')
                throw std::invalid_argument("BitWriter: invalid char in bitstring");
            write_bit(bitstring[i] == '1' ? 1 : 0);
        }
    }

    // write std::string bitstring
    void write_bits(const std::string& bitstring) {
        for (char c : bitstring) {
            if (c != '0' && c != '1')
                throw std::invalid_argument("BitWriter: invalid char in bitstring");
            write_bit(c == '1' ? 1 : 0);
        }
    }

    // ── write full byte directly ────────────────
    void write_byte(unsigned char byte) {
        for (int i = 7; i >= 0; i--)
            write_bit((byte >> i) & 1);
    }

    // ── flush remaining bits + write padding ───
    // MUST be called at end of compression
    void close() {
        if (!file) return;

        int padding = 0;
        if (bit_count > 0) {
            padding = 8 - bit_count;
            // pad remaining bits with zeros
            buffer = buffer << padding;
            fwrite(&buffer, 1, 1, file);
        }

        // bug #9 fix: check fseek return value — fails silently on pipes
        // or non-seekable streams; throw so caller knows padding wasn't written
        if (fseek(file, padding_pos, SEEK_SET) != 0) {
            fclose(file);
            file = nullptr;
            throw std::runtime_error("BitWriter: fseek failed — cannot write padding byte");
        }

        unsigned char p = (unsigned char)padding;
        fwrite(&p, 1, 1, file);

        fclose(file);
        file = nullptr;
    }
};


// ─────────────────────────────────────────────
//  BitReader — reads individual bits from file
//  Reads byte by byte, serves 1 bit at a time
//  Stops early based on padding count
// ─────────────────────────────────────────────

class BitReader {
private:
    FILE*         file;
    unsigned char buffer;       // current byte being read
    int           bit_count;    // bits remaining in buffer
    int           padding;      // padding bits in last byte
    long long     file_size;    // total file size in bytes
    long long     bytes_read;   // bytes read so far (excl. header)
    long long     header_size;  // size of header (magic + padding)
    long long     total_bits;   // total valid bits in stream
    long long     bits_served;  // valid bits served so far

    void load_byte() {
        int result = fread(&buffer, 1, 1, file);
        if (result != 1) {
            buffer    = 0;
            bit_count = 0;
            return;
        }
        bytes_read++;
        bit_count = 8;
    }

public:
    BitReader(const char* filename, const char* expected_magic = nullptr) {
        file = fopen(filename, "rb");
        if (!file)
            throw std::runtime_error("Cannot open file for reading");

        // get total file size first so we can validate
        try {
            file_size = (long long)std::filesystem::file_size(filename);
        } catch (...) {
            file_size = 0;
        }

        header_size = expected_magic ? 5 : 1;

        if (expected_magic) {
            char magic[4] = {0};
            if (fread(magic, 1, 4, file) != 4 || strncmp(magic, expected_magic, 4) != 0) {
                fclose(file);
                file = nullptr;
                throw std::runtime_error("BitReader: invalid magic bytes");
            }
        }

        // bug #12 fix: check fread return — if it fails padding is garbage
        unsigned char p = 0;
        if (fread(&p, 1, 1, file) != 1) {
            fclose(file);
            file = nullptr;
            throw std::runtime_error("BitReader: cannot read padding byte — file too short");
        }
        padding = (int)p;

        // validate padding value — must be 0–7
        if (padding < 0 || padding > 7) {
            fclose(file);
            file = nullptr;
            throw std::runtime_error("BitReader: invalid padding value in header");
        }

        // position is now after header
        buffer      = 0;
        bit_count   = 0;
        bytes_read  = 0;
        bits_served = 0;

        long long data_bytes = file_size - header_size;
        if (data_bytes < 0) data_bytes = 0;
        total_bits = data_bytes * 8 - padding;
        if (total_bits < 0) total_bits = 0;

        // only load first byte if there is data beyond the header
        if (file_size > header_size)
            load_byte();
    }

    ~BitReader() {
        if (file) fclose(file);
    }

    // ── read single bit, returns 0 or 1 ────────
    // returns -1 on end of stream
    int read_bit() {
        if (bits_served >= total_bits)
            return -1;

        if (bit_count == 0) {
            load_byte();
            if (bit_count == 0) return -1;
        }

        // extract MSB
        int bit = (buffer >> (bit_count - 1)) & 1;
        bit_count--;
        bits_served++;
        return bit;
    }

    // ── read full byte (8 bits) ─────────────────
    // returns -1 on end of stream
    int read_byte() {
        unsigned char result = 0;
        for (int i = 7; i >= 0; i--) {
            int bit = read_bit();
            if (bit == -1) return -1;
            result |= (bit << i);
        }
        return (int)result;
    }

    bool is_empty() const { return bit_count == 0; }
};

#endif // BITSTREAM_H