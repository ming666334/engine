# font.hpp 对外接口（用户侧 / 引擎使用者视角）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 只记录 `font.hpp` 暴露的类型和接口——即 game 层 / 未来编辑器 / Text 能合法使用的全部内容。内部实现（`rasterize` / `uploadToAtlas` / `create_textures` / 所有 private 成员）见 `font.cpp.dev.md`，使用者不要碰。

声明文件：`gfx/font.hpp`　实现：`gfx/font.cpp`　配套：实现详解 `font.cpp.dev.md`

---

## 1. 你通常不直接用这个类

绝大多数情况下，画文字的入口是 `Text`（见 `text.cpp.api.md`）——它内部持有一个 `FontAtlas&`，自动帮你解码、排版、切图集、拼四边形。**直接用 FontAtlas 的场景只有两种**：

1. 你在实现自己的文字渲染器（想拿 glyph 元数据自己拼顶点）；
2. 你要初始化/管理一个字体资源，交给多个 Text 共用。

对第 2 种情况，典型用法见第 6 节。

---

## 2. 常量

```cpp
static const int ATLAS_W = 1024, ATLAS_H = 1024;   // 单张图集纹理的像素尺寸
```

`GL_R8` / `GL_CLAMP_TO_EDGE` / `GL_TEXTURE0` / `GL_ACTIVE_TEXTURE` 这几个常量在头文件里有 `#ifndef` fallback（系统 `GL/gl.h` 太老时自动补定义）——使用者无需关心，也不会冲突。

---

## 3. `struct Glyph` —— 一个字的信息

```cpp
struct Glyph {
    Vec2 uv0;        // 图集内左下角 UV（u 小、v 小）
    Vec2 uv1;        // 图集内右上角 UV（u 大、v 大）
    int w, h;        // 字形灰度位图的像素宽高
    int bearingY;    // 基线到字形顶部的偏移（当前 Text 未用，保留语义）
    int advance;     // 光标前进量（像素）——排版算字距靠它
    int page;        // 该字属于哪张图集纹理
};
```

字段说明：

| 字段 | 用法 |
|---|---|
| `uv0` / `uv1` | 拼四边形时：左上=`(uv0.x, uv1.y)`，右下=`(uv1.x, uv0.y)`。⚠️ 头文件注释写"左上/右下"是错的，实际是**左下/右上**，以本表为准 |
| `w` / `h` | 四边形像素尺寸 = `w*scale` × `h*scale`；`w==0` 表示空格/不可见字，不画只前进 |
| `advance` | 光标节奏 = `advance*scale`；空格也有 advance |
| `bearingY` | 目前 `Text` 不用；自己写渲染器且要做精确基线对齐时可用 |
| `page` | 取到 glyph 后先 `bindPage(page)` 再画，否则采错纹理 |

`getGlyph` 返回的是 `Glyph*`，指向内部 `unordered_map` 的项——**可以在多帧间持有**（unordered_map rehash 不失效引用/指针），但 **FontAtlas 析构后全部失效**。

---

## 4. `class FontAtlas`

### 4.1 公开接口一览

```cpp
class FontAtlas {
public:
    float cellW = 0;                                        // 公开数据：估算行高
    ~FontAtlas();                                           // 释放 GDI 对象与全部纹理
    bool init(LPCWSTR name = L"Microsoft YaHei", int size = 96);
    Glyph* getGlyph(uint32_t cp);                           // 查/生成字形
    void bindPage(int page) const;                          // 绑定第 page 张图集纹理
    // 以下为 private，不可访问：pages, hdc, font, curX, curY, rowH, cache, bmp,
    //                          rasterize, uploadToAtlas, create_textures
};
```

### 4.2 `init(name, size)` —— 初始化

| 参数 | 类型 | 说明 |
|---|---|---|
| `name` | `LPCWSTR` | GDI 字体名，宽字符，默认 `L"Microsoft YaHei"`（微软雅黑） |
| `size` | `int` | 字号（像素），默认 `96` |

