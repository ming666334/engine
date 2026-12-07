# window.cpp 实现详解（开发者用）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-12-02

> **这份是给你自己（引擎维护者）看的**：逐函数记录它怎么工作、为什么这么写、有哪些坑。  
> 想查"我该调哪个接口"，看同目录的 `window.cpp.api.md`。  
> 对应源码：`platform/window.cpp`（约 325 行）、`platform/window.hpp`（60 行）。最后核对：2026-12-02（E1-e2b2b PImpl 改造后）。  
> 前置知识：`gl.cpp.dev.md`（上下文创建）、`renderer.cpp.dev.md`（fill / setSize）。

> **v2.0 变更（E1-e2b2b）**：`window.hpp` 去掉 `#include <windows.h>`，Win32 状态与回调全搬进 `window.cpp` 里的 `struct Window::Impl`；公开头只剩 `Impl*` + `Renderer`/`Text` 两个 public 成员 + 纯 C++ 签名。旧的逐行号描述若与现源码不符，以源码为准（整体行数因 PImpl 增加约 70 行）。



---

## 0. 文件总览

| 项    | 内容                                                                                                  |
| ---- | --------------------------------------------------------------------------------------------------- |
| 职责   | Win32 窗口 + WGL 上下文 + 事件循环 + 主循环驱动（回调注入）                                                             |
| 关键设计 | **v2：静态 `Impl::WndProc` → `GWLP_USERDATA` 拿回 `Window*` → `self->impl_->handleMsg` 分发到事件队列**；Impl 持 `owner` 回指够到 public 的 renderer/text/draw |
| 依赖   | `gl.hpp`（`set_pixel_format` / `create_context_attribsARB`）、`renderer.hpp`、`text.hpp`、`geometry.hpp` |
| 谁调用它 | `main()` / game 层：create → setDraw/setUpdate → 循环调 pollEvents/update/draw                           |
| 符号规模 | v2：17 个 Window 方法 + 3 个 Impl 方法（WndProc / handleMsg / get_width_and_height）+ 构造/析构 + 4 个已挪进 .cpp 的 getter |
| 状态   | v2 开发中（e2b2b PImpl 已落地）                                                                              |

**一句话**：这个文件把 Win32 的窗口消息变成引擎自己的 `Event` 队列，把 GL 上下文、Renderer、Text 三者的初始化顺序串起来，并通过 `std::function` 回调把"每帧做什么"交给上层注入。

### 0.1 E1-e2b2b：PImpl 改造（v2 核心变更）

**问题**：`window.hpp` 的 `#include <windows.h>` 让每个 include 它的文件都被 Win32 污染。要清掉它，头里就不能出现 `HWND/HDC/HGLRC`、`WndProc` 的 `LRESULT/CALLBACK/WPARAM/LPARAM` 签名、`SW_SHOWNORMAL` 默认值、`#define UNICODE`。

**做法**（`struct Window::Impl` 定义在 `window.cpp:7-29`）：
- 头里只留 `struct Impl; Impl* impl_ = nullptr;`，加上必须公开的 `Renderer renderer; Text text;`（game 侧 14 处 `w.renderer.xxx` 直接访问，不能搬）。
- 所有 Win32 句柄 + 状态（`keys/eventQueue/m_pos/wheelAccum/dt/...`）搬进 Impl；`Window` 的 17 个方法变成转发壳，成员访问加 `impl_->`。
- `WndProc` / `handleMsg` / `get_width_and_height` 归属改成 `Window::Impl::`，签名里的 Win32 类型全关在 `.cpp`。
- **回指**：`Impl::owner` 存 `Window*`，供 `handleMsg` 够到 `owner->draw()` / `owner->renderer` / `owner->text`。
- `#define UNICODE/_UNICODE` 挪到 `window.cpp:1-2`（必须在最顶部：window.hpp→renderer.hpp→gl.hpp→GL/gl.h→windows.h，晚一步就编成 A 版）。
- `create` 默认 `nCmdShow` 从 `SW_SHOWNORMAL` 改成字面量 `1`（值相同）。
- 4 个 getter（`isPixelMode/getDeltaTime/get_width/get_height`）从头文件 inline 挪进 `.cpp`——`Impl` 在头文件里不完整，inline 访问 `impl_->xxx` 编译不过。

