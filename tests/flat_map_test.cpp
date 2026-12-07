#include <cstdio>
#include <cassert>
#include <vector>
#include <cstdint>
#include "flat_map.hpp"

int main() {
    FlatMap<int, int> m(8);
    std::vector<int> ref(2000, -1);

    std::uint64_t seed = 12345;
    auto rnd = [&]() -> int {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<int>((seed >> 33) % 2000);
    };

    for (int step = 0; step < 200000; ++step) {
        int k = rnd();
        int op = rnd() % 3;
        if (op == 0) {
            int v = rnd();
            bool ok = m.insert(k, v) != nullptr;
            assert(ok == (ref[k] == -1));
            if (ok) ref[k] = v;
        } else if (op == 1) {
            bool ok = m.erase(k);
            assert(ok == (ref[k] != -1));
            if (ok) ref[k] = -1;
        } else {
            int* p = m.find(k);
            if (ref[k] == -1) assert(p == nullptr);
            else assert(p != nullptr && *p == ref[k]);
        }
    }

    for (int k = 0; k < 2000; ++k) {
        int* p = m.find(k);
        if (ref[k] == -1) assert(p == nullptr);
        else assert(p != nullptr && *p == ref[k]);
    }

    FlatMap<int, int> m2(4);
    for (int i = 0; i < 500; ++i) assert(m2.insert(i, i * 2) != nullptr);
    for (int i = 0; i < 500; ++i) assert(m2.erase(i));
    for (int i = 0; i < 500; ++i) assert(m2.insert(i, i * 3) != nullptr);
    for (int i = 0; i < 500; ++i) {
        int* p = m2.find(i);
        assert(p != nullptr && *p == i * 3);
    }

    m2.clear();
    assert(m2.find(499) == nullptr);
    assert(m2.insert(7, 70) != nullptr);
    assert(m2.find(7) != nullptr && *m2.find(7) == 70);

    std::puts("flat_map all tests passed");
    return 0;
}
