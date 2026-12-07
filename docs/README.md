# win3 engine · 引擎主文档

> **文档版本：v2.17** · 对应引擎 **v2（开发中）** · 最后更新 2026-12-04
> v2.17 变更：**E1-f 3D 拾取射线落地，E1 全部收官**——在 `scene/camera3d.hpp` 加 `Ray` 结构 + `Camera3D::screenPointToRay(pixel,w,h)`（像素→NDC→相机空间→相机三轴反变换→世界单位射线；复用此前是死链的 `tools::toNDC`，不补 4×4 求逆）。`camera3d_test` 扩到 30 项（新增 9 项含投影→拾取往返，误差 0.000018）+ 离屏 `picking_render_test` 4/4×3（重心像素 RGB=(255,0,0)，射线交点误差 0.000001）。near/far 默认值由用户改回 E0.5 拍板的 1/10000，偏差消除。两套构建 + CTest 8/8 + game 回归全绿。**E1 六块全部完成**。
> v2.16 变更：**E1-d 3D 相机对象落地**——新建 `scene/camera3d.hpp`（球坐标 target/distance/yaw/pitch + 固定 up + `setPitch` clamp ±89°，不上四元数；`getEye`/`view`/`projection`/`viewProjection` 四函数）。与 2D `Camera` 并存、game 零改动。新增 `tests/camera3d_test`（CTest 8/8，21 项纯数学）+ `D:\work\camera3d_render_test`（离屏 5/5×3，近大远小 2384:860）。踩坑：测试把位移放 `model` 参数但 shader 的 uModel 只算法线，改用 `mvp=P*V*M` 后正常（引擎无 bug）。near/far 默认 0.1/1000（与 E0.5 拍板 1/10000 比值同为 1:10000，详见 dev 文档第 5 节）。**E1 剩 3D 拾取射线**。
> v2.15 变更：**E1-e2b2b Window PImpl 落地**——`window.hpp` 删 `#include <windows.h>` 与 `#define UNICODE`，Win32 句柄/回调/状态整体搬进 `window.cpp` 的 `struct Window::Impl`（持 `owner` 回指够到留在公开头的 `renderer`/`text`）；`WndProc/handleMsg/get_width_and_height` 归属改到 Impl，4 个 inline getter 挪进 .cpp，禁拷贝。审查抓到 4 个 getter 只声明没定义（game 侧链接报 undefined），补实现后全绿。五项验证全过（两套构建 / CTest 7/7 / `window_pimpl_test` 14/14 连跑三次 / game 回归 / 文本扫描 window.hpp Win32 token=0）。**E1 的 e2 去 Win32 链全部收官**；剩 3D 相机对象、3D 拾取射线。
> v2.14 变更：**E1-e2b2a 切断 tools.hpp 的 windows.h 传染链**——`tools.hpp` 删 `#include <windows.h>`，只留无参 `lastErrorString()` 声明；Win32 实现（GetLastError + FormatMessageA + LocalFree）整体搬进新建的 `utils/tools.cpp`，两个构建系统源列表同步加该文件。新增 `tools_test`（7 项，含编译期隔离 `#ifdef _WINDOWS_ #error` + lastErrorString 行为 + 三个纯函数）。五项验证全过（两套构建 / CTest 7/7 / game 回归 / 隔离检查 / include 树扫描）。**e2b2b（Window PImpl + WndProc）未做**，`window.hpp` 仍 include windows.h（其经 GL 头带入的分支属系统头行为，见 7.3 节）。
> 本文只放核心内容：定位、模块地图、启动链、坐标链、现状边界。逐函数细节见各模块的 `*.dev.md`，对外接口见 `*.api.md`。
> v2.13 变更：**E1-e2b1 FontAtlas PImpl 落地**——`font.hpp` 去掉 `#include <windows.h>`，七个私有成员（含 `HDC/HFONT/HBITMAP`）搬进 `font.cpp` 里的 `struct FontAtlas::Impl`，头里只剩 `struct Impl;` + `Impl* impl_`；新增构造函数（分配 Impl）、析构函数 `delete impl_`、两行 `= delete` 禁拷贝。五项验证全过（两套构建 / CTest 6/6 / 文字离屏测试 ASCII 933 + 中文 1206 白像素 / game 回归 / 隔离检查）。**e2b2（Window PImpl + WndProc）未做**，`window.hpp` / `tools.hpp` 仍 include windows.h。
> v2.12 变更：**E1-e2a 公开函数签名去 Win32 类型落地**——四处 `LPCWSTR`→`const wchar_t*`（语义等价，game 零改动）；`WINAPI`→`ENGINE_CALL` 可移植宏（gl.hpp/gl.cpp 共 35 处，x86 保留 `__stdcall`）；WGL 两函数挪进内部头 `gfx/gl_internal.hpp`；`GetErrorString(DWORD)`→无参 `lastErrorString()`（8 处调用点同步）。两项构建 + CTest 6/6 + GL 离屏回归 + game 回归 + 隔离检查全过。**e2b（类成员 PImpl）未做**，`window.hpp`/`font.hpp` 仍 include windows.h。
> v2.11 变更：**E1-e1 CMake 构建迁移落地**——根目录新建 `CMakeLists.txt`，产出 `build/libengine.a` 与老 makefile 的 `libengine.a` 并存（game 侧零改动）；6 个纯头文件测试（flat_map / perspective / vec3 / lookat / rotate / wiring）从 `D:\work` 转正到 `tests/`，接 CTest。四项验证全过（配置 / 构建 / 6 测试全绿 / game 回归）。去 Win32 类型（e2）未做。CMake 命令逐项作用+参数见本节下方构建小节。
> v2.10 变更：**E1-b2b 落地**——`MeshVertex` 加 `Vec2 uv`（24 → 32 字节）、shader UV 通道 + `sampler2D` 纹理采样、新增 `initDefaultTexture()`（1×1 白纹理，texture==0 时乘 1）、纹理绑定约定写定（非 0 时调用方自绑 unit 0）。离屏测试 6 项通过（UV 棋盘格四象限全对）。收尾基准：5 万顶点仅 0.094 ms/帧，**方案 D 未到切换时机**。renderer v2 文档升 v2.3。
> v2.9 变更：**E1-b2a 落地**——shader 加 `aNormal` + 全局方向光；法线变换拍板**方案 C**（shader 内置 `inverse/transpose`，`drawMesh` 加 `model` 参数），方案 D（CPU 法线矩阵）留作性能瓶颈时切换，两者共用同一接口；fragment 加 `precision highp float`（GLES 3.00 硬要求）。离屏测试 5 项通过，含非均匀缩放下法线正确性（验证 C 优于 B）。renderer v2 文档升 v2.2。
> v2.8 变更：**E1-b1 落地**——shader 版本行按平台生成（桌面 `330 core` / GLES `300 es`，源码主体共用），`Renderer::init` 加 `bool gles = false`；开启深度测试（`fill` 清深度位、3D 绘制开、2D 绘制关）。离屏测试 4 项通过（版本行两 stage × 两平台、近物遮挡远物、2D 画家算法恢复）。renderer v2 文档升 v2.1（含踩坑 5：drawShape 误开深度测试）。E1 下一块：b2 光照 + UV + 纹理分支。
> v2.7 变更：**E1-c 首块落地**——retained Mesh 路径（`MeshHandle` / `MeshVertex` / `Material` + `createMesh` / `drawMesh` / `destroyMesh`）编译 + 离屏渲染测试通过（shader 链接成功、三角形 16040 红像素、2D 回归 10000 绿像素、成员 VAO 未污染）。renderer v2 文档新建两份；math 文档升 v2.4（加 `Vec4`）；gl 文档升 v1.1（加两个删除函数指针）。E1 下一块：shader 改 GLES 子集 + 光照。
> v2.6 变更：**E1-a 3/3 收官**——新增 `rotateX()` / `rotateY()`（绕轴旋转，19 项测试通过），两份 math 文档升 v2.3。数学地基（perspective / Vec3+lookAt / rotateXYZ）全部就位。
> v2.5 变更：**E1-a 数学地基推进**——`Vec3` 补齐五个向量运算（16 项测试）+ 新增 `lookAt()` 视图矩阵（26 项测试），两份 math 文档升 v2.2。E1-a 剩 `rotateXYZ`；E1 其余块（shader / Mesh / CMake）未动。
> v2.4 变更：**E1-a 首块落地**——`core/math.hpp` 新增 `perspective()`（3D 透视投影），10 项临时测试全过；两份 math 文档升 v2.0。E1 其余块（lookAt / shader / Mesh）未动。
> v2.3 变更：引擎侧 E1 清单补 3D 拾取射线；世界单位 / material 结构 / 场景格式归 editor 规划的 E0.5 决策（见 `../editor/docs/PLAN.md` 第 5 节）。代码本轮未动。
> v2.2 变更：加入多平台预留约定（运行时全平台含移动端 / 编辑器先 Windows），规则见第 6 节末；代码本轮未动。
> v2.1 变更：v2-1.5 容器三件套全部落地并接线；编辑器排期独立到 `../editor/docs/PLAN.md`，引擎内核与编辑器解耦。
> v1 已冻结并完成文档（2026-11-28）；v2 从 2026-11-29 进入开发，首项是 runtime log，见第 6 节。