**隔离检查注意**：不能用 `#ifdef _WINDOWS_ #error`（e2b2a 的 tools 测试那招）——`window.hpp → renderer.hpp → gl.hpp → GL/gl.h → windows.h` 是系统头行为，删了 window.hpp 自己的 include 也仍会定义 `_WINDOWS_`。判据改为文本扫描：`window.hpp` 里 `HWND|HDC|HGLRC|LRESULT|CALLBACK|WPARAM|LPARAM|SW_SHOWNORMAL|windows.h|#define UNICODE|UINT|DWORD` 命中数 = 0。

**踩坑（本轮实测）**：漏给 4 个 getter 写 `.cpp` 实现——engine 静态库能编过（库内没人调它们，链接期才查符号），game 侧链接报 4 个 `undefined reference`。以后改 inline→声明，必须立刻补实现并跑依赖方回归。

---

## 1. 三个必须先懂的机制

### 1.1 静态回调怎么拿回 C++ 对象（`Impl::WndProc`，约第 153–164 行）

Win32 的窗口过程必须是 **static/C 函数指针**，拿不到 `this`。解法（v2 多了一层 `impl_`）：

1. `create()` 里 `CreateWindow(..., (LPVOID)this)` —— 把 this 塞进创建参数（v2 不变）。
2. `WM_CREATE` 时从 `CREATESTRUCT::lpCreateParams` 取出 `Window*`，用 `SetWindowLongPtr(hwnd, GWLP_USERDATA, ...)` 存在窗口的 user data 里。
3. 之后每条消息都 `GetWindowLongPtr(hwnd, GWLP_USERDATA)` 拿回 `self`，转调 `self->impl_->handleMsg(...)`（v2 多一层 `impl_->`）。
4. `Impl::handleMsg` 返回 `true` = 已处理；`false` → `DefWindowProc` 兜底（系统默认行为）。
5. v2 新增回指：`Impl::owner` 让 `handleMsg` 在 `WM_PAINT` / `WM_SIZE` 里够到 `owner->draw()` / `owner->renderer` / `owner->text`。

### 1.2 事件是"队列"不是"回调"（`getEvents`，第 4–6 行）

`handleMsg` 把消息转成 `Event` push 进 `eventQueue`，上层每帧用 `getEvents(out)` 一次性取走。好处：引擎逻辑与 Win32 消息泵解耦；坏处：事件是**帧末批量**处理，不是即时。

> `getEvents` 用的是 **swap**，会把 `out` 原来的内容塞进 `eventQueue`（下一帧又发一遍）。所以调用时请传**空 vector**；这是 v2-0 要修的坑。

### 1.3 双缓冲与回调注入

`draw()` = 调一次 `userDraw(*this)` + `SwapBuffers(hdc)`。`update()` = 调一次 `userUpdate(*this)`。上层用 `setDraw`/`setUpdate` 注入 lambda，窗口类本身不知道游戏逻辑。

---

## 2. 逐函数详解

### 2.1 `getEvents(std::vector<Event>& out)`（第 4–6 行）

把内部队列整体 `swap` 给 `out`。**注意传空 vector**（见 1.2）。

### 2.2 `getMousePos(Vec2& out_p_pos) const`（第 8–10 行）

输出当前鼠标客户区像素位置到 `m_pos`（由 `WM_MOUSEMOVE` 更新）。

### 2.3 `pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const`（第 12–20 行）

按当前模式转换坐标：

- `pixelMode == true`：`out_pos = p_pos`（原样，绘制函数期待像素）。
- `false`：转 NDC。`x = ((2*x/width) - 1) * aspect`，`y = 1 - 2*y/height`（y 翻转：像素向下 → NDC 向上）。

**坑**：x 乘了 `aspect = width/height`，意味着 x 范围是 `[-aspect, +aspect]`。这是给"非等比投影"准备的，但和 `Renderer::setSize` 用的 `ortho2D(0,w,h,0)` 采取的像素坐标系**不完全是同一套转换**——`Renderer::toNDC` 走的是 `tools::toNDC`。当前 pixelMode=true，这条 NDC 分支实际没被游戏用到（v2 切换模式时要核对一致性）。

### 2.4 `updateDeltaTime()`（第 22–34 行）

用 `high_resolution_clock` 算帧间隔 `dt`（秒）：

1. 第一帧：`_hasLastTime == false` → 记下 `_lastTime`，`dt = 0`。
2. 之后：`dt = duration<float>(now - _lastTime).count()`，更新 `_lastTime`。
3. **`dt > 0.05f` 时钳到 0.05**（即最低按 20 FPS 算）——防止切后台再回来时 dt 巨大导致物理/动画爆炸。

