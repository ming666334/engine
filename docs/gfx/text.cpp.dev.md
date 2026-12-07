# text.cpp 实现详解（开发者用）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> **这份是给你自己（引擎维护者）看的**：逐函数记录它怎么工作、为什么这么写、有哪些坑。
> 想查"我该调哪个接口"，看同目录的 `text.cpp.api.md`。
> 对应源码：`gfx/text.cpp`（179 行）、`gfx/text.hpp`（28 行）。最后核对：2026-11-28。
> 前置知识：`gl.cpp.dev.md`（gXxx 指针）、`renderer.cpp.dev.md`（正交投影的坐标系）、`font.cpp`（FontAtlas 图集，下一份文档详述）。

---

## 0. 文件总览

| 项 | 内容 |
|---|---|
| 职责 | 用字体图集把 UTF-8 字符串画成带颜色的 2D 文字，支持字距 / 缩放 / 旋转 / 居中 |
| 两层结构 | **`Text`** = 着色器 + 排版 + 绘制；**`FontAtlas`**（font.cpp）= GDI 光栅化 + 图集打包 |
| 核心机制 | 逐字符查图集拿 UV → 每个字生成一个 6 顶点四边形 → 一个字一次 `glDrawArrays` |
| 依赖 | `gl.hpp`、`font.hpp`、`tools.hpp`、`GL_BLEND`（标准 GL 函数，非 gXxx） |
| 谁调用它 | `platform/window.cpp` 的 `create()` 里 init/setSize/setPixelMode；上层调 drawText |
| 符号规模 | 3 个自由函数（UTF-8 解码 + 两个着色器构造）+ `Text` 类 6 个方法 |
| 状态 | v1 冻结中，只写文档不改代码 |

**一句话**：`Text` 不自己造字形——字形来自 `FontAtlas`（GDI 画出来贴在 1024² 纹理上）；它做的事是"解码 UTF-8 → 查每个字的 UV 和 advance → 拼四边形 → 逐个画"，旋转和居中都是靠矩阵和测量尺寸算出来的。

---

## 1. 三个必须先懂的机制

### 1.1 顶点格式：位置和 UV 分开（与 renderer 不同）

`renderer.cpp` 的顶点是 **3 float（x,y,0）无 UV**，而 Text 的顶点是 **4 float：(x, y, u, v)**：

```cpp
gVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)0);              // 属性0 = 位置 (x,y)
gVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)(2*sizeof(float))); // 属性1 = UV
```

着色器里 `layout(location=0) in vec2 aPos`、`layout(location=1) in vec2 aTex`。两个类各用各的 VAO/VBO，互不干扰。

### 1.2 片元着色器：图集是灰度图，颜色是 uniform

```glsl
float a = texture(uAtlas, vTex).r;   // 图集是单通道 GL_R8，取红色通道当"字形遮罩"
if (a < 0.02) discard;               // 几乎透明直接丢弃，省混合
FragColor = vec4(uColor, a);         // 颜色来自 uniform，alpha 来自图集灰度
```

所以**颜色是整串统一的**（和 renderer 一样），一个 `drawText` 调用只能一种颜色。想一个字符串里不同颜色，得拆成多次调用。

### 1.3 UTF-8 解码器 `utf8_next`（第 3–13 行，static）

C 字符串是 UTF-8 编码（一个中文占 3 字节），但图集缓存用的是 **Unicode 码点**（`uint32_t`）。这个函数就是.UTF-8 → 码点的解码器，靠首字节的位模式判断几个字节：

| 首字节模式 | 字节数 | 解码 | 例子 |
|---|---|---|---|
| `< 0x80` | 1 | 直接返回 | `'A'` = 0x41 |
| `(c & 0xE0) == 0xC0` | 2 | `(c&0x1F)<<6 \| next&0x3F` | 拉丁扩展 / 希腊字母 |
| 其他（3 字节） | 3 | `(c&0x0F)<<12 \| ...` | **中文**（如"你" U+4F60） |

返回 0 表示字符串结束（`\0`）。参数 `const char*& p` 是**引用**，函数内部 `p += N` 会推进外部的指针——所以 `while (cp = utf8_next(p))` 这个循环能自动往后走。

**坑**：只支持 1–3 字节，**4 字节的 emoji / 部分符号会解错**（会被当成 3 字节读，产生乱码码点）。v2 若要做表情要扩展这里（触发式）。

---

## 2. 逐函数详解

### 2.1 着色器构造：`text_vert` / `text_fragment`（第 15–43 行，自由函数）

版本号仍是 `major*100+minor*10` → 330。和 renderer 的关键差异：