---

## 1. 引擎是什么

一个 **2D C++ 游戏引擎原型**：Win32 窗口 + 自写 GL 加载器 + OpenGL 3.3 core + immediate-mode 2D 图元 + GDI 字体图集。静态库 `libengine.a`，C++17，MinGW-w64（F 盘工具链）。

**它不是什么**：没有对象系统 / 场景图 / 资源管线。entity registry 只提供稳定 id（不持有对象）。每帧重画、无持久状态层。工业级是目标，不是现状。

**规模**：14 个模块文件（8 个编译进库 + 6 个 header-only），约 1500 行源码。

---

## 2. 模块地图

```
                        ┌─────────────────────────────┐
                        │  game 层（独立仓库 circuit_game）│
                        └──────────────┬──────────────┘
                                       │ 使用
        ┌──────────────────────────────┼──────────────────────────────┐
        │                              │                              │
   ┌────▼─────┐                  ┌─────▼─────┐                  ┌─────▼─────┐
   │ platform │                  │   scene   │                  │   utils   │
   │ window   │──── 拥有 ────────▶│  camera   │◀──── 提供 Vec2 ──│  tools    │
   └────┬─────┘                  └─────┬─────┘                  └────┬──────┘
        │ 内含                          │ 构造 view 矩阵              │ GetErrorString
        ├──────────────┬────────────────┘                             │
        ▼              ▼                                             │
   ┌─────────┐   ┌─────────┐        ┌──────────────────────────┐       │
   │renderer │   │  text   │───用──▶│ gfx: font（GDI 图集）    │       │
   │ 2D图元  │   │ 文字排版 │        │ core: math / geometry    │       │
   └────┬────┘   └────┬────┘        └──────────────────────────┘       │
        └───────┬──────┘                                              │
                ▼                                                     │
          ┌─────────┐                                                │
          │ gfx/gl  │  自写 GL 加载器：32 个 gXxx 函数指针             │
          └─────────┘                                                │
                                                                     ▼
        ┌────────────────────────────────────────────────────────────────┐
        │ core/log（v2 新增）：全局 stream 日志                           │
        │   init/shutdown 管 FILE*；LOG_XXX 宏 → 临时对象 → 析构时落盘    │
        │   被上面所有模块调用（错误分支 + 初始化成功点）                 │
        ├────────────────────────────────────────────────────────────────┤
        │ core/entity（v2 新增）：全局稳定 id                             │
        │   create/destroy/alive/restore + 单调递增发号 + 存活表          │
        │   为 v2-2 命令模式（撤销重做）和 v2-5 IPC 打地基；不持有对象     │
        ├────────────────────────────────────────────────────────────────┤
        │ core/arena（v2-1.5 新增）：帧级线性分配器                       │
        │   大块 + 游标往后切；clear() 游标归零复用，稳态零 malloc        │
        │   双指针 head/cur：head 管链表与释放、cur 管分配，旧块能复用    │
        ├────────────────────────────────────────────────────────────────┤
        │ core/array（v2-1.5 新增）：借用存储的长度视图                   │
        │   (data_, cap_, sz) 三字段，不分配/不释放/不扩容               │
        │   push 满返 false；已接线 renderer 的 Circle2/Polygon2           │
        ├────────────────────────────────────────────────────────────────┤
        │ core/flat_map（v2-1.5 新增）：开放寻址表，连续槽无节点分配       │
        │   三态槽(空/占用/墓碑) + 2 的幂容量 + 70% rehash                │
        │   已接线 font 的 glyph cache；find/insert 返回 V*（rehash 后失效）│
        └────────────────────────────────────────────────────────────────┘
```

