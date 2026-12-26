#ifndef MIN_HEAP_H
#define MIN_HEAP_H

#include <stdexcept>

// ─────────────────────────────────────────────
//  MinHeap — generic min heap
//  T must have operator< defined
//  Used by Huffman to always extract two
//  lowest frequency nodes
// ─────────────────────────────────────────────

template <typename T>
class MinHeap {
private:
    T*     data;
    int    capacity;
    int    size;

    // ── index helpers ──────────────────────────
    int parent(int i) { return (i - 1) / 2; }
    int left  (int i) { return 2 * i + 1;   }
    int right (int i) { return 2 * i + 2;   }

    void swap(int i, int j) {
        T tmp   = data[i];
        data[i] = data[j];
        data[j] = tmp;
    }

    // ── bubble up after insert ─────────────────
    void heapify_up(int i) {
        // bug #2 fix: compute parent once, store in p to avoid double call
        while (i > 0) {
            int p = parent(i);
            if (!(data[i] < data[p])) break;
            swap(i, p);
            i = p;
        }
    }

    // ── push down after extract ────────────────
    void heapify_down(int i) {
        int smallest = i;
        int l = left(i);
        int r = right(i);

        if (l < size && data[l] < data[smallest]) smallest = l;
        if (r < size && data[r] < data[smallest]) smallest = r;

        if (smallest != i) {
            swap(i, smallest);
            heapify_down(smallest);
        }
    }

    // ── double capacity when full ──────────────
    void resize() {
        // bug #4 fix: allocate first, only update capacity and data
        // if allocation succeeds — object stays consistent on throw
        int    new_capacity = capacity * 2;
        T*     new_data     = new T[new_capacity];  // throws on OOM, capacity unchanged
        for (int i = 0; i < size; i++)
            new_data[i] = data[i];
        delete[] data;
        data     = new_data;
        capacity = new_capacity;
    }

public:
    // ── constructor / destructor ───────────────
    MinHeap(int initial_capacity = 64)
        : capacity(initial_capacity), size(0) {
        if (initial_capacity <= 0)
            throw std::invalid_argument("MinHeap: capacity must be > 0");
        data = new T[capacity];
    }

    ~MinHeap() {
        delete[] data;
    }

    // ── copy constructor ───────────────────────
    MinHeap(const MinHeap& other)
        : capacity(other.capacity), size(other.size) {
        data = new T[capacity];
        for (int i = 0; i < size; i++)
            data[i] = other.data[i];
    }

    // ── assignment operator ────────────────────
    // bug #3 fix: was missing — default would shallow copy → double free
    MinHeap& operator=(const MinHeap& other) {
        if (this == &other) return *this;   // self-assignment guard
        T* new_data = new T[other.capacity];
        for (int i = 0; i < other.size; i++)
            new_data[i] = other.data[i];
        delete[] data;
        data     = new_data;
        capacity = other.capacity;
        size     = other.size;
        return *this;
    }

    // ── core operations ────────────────────────

    // insert element — O(log n)
    void push(const T& val) {
        if (size == capacity) resize();
        data[size++] = val;
        heapify_up(size - 1);
    }

    // remove and return minimum — O(log n)
    T pop() {
        if (size == 0)
            throw std::underflow_error("Heap is empty");
        T min_val = data[0];
        data[0]   = data[--size];
        heapify_down(0);
        return min_val;
    }

    // peek minimum without removing — O(1)
    T peek() const {
        if (size == 0)
            throw std::underflow_error("Heap is empty");
        return data[0];
    }

    // build heap from array — O(n)
    void build(T* arr, int n) {
        if (n <= 0) {
            T* new_data = new T[64];
            delete[] data;
            data     = new_data;
            capacity = 64;
            size     = 0;
            return;
        }
        int new_capacity = n * 2;
        T* new_data = new T[new_capacity];
        for (int i = 0; i < n; i++)
            new_data[i] = arr[i];
        
        delete[] data;
        data     = new_data;
        capacity = new_capacity;
        size     = n;

        // heapify from last non-leaf to root
        for (int i = (size / 2) - 1; i >= 0; i--)
            heapify_down(i);
    }

    int  get_size()     const { return size;      }
    bool is_empty()     const { return size == 0; }
};

#endif // MIN_HEAP_H