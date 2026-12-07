# font.cpp 开发详解（实现侧 / 给自己恢复上下文用）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 一句话结论：这个文件把 Windows GDI 的"字"变成 GPU 能采样的"灰度图集"。核心是三件事——`rasterize` 用 GDI 把一个码点光栅化成 8 位灰度位图，`getGlyph` 把位图**行优先打包**进 1024² 的 `GL_R8` 纹理并缓存，`uploadToAtlas` 上传到 GPU。它和 `text.cpp` 是两层：**FontAtlas 管"字长什么样、在图集哪个位置"，Text 管"把字摆到屏幕哪个位置"**。

源码：`gfx/font.cpp`（146 行，7 个函数） / 声明：`gfx/font.hpp`
配套阅读：`font.cpp.api.md`（对外接口）、`text.cpp.dev.md`（上层使用者）

---

## 0. 分层定位：为什么 font 和 text 要分开

| 层 | 文件 | 职责 | 依赖 |
|---|---|---|---|
| 上层 | `text.cpp` | UTF-8 解码、排版（penX/tracking）、旋转、拼 6 顶点四边形、逐字 draw | FontAtlas |
| **下层** | **`font.cpp`** | **GDI 光栅化、灰度图集打包、UV 计算、纹理页管理、缓存** | Win32 GDI + OpenGL 纹理 |

一句话记忆：**text 决定"在哪画"，font 决定"画的那个字长什么样、去哪张图采"**。font 完全不知道屏幕坐标，它只返回 `Glyph{uv0, uv1, w, h, advance, bearingY, page}` 这样一份"字的元数据"。

---

## 1. 文件总览

### 1.1 七个函数（按调用关系，非文件顺序）

| 函数 | 行号 | 可见性 | 一句话 |
|---|---|---|---|
| `init(name, size)` | 55–80 | public | 建内存 DC + GDI 字体 + 1×1 彩色垫图 + 第一张空图集，复位排版游标 |
| `getGlyph(cp)` | 82–128 | public | **核心**。缓存命中直接返回；否则光栅化 → 打包 → 上传 → 算 UV → 入缓存 |
| `create_textures()` | 134–146 | private | 新建一张 1024² `GL_R8` 空纹理，push 进 `pages` |
| `rasterize(cp, out, w,h,adv,bearingY)` | 4–36 | private | 用 GDI 两次调用把一个码点变成灰度位图 + 度量 |
| `uploadToAtlas(pixels, w,h, pos, target)` | 38–45 | private | 把位图 blit 到图集纹理的 `(pos.x, pos.y)` 处 |
| `bindPage(page)` | 130–132 | public | 绑定第 page 张图集纹理供着色器采样 |
| `~FontAtlas()` | 47–53 | public | 释放 GDI 对象 + 删所有 GL 纹理 |

### 1.2 头文件里的状态（都是 private，理解算法必须认识它们）

```cpp
static const int ATLAS_W = 1024, ATLAS_H = 1024;  // 单页图集尺寸

std::vector<GLuint> pages;      // 纹理页列表；满了就 push 一张新的
HDC    hdc;                     // 内存 DC —— GDI 光栅化的离屏画布
HFONT  font;                    // GDI 字体对象
HBITMAP bmp;                    // 1×1 彩色位图，垫在 hdc 里防 GetGlyphOutline 崩溃
int    curX = 0, curY = 0;      // 行优先打包的游标：下一个字往哪贴
int    rowH = 0;                // 当前行最高，换行时 curY 往下跳这么多
std::unordered_map<uint64_t, Glyph> cache;  // 码点 → Glyph，命中就不再光栅化
float  cellW;                   // public：估算行高 ≈ size*1.1（text 用来算矩形高）
```

### 1.3 `Glyph` 结构（头文件，8 个字段）

| 字段 | 含义 | 谁用 |
|---|---|---|
| `uv0` | 图集中该字的**左下角** UV（u 小、v 小） | text 拼四边形 |
| `uv1` | 图集中该字的**右上角** UV（u 大、v 大） | text 拼四边形 |
| `w, h` | 字形灰度位图的像素宽高 | text 算四边形尺寸 |
| `advance` | 光标前进量（像素），字间节奏 | text 算 `gridW` |
| `bearingY` | 基线到字形顶部的偏移 | 目前 text 未使用（保留了语义） |
| `page` | 属于哪张图集纹理 | text 用 `bindPage(page)` 切页 |

⚠️ 命名坑：`font.hpp` 注释把 `uv0` 写成"纹理左上角"、`uv1` 写成"右下角"，但**实际数值是左下/右上**（见 2.4 和 text.cpp 的 `L,top → uv0.x,uv1.y`）。记住 **uv0=(u小,v小)、uv1=(u大,v大)**，别被注释带偏。