| 目录 | 文件 | 一句话职责 | 进库方式 |
|---|---|---|---|
| `platform` | window | Win32 窗口、事件队列、主循环回调、GL 上下文生命周期 | 编进库 |
| `gfx` | gl | 运行时掏 GL 3.3 函数指针（跳板上下文） | 编进库 |
| `gfx` | renderer | 线/矩形/圆/多边形 → 三角化 → 统一 drawShape | 编进库 |
| `gfx` | text | UTF-8 解码 + 字形排版 + 旋转 | 编进库 |
| `gfx` | font | GDI 光栅化 + 1024² 图集打包 + UV | 编进库 |
| `scene` | camera | 位置/缩放 + 世界↔屏幕换算 + update 回调 | header-only |
| `core` | math | Vec2/Vec3/Mat4 + 矩阵函数（列主序） | header-only |
| `core` | geometry | Rect/Circle + 相交判定（距离平方，不开方） | header-only |
| `utils` | tools | toNDC / rgb / snapToGrid / GetErrorString（Win32 错误码转字符串） | header-only |
| `core` | log（v2 新增） | 全局运行时日志：等级过滤 + 时间戳 + 文件/行号 + 落盘 `engine.log` | 编进库 |
| `core` | entity（v2 新增） | 全局稳定 id：单调递增发号 + 存活表 + 撤销用的 restore | 编进库 |
| `core` | arena（v2-1.5 新增） | 帧级线性分配：大块 + 双指针 head/cur + clear 复用；只收平凡类型 | 编进库 |
| `core` | array（v2-1.5 新增） | 借用存储的长度视图：三字段、不分配、满了拒写 | header-only |
| `core` | flat_map（v2-1.5 新增） | 开放寻址表：三态槽 + 墓碑 + rehash；glyph cache 底座 | header-only |

---

## 3. 一帧怎么跑（启动链 + 主循环）

game 层（`game.cpp`）驱动一切，引擎只提供零件：

```
启动：Game::run()
  SetProcessDPIAware
  create_game → win.create()（建窗口/像素格式/跳板上下文→3.3 核心上下文）
  win.setPixelMode(true)
  win.setUpdate → Game::update      ┐
  win.setDraw   → Game::draw        ├ 回调注入：引擎定时机，game 定逻辑
  cam.setUpdate → cam_update        ┘
  while(running):
    ① win.updateDeltaTime()      算 dt
    ② win.pollEvents()           PeekMessage → WndProc → handleMsg → eventQueue
    ③ win.getMousePos()
    ④ handleEvents()             取事件 → 判 QUIT/ESC → 交给编辑器命中测试
    ⑤ win.update()               → Game::update：
                                    cam.update(dt)（WASD/滚轮改 pos/scale）
                                    view = multiply(scale2D, translate2D) → setView
                                    cir.update(dt, cam)
    ⑥ win.draw()                 → Game::draw：
                                    renderer.fill(黑)
                                    cir.draw(w, cam) → 一堆 Line2/Circle2/drawText
                                    每条图元 → drawShape → gBufferData + glDrawArrays
```

**关键**：相机在 `⑤` 更新并同步 view 矩阵，`⑥` 才绘制——顺序不能反。

**编译**：engine 出 `libengine.a`（`mingw32-make -C engine`）；game 链接它出 `app.exe`（`mingw32-make`，自动递归编库）。头文件依赖靠 `-MMD -MP` 生成的 `.d` 追踪。

**v2 日志接线**（在 game 的 `main.cpp`）：`log_module::init("engine.log", Level::Debug)` 是**第一条**语句，必须在建窗口之前；catch 块里用 `LOG_FATAL << ...` 兜底未捕获异常。日志在各模块的错误分支（GL 函数加载、shader 编译/链接、字体图集、窗口创建）和关键成功点（初始化完成、图集翻页）用 `LOG_ERROR` / `LOG_INFO` 打。详见 `core/log.hpp.dev.md`。

---

## 4. 坐标链（最容易搞混的部分）

五个空间，两次变换发生在 GPU、一次在 CPU：

```
世界坐标（电路画布，可无限延伸）
   │  CPU: cam.screenToWorld / worldToScreen（逻辑判断用）
   │  GPU: view = multiply(scale2D, translate2D)（game 每帧构造，绘制用）
   ▼
屏幕相对坐标（原点在相机处，y 向下，单位像素）
   │  GPU: projection = ortho2D(0,w,h,0)  ← y 翻转 + 归一化在这里真发生
   ▼
NDC [-1,1]  →  光栅化
```

**三条必须记住的事实**：

1. **翻 y 的是 `ortho2D(0,w,h,0)`**（renderer.cpp:64），不是 `toNDC`。`tools::toNDC` 及其壳 `Renderer::toNDC` 是历史遗留死链——图元函数不调用它们，改它们不影响画面。`pixelMode` 标志目前也只被这条死链读，对绘制无实际作用。
2. **`Camera` 不自动生效**：它是状态容器 + 换算工具，game 每帧手动把 pos/scale 编成 view 矩阵传给 renderer/text 才作用于绘制。
3. **`multiply(a,b)` 是"右先左后"**：`multiply(scale, translate)` = 先平移后缩放。写代码从左到右，看作用从右到左。详见 `math.hpp.dev.md` 4.6 节。

---

## 5. 设计取向（读代码前先建立的心智模型）

| 取向 | 表现 | 影响 |
|---|---|---|
| **immediate-mode** | 每帧重画，无 retained 对象；`Line2` 当场生成顶点当场画 | 简单但 draw call 多：一条线 3 次（矩形+两头圆），文字每字 1 次 |
| **颜色是 uniform** | 顶点只带坐标（renderer 3 float / text 4 float 带 UV），颜色整批设 | 一次 drawShape 只能一种颜色 → 阻碍合批 |
| **回调注入** | `Window::setUpdate` / `setDraw`、`Camera::setUpdate` | 引擎定"何时"，上层定"做什么"，但全靠上层接线 |
| **public 数据成员** | `Camera::pos/scale`、`Renderer` 的 8 个 public 成员 | 上层直接读写，无 setter、无校验 |
| **header-only 工具层** | math / geometry / camera / tools 全在头文件 | 无链接负担，但改动触发全量重编（靠 `.d` 追踪） |

---

## 6. v1 现状与 v2 排期

**v1 冻结**（2026-11-28 完成）：第一版只熟悉 + 补文档，一个问题都不修。

**v2 进行中**（2026-11-29 起）：按主题分阶段推进，**当前在 v2-1**。

