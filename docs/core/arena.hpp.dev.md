# arena.hpp 实现详解

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 逐函数写行号 / 参数 / 内部步骤 / 坑 / 排期，给自己恢复上下文用。使用者视角见 `arena.hpp.api.md`。本文件不写 Python 类比。

---

## 0. 一句话定位

帧级线性分配器：向系统要一大块内存，用游标往后切；帧末把游标归零，下一帧从旧内存开头重切。解决 `renderer.cpp:136` 的 `Circle2` 每画一个圆触发 8 次 malloc 的问题——这些顶点数据活不过一次 `drawShape`，却每次都要走一遍堆管理器。

**当前状态**：类本身已落地并验证通过；**尚未接线到 renderer**。接线要等 `Array<T>` 落地（Arena 提供存储，Array 提供带长度的视图）。

---

## 1. 两个文件

| 文件 | 内容 |
|---|---|
| `core/arena.hpp` | `Block` 结构 + `Arena` 类声明 + 模板 `alloc<T>` 定义 |
| `core/arena.cpp` | 析构、`clear()`、核心 `alloc(bytes, align)` 实现 |

**进库方式**：`core/arena.cpp` 已加入 `makefile:8` 的 `SRCS`，编进 `libengine.a`。`nm -C libengine.a | grep Arena::` 可见 `alloc` / `clear` / `~Arena`（类型 `T` = 已定义）。

---

## 2. 内部状态（arena.hpp:9-15）

```cpp
struct Block {
    Block* next;            // 下一块的地址（链表）
    size_t cap;             // 这块的总容量（字节，不含头部）
    size_t used = 0;        // 这块已经切出去多少字节
};
Block* head = nullptr;      // 链表头；nullptr = 还没申请过
size_t blockSize_;          // 配置：每块申请多大
```

### 2.1 `used` 为什么必须在 Block 里，不能在 Arena 里

多块并存时，每块用掉的量不同——旧块满了（`used == cap`），当前块才用了一半。`clear()` 要把**每一块**都归零，`used` 放在 Arena 里就只能记当前块，旧块下次没法从头再用。

### 2.2 数据区起始位置

`::operator new(sizeof(Block) + blockSize)` 返回的裸内存前 24 字节是 `Block` 头（`next/cap/used` 各 8 字节，x64），**紧跟其后才是可分配的数据区**。`head + 1` 用指针算术跨过头部，拿到数据区起始地址。

`operator new` 返回的地址按 `max_align_t`（x64 通常 16）对齐，所以 `head + 1` = base+24 只有 8 字节对齐——这正是 `alloc` 里必须做对齐运算的原因（见 4.2）。

### 2.3 为什么用链表而不是 realloc

`vector` 扩容要把旧数据拷到新地址，之前拿到的 `data()` 全部悬垂。Arena 切满时申请新块挂到链表头，**旧块原封不动**，之前切出去的指针继续有效。代价是旧块地址不连续——对顶点数据无所谓，反正最后逐个 `drawShape` 分别上传。

---

## 3. 构造 / 析构 / clear

### 3.1 构造（hpp:18）

```cpp
explicit Arena(size_t blockSize = 64 * 1024) : blockSize_(blockSize) {}
```

- `explicit`：禁止 `Arena a = 100;` 这种隐式转换。
- **惰性创建**：`head = nullptr`，第一次 `alloc` 才申请块。Arena 若从头到尾没被用过，一次 malloc 都不发。

### 3.2 析构（cpp:3-10）

```cpp
void* next = head->next;
::operator delete(head);
head = next;
```

遍历链表逐个 `::operator delete`。因为块是 `operator new` 来的裸内存（没调构造函数），释放必须用 `operator delete` 而不是 `delete`。析构只对**块**操作，不关心块里切出去过多少对象。

### 3.3 `clear()`（cpp:12-19）

