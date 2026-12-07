# Text 对外接口（用户侧）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 这份只记录**引擎外部能用的东西**——即 `gfx/text.hpp` 的 public 部分。
> 实现原理、UTF-8 解码、排版规则见同目录的 `text.cpp.dev.md`；字形从哪来见 `font.cpp` 文档。
> 头文件：`gfx/text.hpp`。最后核对：2026-11-28。

---

## 1. 使用前提

1. `#include "gfx/text.hpp"`（已包含 `gl.hpp` / `font.hpp` / `tools.hpp`）。
2. `window.cpp` 已在创建窗口时替你调好了 `init` / `setSize` / `setPixelMode`——**上层一般不用自己调这三个**。
3. 字符串用 **UTF-8 编码的 `const char*`**，支持中文（3 字节）；暂不支持 4 字节 emoji（会乱码）。
4. 坐标是当前模式（默认像素），原点左上、y 向下。
5. **一次 `drawText` 只能一种颜色**（颜色是 uniform）；字距 / 缩放 / 旋转 / 居中都通过参数或对应方法实现。

---

## 2. 生命周期配置（通常由 Window 代劳）

| 接口 | 作用 |
|---|---|
| `void init(int major, int minor)` | 编译文字着色器、建 VAO/VBO、初始化字体图集（写死微软雅黑 48px）。需 GL 上下文就绪 |
| `void setSize(int w, int h)` | 重建正交投影，窗口尺寸变化时调 |
| `void setPixelMode(bool on)` | 坐标模式开关 |
| `void setView(const Mat4& v)` | 设置视图矩阵（相机） |

---

## 3. 绘制接口

### `void drawText(const char* text, Vec2 pos, Vec3 color, float tracking = 4.0f, float scale = 1.0f, float angle = 0.0f)`

在 `pos` 处画字符串，`pos` 是**文本矩形左上角**。

| 参数 | 默认值 | 说明 |
|---|---|---|
| `text` | — | UTF-8 字符串，支持中文 |
| `pos` | — | 左上角坐标（像素） |
| `color` | — | 整串统一颜色 |
| `tracking` | `4.0f` | 字符间距（像素，会随 scale 缩放） |
| `scale` | `1.0f` | 字号缩放倍数 |
| `angle` | `0.0f` | **绕整串中心旋转的角度**（弧度）。因屏幕 y 向下，正角度的视觉方向可能与直觉相反，按需取负 |

### `Vec2 measure(const char* text, float tracking = 4.0f, float scale = 1.0f)`

返回字符串的 `(宽, 高)`（像素），对应 pygame 的 `font.size()`。用于布局：居中、对齐、碰撞框等。`tracking/scale` 要与绘制时传一致，否则量的框和实际不符。

### `void drawTextCentered(const char* text, Vec2 center, Vec3 color, float tracking = 4.0f, float scale = 1.0f, float angle = 0.0f)`

以 `center` 为**整串中心**绘制（内部先 `measure` 算出左上角，再转 `drawText`）。对应 pygame 的 `rect.center = (x, y)`。参数同 `drawText`，只是第二参数是中心点而非左上角。

---

## 4. public 成员（能访问，但通常不要直接改）

| 成员 | 含义 |
|---|---|
| `VAO` / `VBO` / `shaderProgram` | GPU 对象句柄，由 `init()` 创建 |
| `uAtlas` / `uColor` / `uMvp` / `uModel` | uniform 位置，由 `init()` 取得 |

私有成员：`atlas`（字体图集）、`width`/`height`、`pixelMode`、`projection`、`view`——外部不可见。要改视图请走 `setView()`。

---

## 5. 典型用法

```cpp
// window.create() 已初始化 text，这里直接用
win.text.drawText("分数: 100", {20, 20}, {1, 1, 1});          // 左上角画白字
win.text.drawText("暂停", {400, 300}, {1, 0.8f, 0}, 4.0f, 2.0f);  // 2 倍字号
win.text.drawTextCentered("GAME OVER", {640, 360}, {1, 0, 0}, 4.0f, 3.0f);  // 居中大字

// 对齐布局：先量尺寸再决定位置
Vec2 sz = win.text.measure("确定", 4.0f, 1.0f);
win.text.drawText("确定", {640 - sz.x/2, 100}, {0, 1, 0});    // 水平居中

// 旋转
win.text.drawText("旋转文字", {300, 200}, {1, 1, 1}, 4.0f, 1.0f, 0.5f);
```

**注意**：每个中文字都是一次 draw call（见 dev 文档），大段文字建议只在必要时画，或等 v2 batching。
