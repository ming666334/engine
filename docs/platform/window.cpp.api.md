# Window 对外接口（用户侧）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-12-02

> 这份只记录**引擎外部能用的东西**——即 `platform/window.hpp` 的 public 部分和 `Event` 结构。
> 实现原理、消息分发、坑见同目录的 `window.cpp.dev.md`。
> 头文件：`platform/window.hpp`。最后核对：2026-12-02（E1-e2b2b PImpl 改造后）。

---

## 1. 使用前提

1. `#include "platform/window.hpp"`（v2 起**不再包含 windows.h**，只带 geometry / renderer / text 等 C++ 头；Win32 全关在 `window.cpp` 的 `Impl` 里）。
2. 标题用宽字符串（`L"..."`，形参是 `const wchar_t*`；v2 不再从 `window.hpp` 拿 `UNICODE` 宏，`window.cpp` 自己 `#define UNICODE`）。
3. `Window` 内部聚合了两个现成的子系统，public 成员可直接用：`renderer`（画图）、`text`（画字）。
4. 当前游戏跑在**像素坐标模式**（`setPixelMode(true)`），原点左上、y 向下。

---

## 2. 事件结构

```cpp
namespace EventType {
    const int QUIT = 0, KEYDOWN = 1, KEYUP = 2,
              MOUSEBUTTONDOWN = 3, MOUSEBUTTONUP = 4, MOUSEMOTION = 5;
}
struct Event {
    int type = 0;     // EventType::XXX
    int key = 0;      // KEYDOWN/KEYUP: 键码，如 VK_LEFT
    int button = 0;   // 鼠标: 1=左 3=右 2=中
    Vec2 pos;         // 鼠标位置（像素）
};
```

**注意**：滚轮**不产生 Event**，要用 `getWheelDelta()` 单独轮询。

---

## 3. 生命周期接口

### `bool create(int w, int h, const wchar_t* title, int nCmdShow = 1, bool borderless = false)`

创建窗口、OpenGL 上下文、renderer 和 text。成功 true，失败 false（弹窗）。

| 参数 | 说明 |
|---|---|
| `w` / `h` | 窗口宽高（像素）。`borderless=true` 时**被忽略**，改用屏幕分辨率全屏 |
| `title` | 宽字符串标题，如 `L"图灵完备"`；v2 签名从 `LPCWSTR` 改为 `const wchar_t*`（语义等价） |
| `nCmdShow` | 显示方式，默认 `1`（即 Win32 的 `SW_SHOWNORMAL`）；v2 头文件不再 include windows.h，故用字面量。game 侧自己 include windows.h，传 `SW_SHOWNORMAL` 仍是 1，零改动 |
| `borderless` | `true` = 无边框全屏；`false` = 普通带边框窗口 |

**构造/析构（v2 新增，作用 + 参数）**：
- `Window()` — 分配 `Impl` 并绑定回指 `this`。**参数**：无。漏写 → `impl_` 恒为 `nullptr`，首个方法调用即崩。
- `~Window()` — 释放 `Impl`。**参数**：无。GL context 仍由 `WM_DESTROY` 释放（原行为），析构不兜底——若 `create()` 成功后从未收到 `WM_DESTROY` 就析构，context 会泄漏（排期项）。
- 拷贝构造 / 拷贝赋值已 `= delete`：裸 `Impl*` 浅拷贝会 double free。

> 若要改 OpenGL 版本，必须在 `create()` **之前**调 `set_openGL_version()`（默认 3.3）。

### `void pollEvents()`

泵一次 Win32 消息（一帧清空队列），内部会触发 `handleMsg` 把消息转成 Event 存好。**每帧调一次**，放在循环开头。

### `void set_openGL_version(int maj, int min)`

设置上下文版本，默认 3/3。**只在 create 之前有效**。

---

## 4. 每帧驱动

| 接口 | 作用 |
|---|---|
| `void update()` | 调一次你用 `setUpdate` 注入的回调（游戏逻辑） |
| `void draw()` | 调一次你用 `setDraw` 注入的回调（渲染），然后 `SwapBuffers` 交换缓冲 |
| `void setUpdate(std::function<void(Window&)> fn)` | 注入逻辑回调 |
| `void setDraw(std::function<void(Window&)> fn)` | 注入渲染回调 |
| `void updateDeltaTime()` | 计算这一帧的 dt（秒），每帧调一次 |
| `float getDeltaTime() const` | 读 dt。首帧为 0；最大被钳到 0.05 秒（约 20 FPS 下限） |

回调签名都是 `void(Window&)`，通过参数直接访问 `win.renderer` / `win.text` / 输入状态。

---

## 5. 输入接口

### 事件方式（推荐处理一次性动作）

```cpp
void getEvents(std::vector<Event>& out);   // 取走所有事件
```

**调用时请传空 vector**（内部用 swap，传非空的会把旧内容塞回队列，下一帧重复收到）。取回后自己按 `type` 分发。

### 轮询方式（推荐处理持续按键）

| 接口 | 说明 |
|---|---|
| `bool isKeysDown(int vk) const` | 查询某个 VK 键是否按下，如 `win.isKeysDown(VK_LEFT)` |
| `void getMousePos(Vec2& out_pos) const` | 当前鼠标客户区像素位置 |
| `int getWheelDelta()` | 取出这一帧滚轮累计值（上滚 +120 / 下滚 -120），**读走即清零** |

### 坐标转换

```cpp
void pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const;
```

把像素坐标按当前模式转换：pixelMode=true 时原样输出；false 时转成 NDC。日常用像素模式时用不到。

---

## 6. 坐标模式与其他 getter

| 接口 | 说明 |
|---|---|
| `void setPixelMode(bool on)` | **统一开关**：同时设置 Window、renderer、text 三者。当前游戏设为 `true`（像素坐标） |
| `bool isPixelMode() const` | 读当前模式 |
| `int get_width() const` / `get_height() const` | 客户区宽高（像素，窗口变化后自动同步） |

---

## 7. 典型主循环骨架

```cpp
Window win;
win.create(1280, 720, L"图灵完备");
win.setPixelMode(true);
win.setUpdate([](Window& w) {
    float dt = w.getDeltaTime();
    if (w.isKeysDown(VK_LEFT)) { /* ... */ }
});
win.setDraw([](Window& w) {
    w.renderer.fill({0.05f, 0.05f, 0.08f});
    w.renderer.Line2({10,10}, {100,50}, {1,0,0}, 4.0f);
    w.text.draw(...);   // 见 text 模块文档
});

while (running) {
    win.pollEvents();
    std::vector<Event> ev;
    win.getEvents(ev);        // 传空 vector
    for (const auto& e : ev) {
        if (e.type == EventType::QUIT) running = false;
    }
    int wheel = win.getWheelDelta();
    win.updateDeltaTime();
    win.update();
    win.draw();
}
// 关闭窗口时 WM_DESTROY 会自动释放 GL 上下文并入队 QUIT
```
