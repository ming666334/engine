#pragma once
#include <cstddef>
#include <cstdint>

template <typename K, typename V>
class FlatMap {
public:
    struct Slot {
        K key{};
        V value{};
        uint8_t state = 0;  // 0=空 1=占用 2=墓碑
    };

    explicit FlatMap(size_t capacityHint = 16) {
        size_t cap = 1;
        while (cap < capacityHint) cap <<= 1;
        slots_ = new Slot[cap];
        cap_ = cap;
    };
    ~FlatMap() {
        delete[] slots_;
    };
    FlatMap(const FlatMap&) = delete;
    FlatMap& operator=(const FlatMap&) = delete;

    V* find(const K& key) {
        size_t i = findIndex(key);
        if (i == cap_) return nullptr;
        return &slots_[i].value;
    };
    V* insert(const K& key, const V& value) {
        if ((used_ +dead_ + 1) * 10 > cap_ * 7) {
            rehash(used_ * 10 >= cap_ * 7 ? cap_ * 2 : cap_);  // 扩容 + 重哈希
        }
        size_t mask = cap_ - 1, i = hash(key) & mask;
        size_t firstDead = cap_;  // 记录第一个墓碑位置，若没遇到则不复用墓碑

        while (slots_[i].state != 0) {
            if (slots_[i].state == 1 && slots_[i].key == key) return nullptr;  // key 已存在
            if (slots_[i].state == 2 && slots_[i].key == key) {
                // 遇墓碑且 key 相等，先记下
                firstDead = i;
            }
            i = (i + 1) & mask;
        }
        // 找到空位，插入新元素
        if (firstDead != cap_) {
            i = firstDead;  // 优先复用墓碑
            --dead_;
        }
        slots_[i].key = key;
        slots_[i].value = value;
        slots_[i].state = 1;
        ++used_;
        return &slots_[i].value;
    };  // 返回指向新插入的 value 的指针，若 key 已存在则返回 nullptr
    bool erase(const K& key) {
        size_t i = findIndex(key);
        if (i == cap_) return false;
        slots_[i].state = 2;  // 标记为墓碑
        --used_;
        ++dead_;
        return true;
    };                 // 删除 key，返回是否成功
    void clear() {
        for (size_t i = 0; i < cap_; ++i) {
            slots_[i].state = 0;
        }
        used_ = 0;
        dead_ = 0;
    };                             // 清空所有元素，但不释放内存
private:
    Slot* slots_ = nullptr;
    size_t cap_ = 0, used_ = 0, dead_ = 0;  // 容量、占用数、墓碑数
    static size_t hash(const K& key) {
        // hash：splitmix64 finalizer 两轮，把高位搅进低位
        uint64_t x = static_cast<uint64_t>(key);
        x ^= x >> 33; x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33; 
        return (size_t)x;
    };
    size_t findIndex(const K& key) const {
        // findIndex：遇空停，遇墓碑继续走，遇占用且 key 相等返回下标
        size_t mask = cap_ - 1, i = hash(key) & mask;
        while (slots_[i].state != 0) {
            if (slots_[i].state == 1 && slots_[i].key == key) return i;
            i = (i + 1) & mask;
        }
    return cap_;
    };  // 找到 key 的索引，找不到返回cap_做为哨兵
    void rehash(size_t newCap) {
        if (newCap < cap_) return;

        Slot* oldSlots = slots_;
        size_t oldCap = cap_;

        slots_ = new Slot[newCap];
        cap_ = newCap;
        used_ = 0;
        dead_ = 0;

        size_t mask = cap_ - 1;
        for (size_t i = 0; i < oldCap; ++i) {
            if (oldSlots[i].state == 1) {
                size_t j = hash(oldSlots[i].key) & mask;
                while (slots_[j].state == 1) {
                    j = (j + 1) & mask;
                }
                slots_[j] = oldSlots[i];
                ++used_;
            }

        }
        delete[] oldSlots;

    };  // 扩容 + 重哈希
};

