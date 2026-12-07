# Renderer 对外接口（用户侧）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 这份只记录**引擎外部能用的东西**——即 `gfx/renderer.hpp` 里 `Renderer` 类的 public 部分。上层（game / 未来的编辑器）按这份画图即可，不需要知道图元怎么拆成三角形。
> 实现原理、几何拆解、坑见同目录的 `renderer.cpp.dev.md`。
> 头文件：`gfx/renderer.hpp`。最后核对：2026-11-28。

---

## 1. 使用前提

1. `#include "gfx/renderer.hpp"`（已包含 `gl.hpp` / `font.hpp` / `tools.hpp`）。
2. 必须先完成 GL 上下文初始化（由 `platform/window.cpp` 负责），再调 `Renderer::init()`。
3. **坐标系是屏幕坐标：原点左上，x 向右、y 向下**。当前 `pixelMode = true`，直接传像素值即可。
4. **一次绘制调用只能一种颜色**（颜色是 uniform）；"一批多色"要等 v2 的 batching。
5. immediate-mode：没有"图形对象"，每帧重新调绘制函数重画，画完即忘。

---

## 2. 生命周期

```cpp
Renderer r;
r.init(3, 3);            // 编译着色器、建 VAO/VBO（window 已代劳）
r.setSize(1280, 720);    // 窗口尺寸变化时调；建正交投影
r.setPixelMode(true);    // 用像素坐标（game 当前设置）

// 每帧：
r.fill({0.05f, 0.05f, 0.08f});        // 清屏
r.setView(cameraMatrix);              // 可选：注入相机视图矩阵
r.Line2({10, 10}, {100, 50}, {1,0,0,}, 4.0f);
r.Rect2({20, 20}, 80, 40, {0,1,0});
// … 交换缓冲由 window 层负责

// 销毁：由 window 层负责，上层不用管
```

---

## 3. 初始化与配置

### `void init(int major, int minor)`

编译着色器、链接程序、建 VAO/VBO、取 uniform 位置。`major/minor` 是 GL 版本（当前 3/3）。**必须先有 GL 上下文**。失败会弹窗，不返回错误码。

### `void setSize(int w, int h)`

记录视口尺寸并重建正交投影。**窗口尺寸变化时必须重调**，否则画面会变形或裁切。

### `void setPixelMode(bool on)`

是否使用像素坐标。`true` = 直接用像素值；`false` = 走 `tools::toNDC` 转成归一化坐标。当前游戏设为 `true`。

### `void setView(const Mat4& v)`

设置视图矩阵（相机）。最终矩阵 = 投影 × 视图，由 `drawShape` 内部计算。默认 `identity()`（无变换）。

---

## 4. 绘制接口

### `void fill(Vec3 color)`

用指定颜色清屏。当前只清颜色缓冲（没开深度测试，暂时没问题）。

### `void drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color)`

底层通用绘制口，一般直接用下面的图元函数即可，除非要自定义图元。

| 参数 | 说明 |
|---|---|
| `mode` | `GL_TRIANGLES` / `GL_TRIANGLE_FAN` 等拓扑 |
| `verts` | float 数组，**每 3 个 float 是一个顶点 `(x, y, 0)`** |
| `nFloats` | **float 个数**（不是顶点数），顶点数 = `nFloats / 3` |
| `color` | 整批统一颜色 |

### `void toNDC(Vec2 pos, Vec2& out_pos)`

把坐标按当前尺寸/模式转换，结果写入 `out_pos`（引用参数，不是返回值）。一般用不到。

### `void Line2(Vec2 pos1, Vec2 pos2, Vec3 color, float thickness = 4.0f)`

画一条带圆头的线段。`thickness` 默认 4 像素。两端圆头让折线拐角无缝。**注意：一条线内部会产生 3 次 draw call**（矩形 + 两个圆头），大量线段时注意性能。

### `void Rect2(Vec2 pos, float w, float h, Vec3 color)`

画矩形。`pos` 是**左上角**，`w/h` 是宽高。

### `void Circle2(Vec2 pos, float radius, int segments, Vec3 color)`

画填充圆。`pos` 是圆心，`radius` 是半径，`segments` 是圆周细分段数（当前 `Line2` 内部用 24）。**不要传 0**，会除零（v2-0 会加保护）。

### `void Triangle2(Vec2 pos1, Vec2 pos2, Vec2 pos3, Vec3 color)`

画填充三角形，三个顶点坐标。

### `void Polygon2(Vec2 pos, const Vec2* pts, int pc, Vec3 color)`

画填充多边形。

| 参数 | 说明 |
|---|---|
| `pos` | **扇形中心点**，通常取多边形内部一点 |
| `pts` | 顶点数组，**坐标是绝对的**（不会叠加 `pos`） |
| `pc` | 顶点数 |

**限制**：只保证**凸多边形**正确；凹多边形会画错。不要传 `pc = 0`（会越界，v2-0 会加保护）。

---

## 5. public 成员（能访问，但通常不要直接改）

这些成员因为历史原因暴露在 public，调试时可读，**上层不要直接改**——改了会绕过类的一致性维护：

| 成员 | 含义 |
|---|---|
| `VAO` / `VBO` / `shaderProgram` | GPU 对象句柄，由 `init()` 创建 |
| `uColorLoc` / `uMvpLoc` | uniform 位置，由 `init()` 取得 |
| `uAspectLoc` | 死成员（永远是 -1，没有任何地方使用），忽略它 |
| `projection` / `view` | 投影/视图矩阵，请通过 `setSize()` / `setView()` 修改 |

私有成员：`width`、`height`、`pixelMode`、`init_VAO_read3()`——外部不可见。

---

## 6. 未暴露的内部函数

以下只存在于 `renderer.cpp`，未在头文件声明，不属于接口：**`buildVertexShader`**、**`buildFragmenShader`**（原文如此拼写）、`Renderer::init_VAO_read3()`。
