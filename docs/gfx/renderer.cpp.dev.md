# renderer.cpp 实现详解（开发者用）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> **这份是给你自己（引擎维护者）看的**：逐函数记录它怎么工作、为什么这么写、什么时候能调、有哪些坑。
> 想查"我该调哪个接口"，看同目录的 `renderer.cpp.api.md`。
> 对应源码：`gfx/renderer.cpp`（151 行）、`gfx/renderer.hpp`（37 行）。最后核对：2026-11-28。
> 前置知识：`gl.cpp.dev.md`（这里的 `gXxx` 全来自那个文件）。

---

## 0. 文件总览

| 项 | 内容 |
|---|---|
| 职责 | 把所有 2D 图元拆成三角形，走同一条管道画到屏幕 |
| 核心模式 | **immediate-mode（立即模式）**：每帧重画、画完即忘，没有"图形对象"概念 |
| 依赖 | `renderer.hpp` → `gl.hpp` / `font.hpp` / `tools.hpp`；`<string>` `<sstream>` `<vector>` |
| 谁调用它 | `platform/window.cpp`（初始化 + 驱动每帧）、game 侧视图（画图） |
| 符号规模 | 1 个 `Renderer` 类；15 个函数（13 个成员 + 2 个 cpp 内的自由函数） |
| 状态 | v1 冻结中，只写文档不改代码 |

**一句话**：所有图形（`Line2/Rect2/Circle2/Triangle2/Polygon2`）最终都变成一堆 float，塞进同一个 VBO，走同一个 `drawShape()`；颜色是 uniform，所以一次只能画一种颜色。

---

## 1. 三个必须先懂的底层约定

### 1.1 顶点格式：`3 个 float = 1 个顶点`

顶点着色器只接 `layout(location=0) in vec3 aPos`，且 `gl_Position = uMVP * vec4(aPos.xy, 0, 1)`——**只用 xy，z 恒为 0**。颜色不在顶点里，而是 uniform `uColor` 一次设给整批。

Python 类比：`draw(points, color)`，`points` 是纯坐标列表，`color` 是单独参数。后果：**一次 `drawShape` 只能画一种颜色**，想合批就得把颜色塞进顶点（这是 v2 batching 的切入点）。

### 1.2 坐标系：屏幕坐标，y 向下

`setSize` 里 `ortho2D(0, w, h, 0)`——注意上下界是**反的**（top=0, bottom=h）。这是刻意的：y 向下增大，和鼠标像素一致，所以图元算出来的 y 不用翻转。`pixelMode`（由 `game.cpp` 调 `setPixelMode(true)` 打开）决定 `toNDC` 是否原样返回像素值。

### 1.3 唯一出口：`drawShape`（第 75–84 行）

所有图元的最后 9 行都一模一样：

```cpp
gUseProgram → gBindVertexArray → gBindBuffer
gBufferData(上传顶点)                       // 每帧重新上传
Mat4 mvp = multiply(projection, view);      // 视图 * 投影（顺序不能反）
gUniformMatrix4fv(uMvpLoc, 1, GL_FALSE, mvp.data());
gUniform3f(uColorLoc, color.x, color.y, color.z);
glDrawArrays(mode, 0, nFloats/3);           // 顶点数 = float 数 ÷ 3
```

记住这个套路后，每个图元函数都只是在**拼那个 `float v[]` 数组**。

---

## 2. 逐函数详解

### 2.1 `buildVertexShader(int major, int minor)` —— 拼顶点着色器源码（cpp 内部，第 4–13 行）

| 项 | 内容 |
|---|---|
| 参数 | `major` / `minor`：GL 版本（3/3） |
| 返回 | `std::string`：完整 GLSL 源码 |
| 可见性 | **cpp 内的自由函数，未在 renderer.hpp 声明**，外部不可调 |

版本号用 `major * 100 + minor * 10` 拼出：3×100 + 3×10 = **330** → 首行 `#version 330 core`。注意这是核心模式，没有旧固定管线。

生成的源码（有意义的三行）：

```glsl
layout (location = 0) in vec3 aPos;   // 顶点只带位置，location=0 对应 init_VAO_read3 的属性 0
uniform mat4 uMVP;
gl_Position = uMVP * vec4(aPos.xy, 0.0, 1.0);  // z 强制 0，二维
```

---

### 2.2 `buildFragmenShader(int major, int minor)` —— 拼片元着色器源码（cpp 内部，第 15–24 行）

