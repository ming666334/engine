#include "arena.hpp"

Arena::~Arena() {
    clear();
    while (head) {
        Block* next = head->next;
        ::operator delete(head);
        head = next;
    }
}

void Arena::clear() {
    Block* block = head;
    while (block) {
        block->used = 0;
        block = block->next;
    }
    cur = head;  // 重置 cur 指针，下一次 alloc 会从头块开始找
}

void* Arena::alloc(size_t bytes, size_t align) {
    if (bytes == 0) return nullptr;

    // ① 从 cur 沿链往更老的块找，找一块放得下的
    while (cur && cur->used + bytes + (align - 1) > cur->cap) {
        cur = cur->next;  
    }

    // ② 走到链尾还不够（cur==nullptr）才申请新块，挂回表头
    if (cur == nullptr) {   
        size_t blockSize = std::max(blockSize_, bytes + (align - 1)); 
        size_t totalSize = sizeof(Block) + blockSize;
        Block* newBlock = static_cast<Block*>(::operator new(totalSize));
        newBlock->next = head;
        newBlock->cap  = blockSize;
        newBlock->used = 0;                          
        head = cur = newBlock;          // head 当表头，cur 当当前块
    }

    // ③ 从 cur 切（原来⑤⑥⑦⑨原样搬过来，head 全改 cur）
    std::uintptr_t p = (std::uintptr_t)(cur + 1) + cur->used;  
    p = (p + align - 1) & ~(std::uintptr_t)(align - 1);          
    cur->used = p + bytes - (std::uintptr_t)(cur + 1);
    
    return reinterpret_cast<void*>(p);
    
} 