遍历每块把 `used = 0`，然后 **`cur = head`**——把分配游标拨回链表头。不释放块、不调析构：下一帧从旧内存重切，连第一次 malloc 都省了。

**这里踩过一个真 bug（2026-11-29）**：初版 `clear()` 只清零 `used`、没有 `cur`（当时 `alloc` 直接用 `head` 当游标）。因为新块申请时挂表头（`newBlock->next = head; head = newBlock;`），`head` 永远钉在最新块上，`alloc` 每次都从最新块切、切满就再造新块——旧块 `used` 虽为 0 却永远够不着。实测每帧 10 次 `alloc(1,16)`：frame1 申请 3 块，frame2/frame3 各**新增 2 块**，块数随帧线性增长（内存泄漏）。根因是 `head` 一个指针同时扛了"有哪些块 / 从哪块切"两个职责，而这两件事在 `clear()` 时想要的指向不同。修法是角色拆分：`head` 固定当表头和释放入口，`cur` 当分配游标，二者不同指向。

---

## 4. 核心：`alloc(bytes, align)`（cpp:21-47）

### 4.1 完整代码（定稿，双指针版）

```cpp
void* Arena::alloc(size_t bytes, size_t align) {
    if (bytes == 0) return nullptr;

    // ① 从 cur 沿链往更老的块找，找一块放得下的
    while (cur && cur->used + bytes + (align - 1) > cur->cap)
        cur = cur->next;

    // ② 走到链尾还不够（cur==nullptr）才申请新块，挂回表头
    if (cur == nullptr) {
        size_t blockSize = std::max(blockSize_, bytes + (align - 1));
        size_t totalSize = sizeof(Block) + blockSize;
        Block* newBlock = static_cast<Block*>(::operator new(totalSize));
        newBlock->next = head;
        newBlock->cap  = blockSize;
        newBlock->used = 0;
        head = cur = newBlock;       // head 当表头，cur 当当前块
    }

    // ③ 从 cur 切
    std::uintptr_t p = (std::uintptr_t)(cur + 1) + cur->used;
    p = (p + align - 1) & ~(std::uintptr_t)(align - 1);
    size_t need = p + bytes - (std::uintptr_t)(cur + 1);
    cur->used = need;               // ②的保守检查保证 need <= cap
    return reinterpret_cast<void*>(p);
}
```

**和上一版的关键差别**：上一版只有 `head`、只从 `head` 切、满了就造新块；定稿版用 `cur` 沿链找旧块，`head` 退居"表头 + 释放入口"。① 那个 `while` 就是"旧块复用"的实现——`cur` 会顺着 `next` 走到每一块，直到找到放得下的或走到链尾。⑧ 兜底那行删了：②的保守检查 `used + bytes + (align-1) <= cap` 数学上保证 `need <= cap`。

### 4.2 逐段解释

**① `while` 沿链找块**：从 `cur`（当前块）开始，只要放不下就顺着 `next` 走到更老的块。这一步是"旧块复用"的核心。注意走的是 `next` 方向——新块挂表头，所以越往后越老。`cur == nullptr` 表示走到链尾还没找到。

**② `cur == nullptr` 才申请新块**：新块挂回表头（`newBlock->next = head`），然后 `head = cur = newBlock`——`head` 记表头供 clear/析构遍历，`cur` 记当前块供切分，两个角色分开。

**③ `bytes + (align - 1)`**：`bytes` 恰好等于 `blockSize_` 时，对齐一吃必然超限；留一份对齐余量保证新块一定放得下，否则换块后依旧超限 → 死循环。

**对齐公式**：地址是整数类型才做得了加减位运算，所以先转 `std::uintptr_t`。`align=16`、相对偏移 20 时：`(20+15) & ~15 = 32`，跳过 12 字节 padding。用位运算而非除法取模，因为 `alignof(T)` 必是 2 的幂，`~(align-1)` 恰好是"低 n 位清零"掩码。