> 注意函数名原文拼作 `Fragmen`（少了 t），不是笔误记录错误——代码里就是这个拼写，改时要连调用处一起改。

| 项 | 内容 |
|---|---|
| 参数 / 返回 | 同上 |
| 可见性 | cpp 内自由函数，未暴露 |

生成的源码极度简单：输入只有 `uniform vec3 uColor`，输出 `FragColor = vec4(uColor, 1.0f)`——**alpha 恒为 1**，不支持半透明。这解释了为什么图元没有透明度参数。

---

### 2.3 `Renderer::init_VAO_read3()` —— 建 VAO/VBO 并取 uniform 位置（private，第 26–38 行）

| 项 | 内容 |
|---|---|
| 参数 / 返回 | 无 / 无 |
| 调用者 | 只被 `Renderer::init()` 调一次 |

**内部步骤**：

1. `uColorLoc = gGetUniformLocation(shaderProgram, "uColor")`、`uMvpLoc = ... "uMVP"`——把 uniform 名字换成整数位置，之后设置值要用这个位置。
2. `gGenVertexArrays(1, &VAO)`、`gGenBuffers(1, &VBO)` 生成对象名。
3. `gBindVertexArray(VAO)` + `gBindBuffer(GL_ARRAY_BUFFER, VBO)` 绑定。
4. `gVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3*sizeof(float), (void*)0)`——**这句定义了顶点格式**：属性 0、每顶点 3 个 float、不归一化、步长 12 字节、偏移 0。
5. `gEnableVertexAttribArray(0)` 启用属性通道。
6. `gBindVertexArray(0)` 解绑（好习惯，避免后续操作误改 VAO 状态）。

**坑**：`uAspectLoc` 成员在头文件里声明并初始化为 -1，但这个函数**没有取它**，全局也搜不到使用——是个死成员（见第 4 节）。

---

### 2.4 `Renderer::init(int major, int minor)` —— 初始化渲染器（公开，第 40–60 行）

| 项 | 内容 |
|---|---|
| `major` / `minor` | GL 版本，window 默认传 3/3 |
| 前置条件 | **GL 上下文已创建且 GL 函数已加载**（即 `gl.cpp` 的初始化已完成） |
| 调用者 | `platform/window.cpp` 窗口创建后 |

**内部步骤**：

1. 调两个 build 函数拿到 GLSL 源码。
2. `compileShader` 两次编译 vs/fs。
3. `gCreateProgram` → `gAttachShader` ×2 → `gLinkProgram` 组装程序。
4. `gGetProgramiv(..., GL_LINK_STATUS, &ok)` 查链接结果，失败弹窗 `"Shader link error"`（用 `gGetProgramInfoLog` 取日志）。
5. `gDeleteShader(vs/fs)`——link 之后着色器对象可以删，程序对象已持有编译结果。
6. `init_VAO_read3()` 建顶点对象。

**坑**：链接失败时只弹窗，**不返回错误码、不回滚**，仍继续往下建 VAO——后续绘制会用一个未链接成功的程序。和 `compileShader` 一样属于"弹窗依赖症"，等 runtime log 接入时一起改。

---

### 2.5 `Renderer::setSize(int w, int h)`（第 62–65 行）

记录宽高，并重建正交投影 `ortho2D(0, w, h, 0)`（y 向下）。**窗口尺寸变化时必须调**，否则投影矩阵还是旧的，画面会拉伸/裁切。

### 2.6 `Renderer::setPixelMode(bool on)`（第 67–69 行）

设置 `pixelMode`，影响 `toNDC` 的坐标转换。`game.cpp:43` 传 `true`，所以当前整个游戏跑在像素坐标系。

### 2.7 `Renderer::setView(const Mat4& v)`（第 71–73 行）

设置视图矩阵。`drawShape` 里 `mvp = multiply(projection, view)`——**顺序是投影 × 视图**，不能反。当前 view 默认是 `identity()`，即没有相机变换（Camera 在别的模块，通过这里注入）。

---

### 2.8 `Renderer::drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color)`（公开，第 75–84 行）

| 项 | 内容 |
|---|---|
| `mode` | `GL_TRIANGLES` / `GL_TRIANGLE_FAN` 等图元拓扑 |
| `verts` | float 数组，每 3 个 float 一个顶点 `(x, y, 0)` |
| `nFloats` | **float 的个数，不是顶点数**；顶点数 = `nFloats / 3` |
| `color` | 整批共用的颜色（uniform） |

