# array.hpp 对外接口（使用者视角）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 这是给**引擎使用者**（game 层或未来编辑器）看的：只列 `array.hpp` 暴露的东西，不写内部实现。
> 实现细节见 `array.hpp.dev.md`。

---

## 1. 接口一览

```cpp
#include "array.hpp"   // 提供模板类 Array<T>

template <typename T>
class Array {
public:
    Array(T* storage, size_t cap);
    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;

    bool push(const T& v);          // 满 → false；成功 → true
    size_t size() const;
    T* data();
    const T* data() const;
    T& operator[](size_t i);        // 无边界检查
    void clear();                   // 只把 size 归零，不清内存
};
```

**进库方式**：header-only，模板定义全在 `core/array.hpp`，无 `.cpp`、不进 `makefile` 的 `SRCS`。包含头文件即可用，跨翻译单元链接已验证。

---

## 2. 它是什么

一个**借用存储的长度视图**：把一块外部给的内存，包成"指针 + 容量 + 当前长度"。

- **不分配**：内存由调用方给（栈数组、Arena、静态缓冲都行）。
- **不释放**：没有析构，生命周期由内存来源决定。
- **不扩容**：容量构造时定死，`push` 到满就返回 `false`。

与 `std::vector` 的区别：`vector` 自己管内存、满了悄悄 realloc；`Array` 把容量摆在调用点、满了明确拒绝。

---

## 3. 典型用法

### 3.1 栈上固定缓冲

```cpp
float buf[8];
Array<float> v(buf, 8);
v.push(1.0f);
v.push(2.0f);
// v.size() == 2, v.data() == buf, v[0] == 1.0f
```

### 3.2 配合 Arena 做帧级顶点缓冲

```cpp
Arena arena;
size_t n = (size_t)(segments + 2) * 3;   // 容量先算准
Array<float> v(arena.alloc<float>(n), n);
for (...) v.push(x);                      // 只写游标，不碰堆
drawShape(GL_TRIANGLE_FAN, v.data(), (int)v.size(), color);
```

`Array::data()` + `size()` 正好对上 `drawShape` 的 `(const float*, int nFloats)` 参数，不需要改 `drawShape`。

### 3.3 清空复用

```cpp
v.clear();        // sz = 0，data() 地址不变
v.push(3.0f);     // 从 data_[0] 覆盖写
```

---

## 4. 注意事项

- **禁拷贝**：拷贝构造和赋值都 `delete`。因为两个副本会各自维护 `sz`、写同一块内存互相覆盖。需要"传出去"就传指针/引用，或现场重新构造一个视图。
- **`push` 要看返回值**：满时返回 `false` 且不写入。连续 `push` 的调用点应该算准容量（或直接忽略返回值——如果你确信不会满）。
- **`operator[]` 不检查**：调用方保证 `0 <= i < size()`。越界写不会被拦。
- **借来的内存，别让它先死**：`Array` 不延长内存生命周期。栈数组出了作用域、Arena `clear()` 之后，`Array` 里存的地址就悬垂了。
- **可赋值的 T**：`push` 用赋值 `data_[sz++] = v`，所以 `T` 至少要能赋值。当前只装 `float` / `Vec2` 这类简单类型。
- **当前未接线**：`renderer.cpp` 的顶点缓冲还在用 `std::vector<float>`，本模块已就位但尚未接入渲染路径。