上层每帧调一次，用 `getDeltaTime()` 读。

### 2.5 `Window::create(int w, int h, LPCWSTR title, int nCmdShow, bool borderless)`（第 36–90 行，公开）

**整个初始化顺序都在这里**，是理解引擎启动的主线：

1. 注册窗口类 `WNDCLASS`：`CS_OWNDC`（独占 DC，所以 hdc 可以在整个生命周期复用）、箭头光标、`WndProc` 回调。
2. 窗口样式二选一：
   - `borderless = true`：宽高改用屏幕真实分辨率 `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`，样式 `WS_POPUP`，位置 (0,0)，强制 `SW_SHOW` → **全屏无边框**。
   - `false`：`WS_OVERLAPPEDWINDOW`，普通窗口。
3. `CreateWindow(..., (LPVOID)this)` 创建窗口，失败弹窗并返回 false。
4. `hdc = GetDC(hwnd)` → `set_pixel_format(hdc)` → `create_context_attribsARB(hdc, ctxMajor, ctxMinor)`（GL 上下文就绪）。
5. `renderer.init(3,3)` → `text.init(3,3)`（编译着色器 + 生成字体图集资源）。
6. `ShowWindow` + `UpdateWindow`。
7. **关键顺序**：第 79–82 行注释明确——必须在 ShowWindow/UpdateWindow **之后**才用 `GetClientRect` 取客户区尺寸。否则窗口未完成布局，拿到的 height 可能是 0，导致 `text.setSize` 拿到错值、文字被 `toNDC` 推到屏外。这是个踩过坑才写下的注释，别挪顺序。
8. `renderer.setSize` / `setPixelMode` / `text.setSize` / `text.setPixelMode` / `glViewport(0,0,width,height)` 全部同步到实际客户区尺寸。

**坑**：`RegisterClass` 的返回值没检查（重复注册会失败，但通常不影响已有类）；`hdc` 没有 `ReleaseDC`（`CS_OWNDC` 下窗口销毁时系统会回收，但显式释放更稳妥）。

### 2.6 `pollEvents()` —— 消息泵：把系统队列抽干（第 92–98 行）

```cpp
void Window::pollEvents() {
    MSG msg{};
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}
```

**消息从哪来**：用户按键 / 点鼠标 → Windows 把原始输入包装成 `MSG` 放进**线程消息队列**（每个建了窗口的线程都有一个）。`MSG` 的关键字段：

| 字段 | 含义 | 本引擎用法 |
|---|---|---|
| `hwnd` | 消息发给哪个窗口 | `DispatchMessage` 靠它找到对应的 `WndProc` |
| `message` | 消息类型，如 `WM_KEYDOWN` | 决定 `handleMsg` 走哪个 `case` |
| `wParam` / `lParam` | 两个"通用行李箱"，不同消息装不同东西 | 见 2.7A 解包表 |
| `time` / `pt` | 时间戳 / 光标屏幕坐标 | 未用 |

**逐句拆解**：

1. `MSG msg{}` —— 零初始化的局部变量，每轮被 `PeekMessage` 覆盖。
2. `PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)`：
   - 参数 2/3/4 = `NULL, 0, 0`：不过滤窗口、不过滤消息号，**这个线程的所有消息都抓**。
   - `PM_REMOVE` = 取出即从队列删除；不传就只"看"不删，同一条会被处理无数次。
   - **返回 bool，队列空时立刻返回 false、不阻塞**。这是 `PeekMessage` 和 `GetMessage` 的根本区别：`GetMessage` 队列空会让线程睡眠等待（传统阻塞式主循环），`PeekMessage` 适合游戏——"有消息就处理，没消息就继续渲染"。
3. `TranslateMessage(&msg)`：把按键消息翻译成字符消息（如 `WM_KEYDOWN` → `WM_CHAR`），**投递回队列尾部**。本引擎的 `handleMsg` 没有 `WM_CHAR` 分支，所以这句当前没有直接作用，但它是 Win32 标准流程，将来要输入文本时不用改这里。副作用：队列里可能多出新消息，`while` 会多跑几轮。
4. `DispatchMessage(&msg)`：**全链条最关键的一步**。系统根据 `msg.hwnd` 找到那个窗口注册的 `WndProc`，**同步调用**它，等返回后才继续循环。所以不是"我们手动调 WndProc"，而是**操作系统回调我们**。调用链：`pollEvents → DispatchMessage → WndProc → handleMsg → eventQueue.push_back`。
5. `while`：一帧把队列抽干。响应及时；代价是某帧若产生海量消息（比如狂拖窗口），这一帧会全处理完才往下走。