- **顶点着色器多一个 `uModel` 矩阵**：`gl_Position = uMVP * uModel * vec4(aPos, 0, 1)`。因为文字要**整串旋转**，旋转靠 `uModel` 实现（见 2.4）。
- **有 `aTex` / `vTex`**：传 UV 给片元着色器。
- 片元着色器见 1.2：灰度图集 + uniform 颜色 + blend。

> 这两个函数名没在 text.hpp 声明，是 cpp 内部自由函数。`text_fragment` 拼写是正确的（对比 renderer 里拼错的 `buildFragmenShader`）。

### 2.2 `Text::init(int major, int minor)`（第 45–86 行）

和 `Renderer::init` 几乎同构：编译两个着色器 → `gCreateProgram` → attach → link → 查 `GL_LINK_STATUS`（失败弹窗 `"Shader link error"`）→ `gDeleteShader` ×2。

**Text 特有的部分**：

1. **顶点布局**（第 64–75 行）：生成 VAO/VBO，设两个属性（位置 + UV，见 1.1）。
2. **取 uniform 位置**（第 77–80 行）：`uAtlas`、`uColor`、`uMvp`、`uModel` 四个。注意 `uAtlas` 是采样器，第 101 行用 `gUniform1i(uAtlas, 0)` 设成纹理单元 0。
3. **字体图集初始化**（第 82–84 行）：`atlas.init(L"Microsoft YaHei", 48)` —— 写死雅黑 48px；失败弹窗 `"Font init failed"`。

**坑**：链接失败只弹窗不回滚（同 renderer）；字体名和尺寸硬编码，要换字体得改代码（v2 若做主题/多字体要参数化）。

### 2.3 `setSize` / `setPixelMode` / `setView`（第 88–94 行）

和 Renderer 三件套语义完全一致：`setSize` 重建正交投影 `ortho2D(0,w,h,0)`；`setPixelMode` 设模式；`setView` 设视图矩阵。三者都由 `window.cpp` 在初始化和 WM_SIZE 时调用。

### 2.4 `Text::drawText(text, pos, color, tracking, scale, angle)`（第 96–151 行，核心）

默认参数：`tracking=4.0f`（字距）、`scale=1.0f`、`angle=0.0f`。

**设置阶段（循环前只做一次，第 97–112 行）**：

1. 开混合 `GL_BLEND`，混合函数 `SRC_ALPHA / ONE_MINUS_SRC_ALPHA`（标准 alpha 混合，让字形边缘平滑）。
2. 用 program、激活纹理单元 0、设 `uAtlas=0`、设颜色 `uColor`。
3. **算旋转矩阵**（第 105–112 行）——这是"绕整串中心旋转"的关键：

   ```cpp
   Vec2 size   = measure(text, tracking, scale);          // 量出整串宽高
   Vec2 center = { pos.x + size.x/2, pos.y + size.y/2 };  // 中心点（像素）
   Mat4 model  = T(center) * R(-angle) * T(-center);      // 平移到原点→旋转→平移回来
   ```

   这是经典的"绕任意点旋转"三步变换：把中心移到原点、旋转、再移回。角度取负 `-angle` 是因为屏幕 y 向下，正角度视觉上会反向（见第 4 节）。`uModel` 整串共用，循环外算一次设一次。

4. `mvp = projection * view`，设 `uMvp` 和 `uModel`。

**逐字循环（第 116–148 行）**：

```cpp
const char* p = text;
float penX = pos.x;                        // 笔的 x 位置，逐字右移
float trackingS = tracking * scale;        // 字距也要跟着缩放
float lineH = atlas.cellW * scale;         // 行高
while (uint32_t cp = utf8_next(p)) {       // 每轮取一个码点，p 自动前进
    Glyph* gl = atlas.getGlyph(cp);        // 查/生成字形
    float gridW = (gl && gl->advance>0) ? gl->advance*scale : atlas.cellW*0.5f*scale;
    if (!gl || gl->w==0) { penX += gridW + trackingS; continue; }  // 空格/不可见：只前进
    atlas.bindPage(gl->page);              // 切到该字所在图集页
    ...
    gBufferData(...); glDrawArrays(GL_TRIANGLES, 0, 6);  // 画这一个字
    penX += gridW + trackingS;             // 笔右移
}
```

**每个字生成 6 顶点（2 三角形）的四边形**（第 130–143 行）：

