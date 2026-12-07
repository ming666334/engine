# array.hpp 实现详解（开发者视角）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 给自己恢复上下文用：逐行讲清每个设计点的"为什么"。对外接口见 `array.hpp.api.md`。

---

## 1. 定位

`Array<T>` 是 **借用存储的长度视图**：三个字段 `(data_, cap_, sz)`，不分配、不释放、没有析构。它给一块外部给的内存套上"带长度"的外壳，用途是把 `renderer.cpp` 里逐图元 `std::vector<float>` 的隐式 realloc 换成"调用点一眼看得见的固定容量"。

**它不是容器库**：没有 `reserve`、没有 `emplace_back`、没有迭代器、没有 `at`。满时 `push` 返回 `false`，决策权在调用方。

**进库方式**：header-only（`core/array.hpp`）。模板定义必须在每个使用它的翻译单元可见，所以**没有 `.cpp`、不进 `makefile` 的 `SRCS`**。多翻译单元链接已实测正常。

---

## 2. 完整源码（带原文行号）

```cpp
 1  #pragma once
 2  #include <cstddef>                    // size_t
 3
 4  template <typename T>
 5  class Array {
 6  public:
 7      Array(T* storage, size_t cap) : data_(storage), cap_(cap) {}
 8      Array(const Array&) = delete;
 9      Array& operator=(const Array&) = delete;
10
11      bool push(const T& v) {
12          if (sz >= cap_) return false;
13          data_[sz++] = v;
14          return true;
15      }
16
17      size_t size() const { return sz; }
18      T* data() { return data_; }
19      const T* data() const { return data_; }
20      T& operator[](size_t i) { return data_[i]; }
21      void clear() { sz = 0; }
22  private:
23      T* data_;
24      size_t cap_;
25      size_t sz = 0;
26  };
```

---

## 3. 逐行拆解

### 3.1 字段（23-25 行）

| 字段 | 谁给的值 | 谁维护 | 语义 |
|---|---|---|---|
| `data_` | 构造时调用方传 | 构造后不变 | 借来的内存首址，**不拥有** |
| `cap_` | 构造时调用方传 | 构造后不变 | 容量硬上限，外部契约 |
| `sz` | 默认 `= 0` | `push`/`clear` | 已写入元素个数 = 下一个落点 |

`sz` 命名无下划线，与 Arena 的 `used` 同角色：都是"写到哪了"的游标。

### 3.2 构造函数（第 7 行）

`Array(T* storage, size_t cap)` 里**没有 new**，只把指针和数字存进去。初始化列表写法与 `Arena` 一致。

`storage` 可以来自三处：栈数组（`float buf[8]`）、Arena（`arena.alloc<float>(n)`）、静态缓冲。**来源决定生命周期，`Array` 一概不管**。

### 3.3 禁拷贝（8-9 行）——理由与 Arena 不同

Arena 禁拷贝是怕 double-free；`Array` 不拥有内存，拷贝不会 double-free，但会 **sz 分叉**：

```cpp
Array<float> a(buf, 8);
Array<float> b = a;      // 若允许：b.sz 也从 0 开始
a.push(1.0f);            // a.sz=1，写 buf[0]
b.push(2.0f);            // b.sz=1，也写 buf[0]，静默覆盖
```

两个对象各自维护 `sz`，写同一块内存互不知情。禁拷贝把这个歧义从根上消掉。

### 3.4 `push`（11-15 行）

- **第 12 行** `sz >= cap_` 用 `>=` 而非 `==`：防止外部误调用让 `sz` 越界后卡死判断。满时返回 `false`，不扩容、不覆盖、不抛异常。
- **第 13 行** `data_[sz++] = v`：后置自增——先写 `data_[sz]`，再把 `sz` 加 1。`sz` 始终等于"已写入个数"，也等于下一个落点。
- **返回值语义**：`true` = 写进去了，`false` = 容量已满（调用点算错了 n，或真要截断）。这是**契约失败信号**，不是"防御机制"——`cap_` 是调用方给的硬上限，第 `cap_+1` 个元素物理上没地方放。