| 阶段 | 主题 | 修什么（来源） | 状态 |
|---|---|---|---|
| v2-0 | 启动加固 | GL 指针 NULL 检查；多处 0 除零/越界（Circle2 零段、toNDC 宽高、snapToGrid g、camera scale）；`isKeysDown` off-by-one；`getEvents` swap 污染；注释与代码不符（uv0/uv1、this->hwnd） | 部分：GL 指针检查、set_pixel_format 返回值检查已随 v2-1 顺手做掉 |
| v2-1 | 基建 | runtime log 系统（替换 `MessageBoxA` 弹窗）+ entity registry（全局稳定 id） | **已完成**：runtime log 已落地并铺到各模块；entity registry 已落地（单调递增 id + 存活表 + restore），编译/链接/行为均验证通过 |
| v2-1.5 | 内存与容器基建 | 自研 `Array<T>`、`FlatMap<K,V>`、`Arena`；替换 `renderer` 顶点缓冲、`font` glyph cache；`makefile` 加 `-O2/-Og` | **已完成**：三个容器全部落地并通过各自单测；`renderer` 的 `Circle2/Polygon2` 已换 Array+Arena（Renderer 成员 scratch，`fill()` 帧首 clear）；`font` glyph cache 已换 FlatMap；编译/链接/端到端运行均验证通过。entity 存活表按既定方向不改（走连续 id 直接索引） |
| v2-2 | 命令驱动 | Cmd/Event schema；滚轮/PAINT 统一进事件；相机 view 矩阵与范围约束收进引擎；资源复核（hdc ReleaseDC） | **移交编辑器**：命令 schema 并入 E2、撤销重做并入 E4，见 `../editor/docs/PLAN.md` |
| v2-3 | 渲染优化 | batching（攒顶点帧末一次 flush）；颜色塞进顶点；删 `uAspectLoc` 死成员；去掉 toNDC 死链 | **移交编辑器**：合批并入 E5，杂项按需 |
| v2-4 | 线程边界 | 插线程前复核全局函数指针只读约束；相机回调生命周期 | 推迟到 E5 后 |
| v2-5 | 远期 IPC | 换运输层但 schema 不变 | 推迟，与编辑器无关 |

**编辑器独立项目（2026-11-29 决策）**：目标 3D 工业级编辑器，自持对象模型、自研 Win32 面板系统、与 engine 解耦。引擎内核只提供 3D 渲染后端（`MeshHandle + Mat4` 接口边界），2D 图元保留但冻结（服务 game 侧电路游戏）。完整排期 E0～E5 见 `../editor/docs/PLAN.md`，本文件只记录引擎侧地基。

### 多平台预留约定（2026-11-29，v2.2）

**范围**：引擎**运行时**面向主流全平台（Windows / Linux / macOS / Android / iOS），编辑器先只在 Windows——自研 Win32 面板这条决策不变。本轮只定规则、不改源码。

**当前代码实测的分布**：14 个模块中只有 5 处直接依赖 Win32，其余（core 容器 + math + renderer 顶点生成 + text 排版）平台无关。

| 耦合点 | 平台专有内容 | 目标 |
|---|---|---|
| `platform/window` | `HWND/HDC/HGLRC`、`WM_*` 消息循环、`create(..., LPCWSTR, SW_SHOWNORMAL, ...)` | 公开签名去 Win32 类型；实现按平台分目录 |
| `gfx/gl` | `wglGetProcAddress`、`GetModuleHandleA("opengl32.dll")`、`set_pixel_format(HDC)` | WGL → EGL/GLX；HDC 参数挪进 cpp |
| `gfx/font` | `GetGlyphOutlineW` / `CreateFontW` / GDI 位图 | 抽象 `GlyphRasterizer`；其他平台用 FreeType |
| `utils/tools` | `GetErrorString(DWORD)` + `FormatMessageA` | 平台私有，公开侧无参 `lastErrorString()` |
| `core/log` | `wideToUtf8` 用 `WideCharToMultiByte` | 已在 cpp 内，包一层即可 |

**三条 E1 前必须落对的约束**（晚改就是重写，不是移植）：

1. **shader 公共子集**：现有 `#version 330 core` 在移动端（OpenGL ES）编译失败。E1 起 shader 按 **GLES 3.0 / WebGL2 公共子集**写，桌面与移动端共用一套。
2. **构建系统**：E1 开工时把 `makefile` 换成 **CMake**，一套配置生成 VS 工程 / NDK / Xcode。早切是为了把"构建迁移"与"平台适配"两个变量分开，便于定位问题。
3. **上下文生命周期**：Android/iOS 切后台会丢 GL 上下文、回来要重建，`Renderer` 必须支持重新 init，不能假设 `create()` 只调一次。

**已知硬骨头**：字形光栅化——GDI 无跨平台对应，其他平台必须引入 FreeType，这是"零第三方依赖"守不住的唯一一处。触摸输入推迟到真上移动端再做，但 `Event` 别写成不可扩展的 enum。

**E1 进度**：**E1-a 数学地基 3/3 收官**（`perspective()`、`Vec3` 五运算、`lookAt()`、`rotateX/Y()`，累计 71 项测试）+ **E1-c Mesh 首块落地**（retained 路径：`MeshHandle` / `MeshVertex` / `Material` / `MeshEntry` 四类型 + `createMesh` / `drawMesh` / `destroyMesh` 三函数，离屏测试 shader 链接、三角形 16040 红像素、handle 单调、幂等销毁、2D 回归全过）+ **E1-b1 shader 版本切换 + 深度测试落地**（版本行按平台拼 `330 core` / `300 es`，`init` 加 `gles` 参数；深度测试 `fill` 清深度位 / 3D 开 / 2D 关；4 项离屏测试通过）+ **E1-b2a 光照落地**（`aNormal` + 全局方向光 `setLight()` + 方案 C 法线逆转置，`drawMesh` 加 `model` 参数；5 项离屏测试通过，含 2D 纯色保护 + 非均匀缩放法线正确性）+ **E1-b2b 纹理落地**（`MeshVertex` 24→32 字节加 UV，shader UV 通道 + `sampler2D`，`initDefaultTexture()` 白纹理兜底；6 项离屏测试通过，UV 棋盘格四象限全对；收尾基准 5 万顶点 0.094 ms/帧、方案 D 未到切换时机。详见 `gfx/renderer.cpp.v2.dev.md` 第 12 / 13 节）。+ **E1-e1 CMake 构建迁移落地**（根目录 `CMakeLists.txt` 并行构建，`build/libengine.a` 不覆盖 makefile 产物；6 个纯头文件测试转正到 `tests/` 并接 CTest，6/6 全绿；game 侧老 makefile 回归通过）+ **E1-e2a 公开签名去 Win32 落地**（四处 `LPCWSTR`→`const wchar_t*`、`WINAPI`→`ENGINE_CALL`、WGL 两函数进内部头 `gl_internal.hpp`、`GetErrorString`→无参 `lastErrorString()`；两套构建 + CTest 6/6 + GL 离屏回归 + game 回归 + 隔离检查全过）。+ **E1-e2b1 FontAtlas PImpl 落地**（`font.hpp` 去 windows.h；七个私有成员搬进 `font.cpp` 的 `FontAtlas::Impl`；新增构造函数/`delete impl_`/禁拷贝；文字离屏测试 ASCII 933 + 中文 1206 白像素，链路全通）。+ **E1-e2b2a 切断 tools.hpp 的 windows.h 传染链落地**（`tools.hpp` 去 windows.h，Win32 实现搬进新建 `utils/tools.cpp`，两构建同步加源；新增 tools_test 编译期隔离 + 运行期行为，7/7 全绿；隔离扫描 tools.hpp include 树 windows.h=0）。+ **E1-e2b2b Window PImpl 落地**（`window.hpp` 去 windows.h；Win32 句柄/回调搬进 `window.cpp` 的 `Impl`；4 getter 挪进 .cpp；禁拷贝；`window_pimpl_test` 14/14）。**e2 去 Win32 链全部收官**。近/far 用 E0.5 拍板的 1 / 10000。+ **E1-d 3D 相机对象落地**（新建 `scene/camera3d.hpp`：球坐标 yaw/pitch + clamp ±89° + 固定 up，`getEye/view/projection/viewProjection` 四函数；`camera3d_test` 21 项 + 离屏渲染 5/5，near/far 默认 1/10000）。+ **E1-f 3D 拾取射线落地**（`camera3d.hpp` 加 `Ray` + `screenPointToRay`：复用 `toNDC` 做像素→NDC，再用相机三轴反变换求世界射线，不补 4×4 求逆；`camera3d_test` 扩到 30 项含往返测试，离屏 `picking_render_test` 4/4×3）。**E1 六块全部完成**。`lookAt` 的平行边界（up//back）无保护，实测退化为零向量，调用方需避开（3D 相机用 `setPitch` clamp 绕开）。