**它不做什么**：不构造 Event、不清 `eventQueue`、不碰滚轮累计值——这些都在下游发生。可以说 `pollEvents` 只负责把消息从系统队列搬到 `WndProc`。

---

### 2.7 `Window::WndProc(...)` —— 静态回调：Win32 通往 C++ 对象的桥（第 100–111 行，static）

```cpp
LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wP, LPARAM lP) {
    Window* self = nullptr;
    if (msg == WM_CREATE) {
        CREATESTRUCT* cs = (CREATESTRUCT*)lP;
        self = (Window*)cs->lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    } else {
        self = (Window*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }
    if (self && self->handleMsg(msg, wP, lP)) return 0;
    return DefWindowProc(hwnd, msg, wP, lP);
}
```

**为什么必须是 static**（C++ 写 Win32 的第一个坎）：
`WNDPROC` 类型是 `LRESULT (CALLBACK*)(HWND, UINT, WPARAM, LPARAM)`——一个 C 风格函数指针。而**非静态成员函数隐含一个 `this` 参数**，实际签名是 `LRESULT (Window::*)(Window*, HWND, ...)`，类型对不上，没法赋给 `wc.lpfnWndProc`。所以窗口过程只能是 static（或自由函数）。

但 static 没有 `this`，怎么访问 `renderer` / `eventQueue` 这些成员？靠"把 this 藏进窗口，用时取回来"——**两次存款、一次取款**：

**第一次存款（create 第 60 行）**：
```cpp
CreateWindow(TEXT("EngineWindow"), title, style, x, y, w, h,
             NULL, NULL, GetModuleHandle(NULL), (LPVOID)this);   // ← 最后一个参数 lpParam
```
这个 `this` 会原封不动地出现在随后发出的 `WM_CREATE` 消息里：`lP` 指向一个 `CREATESTRUCT`，其 `lpCreateParams` 就是它。注意 `CreateWindow` 内部会**同步**发出 `WM_CREATE`，此时 WndProc 已经被调用——所以"第一次取款"就发生在这一刻。

**第二次存款（第 103–105 行，WM_CREATE 分支）**：
```cpp
CREATESTRUCT* cs = (CREATESTRUCT*)lP;                    // lP → CREATESTRUCT
self = (Window*)cs->lpCreateParams;                       // 取回第一次存的 this
SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);    // 存进窗口的 user data 槽
```
为什么还要再存一次？因为 `WM_CREATE` **只来一次**，而之后每条消息都得拿到 `this`。`GWLP_USERDATA` 是 Win32 给每个窗口预留的一个指针大小的"私人存储格"，专门干这事。

**取款（第 107 行，其他消息）**：
```cpp
self = (Window*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
```
后续每条消息都从这里拿回 `self`，下面的 `self->handleMsg(...)` 才能访问成员。

**返回值语义（第 109–110 行）**：
- `handleMsg` 返回 **true** = 引擎自己处理了 → `WndProc` 返回 0 **吞掉消息**，系统不再插手。
- 返回 **false**（或 self 为空）→ `DefWindowProc` 兜底，让系统执行默认行为（标题栏拖动、最小化、关闭按钮的实际销毁动作等）。

**容易混淆的点**：`WndProc` 是在 `DispatchMessage` **内部被同步调用**的。所以 `pollEvents` 的 `while` 每循环一次，就把一条消息完整地走完 `WndProc → handleMsg → 入队`；`eventQueue` 是在**这一刻**被填的，不是等到 `getEvents()` 才填。`getEvents()` 只是把已经填好的队列取走。

---

### 2.7A 参数解包速查：`WPARAM` / `LPARAM` 里到底装了什么

Win32 把 `wParam` / `lParam` 当通用行李箱：**同一个字段在不同消息里含义完全不同**。这是读 `handleMsg` 时最容易卡的地方。（x64 上两者都是 64 位，但多数消息只用低 32 位。）

