#pragma once
#include <cstdint>
#include <unordered_set>

namespace entity {
    using Id = std::uint64_t;  // 0 = 无效哨兵，永不发出

    // 两份内部状态，都是函数内静态 → 全程序唯一实例
    inline std::unordered_set<Id>& liveSet();
    inline Id& counter();        // 下一个待发号，初值 1

    Id create();  // 发号 + 入表，返回新实体 ID
    void destroy(Id id);         // 出表；id 永不复用
    bool alive(Id id);           // 是否仍有效
    bool restore(Id id);         // 撤销删除：复活旧 id，返回是否成功
}