**E1 清单补充**：除 3D 数学 + shader + Mesh 接口外，还要做 **3D 拾取射线**（屏幕点 → 世界射线 → ray-AABB / ray-triangle）——现有 `geometry.hpp` 只有 2D 相交，而编辑器的选择系统直接依赖它。

**性能是长期约束**：每个阶段收尾跑基准记数字（帧时间 / draw call / Mesh 数 / 内存峰值），不攒到 E5 一次性优化。E1 的 Mesh 接口要为合批留余地，E2 的对象模型要用脏标记避免每帧全量遍历。

**硬规则（从现在起守）**：**GL 调用只在主线程**。log 无锁是已知风险，移动端资源异步加载几乎必需；线程边界仍推迟到 E5 后，但这条规则先立。

完整规则（目录划分、两处缝、当前不做什么）见 `../editor/docs/PLAN.md` 第 3 节；世界单位 / material / 场景格式等 E0.5 决策见同文档第 5 节。

各模块的完整问题清单见对应 `*.dev.md` 末尾的排期表。

### 自研容器的依据（2026-11-29 实测，防止认知走偏）

**动机修正**：最初的说法是"标准库容器有防御机制拖累性能"——查证后这个前提不成立，排期内容据此重写：

| 查证项 | 实测结果 |
|---|---|
| `vector` 的 `operator[]` 在 `-O2` 下的汇编 | 0 个边界检查、0 个 throw。`[]` 标准规定不检查，`at()` 才检查；项目里只用了 `[]`。libstdc++ 无 MSVC 那种 debug iterator 检查 |
| `unordered_map` 插 8 个元素 | **9 次堆分配**（每节点一次），节点散落、缓存不友好 |
| `vector` `reserve(8)` + 8 次 push | **1 次堆分配** |
| 当前 `makefile` 优化选项 | 只有 `-g`，**没有 `-O`**——优化根本没开 |

**结论**：自研容器打的是"节点分配 + 分配次数"这两个真实瓶颈，不是"防御机制"。三个目标：

1. **`Array<T>`** — 连续内存、构造定容量、无 realloc、无边界检查。**已落地并接线**：`renderer.cpp` 的 `Circle2/Polygon2` 用 `Arena` 切内存 + `Array<float>` 借用，替掉逐图元 `vector<float>`。兼作未来 batching 顶点缓冲地基。
2. **`FlatMap<K,V>`** — 开放寻址 + 连续存储，无每节点分配。**已落地并接线**：`font.hpp` 的 glyph cache 从 `unordered_map` 换过来。注意 `find/insert` 返回的 `V*` 在 rehash 后失效，调用方不能跨插入持有指针；`text.cpp` 当前是当次循环用完即弃，安全。entity 存活表按既定方向不改。
3. **`Arena`** — 帧级线性分配器，配合上面两个使用。**已落地并接线**：Renderer 成员 `scratch`，`fill()` 帧首 clear。实现详解见 `core/arena.hpp.dev.md`，含 `used` 绝对偏移的 bug 史。

**明确不做**：自研 `string`（`log.cpp` / `tools.hpp` / shader 拼接都是冷路径，SSO 已高效，自研收益为负）；全盘替换 `vector`（无检查的 `[]` 已是零成本抽象）；为"防御机制"做优化（实测不存在）。

**零成本第一步**：`makefile` 加 `-O2`（发布）/ `-Og -g`（开发）。不改任何源码，收益大于自研容器本身。

**放在 v2-1.5 的理由**：v2-2 命令系统会高频查询 entity 存活表、v2-3 batching 会改变顶点缓冲形态；先定容器避免 v2-2 写完返工。v2-1 已收官，不回头塞。

---

## 7. 构建与测试（CMake，E1-e1 落地）

**两套构建并存**：老 `makefile` 原样保留（根目录产出 `libengine.a`，game 侧写死 `../engine/libengine.a`，零改动）；CMake 在根目录新增 `CMakeLists.txt`，产物在 `build/`，**不覆盖** makefile 的库。E1-e2 去掉公开头的 Win32 类型后再决定何时收编 makefile。

**三条命令**：

```bash
cmake -S F:/projects/engine -B F:/projects/engine/build -G "MinGW Makefiles" -DCMAKE_CXX_COMPILER=g++
cmake --build F:/projects/engine/build -j4
ctest --test-dir F:/projects/engine/build --output-on-failure
```

- `-G "MinGW Makefiles"` **必须显式给**：本机 CMake 默认生成器是 Visual Studio 18 2026，不给就产出不了 `.a`。`-DCMAKE_CXX_COMPILER=g++` 锁定 g++ 16.2.0。
- `cmake --build` 编 8 个 .cpp 出 `build/libengine.a`，再编 6 个测试。
- `ctest` 跑 6 个纯头文件测试，全部通过。

**CMakeLists 命令逐项（作用 + 参数）**：