见第 1.3 节的 9 行固定套路。

**性能事实（v2 batching 的动机）**：每次调用都 `gBufferData` + `glDrawArrays` 各一次 → **一帧 draw call 数 ≈ 图元数**。`Line2` 一条线 = 3 次（矩形 + 两个圆头），一屏 100 条网格线 ≈ 300 次。正确但奢侈，不是最终形态。

> 第 76 行注释 `// this->hwnd 成员，drawShape 能直接访问` 是**过期注释**——`Renderer` 类里根本没有 `hwnd` 成员（那是从 `window.cpp` 拷代码时留下的）。v2-0 清理。

---

### 2.9 `Renderer::fill(Vec3 color)`（第 86–89 行）

`glClearColor` + `glClear(GL_COLOR_BUFFER_BIT)`——只清颜色缓冲。当前没开深度测试，所以没问题；将来用深度/模板时必须补 `GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT`（触发式修复）。

### 2.10 `Renderer::toNDC(Vec2 pos, Vec2& out_pos)`（第 91–93 行）

纯转调：`tools::toNDC(pos, width, height, pixelMode)`。结果通过引用参数 `out_pos` 返回（不是返回值）。本文件不关心转换细节，实现在 `utils/tools.hpp`。

---

### 2.11 `Renderer::Line2(Vec2 pos1, Vec2 pos2, Vec3 color, float thickness = 4.0f)`（第 95–113 行）

最复杂、也最值得懂的图元。`thickness` 默认值 4.0f 在头文件里。

**几何拆解**：

1. 方向 `d = pos2 - pos1`，长度 `len = sqrt(dx²+dy²)`；`len < 1e-4f` 直接返回（零长线不画）。
2. 单位法线 `n = (-dy/len, dx/len)`——垂直于线段。
3. 半宽 `hw = thickness * 0.5f`。
4. 四个角 = 两端各 ±`n × hw`：`a1/a2`（pos1 两侧）、`b1/b2`（pos2 两侧）。
5. 六个顶点拼成两个三角形：`a1,b1,a2` 和 `a2,b1,b2` → `drawShape(GL_TRIANGLES, v, 18, color)`（6 顶点 × 3 float = 18）。
6. **两端各补一个圆头**：`Circle2(pos1, hw, 24, color)` 和 `Circle2(pos2, hw, 24, color)`。

**为什么补圆头**：折线的拐角是两条矩形线的接缝，没有圆头会露出 V 形缺口。补圆后任何角度都无缝。代价是**一条线 3 次 draw call**。

**坑**：圆头段数硬编码 24，没有随 `thickness` 调整——粗线的圆头可能不够圆（远看无感，触发式修复）。

---

### 2.12 `Renderer::Triangle2(...)`（第 115–118 行）

三个点直接铺 9 个 float，`drawShape(GL_TRIANGLES, v, 9, color)`。最简单。

### 2.13 `Renderer::Rect2(Vec2 pos, float w, float h, Vec3 color)`（第 120–127 行）

`pos` 是左上角，`pos2 = (pos.x+w, pos.y+h)` 是右下角。拆两个三角形：`(pos, (x+w,y), (x,y+h))` 和 `((x,y+h), (x+w,y), pos2)`，共 6 顶点 18 float。注意顶点顺序保证正面朝上（配合核心模式的面剔除时不会消失）。

### 2.14 `Renderer::Circle2(Vec2 pos, float radius, int segments, Vec3 color)`（第 129–141 行）

用 `std::vector<float>` 动态拼（段数运行时才知道）：

1. 先 push 中心点 `(pos.x, pos.y, 0)` 作为扇心。
2. `for i = 0 .. segments`（**<=，包含 i=segments**）：`a = i/segments * 2π`，push `(pos.x + cos(a)*radius, pos.y + sin(a)*radius, 0)`。i=0 和 i=segments 是同一个点，重复一次是为了闭合 `TRIANGLE_FAN`。
3. `drawShape(GL_TRIANGLE_FAN, v.data(), v.size(), color)`。24 段 → 26 个顶点 → 78 个 float。

**坑**：`segments = 0` 会导致除零（浮点 inf → cos/sin 产生 NaN）。v2-0 加边界校验。

---

### 2.15 `Renderer::Polygon2(Vec2 pos, const Vec2* pts, int pointCount, Vec3 color)`（第 143–151 行）

