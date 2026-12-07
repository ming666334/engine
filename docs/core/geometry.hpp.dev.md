# geometry.hpp 开发详解（实现侧 / 给自己恢复上下文用）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 一句话结论：这是一个**纯头文件（header-only）的 2D 几何碰撞库**，只有两个结构 `Rect`（轴对齐矩形）和 `Circle`（圆），提供"点是否在形内"和"两形是否相交"两类判定。全部函数内联定义在头文件里，没有 .cpp。核心技巧是**全程用距离平方比较，不开平方**，以及矩形和圆互相判定时**委托给对方实现、避免写两遍**。

源码：`core/geometry.hpp`（40 行，header-only）　依赖：`core/math.hpp`（`Vec2` 及其 `dot`）
被引用：`font.hpp` / `window.hpp` / `camera.hpp` / `utils/tools.hpp`

---

## 0. 为什么是纯头文件

整个文件没有一行需要链接的符号——所有函数要么直接写在 struct 内部（`contains` / `intersects` 的成员函数，自动 inline），要么显式 `inline`（第 38 行的 `Rect::intersects(Circle)`）。所以：
- 任何文件 `#include "geometry.hpp"` 即可用，makefile 里不需要额外的 .o；
- 多个 .cpp 同时包含不会重复定义（`inline` 和类内定义都满足 ODR）。

这和 `netlist.hpp`（game 侧仿真内核）是同一种 header-only 思路：小、无状态、纯计算，适合放头文件。

---

## 1. 文件结构总览

```
前向声明 struct Circle;              （3 行）—— 因为 Rect 要声明一个以 Circle 为参数的函数
struct Rect  {                       （5–16 行）
    float x, y, w, h;                矩形 = 左上角 (x,y) + 宽高 (w,h)
    ctor(Vec2 pos, w, h)
    contains(Vec2)                   点在矩形内
    intersects(Rect)                 矩形 vs 矩形
    intersects(Circle)               矩形 vs 圆 —— 只声明，定义在文件末尾
}
struct Circle {                      （18–36 行）
    Vec2 c; float r;                 圆心 + 半径
    ctor(Vec2 pos, r)
    contains(Vec2)                   点在圆内
    intersects(Circle)               圆 vs 圆
    intersects(Rect)                 圆 vs 矩形 —— 完整实现在这里
}
inline Rect::intersects(Circle)       （38–40 行）—— 委托给 Circle::intersects(Rect)
```

**为什么要前向声明 + 分离定义**：C++ 里 `Rect::intersects(const Circle&)` 的参数类型 `Circle` 在写 `Rect` 时还没定义，只能先声明 `struct Circle;`（不完整类型）让编译器知道"有这么个类型"。但函数体里要访问 `Circle` 的成员，必须等 `Circle` 定义完才能写——所以定义挪到文件末尾第 38 行。这是处理"两个类互相引用"的标准手法，理解这个就懂了文件为什么长这样。

---

## 2. `struct Rect` —— 轴对齐矩形

**数据**：`float x, y, w, h`，`(x,y)` 是**左上角**，向右为 +x、向下为 +y（屏幕坐标系，和 renderer 的 `ortho2D(0,w,h,0)` 一致）。

**构造**：`Rect(Vec2 pos, float w, float h)` —— 只接受 Vec2 形式的左上角，没有默认构造、没有 (x,y,w,h) 四参数版本。

### 2.1 `Rect::contains(const Vec2& p)`（8–10 行）

```cpp
return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h;
```

- 语义：**闭区间**判定，点落在边界（含右下角 `x+w, y+h`）也算"在内"。
- 注意右下边界 `x+w` / `y+h` 是**包含**的（`<=`），而下面 `intersects(Rect)` 用的是**严格** `<`/`>`——两个函数对边界的口径不一致，这是刻意还是疏忽见第 5 节 F1。
- 无开方、无除法，纯四次浮点比较。

### 2.2 `Rect::intersects(const Rect& o)`（11–14 行）

```cpp
return x < o.x + o.w && x + w > o.x &&
       y < o.y + o.h && y + h > o.y;
```

经典的**分离轴判定（AABB overlap）**：两个矩形在 x 轴和 y 轴上的投影区间只要有重叠，就相交。四行分别是：
- 本矩形左边界 < 对方右边界
- 本矩形右边界 > 对方左边界
- y 轴同理

⚠️ 用的是严格 `<`/`>`，**边界刚好贴住（如 `x+w == o.x`）返回 false**——即"两矩形边缘相接不算相交"。这是这套代码的既定语义，用前要清楚（F1）。

### 2.3 `Rect::intersects(const Circle& o)`（15 行声明 + 38–40 行定义）

```cpp
inline bool Rect::intersects(const Circle& o) const {
    return o.intersects(*this);   // 直接委托
}
```

**一行委托**，不重复实现。因为"圆 vs 矩形"的算法已经在 `Circle::intersects(Rect)` 里写好了，相交判定是对称的（`A 碰 B == B 碰 A`），调过去即可。这保证了两个方向的结果**永远一致**——如果两边各写一份，改了一处忘了另一处，就会出现"圆碰矩形 true、矩形碰圆 false"的诡异 bug。这是这个文件最值得学的工程设计。

---

## 3. `struct Circle` —— 圆