| 命令 | 作用 | 关键参数 |
|---|---|---|
| `cmake_minimum_required(VERSION 3.16)` | 声明最低版本，低于它报错 | 本机 4.4.3 满足；CMake 4.x 不再兼容 3.5 以下 |
| `project(win3_engine LANGUAGES CXX)` | 工程名 + 语言 | `LANGUAGES CXX` 只启 C++，省掉 C 编译器探测 |
| `set(CMAKE_CXX_STANDARD 17)` | 对应 makefile 的 `-std=c++17` | 传 14 会让结构化绑定编译失败 |
| `set(CMAKE_CXX_STANDARD_REQUIRED ON)` | 严格要求该标准，不允许降级 | 关掉会静默降到更低标准 |
| `set(CMAKE_CXX_EXTENSIONS OFF)` | 用 `-std=c++17` 而非 `gnu++17` | 开扩展会在跨平台时暴露"Windows 能编、移动端编不过" |
| `set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)` | 没指定时默认 Debug（带 `-g`） | 对齐 makefile 的 `-Og -g`；`FORCE` 保证写入缓存 |
| `add_library(engine STATIC ...)` | 静态库目标，MinGW 下自动成 `libengine.a` | `STATIC`：静态（动态写 `SHARED`）；8 个 .cpp 漏一个 → 链接 `undefined reference` |
| `target_include_directories(engine PUBLIC ...)` | 6 个头文件搜索路径，对应 6 个 `-I` | `PUBLIC` 让链接它的测试也继承；`${CMAKE_SOURCE_DIR}` = 源码根 |
| `target_compile_options(engine PRIVATE -Wall -Wextra)` | 警告开关，对应 makefile | `PRIVATE` 只给自己，不污染测试 |
| `target_link_libraries(engine PUBLIC opengl32 gdi32)` | 链接系统库，对应 `-lopengl32 -lgdi32` | `PUBLIC` 传给使用者；写 `libopengl32` 反而找不到 |
| `include(CTest)` | 引入 CTest，定义 `BUILD_TESTING`（默认 ON） | 无参数；不写后面的 `add_test` 不生效 |
| `if(BUILD_TESTING)` / `endif()` | 包住测试定义，`-DBUILD_TESTING=OFF` 可跳过 | — |
| `set(HEADER_TESTS ...)` | 6 个测试名列表 | 名字写错 → `add_executable` 找不到源文件 |
| `foreach(t IN LISTS HEADER_TESTS)` / `endforeach()` | 遍历列表 | `IN LISTS`：遍历指定列表 |
| `add_executable(${t} tests/${t}.cpp)` | 每个测试生成可执行文件 | 6 个 .cpp 已从 `D:\work` 复制到 `tests/` |
| `target_link_libraries(${t} PRIVATE engine)` | 测试链引擎，自动继承 include 和系统库 | 写目标名 `engine` 而非文件名，CMake 自动处理依赖 |
| `add_test(NAME ${t} COMMAND ${t})` | 注册给 CTest | `COMMAND` 里的程序名自动替换成完整路径 |

**踩坑（CMake 语法）**：CMake 注释是 `#`，**不是 `//`**。第一版把讲解用的 `// 说明` 贴进文件，第一行就 `Parse error, got unquoted argument "//"`。C++ 的注释语法在 CMake 里不成立。

**测试转正范围**：只转 6 个纯头文件测试（flat_map / perspective / vec3 / lookat / rotate / wiring），不依赖 GL、不依赖内部符号。5 个要建隐藏窗口的 GL 测试（mesh / shader_b1 / shader_b2a / shader_b2b / perf_bench）暂留 `D:\work`——它们 `extern` 了 `buildVertexShader` 这类没在头文件声明的内部符号，转正要先决定"内部函数怎么暴露"，属另一个概念。

### 7.1 E1-e2a：公开签名去 Win32 类型（已落地）

按 PLAN 第 88–98 行"缝 1"规则做，e2 拆两步：e2a 清理函数签名层（本轮），e2b 清理类成员层（PImpl，未做）。

| 改动 | 文件 | 说明 |
|---|---|---|
| `LPCWSTR` → `const wchar_t*` | `window.hpp:58` / `window.cpp:39` / `font.hpp:51` / `font.cpp:57` 四处 | typedef 语义等价（Windows 上 `LPCWSTR` 就是 `const wchar_t*`），game 侧 `create_game(..., LPCWSTR)` 传入零改动 |
| `WINAPI` → `ENGINE_CALL` | `gl.hpp:6-10` 定义宏；gl.hpp 34 处 + gl.cpp 35 处（含 typedef） | x86 展开 `__stdcall`（WGL 函数指针必须匹配调用约定），x64/其他平台展开空。声明与定义必须同改，漏一处链接失败 |
| WGL 两函数挪进内部头 | 新建 `gfx/gl_internal.hpp`（含 `windows.h`）；`gl.hpp` 删两声明；`window.cpp:2` 改 include | `HDC` 是 WGL 独有概念，不进公开头。`window.cpp` 只用这两个符号，换 include 不漏 |
| `GetErrorString(DWORD)` → `lastErrorString()` | `tools.hpp:33`；8 处调用点（window.cpp 4 + font.cpp 4） | 无参版本内部第一行 `GetLastError()`，避免公开头暴露 `DWORD`。调用点必须紧邻失败 API，中间不能插别的 Win32 调用 |

**`ENGINE_CALL` 作用**：可移植调用约定宏。Windows x86 为 `__stdcall`，其他为空。不是新函数。
**`lastErrorString()` 作用 + 参数**：读当前线程错误码转字符串；**无参数**（旧版要传 `DWORD`，暴露 Win32 类型，新版内部自取）。

**五项验证（2026-12-01）**：两套构建（makefile + CMake）通过；CTest 6/6；GL 离屏回归（`shader_b2b_test.cpp`：shader link、UV 棋盘格四象限、2D 画家算法、白纹理 full255=2724）；game 老 makefile 回归通过；隔离检查（公开头已无 `LPCWSTR`/`WINAPI`，`gl.hpp` 的 `HDC/HGLRC` 只剩注释）。

**测试波动坑**：`shader_b2b_test` 的 [4] 曾一次读到 avg R=221（预期 255），查证是 `glViewport` 用 `GetClientRect` 的真实客户区尺寸、而测试按固定 320×240 读像素，窗口尺寸偶尔不同导致边缘抗锯齿灰边被算进平均。判据改为"R==255 纯白像素数 > 1000"后连跑 5 次稳定（full255=2724、edge=0）。**引擎无 bug，是测试判据问题**。

**仍残留（e2b）**：`window.hpp` 的 `HWND/HDC/HGLRC`、`font.hpp` 的 `HDC/HFONT/HBITMAP` 成员 + 两个头的 `#include <windows.h>`；`CALLBACK` 宏（跟 `WndProc` 一起等 PImpl）。

### 7.2 E1-e2b1：FontAtlas PImpl（已落地）

PImpl（Pointer to Implementation）= 头文件只留一个指向不完整类型的指针，把平台相关的成员整体搬进 `.cpp`。C++ 允许声明指向不完整类型的指针（编译器只需知道指针 8 字节），但 `delete` 该指针要求完整类型——所以**析构函数必须留在 `.cpp`**。

