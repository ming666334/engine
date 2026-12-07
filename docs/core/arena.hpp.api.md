# arena.hpp 对外接口（使用者视角）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 这是给**引擎使用者**（game 层或未来编辑器）看的：只列 `arena.hpp` 暴露的东西，不写内部实现。
> 实现细节见 `arena.hpp.dev.md`。

---

## 1. 接口一览

```cpp
#include "arena.hpp"   // 提供全局类 Arena

class Arena {
public:
    explicit Arena(size_t blockSize = 64 * 1024);   // 默认每块 64KB
    ~Arena();

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* alloc(size_t bytes, size_t align = alignof(std::max_align_t));
    template <typename T> T* alloc(size_t count = 1);

    void clear();      // 把每块游标归零，块本身留着复用
};
```

**进库方式**：实现在 `core/arena.cpp`，已加入 `makefile` 的 `SRCS`，编进 `libengine.a`。使用者链接引擎库即可。

---

## 2. 三个操作

### 2.1 `alloc(bytes, align)` → `void*`

切一块 `bytes` 字节、按 `align` 对齐的连续内存。`align` 必须是 **2 的幂**（`alignof(T)` 天然满足）。`bytes == 0` 返回 `nullptr`。块不够时自动申请新块，旧块里的指针继续有效。

### 2.2 `alloc<T>(count = 1)` → `T*`

类型化版本，等价于 `alloc(count * sizeof(T), alignof(T))` 再转类型。

**限制**：`T` 必须满足 `std::is_trivially_destructible_v<T>`（平凡可析构）。`float`、`Vec2`、`Glyph` 可以；`std::string`、`std::vector` 等有析构函数的类型**编译报错**——因为 `clear()` 不调析构函数，放进去会静默泄漏。

```cpp
float* verts = arena.alloc<float>(102);   // 102 个 float，408 字节，4 字节对齐
Vec2*  pts   = arena.alloc<Vec2>(8);
```

### 2.3 `clear()`

把所有块的游标归零。块不释放，下一帧从旧内存开头重切——稳态下 `alloc` 不再触发 malloc。

---

## 3. 典型用法：帧级临时缓冲

```cpp
Arena gFrameArena;                 // 全局或长生命周期对象

// 每帧开头：
gFrameArena.clear();

// 帧内任意次：
void drawCircle(Arena& a, int segments) {
    size_t n = (size_t)(segments + 2) * 3;
    float* v = a.alloc<float>(n);          // 一次切好，不扩容
    v[0] = 0; /* ... */
    drawShape(GL_TRIANGLE_FAN, v, (int)n, color);
    // 无需释放
}
```

**注意**：当前 `renderer.cpp` 还没接线，上面的 `drawCircle` 是目标形态，不是现状。接线要等 `Array<T>` 一起做。

---

## 4. 注意事项

- **不要跨帧持有指针**：`clear()` 后旧指针指向的内存会被下一帧覆盖；换块时旧块虽不搬家，但切出去的区间仍受 `clear()` 影响。
- **不要放进需要析构的类型**：编译期 `static_assert` 会拦住，别想办法绕过。
- **不要跨线程共用同一个 Arena**：当前无锁，游标竞争会写到同一地址。
- **块按需增长，不随帧数泄漏**：`clear()` 把所有块归零复用，块数只由"单帧最大用量"决定。稳态下 `alloc` 不再触发 malloc；只有某一帧需要更多空间时才申请新块。
- **地址不是连续的**：切满一块会挂新块，跨块的两次 `alloc` 地址可能相距很远。需要一次性连续的大缓冲就直接请求足够大的 `bytes`。