和圆类似：push 扇心 `pos`，再逐个 push `pts[i]`（**注意直接用 pts 的坐标，不叠加 pos**——`pos` 只是扇心，pts 是绝对坐标，这点从签名很容易误解），最后重复 `pts[0]` 闭合，用 `GL_TRIANGLE_FAN` 绘制。

**限制**：`TRIANGLE_FAN` 只保证**凸多边形**正确；凹多边形会画错（扇形三角形重叠/出界）。当前编辑器画的应该是凸形状，将来要画任意多边形得换三角剖分。

**坑**：`pointCount = 0` 时访问 `pts[0]` 越界。v2-0 加边界校验。

---

## 3. 一帧的调用链（把文件串起来）

```
window 初始化：
  Renderer::init(3, 3)
    ├─ buildVertexShader / buildFragmenShader  →  GLSL 源码
    ├─ compileShader × 2  →  gCreateProgram/gAttachShader/gLinkProgram
    ├─ gDeleteShader × 2
    └─ init_VAO_read3()  →  VAO/VBO + uniform 位置
  Renderer::setSize(w,h)  →  正交投影
  Renderer::setPixelMode(true)

每帧：
  Renderer::fill(bgColor)  →  glClear
  Renderer::setView(cameraMatrix)  →  view 矩阵
  Renderer::Line2/Rect2/Circle2/...  →  拼 float 数组
        └─ 全部汇入 drawShape()
              └─ gBufferData + gUniform + glDrawArrays  （每个图元一次）
  交换缓冲（window 层）
```

---

## 4. 发现的问题与修复排期

> **排期前提**：v1 冻结，只熟悉代码 + 补文档，**不改代码**。阶段代号定义见 `gl.cpp.dev.md` 第 5 节。

| 项 | 位置 / 现象 | 影响 | 建议时机 |
|---|---|---|---|
| draw call 奢侈 | `drawShape` 每次都 `BufferData + DrawArrays`；`Line2` = 3 次，一屏 100 条线 ≈ 300 次 | 性能瓶颈，图元一多就掉帧 | **v2-3 渲染优化**：攒顶点缓冲，帧末一次 `flush()`；同时把颜色塞进顶点 |
| 颜色是 uniform | 一次 `drawShape` 只能一色 | 合批的前提障碍 | **v2-3**：和 batching 一起改顶点格式 |
| 过期注释 | `drawShape` 里 `// this->hwnd 成员...`，但类里没有 `hwnd` | 误导阅读 | **v2-0 启动加固**：纯注释，零风险 |
| `uAspectLoc` 死成员 | 头文件声明、初始化为 -1，从未取值或使用 | 死代码 | **v2-3**：随顶点/着色器重构一起删 |
| `fill` 不清深度/模板 | 只清 `GL_COLOR_BUFFER_BIT` | 开了深度测试后会残留上一帧 | **触发式**：真正启用深度测试时再补 |
| 零段/零点边界 | `Circle2(segments=0)` 除零；`Polygon2(pointCount=0)` 越界 | 崩溃 / NaN | **v2-0 启动加固**：加早退判断 |
| `Polygon2` 仅凸多边形 | `TRIANGLE_FAN` 对凹多边形画错 | 功能限制 | **触发式**：真要画凹多边形时换三角剖分 |
| `Circle2` 圆头段数硬编码 24 | `Line2` 里写死 | 粗线圆头不够圆 | **触发式**：远看无感，不单独排 |

**整 engine 的排期总表**（gl + renderer 合并，方便你一眼看全）：

| 阶段 | 内容 | 对应问题 |
|---|---|---|
| **v1（现在，冻结）** | 熟悉代码 + 补文档，零代码改动 | — |
| **v2-0 启动加固** | GL 指针 NULL 检查、Circle/Polygon 边界、清过期注释 | gl#1、renderer×3 |
| **v2-1 基建** | runtime log 系统 + registry | gl#2（弹窗改日志） |
| **v2-2 命令驱动** | 单线程 Cmd/Event 跑通；资源销毁复核（上下文已在 window 的 WM_DESTROY 释放） | gl#6（修正：非遗漏） |
| **v2-3 渲染优化** | batching、顶点格式含颜色、删死成员 | renderer×3、gl#4 |
| **v2-4 线程边界** | 插线程，复核全局只读约束 | gl#3 |
| **v2-5 远期** | IPC、新扩展 | gl#5（触发式） |