### 3.5 访问器（17-21 行）

- `size()` / `data()` / `operator[]` 都无边界检查，与 `vector::operator[]` 同契约：调用方保证 `i < size()`。
- `operator[]` 只有非 const 版本——目前所有调用点都是非 const 的 `Array`；需要 const 版本时再加。
- `clear()` **只把 `sz` 归零**，不动 `data_`/`cap_`、不清内存。下一次 `push` 从 `data_[0]` 覆盖写。与 `Arena::clear()` 语义对齐：都只动游标。

### 3.6 为什么没有析构函数

不是遗漏。`data_` 是借来的，释放归 Arena / 栈 / 静态缓冲管。`Array` 若写 `delete[] data_`，借来的栈地址会直接崩。这条也解释了为什么它不需要 Rule of Five 里的析构——拷贝/赋值已经 `delete`，剩下移动用隐式默认（就是浅拷贝指针，但禁拷贝后移动也不会从外部触发）。

---

## 4. 与 Arena 的分工

```
Arena::alloc<T>(n)  → 切出连续内存，返回 T*
Array<T>(ptr, n)    → 给这块内存套 (data_, cap_, sz) 外壳
push × n            → 只写 sz，不碰堆
data() + size()     → 交给 drawShape(mode, const float*, int nFloats, color)
```

`renderer.cpp:82` 的 `drawShape` 收 `const float*` + `int nFloats`——正好是 `Array<float>::data()` + `size()`，不需要改 `drawShape` 的签名。

**接线时 `n` 怎么算**（本阶段未落码，先记着）：
- `Circle2`（renderer.cpp:136）：`(segments + 2) * 3`。中心 1 点 + 边缘 `segments+1` 点 = `segments+2` 点，每点 3 float。`segments=32` → 102 float = 408 字节（正好对上旧的 8 次 malloc 那组数据）。
- `Polygon2`（renderer.cpp:150）：`(pointCount + 2) * 3`。中心 + `pointCount` 点 + 闭合回第 0 点。
- `Rect2` / `Triangle2` / `Line2` 自身用栈 C 数组，不动；但 `Line2` 内部两次 `Circle2`，`Circle2` 优化后自动受益。

---

## 5. 实测验收（2026-11-29）

测试代码：`/tmp/array_test.cpp`（临时，未入库）。

```
after 8 push: size=8 data_same=1          ← 地址不变 = 没有 realloc
9th push returns=0 (期望0) size=8         ← 满时拒绝，size 不变
values: buf[0]=0 buf[7]=7                 ← 写入位置正确
after clear: size=0 data_same=1           ← clear 只清长度
after repush: buf[0]=3.5 data_same=1      ← 从 data_[0] 覆盖写
const data readable: 3.5                  ← const 重载可用
Arena-backed: size=100 last=99            ← 与 Arena 配合
ALL_PASS
```

另外两组：
- `static_assert(!std::is_copy_constructible_v<Array<float>>)` 与 `is_copy_assignable` 都通过 → 禁拷贝在编译期生效。
- 两个翻译单元各 include `array.hpp`，一个返回 `Array<int>`、一个接收并 push → 链接 + 运行输出 `multi-TU: 7`，证实模板跨 TU 正常。

---

## 6. 排期 / 已知边界

| 项 | 状态 |
|---|---|
| 本体实现 + 单测 | 已完成（2026-11-29） |
| 接 `renderer.cpp` 的 Circle2 / Polygon2 | 待做：需先定 Arena 实例放哪、每帧在哪 `clear()` |
| v2-3 batching 下的顶点缓冲 | 待做：`Array` 是单块视图，跨帧持有的数据要换存储策略 |
| const `operator[]` | 未加，当前无需求 |
| 非平凡类型 T | 未限制（`push` 用赋值，要求 T 可赋値）；当前只装 float / Vec2 这类 POD |