---

## 2. 逐函数详解

### 2.1 `FontAtlas::init(LPCWSTR name, int size)`（55–80 行）

**签名**：`bool init(LPCWSTR name = L"Microsoft YaHei", int size = 96)` → 成功 true

**内部步骤**：
1. `CreateCompatibleDC(nullptr)` —— 建内存 DC（离屏画布，不显示到屏幕）
2. `CreateFontW(-size, ...)` —— 建 GDI 字体。**高度传负值** `-size`：GDI 约定负高度 = 按字符高度（cell height）解释，正高度 = 按 em height，负号是常规写法。失败返回 false。
3. `SelectObject(hdc, font)` —— 把字体选进 DC。
4. `cellW = size * 1.1f` —— 估算行高（1.1 是经验留白系数）。注意这是**估算**，不是 GDI 真实度量。
5. `GetDC(nullptr)` + `CreateCompatibleBitmap(screen, 1, 1)` + `ReleaseDC` —— **跟着真彩屏幕创建 1×1 彩色兼容位图**，垫进 hdc。
6. `SelectObject(hdc, bmp)` → `create_textures()` → 复位 `curX=curY=rowH=0` → true。

**关键坑（踩过的，注释里留了痕）**：第 5 步不能省。内存 DC 默认带的是 **1×1 单色位图**，在这种 DC 上调 `GetGlyphOutlineW(GGO_GRAY8_BITMAP)` 会崩溃。垫一张 32bpp 彩色位图就正常——注释 `修复单色位图崩溃` 说的就是这件事。

> 注：头文件默认 `size=96`，调用方（`Text`）可显式传别的值。字体名/尺寸由上层决定，font 本身不写死。

### 2.2 `FontAtlas::create_textures()`（134–146 行）

建一张新纹理页：

```cpp
glGenTextures(1, &t);
glBindTexture(GL_TEXTURE_2D, t);
glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H,
             0, GL_RED, GL_UNSIGNED_BYTE, nullptr);   // null = 先建空纹理，后面逐字 blit
// FILTER = LINEAR（放大缩小都线性）, WRAP = CLAMP_TO_EDGE（防边缘渗色）
pages.push_back(t);
```

**为什么用 `GL_R8`（单通道 8 位）**：字形是灰度图，一个字节一个像素足够。相比 `GL_RGBA` 省 4 倍显存——一张 1024² 页只要 1MB。采样时着色器读 `.r` 当 alpha 用（见 text 的着色器）。

**为什么 `GL_LINEAR`**：文字缩放/旋转时边缘要平滑；`CLAMP_TO_EDGE` 防止采样越过字形边界时绕回图集另一头。

**零依赖代价**：`GL_R8`、`GL_CLAMP_TO_EDGE`、`GL_TEXTURE0`、`GL_ACTIVE_TEXTURE` 在 `font.hpp` 顶部用 `#ifndef ... #define` 手写 fallback（系统 `GL/gl.h` 太老不认识 3.x 常量）。这和 `gl.cpp` 自写加载器是同一种"不引第三方库"的思路。

### 2.3 `FontAtlas::getGlyph(uint32_t cp)`（82–128 行）—— 核心

**签名**：`Glyph* getGlyph(uint32_t cp)` → 返回缓存中的 Glyph 指针，取不到（字太大/未初始化）返回 `nullptr`。

**流程（六级决策）**：

```
① 防御：!font || !hdc || pages.empty()  → nullptr（init 失败后的双重保险）
② 查 cache[cp] 命中                    → 直接返回 &it->second（最常见路径）
③ rasterize(cp) 光栅化 → pix/w/h/adv/by
④ g.advance/g.bearingY/g.w/g.h 填好
   若 w==0||h==0（空格/不可见）：UV 全 0，入缓存，返回（只占一个 advance，不占图集）
⑤ 行优先打包：
   - curX + w > ATLAS_W  → 换行：curX=0, curY+=rowH, rowH=0
   - h > ATLAS_H         → nullptr（字比整页还高，放不下）
   - curY + h > ATLAS_H  → create_textures() 开新页，游标归零
   - page = pages.size()-1（当前页）
⑥ 上传 + 算 UV + 推进游标：
   - uploadToAtlas(pix, w, h, Vec2(curX, ATLAS_H-curY-h), pages[page])  ← y 翻转！
   - uv0 = ( curX/W,        1-(curY+h)/H )   左下
   - uv1 = ( (curX+w)/W,    1-curY/H      )   右上
   - curX += w+1（1px 间距防渗色）; rowH = max(rowH, h+1)
   - cache[cp] = g; 返回指针
```

