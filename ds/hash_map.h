#ifndef HASH_MAP_H
#define HASH_MAP_H

#include <stdexcept>
#include <string>
#include <cstdint>
#include <cstdio>

// ─────────────────────────────────────────────
//  HashMap — separate chaining hash map
//  Key   : unsigned char (byte value 0–255)
//  Value : std::string   (bitstring like "0110")
//
//  Used by Huffman to store and lookup
//  the encoding table: byte → bitstring
// ─────────────────────────────────────────────

class HashMap {
private:
    // ── linked list node for chaining ──────────
    struct Node {
        unsigned char key;
        std::string   value;
        Node*         next;

        Node(unsigned char k, const std::string& v)
            : key(k), value(v), next(nullptr) {}
    };

    Node** buckets;
    int    capacity;
    int    size;

    // ── hash function — maps byte to bucket ────
    int hash(unsigned char key) const {
        // bug #5 fix: explicit uint32_t cast — prevents overflow if
        // unsigned int is 16-bit on non-standard platforms
        return (int)((uint32_t)key * (uint32_t)2654435761u % (uint32_t)capacity);
    }

    // ── rehash when load factor > 0.7 ──────────
    void rehash() {
        int    new_capacity = capacity * 2;

        // bug #6 fix: allocate new bucket array BEFORE touching old state
        // if new[] throws, old buckets and nodes are untouched
        Node** new_buckets  = new Node*[new_capacity]();

        // re-insert all existing nodes into new buckets
        for (int i = 0; i < capacity; i++) {
            Node* curr = buckets[i];
            while (curr) {
                Node* next = curr->next;
                // recompute index using new capacity
                int idx = (int)((uint32_t)curr->key * (uint32_t)2654435761u
                                % (uint32_t)new_capacity);
                curr->next    = new_buckets[idx];
                new_buckets[idx] = curr;
                curr = next;
            }
        }

        delete[] buckets;       // only frees pointer array, nodes are relinked
        buckets  = new_buckets;
        capacity = new_capacity;
    }

public:
    // ── constructor / destructor ───────────────
    HashMap(int initial_capacity = 256)
        : capacity(initial_capacity), size(0) {
        if (initial_capacity <= 0)
            throw std::invalid_argument("HashMap: capacity must be > 0");
        buckets = new Node*[capacity]();    // zero-init all buckets
    }

    ~HashMap() {
        clear();
        delete[] buckets;
    }

    // ── copy constructor ───────────────────────
    HashMap(const HashMap& other)
        : capacity(other.capacity), size(0) {
        buckets = new Node*[capacity]();
        try {
            for (int i = 0; i < other.capacity; i++) {
                Node* curr = other.buckets[i];
                while (curr) {
                    insert(curr->key, curr->value);
                    curr = curr->next;
                }
            }
        } catch (...) {
            clear();
            delete[] buckets;
            throw;
        }
    }

    // ── assignment operator ────────────────────
    HashMap& operator=(const HashMap& other) {
        if (this == &other) return *this;
        clear();
        delete[] buckets;
        capacity = other.capacity;
        size     = 0;
        buckets  = new Node*[capacity]();
        try {
            for (int i = 0; i < other.capacity; i++) {
                Node* curr = other.buckets[i];
                while (curr) {
                    insert(curr->key, curr->value);
                    curr = curr->next;
                }
            }
        } catch (...) {
            clear();
            delete[] buckets;
            buckets = nullptr;
            capacity = 0;
            throw;
        }
        return *this;
    }

    // ── insert or update — O(1) average ────────
    void insert(unsigned char key, const std::string& value) {
        // bug #7 fix: integer math instead of floating point comparison
        // size * 10 >= capacity * 7  is exact equivalent of size/capacity >= 0.7
        if (size * 10 >= capacity * 7) rehash();

        int   idx  = hash(key);
        Node* curr = buckets[idx];

        // update if key already exists
        while (curr) {
            if (curr->key == key) {
                curr->value = value;
                return;
            }
            curr = curr->next;
        }

        // prepend new node to chain
        Node* node    = new Node(key, value);
        node->next    = buckets[idx];
        buckets[idx]  = node;
        size++;
    }

    // ── lookup — O(1) average ──────────────────
    // returns empty string if key not found
    std::string get(unsigned char key) const {
        int   idx  = hash(key);
        Node* curr = buckets[idx];
        while (curr) {
            if (curr->key == key) return curr->value;
            curr = curr->next;
        }
        return "";
    }

    // ── check existence — O(1) average ─────────
    bool contains(unsigned char key) const {
        int   idx  = hash(key);
        Node* curr = buckets[idx];
        while (curr) {
            if (curr->key == key) return true;
            curr = curr->next;
        }
        return false;
    }

    // ── remove key — O(1) average ──────────────
    void remove(unsigned char key) {
        int   idx  = hash(key);
        Node* curr = buckets[idx];
        Node* prev = nullptr;

        while (curr) {
            if (curr->key == key) {
                if (prev) prev->next  = curr->next;
                else      buckets[idx] = curr->next;
                delete curr;
                size--;
                return;
            }
            prev = curr;
            curr = curr->next;
        }
    }

    // ── clear all entries ──────────────────────
    void clear() {
        for (int i = 0; i < capacity; i++) {
            Node* curr = buckets[i];
            while (curr) {
                Node* next = curr->next;
                delete curr;
                curr = next;
            }
            buckets[i] = nullptr;
        }
        size = 0;
    }

    // ── print all entries (for debugging) ──────
    void print() const {
        for (int i = 0; i < capacity; i++) {
            Node* curr = buckets[i];
            while (curr) {
                // print byte as decimal and its bitstring
                printf("  [%3d] -> %s\n", (int)curr->key, curr->value.c_str());
                curr = curr->next;
            }
        }
    }

    int get_size()     const { return size; }
    bool is_empty()    const { return size == 0; }
};

#endif // HASH_MAP_H