**`need` 的定义（全类最关键）**：`need = 本次分配结束位置 - 数据区起始位置`，它是**绝对偏移**，不是增量。`cur->used = need` 直接赋值，不能 `+=`，也不能不写。

### 4.3 四个版本的 bug 史（实测，别再走回头路）

| 版本 | 症状 | 根因 |
|---|---|---|
| 第一版 `used += need` | 每 3 次换块，`used` 指数膨胀 | `need` 是绝对偏移，不是增量 |
| 第二版 换块时写 `need - cap`、正常分支不写 | 8 次 `alloc(1,16)` 全返回同一地址；`big(200,16)` 未对齐 | `used` 根本没更新 |
| 第三版 `used = need` 但只有 `head` | 地址/对齐都对，**但每帧新增 2 块**，块数线性增长 | `head` 一指针两用；新块挂表头，`alloc` 永远从最新块切，旧块够不着 |
| **定稿** `cur` 沿链 + `head` 当表头 | 稳态 0 新增、全对齐 | 职责拆分 |

根因演变：先没弄清 `need` 的定义，后没分清"有哪些块"和"从哪块切"两个职责。

### 4.4 模板重载（hpp:24-28）

```cpp
template <typename T>
T* alloc(size_t count = 1) {
    static_assert(std::is_trivially_destructible_v<T>);
    return static_cast<T*>(alloc(sizeof(T) * count, alignof(T)));
}
```

- 与 `alloc(bytes, align)` 构成**重载**：带尖括号 `alloc<float>(n)` 走模板，不带走原始版。
- `static_assert` 是硬闸：`clear()` 不调析构，若放进 `std::string`，它内部堆内存永远没人释放——静默泄漏。编译期直接挡住。`float` / `Vec2` / `Glyph` 全过。
- `out.data()` 从 C++17 起可写，但这里是裸内存指针，无关。

---

## 5. 实测验收数据（2026-11-29）

**地址跨度**：黑盒 `Arena a(64)` 连续 8 次 `alloc(1,16)`：

```
#1..#4 step=16（每块 4 次）→ #5 换块 → #6..#8 step=16
big(200,16) aligned16=1
edge alloc(64,16) in cap=64: aligned16=1  ← 不死循环（③的余量起作用）
对齐失败 = 0
```

**多帧复用**（重载全局 `operator new` 计数，每帧 10 次 `alloc(1,16)`）：

```
frame1: 申请块数=3
frame2..frame5: 新增块数=0     ← 定稿；旧版这里每帧 +2
20 帧后总块数=3（稳定）
突发 30 次/帧 → 总块数=8（按需增长，非泄漏）
```

**压力**：500 帧 × 12 次混合分配（bytes 1–5、align 8/16 交替）→ 对齐失败 0、无崩溃。

**链接**：engine / game 编译 exit 0；`g++ /tmp/link.cpp libengine.a` → `linked via libengine.a: 1.5`。

（注：`-fsanitize=address` 在当前 MinGW 工具链不可用——缺 `libasan`，故越界验证用保守检查的数学界 + 压力测试覆盖。）

---

## 6. 已知问题 / 排期

| 问题 | 说明 | 排期 |
|---|---|---|
| **尚未接线到 renderer** | `Circle2` / `Polygon2` 仍在用 `vector<float>`；Arena 目前只是可用的独立零件 | 等 `Array<T>` 落地后一起换（Arena 给存储，Array 给视图） |
| **无线程锁** | 多线程同时 `alloc` 会竞争游标 | v2-4 线程边界阶段 |
| **旧指针在 clear 后失效** | `clear()` 只归零游标，不跟踪谁拿过指针；换块后旧块指针悬垂 | 用法约束，写进 api 文档；不做运行时检测 |
| **没有整块回收能力** | 只有程序结束才 `::operator delete`，帧级复用靠 `clear()` | 当前设计如此；需要动态收缩时再考虑 |
| **`blockSize_` 不可变** | 构造后不能调整每块大小 | 需要时加 setter |