| 改动 | 位置 | 说明 |
|---|---|---|
| 七个私有成员搬走 | `font.hpp` → `font.cpp:6-14` 的 `struct FontAtlas::Impl` | `pages/hdc/font/curX,curY/rowH/cache/bmp`，其中 3 个是 Win32 句柄 |
| `struct Impl;` + `Impl* impl_ = nullptr` | `font.hpp:43-44` | 只有一句前置声明，编译器不需要 windows.h |
| 构造函数 `FontAtlas()` | `font.cpp:16`：`impl_(new Impl{})` | **作用**：分配 Impl；**参数**：无。漏写 → `impl_` 恒为 nullptr，第一次访问即崩 |
| 析构 `~FontAtlas()` | `font.cpp:63-71` | 释放 GDI/GL 资源后 `delete impl_` 并置空。必须在 `.cpp`，因为头文件里 Impl 不完整 |
| 两行 `= delete` | `font.hpp:54-55` | 禁拷贝构造/赋值，避免裸指针浅拷贝导致 double free |
| `#include "tools.hpp"` 挪进 `.cpp` | `font.cpp:3` | 当时 `tools.hpp` 内部还有 `windows.h`（已在 e2b2a 清掉，见 7.3 节）；不放公开头是当时的临时规避 |

`cellW` **不搬**：它是 public 字段、`text.cpp:121/128/172` 直接读，且不是 Win32 类型。

**约 30 处成员访问**改成 `impl_->xxx`（`rasterize` / `init` / `getGlyph` / `bindPage` / `create_textures` / 析构）。漏改会直接编译报错（类里已无这些成员），所以编译通过即等于没漏。

**五项验证（2026-12-01）**：两套构建通过；CTest 6/6；`font_pimpl_test.cpp`（`D:\work`，不进仓库）文字离屏——ASCII 933 个白像素、中文 1206 个、`measure("AB")` = (68.0, 52.8)（高度 = 48×1.1，`Text::init` 传 size 48）；game 回归通过；隔离检查 `font.hpp` 无有效 Win32 类型（第 35/36/40 行的 `HDC/HFONT/HBITMAP` 只是注释）。

### 7.3 E1-e2b2a：切断 tools.hpp 的 windows.h 传染链（已落地）

e2 三步走的第 2 步后半：e2a 清函数签名、e2b1 清 FontAtlas 成员、e2b2a 清 tools 公开头（本轮）、e2b2b 清 Window 成员（未做）。

| 改动 | 文件 | 说明 |
|---|---|---|
| 删 `#include <windows.h>` | `utils/tools.hpp` | 公开头不再引入任何 Win32 头；只剩 `<cstdint>` / `<string>` / `geometry.hpp` |
| 新建 `utils/tools.cpp` | 1 个函数 `lastErrorString()` | Win32 实现（GetLastError / FormatMessageA / LocalFree）关进 `.cpp`，头里只留无参声明 |
| 两构建加源文件 | `makefile` 的 `SRCS`、`CMakeLists.txt` 的 `add_library` | 漏加会链接期报 unresolved external |
| 新增 `tests/tools_test.cpp` | 编译期 `#ifdef _WINDOWS_ #error` + 运行期断言 | 公开头一旦重新引入 windows.h，测试**编译失败**，比运行时断言更早拦住回归 |

**`lastErrorString()`（第 32 行声明）作用 + 参数**：读当前线程 last-error 码转字符串；**无参数**（错误码内部第一行自取，不再暴露 `DWORD`）。调用点必须紧邻失败 API，中间不能插别的 Win32/CRT 调用，否则读到无关错误。逐 flag 拆解与两个边界见 `docs/utils/tools.cpp.dev.md`。

**五项验证（2026-12-02）**：两套构建（makefile + CMake）通过；CTest 7/7；`tools_test` 编译期隔离 + `lastErrorString` 非空/非 fallback + 三个纯函数；game 老 makefile 回归通过；隔离检查——`g++ -H -E` 扫描 `tools.hpp` 的 include 树，`windows.h` 出现 0 次。

**残留说明**：`renderer.hpp` / `text.hpp` / `font.hpp` / `gl.hpp` / `window.hpp` 的 include 树仍能扫到 `windows.h`，但来源是系统头 `GL/gl.h` → MinGW `windows.h`（`g++ -H` 已定位到 `mingw64/.../include/GL/gl.h`），不是引擎公开头自己 include 的。`gl_internal.hpp` 是内部头，不进公开 include 面。e2b2b 完成后，**引擎所有公开头自身已无 `#include <windows.h>`**。

### 7.4 E1-e2b2b：Window PImpl（已落地）

e2 去 Win32 链的收官步：e2a 清函数签名、e2b1 清 FontAtlas 成员、e2b2a 清 tools 头、e2b2b 清 Window（本轮）。至此引擎公开头对 Win32 零暴露。

| 改动 | 位置 | 说明 |
|---|---|---|
| 头去 Win32 | `platform/window.hpp` | 删 `#include <windows.h>` / `#define UNICODE` / 两行 GL include / `HWND/HDC/HGLRC` 成员 / `WndProc` Win32 签名 / `SW_SHOWNORMAL` 默认值 → `1` |
| Impl 结构体 | `window.cpp:7-29` | 全部 Win32 句柄 + 状态搬入；`owner` 回指够到 public 的 `renderer`/`text`/`draw()` |
| 回调归属 | `Window::Impl::WndProc` / `handleMsg` / `get_width_and_height` | `GWLP_USERDATA` 仍存 `Window*`，多一层 `self->impl_->handleMsg(...)` |
| 构造/析构 + 禁拷贝 | `window.cpp:31-36` | `new Impl(this)` / `delete impl_`；裸指针浅拷贝会 double free |
| 4 getter 挪 .cpp | `window.cpp` 末尾 | `Impl` 在头里不完整，inline 访问 `impl_->x` 编译不过 |

**`Window()` / `~Window()` 作用 + 参数**：构造分配 `Impl` 并绑定回指 `this`；析构释放 `Impl`；均**无参数**。GL context 仍由 `WM_DESTROY` 释放（原行为），析构不兜底——`create()` 后未收到 `WM_DESTROY` 就析构会泄漏 context（排期项）。

**五项验证（2026-12-02）**：两套构建通过；CTest 7/7；`window_pimpl_test`（`D:\work`，14/14 连跑三次：create / 按键队列 / `WM_SIZE` / `WM_CLOSE`→QUIT / getter）；game 回归通过；隔离检查——`window.hpp` 文本扫描 Win32 token=0，`g++ -H` 显示 windows.h 只剩 GL 系统头路径。

**测试判据坑**：`WM_SIZE` 分支末尾用 `GetClientRect` 读真实客户区覆盖 `lP`。初版用 `PostMessage(WM_SIZE, ..., MAKELPARAM(200,150))` 投递假尺寸，断言 width==200 失败——引擎无 bug，是测试判据错。改用 `SetWindowPos` 真改尺寸后稳定（客户区 384×261）。

### 7.5 E1-d：3D 相机对象（已落地）