| 消息 | `wP` (WPARAM) | `lP` (LPARAM) | 代码怎么拆 | 转成 Event |
|---|---|---|---|---|
| `WM_KEYDOWN` / `UP` | 低 8 位 = 虚拟键码 `VK_*` | 位 0–15 重复次数、16–23 扫描码、24 扩展标志、30 先前状态 | 直接用 `(int)wP` | `KEYDOWN/UP`，`key=VK` |
| `WM_SYSKEYDOWN` / `UP` | 同上，但来自 Alt / 系统键 | 同上，位 29 是 Alt 标志 | 同上，**转发**成普通按键 | 同上 |
| `WM_MOUSEMOVE` | 低 8 位 = 鼠标键状态 | 低 16 位 = x，高 16 位 = y（**客户区**像素） | `LOWORD(lP)` / `HIWORD(lP)`，`(int)(short)` 保符号 | `MOUSEMOTION`，`pos=(x,y)` |
| `WM_LBUTTONDOWN/UP` | 低 8 位 = 左键按下标志 | 同上 | 坐标取 `lP`，`button` **硬编码 1** | `MOUSEBUTTONDOWN/UP`，`button=1` |
| `WM_RBUTTONDOWN/UP` | 同上 | 同上 | `button` 硬编码 **3** | 同上，`button=3` |
| `WM_MBUTTONDOWN/UP` | 同上 | 同上 | `button` 硬编码 **2** | 同上，`button=2` |
| `WM_MOUSEWHEEL` | **高 16 位** = 滚轮增量（±120），低 16 位 = 按键标志 | x/y 是**屏幕坐标**（不是客户区） | `GET_WHEEL_DELTA_WPARAM(wP)` | **无 Event**，累加 `wheelAccum` |
| `WM_SIZE` | 新窗口状态（最大化/最小化等） | 低 16 位 = 新宽，高 16 位 = 新高 | `LOWORD(lP)` / `HIWORD(lP)` | **无 Event**，直接 `setSize` |
| `WM_DESTROY` / `WM_PAINT` / `WM_KILLFOCUS` | 未使用 | 未使用 | — | 仅 `WM_DESTROY` 入队 `QUIT` |

**三个必须记住的细节**：

1. **坐标单位**：鼠标消息的 x/y 是**客户区像素**（内容区左上角为原点，y 向下），正好和 `pixelMode=true` 的渲染坐标一致，所以 `m_pos` 直接给游戏用、不用转换。`WM_MOUSEWHEEL` 的 `lP` 是例外（屏幕坐标），但本引擎没用它，只从 `wP` 取滚轮增量。
2. **滚轮的 120 是什么**：Windows 定义一个"滚轮格" = 120，上滚 +120、下滚 -120。`wheelAccum` 累加它，`getWheelDelta()` 读出后清零；上层可以按 `delta / 120` 算滚了几格。
3. **键盘为什么能直接 `(int)wP`**：虚拟键码（如 `VK_LEFT` = 0x25 = 37）放在 WPARAM 低字节、小于 256，所以 `keys[wP]` 能直接当数组下标——这也正是"越界检测不严谨"的来源（见第 4 节）。

**一条消息的完整旅程（例子：玩家点了一下左键，客户区坐标 (200, 150)）**：

```
① 硬件 → OS：鼠标按下，系统生成 MSG{message=WM_LBUTTONDOWN,
                                    wP=0x0001,          ← 左键标志
                                    lP=0x009600C8}      ← 高16位=150(y), 低16位=200(x)
                                    投递到窗口线程消息队列
② pollEvents：PeekMessage 取出（PM_REMOVE 删除）→ TranslateMessage（非字符消息，原样）
              → DispatchMessage → 系统按 msg.hwnd 找到 WndProc，同步调用
③ WndProc：msg != WM_CREATE → GetWindowLongPtr(GWLP_USERDATA) 拿回 self
           → self->handleMsg(WM_LBUTTONDOWN, 0x0001, 0x009600C8)
④ handleMsg：case WM_LBUTTONDOWN:
              keys[0x0001] = true;                       // 状态线：记录"左键按着"
              eventQueue.push_back({MOUSEBUTTONDOWN, 0, 1, Vec2(200,150)});  // 事件线
              return true;                              // 吞掉消息
⑤ 回到 WndProc：return 0 → 回到 DispatchMessage → 回到 pollEvents 的 while
⑥ 同帧稍后：上层 win.getEvents(ev) 用 swap 一次性取走这条 Event 并处理
⑦ 松开左键：同样流程产生 WM_LBUTTONUP → Event{MOUSEBUTTONUP, 0, 1, pos}
```