- 宽高：`gw = gl->w * scale`、`gh = gl->h * scale`。
- 纵向：`top = pos.y + lineH - gh`、`bottom = pos.y + lineH` —— **字形底贴文本矩形底**（注释 120 行说明：不用统一 baseline，因为每个字的 h 可能略不同）。
- 横向：`L = penX + (gridW - gw)*0.5f`，居中放在这一格内；`R = L + gw`。
- 6 个顶点 = 两个三角形，每个顶点带 `(x,y,u,v)`，UV 直接取 `gl->uv0/uv1`（来自图集）。

**注意一个和 renderer 相同的性能特征**：循环里**每个字都 `gBufferData` + `glDrawArrays` 一次**——一个字符串 N 个字 = N 次 draw call。一屏几百字就是几百次，这是 v2 batching 的另一个大头（见第 4 节）。

### 2.5 `Text::measure(text, tracking, scale)`（第 155–171 行）

返回字符串的 `(宽, 高)`，对应 pygame 的 `font.size()`。逻辑和 `drawText` 的循环**用同一套 gridW/tracking 规则**（注释 154 行强调——必须一致，否则量出来的框和实际绘制对不齐）：

- 累加每个字的 `gridW + trackingS` 到 `penX`。
- 末尾多算了一个 tracking，`w = penX - trackingS`（n>0 时）。
- 高 = `atlas.cellW * scale`（行高），和 drawText 的 `lineH` 一致。

**关键点**：`measure` 和 `drawText` 是"孪生函数"——改任何一个的排版规则，另一个必须同步改。这是维护时最容易出 bug 的地方（旋转中心算错、居中偏移，多半是这里不同步）。

### 2.6 `Text::drawTextCentered(...)`（第 175–179 行，Python 类比见注释）

"以 center 为中心画整串"：

```cpp
Vec2 size = measure(text, tracking, scale);
Vec2 topleft = { center.x - size.x*0.5f, center.y - size.y*0.5f };
drawText(text, topleft, ...);
```

就是 pygame 的 `rect = font.render(s).get_rect(); rect.center=(x,y); screen.blit(surf, rect)` 的 C++ 版。代码注释里直接写了这个类比——这是你从 Python 转 C++ 时留的对照，很有价值，别删。

---

## 3. 一次文字绘制的完整链

```
window.create() → text.init(3,3)
   ├─ 编译 text_vert / text_fragment → link program
   ├─ 建 VAO/VBO（属性0=位置xy, 属性1=UV）
   ├─ 取 uniform: uAtlas/uColor/uMvp/uModel
   └─ atlas.init("Microsoft YaHei", 48)   → GDI 字体 + 空 GL_R8 纹理
window.setSize → text.setSize(w,h) → 正交投影
window.setPixelMode → text.setPixelMode

上层调 text.drawText("你好", {100,50}, color, 4.0f, 1.0f, 0.0f):
   ├─ 开 BLEND，设 program / uAtlas / uColor
   ├─ measure("你好") → size → center → model = T·R·T
   ├─ mvp = projection * view，设 uMvp / uModel
   └─ 逐字循环「你」「好」:
         utf8_next → 码点 (如 U+4F60)
         atlas.getGlyph(码点) → 命中缓存或光栅化+上传图集 → Glyph{uv0,uv1,w,h,advance,page}
         bindPage → 拼 6 顶点 (x,y,u,v) → gBufferData → glDrawArrays(6)
         penX += gridW + trackingS
   └─ 关 BLEND
```

---

## 4. 已知问题与修复排期

> **排期前提**：v1 冻结，只熟悉代码 + 补文档，**不改代码**。阶段代号见 `gl.cpp.dev.md` 第 5 节。

| 项 | 位置 / 现象 | 影响 | 建议时机 |
|---|---|---|---|
| 每字一次 draw call | `drawText` 循环里每字 `gBufferData + glDrawArrays` | 一屏数百字 = 数百次调用，性能瓶颈 | **v2-3 渲染优化**：与 renderer 的 batching 一起做，攒整串顶点一次提交 |
| `measure` / `drawText` 规则孪生 | 两处各有一份 gridW / tracking 计算 | 改一处忘另一处 → 旋转中心/居中偏移 | **v2-3**：抽成公共函数，消除重复 |
| 字体名 + 尺寸硬编码 | 写死 `L"Microsoft YaHei", 48` | 换字体/多字体/主题化做不到 | **触发式**：真要多字体时参数化 |
| `utf8_next` 只支持 1–3 字节 | 4 字节 emoji 会解错 | 表情/生僻字符乱码 | **触发式**：要显示 emoji 时扩展解码 |
| 链接失败只弹窗 | 同 renderer | 无错误码、无日志 | **v2-1 基建**：接入 runtime log |
| `angle` 取负 | `rotateZ(-angle)` | 调用方要留意正负方向（屏幕 y 向下） | **文档层已说明**，代码不必改 |
