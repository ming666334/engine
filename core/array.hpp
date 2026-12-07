#pragma once
#include <cstddef>

template <typename T>
class Array {
public:
    Array(T* storage, size_t cap) : data_(storage), cap_(cap) {}
    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;

    bool push(const T& v) {
        if (sz >= cap_) return false;
        data_[sz++] = v;
        return true;
    }

    size_t size() const { return sz; }
    T* data() { return data_; }
    const T* data() const { return data_; }
    T& operator[](size_t i) { return data_[i]; }
    void clear() { sz = 0; }
private:
    T* data_;
    size_t cap_;
    size_t sz = 0;
};