#include <cstdio>
#include <cassert>
#include <cmath>
#include "arena.hpp"
#include "array.hpp"
#include "flat_map.hpp"

static void test_circle_verts() {
    Arena scratch(64 * 1024);
    const int segments = 24;
    size_t nFloats = (size_t)(segments + 2) * 3;   // 与 renderer.cpp 同公式

    for (int frame = 0; frame < 100; ++frame) {
        scratch.clear();
        for (int k = 0; k < 20; ++k) {
            float* mem = scratch.alloc<float>(nFloats);
            Array<float> v(mem, nFloats);
            float cx = 100.0f * k, cy = 200.0f, r = 12.0f;
            v.push(cx); v.push(cy); v.push(0);
            for (int i = 0; i <= segments; ++i) {
                float a = (float)i / (float)segments * 3.14159265f * 2;
                v.push(cx + cosf(a) * r);
                v.push(cy + sinf(a) * r);
                v.push(0);
            }
            assert(v.size() == nFloats);                 // push 没被截断
            assert(std::fabs(v[0] - cx) < 1e-4f);
            assert(std::fabs(v[3] - (cx + r)) < 1e-4f);  // i=0 在正右方
            assert(std::fabs(v[nFloats - 1]) < 1e-6f);   // 最后 z=0
        }
    }
    std::puts("circle verts: ok (100 frames x 20 circles, no truncation)");
}

static void test_glyph_cache() {
    FlatMap<unsigned long long, int> cache;
    const int N = 500;
    for (int i = 0; i < N; ++i) {
        int* p = cache.insert((unsigned long long)(0x4e00 + i), i * 3);
        assert(p != nullptr && *p == i * 3);
    }
    for (int i = 0; i < N; ++i) {
        int* p = cache.find((unsigned long long)(0x4e00 + i));
        assert(p != nullptr && *p == i * 3);
    }
    assert(cache.find(12345) == nullptr);
    std::puts("glyph cache: ok (500 codepoints survived rehash)");
}

int main() {
    test_circle_verts();
    test_glyph_cache();
    std::puts("wiring tests passed");
    return 0;
}
