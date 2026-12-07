# geometry.hpp 对外接口（用户侧 / 引擎使用者视角）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 只记录 `core/geometry.hpp` 暴露的类型和方法——即 game 层 / 编辑器 / camera / tools 能合法使用的全部内容。本文件是 header-only，所有实现都在头文件里，没有 .cpp、没有链接步骤。内部算法细节见 `geometry.hpp.dev.md`。

声明文件：`core/geometry.hpp`（依赖 `core/math.hpp` 提供 `Vec2`）

---

## 1. 快速上手

```cpp
#include "geometry.hpp"   // 只需这一行，不用链接任何 .o

Rect   box(Vec2(100, 50), 200, 80);   // 左上角(100,50)，宽200高80
Circle ball(Vec2(150, 90), 30);       // 圆心(150,90)，半径30

bool a = box.contains(Vec2(120, 60));   // 点是否在矩形内
bool b = box.intersects(ball);          // 矩形是否碰圆（两个方向都可）
bool c = ball.intersects(box);          // ——和上一行结果永远相同
```

坐标系：**屏幕坐标系**，原点左上，+x 向右、+y 向下（与 renderer 的像素模式一致）。

---

## 2. `struct Rect` —— 轴对齐矩形

```cpp
struct Rect {
    float x, y, w, h;                                  // 左上角 (x,y) + 宽 w + 高 h
    Rect(Vec2 pos, float w, float h);                  // 构造：pos = 左上角
    bool contains(const Vec2& p) const;                // p 是否在内（含边界）
    bool intersects(const Rect& o) const;              // 与另一矩形相交
    bool intersects(const Circle& o) const;            // 与圆相交
};
```

| 方法 | 参数 | 返回 | 边界语义 ⚠️ |
|---|---|---|---|
| `contains(p)` | `Vec2` 点 | 在内 true | **闭区间**：`p.x==x+w` 或 `p.y==y+h`（右/下边界）算在内 |
| `intersects(Rect)` | 另一矩形 | 相交 true | **严格**：两矩形仅边缘贴住（`x+w == o.x`）算**不相交** |
| `intersects(Circle)` | 圆 | 相交 true | **含相切**：圆边缘刚好碰到矩形算相交 |

> 三个方法的边界口径不同，这是当前版本的既定行为（不是 bug）。需要严格一致的语义时，调用方自行加容差判断；详见 dev 文档 G1。

**没有默认构造**：必须带参数构造，不能 `Rect r;`，也不能 `std::vector<Rect> v(10)`（resize 要默认构造）。

---

## 3. `struct Circle` —— 圆

```cpp
struct Circle {
    Vec2 c; float r;                        // 圆心 c + 半径 r
    Circle(Vec2 pos, float r);              // 构造：pos = 圆心
    bool contains(const Vec2& p) const;     // p 是否在内（含圆周）
    bool intersects(const Circle& o) const; // 与另一圆相交（含相切、内含）
    bool intersects(const Rect& o) const;   // 与矩形相交（含相切）
};
```

| 方法 | 参数 | 返回 | 边界语义 |
|---|---|---|---|
| `contains(p)` | `Vec2` 点 | 在内 true | `距离 <= r`，落在圆周上算在内 |
| `intersects(Circle)` | 另一圆 | 相交 true | `圆心距 <= r1+r2`，相切或一个圆完全包含另一个都算相交 |
| `intersects(Rect)` | 矩形 | 相交 true | 含相切 |

**`intersects` 对称保证**：`a.intersects(b)` 与 `b.intersects(a)` 结果**恒等**——`Rect::intersects(Circle)` 内部直接委托给 `Circle::intersects(Rect)`，只实现一份算法。你可以按书写方便任选方向。

**同样没有默认构造**。

---

## 4. 典型用法

### 4.1 鼠标点选（命中测试）

```cpp
// 判断鼠标点击点是否落在某个 UI 矩形内
Rect button(Vec2(200, 150), 120, 40);
if (button.contains(mousePos)) { /* 点了按钮 */ }

// 判断点击是否命中一个圆形手柄
Circle handle(Vec2(300, 300), 8);
if (handle.contains(mousePos)) { /* 拖动手柄 */ }
```

### 4.2 矩形框选（drag-select）

```cpp
Rect selection(selStart, selEnd.x - selStart.x, selEnd.y - selStart.y);
for (auto& node : nodes)
    if (selection.intersects(Rect(node.pos, node.w, node.h)))
        node.selected = true;
```

注意框选矩形要把两个角点规范化成"左上角 + 正宽高"——如果拖拽方向可能是从右下往左上，需自己取 min 并取绝对值，这个类不帮你规范化（它假定 `w/h > 0`）。

### 4.3 圆与矩形碰撞（如节点吸附范围）

```cpp
Circle snapZone(Vec2(mx, my), 20);
if (snapZone.intersects(Rect(node.pos, node.w, node.h))) { /* 吸附 */ }
```

---

## 5. 使用注意（选读）

1. **只做轴对齐矩形**：`Rect` 不能表示旋转的矩形。要旋转碰撞得自己做 OBB / 多边形，或把物体转成圆近似。
2. **只返回 bool**：相交判定不提供接触点、穿透深度、分离向量——这些是物理引擎的需求，这个类只服务"命中/框选"这类轻量判定。
3. **浮点精确比较、无 epsilon**：临界情况下（坐标恰好相等）结果由上面表格的边界语义决定，没有容差。
4. **无默认构造 / 无序列化**：纯值类型，按值传递即可；要存容器用 `std::vector<Rect> v; v.push_back(...)`，别用 `resize(n)`。
5. **`math.hpp` 已自动包含**：`#include "geometry.hpp"` 会带上 `Vec2` 等数学类型，不用再单独 include math.hpp。