- **返回**：`true` 成功，`false` 失败（字体创建失败）。
- **副作用**：建立 GDI 环境与第一张图集纹理，复位内部打包游标。`cellW` 被设为约 `size*1.1f`。
- **必须先调用**，否则 `getGlyph` 会返回 `nullptr`。
- **调用时机**：在任何 GL 上下文创建之后（内部会调 `glGenTextures` 等）；图集是 GL 资源，脱离上下文无效。
- **字体是按需光栅化的**：init 不预生成任何字，而是在 `getGlyph` 首次遇到某码点时生成并缓存。

### 4.3 `getGlyph(cp)` —— 取字形（核心）

| 参数 | 类型 | 说明 |
|---|---|---|
| `cp` | `uint32_t` | Unicode 码点（不是 UTF-8 字节；上层先用 `utf8_next` 解出码点） |

- **返回**：`Glyph*`，命中缓存或新生成后返回；**`nullptr`** 表示取不到（未初始化 / 字比整张图集还高）。
- **缓存语义**：同一码点只光栅化一次，之后返回同一个指针。
- **调用方契约**：
  1. 判空再解引用——即使是空格这类不可见字，返回的是有效 Glyph（`w==0`），但字体未初始化/异常时会是 `nullptr`；
  2. 画之前必须 `bindPage(g->page)`；
  3. `g->w == 0` 时不要画（只按 `advance` 前进光标）。

### 4.4 `bindPage(page)` —— 切图集纹理

| 参数 | 类型 | 说明 |
|---|---|---|
| `page` | `int` | 图集页索引，取自 `Glyph::page` |

- 效果：把第 page 张 `GL_R8` 图集纹理绑定到 `GL_TEXTURE_2D`，供当前着色器采样。
- **每个字绘制前都要调**，因为一个字符串可能跨多张图集页。
- ⚠️ 无边界检查——传非法值会越界（调用方只会传 `getGlyph` 给出的 page，正常路径安全）。

### 4.5 `cellW`（公开成员）

- 类型 `float`，`init` 后 ≈ `size * 1.1f`。
- 语义：**估算的行高**。Text 用它算 `lineH`、`measure` 的高度、以及取不到字形时的回退前进量（`cellW*0.5`）。
- ⚠️ 是估算值不是 GDI 精确度量；不同字体可能略有偏差。只读使用，不要改。

### 4.6 `~FontAtlas()` —— 析构

释放 GDI 字体 / 内存 DC / 垫图，并 `glDeleteTextures` 所有图集页。
**要求**：析构时 GL 上下文仍需有效（单窗口生命周期下天然满足）。

---

## 5. 最短调用骨架（自己写渲染器时）

```cpp
FontAtlas atlas;
if (!atlas.init(L"Microsoft YaHei", 48)) { /* 处理失败 */ }

// 拿到一个码点 cp（例如来自 utf8_next）
Glyph* g = atlas.getGlyph(cp);
if (g) {
    if (g->w > 0) {
        atlas.bindPage(g->page);          // 必须在画之前切页
        // 用 g->uv0 / g->uv1 / g->w / g->h 拼 6 顶点，交给你的着色器
        // 着色器采样 GL_TEXTURE_2D 的 .r 通道作为灰度/alpha
    }
    penX += (float)g->advance * scale;    // 空格也要前进
}
```

采样着色器要点：纹理是 **单通道 `GL_R8`**，采样值在 `.r`；`GL_LINEAR` 已设好，UV 直接用 `g->uv0/uv1`，无需再做纵向翻转——font 内部已经处理了 GDI→GL 的翻转链。

---

## 6. 和 Text 的分工边界（用哪个？）

| 需求 | 用谁 |
|---|---|
| 在屏幕上画一行/一段文字 | **Text::drawText**（自动排版、旋转、居中） |
| 量一段文字的尺寸 | **Text::measure** |
| 自己实现排版/特效，只要字的信息和纹理 | FontAtlas::getGlyph + bindPage |
| 管理字体资源给多处共用 | FontAtlas 实例 + 引用传递给 Text |

Text 的构造函数接收 `FontAtlas&`（见 `text.cpp.api.md`）——**FontAtlas 的生命周期必须长于所有引用它的 Text**，通常做法是让它比 Text 先创建、后析构。
