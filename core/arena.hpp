#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <new>
#include <algorithm>

class Arena {
    struct Block { 
        Block* next;            // 下一个块地址
        size_t cap;             // 块容量
        size_t used = 0;        // 已使用容量
    };
    Block* head = nullptr;      // 块链表头
    Block* cur = nullptr;       // 当前块用于寻找老块是否能装下
    size_t blockSize_;          // 块容量（不含 Block 头部），单位字节

public:
    explicit Arena(size_t blockSize = 64 * 1024) : blockSize_(blockSize) {}
    ~Arena();
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* alloc(size_t bytes, size_t align = alignof(std::max_align_t));
    template <typename T>
    T* alloc(size_t count = 1) {
        static_assert(std::is_trivially_destructible_v<T>);
        return static_cast<T*>(alloc(sizeof(T) * count, alignof(T)));
    }

    void clear();             // 清空所有分配的内存，但不释放块
};