**几个为什么**：

- **行优先（shelf packing）而不是逐行填满**：字形高度不一，按"行"堆放——同一行里横向排，排不下就换行，`rowH` 记住本行最高的字，下次换行 `curY` 跳 `rowH`。简单、O(1) 分配，代价是有碎片浪费（矮字旁边空一片）。对几百个常用字足够，不值得上更复杂的矩形装箱。
- **1px 间距**：`GL_LINEAR` 插值会采到相邻字的边缘像素，留 1px 空隙防渗色。
- **`unordered_map<uint64_t, Glyph>` 的指针稳定性**：`unordered_map` rehash 时**引用和指针不失效**（只有迭代器失效），所以返回 `&cache[cp]` 给上层长期持有是安全的——这是选 unordered_map 而不是 vector 存 Glyph 的隐含原因。
- **空格特殊处理**：GDI 对空格返回 `w=h=0` 但有 `advance`。此时不上传纹理、UV 留 0（text 层检测 `gl->w==0` 就跳过绘制只前进 penX，见 text.cpp:127）。

### 2.4 三次"翻转"的对齐链 —— 全文件最容易绕的地方

字形从 GDI 到屏幕要跨三个坐标系，每一步的"上下方向"都可能反，代码里做了**三次翻转**让它最终正确。这是理解 `rasterize`/`uploadToAtlas`/UV 计算的钥匙：

```
GDI GetGlyphOutlineW 返回：自顶向下位图（buf[0] = 字形顶部）
        │  ① rasterize 第 30-35 行：out[y] = buf[h-1-y]，翻转
        ▼
out[0] = 字形底部，out[h-1] = 字形顶部
        │  ② uploadToAtlas 的 yoffset = ATLAS_H - curY - h，翻转
        ▼
纹理里：字形顶部落在 v 大的一侧（GL 的 v=0 在纹理底部）
        │  ③ UV：uv0.v = 1-(curY+h)/H（小），uv1.v = 1-curY/H（大）
        ▼
text 四边形：top 顶点用 uv1.y，bottom 顶点用 uv0.y → 字是正的
```

**结论**：不要试图去掉任何一次翻转。如果哪天文字上下颠倒，先对照这条链查是哪一环被改了。

### 2.5 `FontAtlas::rasterize(...)`（4–36 行）—— GDI 两次调用

**为什么两次 `GetGlyphOutlineW`**：第一次用 `GGO_METRICS` **只问尺寸**（不取像素），拿到 `gmBlackBoxX/Y` 才知道第二次要分配多大的 buffer。这是 GDI 的固定套路。

**第一次（9–15 行）**：`GGO_METRICS` 填 `GLYPHMETRICS gm`，取出四个度量——
- `gm.gmBlackBoxX/Y` → `w/h`（字形墨迹宽高）
- `gm.gmCellIncX` → `adv`（光标前进量）
- `gm.gmptGlyphOrigin.y` → `bearingY`

`GDI_ERROR` 或 `w/h==0` 提前返回（后者是空格，不取像素）。

**第二次（19–35 行）**：`GGO_GRAY8_BITMAP` 取 256 级灰度位图——
- `MAT2 mat = {{0,1},{0,0},{0,0},{0,1}}` 是 GDI 的**定点数单位矩阵**（0x0001 = 1.0），表示不旋转不缩放。
- `pitch = ((w+3)/4)*4` —— GDI 每行按 **4 字节对齐**，不是简单的 `w`。忘了这行会读出斜的乱码。
- **灰阶映射**：`GGO_GRAY8_BITMAP` 实际只返回 **0–64（64 级）**，不是 0–255。用 `row[x] * 255 / 64` 线性拉到 0–255。注释特意写"`*255/64` 避免 `*4` 溢出"——因为直觉会写 `*4`（64×4=256），但 `uint8_t` 装不下 256 会溢出，`255/64≈3.98` 既正确又安全。

### 2.6 `FontAtlas::uploadToAtlas(...)`（38–45 行）

```cpp
glPixelStorei(GL_UNPACK_ALIGNMENT, 1);   // 按 1 字节对齐读，否则 GL 默认 4 字节对齐会错位
glBindTexture(GL_TEXTURE_2D, target);
glTexSubImage2D(..., pos.x, pos.y, w, h, GL_RED, GL_UNSIGNED_BYTE, pixels);
```