11-30 拍板（球坐标 / clamp / 归属）落地，源码零争议。新建 `scene/camera3d.hpp`，与 2D `camera.hpp` 并存。

| 项 | 内容 |
|---|---|
| 状态 | `target` / `distance` / `yaw` / `pitch` / `fovY` / `aspect` / `nearZ` / `farZ`，全 public |
| 朝向表示 | 球坐标 yaw/pitch + 固定 up=(0,1,0)，**不上四元数**（编辑器轨道相机用不上；四元数留 Final_goal 自由飞行） |
| 退化防护 | `setPitch()` clamp ±89°，绕开 pitch=±90° 时 `lookAt` 的 `up.cross(back)` 零向量 |
| 四函数 | `getEye()`（球坐标→世界）、`view()`（lookAt）、`projection()`（perspective）、`viewProjection()`（P*V） |
| 归属 | 相机对象在 engine/scene；输入驱动（拖拽/WASD）在 editor/game 侧（3D 不放 `onUpdate` 回调） |

**四个函数作用 + 参数**见 `docs/scene/camera3d.hpp.api.md` 第 3 节；球坐标推导、`drawMesh` 的 mvp 约定、near/far 取值说明见 dev 文档第 3/5 节。

**near/far 默认值**：当前 1/10000（E0.5 拍板值）。历史：首轮落码曾写 0.1/1000（比值同为 1:10000，深度精度等价），E1-f 落码时用户自行改回拍板值，偏差已消除。

**验证（2026-12-04）**：CTest 8/8（`camera3d_test` 21 项纯数学：球坐标 / clamp / view 送到 -Z / near→-1 far→+1 / VP==P*V）；离屏 `camera3d_render_test` 5/5 连跑三次（VP 喂 `drawMesh`，近 2384 : 远 860 像素，yaw 侧看 0 像素，pitch clamp 后不黑）；两套构建 + game 回归全过。

**测试判据坑（两处，引擎均无 bug）**：① `yaw=90°` 时三角形侧视退化成线/离屏，判据从"完全消失"改为"显著变小"；② 初版把位移放 `model` 参数、mvp 只传 `P*V`，near/far 同为 2384 像素——shader 的 `gl_Position` 只用 `uMVP`、`uModel` 只算法线，位移必须乘进 mvp（`multiply(vp, model)`）。

### 7.6 E1-f：3D 拾取射线（已落地，E1 收官）

11-30 拍板"用相机基轴反变换、不补 4×4 求逆"落地。在 `scene/camera3d.hpp` 加 `Ray{origin,direction}` + `Camera3D::screenPointToRay(pixel, width, height)`，不改现有成员与函数，game 零改动。

| 项 | 内容 |
|---|---|
| 四步推导 | ① `tools::toNDC(pixel,w,h,true)` 像素→NDC（y 翻转）；② NDC→相机空间 `(nx*aspect*tan(fovY/2), ny*tan(fovY/2), -1)`；③ 用 `back/right/up2` 三轴点乘转到世界（与 `lookAt` 同源）；④ 归一化返回 |
| 起点与单位 | `origin = eye`；`direction` 单位向量，相交参数 t 即厘米为单位的真实距离 |
| 依赖 | 复用 `tools::toNDC`——此前是文档标注的死链，这是它第一次被真正使用；`camera3d.hpp` 新增 include `tools.hpp` |
| 边界 | `width/height` 必须 >0（否则除零），且与 `cam.aspect` 保持 w/h；`pitch` 绕过 `setPitch` 写 ±90° 会让 right 轴退化（与 view 同一已知边界） |
| 不做 | ray-AABB / ray-triangle 相交（属 editor 选择系统，或按需加进 `geometry.hpp`）；正交相机拾取 |

**验证（2026-12-04）**：CTest 8/8，`camera3d_test` 扩到 30 项——新增 9 项射线断言 [22]–[30]，含投影→拾取往返（世界点 P(10,5,20) → 像素 (415.1,292.5) → 射线交点吻合，叉积误差 0.000018）。离屏 `D:\work\picking_render_test` 4/4 连跑三次：三角形重心投影像素读回 RGB=(255,0,0)，射线与 z=0 平面交点误差 0.000001（厘米级），t=30.03；屏幕角落射线不误拾取。两套构建 + game 回归全过。

---

## 8. 文档索引

| 模块 | 实现详解 dev | 对外接口 api |
|---|---|---|
| gfx/gl | `gfx/gl.cpp.dev.md` | `gfx/gl.cpp.api.md` |
| gfx/renderer（v1 2D） | `gfx/renderer.cpp.dev.md` | `gfx/renderer.cpp.api.md` |
| gfx/renderer（v2 Mesh） | `gfx/renderer.cpp.v2.dev.md` | `gfx/renderer.cpp.v2.api.md` |
| gfx/text | `gfx/text.cpp.dev.md` | `gfx/text.cpp.api.md` |
| gfx/font | `gfx/font.cpp.dev.md` | `gfx/font.cpp.api.md` |
| platform/window | `platform/window.cpp.dev.md` | `platform/window.cpp.api.md` |
| core/math | `core/math.hpp.dev.md` | `core/math.hpp.api.md` |
| core/geometry | `core/geometry.hpp.dev.md` | `core/geometry.hpp.api.md` |
| scene/camera（2D） | `scene/camera.hpp.dev.md` | `scene/camera.hpp.api.md` |
| scene/camera3d（v2） | `scene/camera3d.hpp.dev.md` | `scene/camera3d.hpp.api.md` |
| utils/tools.hpp | `utils/tools.hpp.dev.md` | `utils/tools.hpp.api.md` |
| utils/tools.cpp（v2） | `utils/tools.cpp.dev.md` | `utils/tools.cpp.api.md` |
| core/log（v2） | `core/log.hpp.dev.md` | `core/log.hpp.api.md` |
| core/entity（v2） | `core/entity.hpp.dev.md` | `core/entity.hpp.api.md` |
| core/arena（v2-1.5） | `core/arena.hpp.dev.md` | `core/arena.hpp.api.md` |
| core/array（v2-1.5） | `core/array.hpp.dev.md` | `core/array.hpp.api.md` |
| core/flat_map（v2-1.5） | 待补（往后排） | 待补（往后排） |

**文档版本约定**：v1 文档头部标 `v1.0 · 引擎 v1（冻结）`，描述的是冻结版源码；v2 新增/改动的文档标 `v2.0 · 引擎 v2（开发中）`。旧模块文档暂保持 v1.0（其对应代码未变），待各自模块在 v2 真正改动时再升版本。

**约定**：dev 版逐函数写行号/参数/内部步骤/坑/排期，给自己恢复上下文用；api 版只列头文件暴露的东西，给引擎使用者（game 或未来的编辑器）看。源码改动仍需明确说"改/落"才动。
