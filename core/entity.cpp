#include "entity.hpp"

namespace entity {
    std::unordered_set<Id>& liveSet() {
        static std::unordered_set<Id> set;
        return set;
    }

    Id& counter() {
        static Id nextId = 1;  // 初值 1
        return nextId;
    }

    Id create() {
        Id id = counter()++;
        liveSet().insert(id);
        return id;
    }

    void destroy(Id id) {
        liveSet().erase(id);
    }

    bool alive(Id id) {
        if (id == 0) return false;  // 无效哨兵
        return liveSet().find(id) != liveSet().end();
    }

    bool restore(Id id) {
        if (id == 0 || id >= counter()) {
            return false;  // 无效哨兵或未发过号
        }
        return liveSet().insert(id).second;
    }
}