- `GL_UNPACK_ALIGNMENT=1` 必须：字形宽度是任意值（如 13px），GL 默认按 4 字节对齐读每行，13 不是 4 的倍数就会错位。设 1 表示"紧密排列按 w 字节读"。
- 用 `glTexSubImage2D`（局部更新）而不是 `glTexImage2D`（重建整张）——每次只往图集里贴一个字，不动其他字。
- `pos.y` 由调用方传 `ATLAS_H - curY - h`（见 2.3、2.4 的翻转）。

### 2.7 `FontAtlas::bindPage(int page) const`（130–132 行）

一行：`glBindTexture(GL_TEXTURE_2D, pages[page])`。text 每字调用一次（`text.cpp:129`），切到该字所在的图集页。**无边界检查**——传非法 page 会越界。

### 2.8 `~FontAtlas()`（47–53 行）

`DeleteObject(font)` / `DeleteDC(hdc)` / `DeleteObject(bmp)` / 遍历 `pages` 调 `glDeleteTextures`。

⚠️ 顺序依赖：GL 纹理删除要求当前有**有效的 GL 上下文**。如果 FontAtlas 的析构发生在窗口/上下文销毁之后，`glDeleteTextures` 是无效调用（通常静默失败，但语义上资源没释放）。当前单窗口生命周期下没问题（Text 随窗口一起析构），多窗口/重建时要复核。

---

## 3. 一帧文字绘制中 font 的位置（和 text 的协作链）

```
Text::drawText
  ├─ atlas.cellW                    → 行高 lineH
  └─ for each 码点 cp:
       ├─ atlas.getGlyph(cp)        → Glyph*（内部：缓存 / 光栅化 / 打包 / 上传）
       ├─ gridW = gl->advance*scale → 光标节奏
       ├─ atlas.bindPage(gl->page)  → 切纹理页
       └─ 用 gl->uv0/uv1 + gl->w/h 拼 6 顶点 → gBufferData → glDrawArrays
```

关键：**font 不参与 draw call**，它只在 CPU 侧准备"字的元数据 + GPU 纹理"。真正的 `glDrawArrays` 在 text 里，每个字一次。

---

## 4. 已知问题与修复排期

> 当前引擎版本冻结为 **v1**，以下问题**全部不修**。排期原则：按"什么时候会真的痛"，不按"哪里不优雅"。

| # | 问题 | 影响 | 建议时机 |
|---|---|---|---|
| F1 | `rasterize` 第一次 `GGO_METRICS` 失败时只设 `w=h=0`，`adv`/`bearingY` 未赋值；`getGlyph` 仍执行 `g.advance=adv`（读未初始化值） | 极端情况（坏字体/无该字形）拿到垃圾 advance；因 `w==0` 时 text 走 fallback 才侥幸没炸 | **v2-0 启动加固**：失败分支把 adv/by 也清零 |
| F2 | `init` 没检查 `CreateCompatibleDC` 失败（`hdc` 可能 null 却继续用） | 内存极低/GDI 句柄耗尽时崩 | **v2-0**：加 null 检查 |
| F3 | `font.hpp` 把 `uv0/uv1` 注释成"左上/右下"，实际是"左下/右上" | 误导维护者，改 UV 时改反 | **v2-0**：改注释（纯文档，零风险） |
| F4 | `bindPage` 无 page 边界检查 | 传错 page 越界 | **v2-0**：加断言 |
| F5 | GDI_ERROR 静默返回，无任何日志 | 字形缺失难排查 | **v2-1 基建**：接 runtime log（和 registry 同期） |
| F6 | `cache` 只增不减、无上限 | 动态文字（聊天/输入）长时间运行会持续涨内存 | **v2-2**：加淘汰策略或容量上限（触发式，非必需） |
| F7 | 析构时 GL 上下文可能已销毁，`glDeleteTextures` 失效 | 多窗口/重建时资源泄漏 | **v2-2**：复核生命周期顺序 |
| F8 | 每字一次 draw call + 跨字 `bindPage`（状态切换） | 性能瓶颈，与 renderer 同类 | **v2-3 渲染优化**：图集按页分组 + 动态字形合批，和 renderer batching 一起做 |
| F9 | 手写 GL 常量 fallback（`GL_R8` 等） | 驱动/新常量需自己补 | **v2-5 远期**：引入官方头或生成机制（与 gl#手写 WGL 常量同类） |
| F10 | `cellW = size*1.1f` 是估算行高，非 GDI 真实度量 | 不同字体行高可能偏大/偏小 | 不排期——触发式，实际显示有问题再调系数 |

**v1 期间的正确做法**：以上都不动。读到相关代码时知道"这是已知债、有排期"即可。