这个例子揭示了一个关键设计：**状态**（`keys[]`）和**事件**（`eventQueue`）是两条并行更新的线——问"现在按着没"用 `isKeysDown()`，问"刚刚发生了什么"用 `getEvents()`。

---

### 2.8 `Window::handleMsg(UINT msg, WPARAM wP, LPARAM lP)`（第 113–209 行）

**整个消息分发中心**。2.7A 的表讲"参数怎么拆"，这张表讲"每条消息做了什么动作、入不入队"——配合看。按消息类型：

| 消息                                      | 行为                                                                                                       | 入队事件                                |
| --------------------------------------- | -------------------------------------------------------------------------------------------------------- | ----------------------------------- |
| `WM_DESTROY`                            | **`wglMakeCurrent(NULL,NULL)` + `wglDeleteContext(hglrc)` + 置 NULL**                                     | `QUIT`                              |
| `WM_PAINT`                              | 调 `draw()`（→userDraw + SwapBuffers）→ `ValidateRect` 告诉系统不用再重绘                                            | —                                   |
| `WM_SIZE`                               | 取 LOWORD/HIWORD 为新宽高；有效则 `glViewport` + `renderer.setSize` + `text.setSize`；最后 `get_width_and_height` 重读 | —                                   |
| `WM_KEYDOWN` / `WM_KEYUP`               | 更新 `keys[wP]`，入队                                                                                         | `KEYDOWN` / `KEYUP`                 |
| `WM_SYSKEYDOWN` / `WM_SYSKEYUP`         | **Alt 等系统键转发成普通 KEYDOWN/KEYUP**，让游戏能收到 Alt                                                               | `KEYDOWN` / `KEYUP`                 |
| `WM_MOUSEMOVE`                          | 更新 `m_pos`（客户区像素，y 向下）                                                                                   | `MOUSEMOTION`                       |
| `WM_LBUTTONDOWN/UP`、`RBUTTON`、`MBUTTON` | 更新 keys，入队，button = 1左/3右/2中                                                                             | `MOUSEBUTTONDOWN` / `MOUSEBUTTONUP` |
| `WM_MOUSEWHEEL`                         | `wheelAccum += GET_WHEEL_DELTA_WPARAM(wP)`（上滚 +120 / 下滚 -120）                                            | —                                   |
| `WM_KILLFOCUS`                          | **清空全部 keys + m_pos 归零**，防止失焦后"卡键"                                                                       | —                                   |
| 其他                                      | 返回 false → `DefWindowProc`                                                                               | —                                   |

**三个要注意的点**：

1. **上下文销毁就在这里**（`WM_DESTROY` 分支）——`gl.cpp.dev.md` 里"无上下文销毁"的说法指的是 **gl.cpp 这个文件本身只建不删**，销毁由本文件完成，不是漏了。
2. `WM_KILLFOCUS` 只清了 keys 状态，**没有入队 KEYUP 事件**；如果上层依赖事件而非 `isKeysDown` 轮询，失焦后状态可能不同步（v2-0 修）。
3. 所有键盘分支写 `keys[wP]` 前只判断 `< 256`，没判负数（`WPARAM` 转 int 可能为负）——理论上的越界（v2-0 修）。

### 2.9 `getWheelDelta()`（第 211–215 行）

返回累计滚轮值并**立即清零**（边沿触发/消费式读取）。上层每帧调一次拿到"这一帧滚了多少"。

### 2.10 `get_width_and_height(HWND hwnd)`（private，第 217–222 行）

`GetClientRect` 读客户区 RECT，把 `width=rc.right`、`height=rc.bottom` 写进成员。经常在尺寸变化后调用以同步真实尺寸。

### 2.11 `setDraw(std::function<void(Window&)> fn)`（第 224–226 行）/ `setUpdate(...)`（第 228–230 行）

注入每帧回调。存进 `userDraw` / `userUpdate` 成员，由 `draw()` / `update()` 调用。

### 2.12 `draw()` / `update()`（第 232–239 行）

```cpp
draw()   { if (userDraw) userDraw(*this); SwapBuffers(hdc); }   // 每帧渲染 + 交换缓冲
update() { if (userUpdate) userUpdate(*this); }                 // 每帧逻辑
```

`draw()` 内部**无条件 `SwapBuffers`**，即使没设 userDraw 也会交换（空帧）。