**数据**：`Vec2 c`（圆心）、`float r`（半径）。构造 `Circle(Vec2 pos, float r)`，同样无默认构造。

### 3.1 `Circle::contains(const Vec2& p)`（21–24 行）

```cpp
Vec2 d = c - p;
return d.dot(d) <= r * r;
```

**核心技巧：不开平方**。"点 p 到圆心距离 ≤ r" 等价于 "距离平方 ≤ r²"。`d.dot(d)` 就是 `dx²+dy²`（见 math.hpp:21），直接和 `r*r` 比，省掉一次 `sqrt`。这是几何判定的通用优化——比较大小时平方和原值单调等价，不必付开方的代价。边界（距离正好 = r）算"在内"（`<=`）。

### 3.2 `Circle::intersects(const Circle& o)`（25–29 行）

```cpp
Vec2 d = c - o.c;
float rr = r + o.r;
return d.dot(d) <= rr * rr;
```

同样是距离平方比较：两圆心距离 ≤ 两半径之和，就是相交。包含关系也算相交（小圆完全在大圆内时距离 < 半径和，成立）。边界相切算相交（`<=`）。

### 3.3 `Circle::intersects(const Rect& o)`（30–35 行）—— 文件里最需要动脑的函数

```cpp
float nx = (c.x < o.x) ? o.x : ((c.x > o.x + o.w) ? o.x + o.w : c.x);
float ny = (c.y < o.y) ? o.y : ((c.y > o.y + o.h) ? o.y + o.h : c.y);
Vec2 d = c - Vec2(nx, ny);
return d.dot(d) <= r * r;
```

**算法：把圆心"夹"到矩形上，找最近点**。

这两行三元表达式是求**矩形上距离圆心最近的点 `(nx, ny)`**：

| 圆心位置 | nx 的取值 | 含义 |
|---|---|---|
| 在矩形左侧（`c.x < o.x`） | `o.x` | 取左边界 |
| 在矩形右侧（`c.x > o.x+o.w`） | `o.x+o.w` | 取右边界 |
| x 落在矩形横向范围内 | `c.x` | 取圆心自己的 x（垂直投影） |

`ny` 同理。合起来 `(nx, ny)` 就是：圆心在矩形内 → 就是圆心自己（`d=0`，必然相交）；在矩形外 → 是矩形边界上离圆心最近的点（角或边）。然后判定 `圆心到最近点的距离 ≤ r`——这正是"圆与矩形相交"的充要条件。

**为什么这样是对的**：矩形上离圆心最近的点，只可能是圆心的垂直投影（若投影落在边上）或某个顶点。clamp 两个坐标恰好覆盖这两种情况。这是圆-AABB 碰撞检测的标准最优解，比逐边判定简洁得多。

配图见本回复正文，把"圆心在矩形右下角外侧"的情况画出来，`(nx,ny)` 落在右下角，`d` 是圆心到该角的连线。

---

## 4. 依赖 `math.hpp` 的哪些符号

| 符号 | 定义位置 | 本文件用途 |
|---|---|---|
| `Vec2` | math.hpp:7–22 | `Rect` 构造参数、`Circle::c`、所有点的表示 |
| `Vec2::operator-` | math.hpp:12 | `c - p` 求向量差 |
| `Vec2::dot` | math.hpp:21 | 距离平方 `d.dot(d)` |
| `Vec2(float,float)` | math.hpp:10 | 构造最近点 `Vec2(nx, ny)` |

`geometry.hpp` 自己**不定义任何数学运算**，只做组合。数学基础全在 math.hpp。

> 顺带一提：math.hpp 末尾还有个 `distance_squared_point_to_segment(p, a, b)`（点到线段距离平方，93–101 行），也是同类"距离平方 + clamp 到 [0,1]"的技巧，和这里的圆-矩形最近点算法思路相通——读一个就懂另一个。

---

## 5. 已知问题与维护注意

> v1 冻结，以下都不改；排期原则仍按"什么时候真的痛"。

| # | 项 | 说明 | 建议时机 |
|---|---|---|---|
| G1 | 边界口径不一致 | `contains` 用闭区间（边界算内），`intersects(Rect,Rect)` 用严格不等（贴边不算相交），`intersects(Circle,*)` 用 `<=`（相切算相交）。三个口径不同，混用会出细微 bug | **v2-0**：文档已明确标注（本表 + api 版），写代码时按语义选；统一口径要改测试，暂不动 |
| G2 | 无默认构造 | `Rect` / `Circle` 都没有无参构造，不能 `Rect r;` 后赋值，也不能放 `std::vector` 后 `resize` | 不排期——触发式，真需要时加即可 |
| G3 | 浮点精度无容差 | 全用精确比较，临界值受浮点误差影响可能抖 | 不排期——当前 2D 编辑器网格吸附场景下够用 |
| G4 | 只有轴对齐矩形（AABB） | `Rect` 不能旋转；旋转的碰撞要另外做 OBB 或转成多边形 | 不排期——需要旋转碰撞时再设计，属功能扩展 |
| G5 | 只有相交判定，无分离向量/交点 | 碰撞后要"推开"或求接触点，这里只给 bool | 不排期——编辑器点选用不到，物理需求出现时再加 |

**v1 期间正确做法**：读代码时知道口径差异（G1）即可，其余都是"没需求就不做"的功能边界，不是 bug。