### 2.13 `isKeysDown(int vk) const`（第 241–244 行）

|                                                        |   |                                                                              |
| ------------------------------------------------------ | - | ---------------------------------------------------------------------------- |
| 查 `keys[vk]`，VK 键码（如 `VK_LEFT`）。**bug**：判断写的是 \`vk < 0 |   | vk > 256`，但 `keys`数组是`[256]`，合法下标 0–255；`vk == 256`会越界。应改成`>= 256\`（v2-0 修）。 |

### 2.14 `set_openGL_version(int maj, int min)`（第 246–249 行）

设置 `ctxMajor/ctxMinor`，默认 3/3。**必须在 `create()` 之前调用**，否则上下文已建好了改不动。

### 2.15 `setPixelMode(bool on)`（第 251–255 行）

设置自己的 `pixelMode`，并**同时转发给 renderer 和 text**——它是三者坐标模式的统一开关。别直接改 renderer/text 的，会不一致。

### 2.16 头文件内联 getter（window.hpp）

`isPixelMode()`、`getDeltaTime()`、`get_width()`、`get_height()` —— 简单返回对应成员，无逻辑。

---

## 3. 一帧的完整驱动链（把三个文件串起来）

```
main / game loop:
  Window win;
  win.set_openGL_version(3,3);      // 可选
  win.create(1280, 720, L"图灵完备", SW_SHOWNORMAL, false);
     └─ set_pixel_format → create_context_attribsARB → renderer.init → text.init
        → ShowWindow → GetClientRect → setSize ×2 → glViewport

  win.setPixelMode(true);           // 统一开关，转发给 renderer/text
  win.setUpdate([](Window& w){ ... });   // 游戏逻辑
  win.setDraw([](Window& w){ ... });     // 调用 w.renderer.Line2(...)

  while (running) {
      win.pollEvents();             // 泵消息 → handleMsg → 填 eventQueue
      std::vector<Event> ev;
      win.getEvents(ev);            // 取走事件（传空 vector！）
      for (auto& e : ev) { ... }    // 上层处理
      win.getWheelDelta();          // 消费滚轮
      win.updateDeltaTime();        // 算 dt
      win.update();                 // userUpdate 回调
      win.draw();                   // userDraw 回调 + SwapBuffers
  }

  关闭窗口 → WM_DESTROY → 释放 GL 上下文 + 入队 QUIT
```

---

## 4. 发现的问题与修复排期

> **排期前提**：v1 冻结，只熟悉代码 + 补文档，**不改代码**。阶段代号见 `gl.cpp.dev.md` 第 5 节。

| 项                                         | 位置 / 现象                            | 影响             | 建议时机                                          |
| ----------------------------------------- | ---------------------------------- | -------------- | --------------------------------------------- |
| `getEvents` 用 swap                        | 传非空 `out` 会把旧内容塞回队列                | 下一帧重复收到旧事件     | **v2-0 启动加固**：文档约定传空 vector，代码改成 clear/insert |
| `isKeysDown` 越界                           | `vk > 256` 应为 `>= 256`             | `vk==256` 数组越界 | **v2-0 启动加固**：一行修                             |
| `handleMsg` 键盘分支                          | 只判 `< 256` 没判负数                    | 理论越界           | **v2-0**：同上批量修                                |
| `WM_KILLFOCUS` 不发 KEYUP                   | 只清 keys 与 m_pos                    | 依赖事件的上层状态不同步   | **v2-0**：补发 KEYUP 或直接规定用 isKeysDown           |
| `WM_PAINT` 直接调 draw                       | 与主循环的 draw 可能重复交换缓冲                | 潜在重复渲染         | **v2-2 命令驱动**：理顺"谁触发绘制"                       |
| 滚轮不入 eventQueue                           | 只能 `getWheelDelta()` 轮询            | 事件模型不统一        | **v2-2**：Cmd/Event schema 设计时统一               |
| `hdc` 无 `ReleaseDC` / `RegisterClass` 无检查 | 资源与错误路径                            | 单窗口下影响小        | **v2-2**：资源销毁复核（上下文销毁已在 WM_DESTROY 做了）        |
| `pixelToCurrent` 的 aspect 分支              | x 乘 aspect，与 renderer 的 toNDC 不是一套 | 切 NDC 模式时可能错位  | **触发式**：真要关掉 pixelMode 时再核对                   |
