# tools.hpp 开发详解（实现视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 位置：`engine\utils\tools.hpp` · 约 39 行 · 三个纯 `inline` 函数 + 一个非内联声明 `lastErrorString(uint32_t)`（实现在 `utils/tools.cpp`）
> 依赖：`<cstdint>`、`<string>`、`geometry.hpp`（间接带入 `math.hpp` 的 `Vec2/Vec3` 与 `<cmath>`）
> v2.1 变更（E3-a 触发）：`lastErrorString()` 加可选参数 `std::uint32_t errCode = 0xFFFFFFFF`。**没有引入 Win32 类型**——用 `uint32_t` 而非 `DWORD`，隔离仍成立。默认哨兵 = 现场取 `GetLastError()`；显式传码给"紧邻失败 API 先存码、之后再格式化"的场景（E3-a 的 `RegisterClassExW` 失败分支）。
> v2.0 变更（E1-e2b2a）：删除 `#include <windows.h>`，公开的 Win32 依赖彻底切断。`lastErrorString()` 的实现拆进 `utils/tools.cpp`。其余三个函数未改。
> 隔离由 `tests/tools_test.cpp` 的编译期 `#ifdef _WINDOWS_ #error` 守住——本头一旦重新引入 `windows.h`，测试直接编译失败。

---

## 1. 一句话定位

一个工具箱命名空间：三个纯 `inline` 函数 `toNDC`（像素→裁剪坐标）、`rgb`（0–255 颜色→0–1 浮点）、`snapToGrid`（坐标吸附网格），加一个平台私有实现的 `lastErrorString(std::uint32_t errCode = 0xFFFFFFFF)`（声明在此、实现在 `tools.cpp`，参数可选）。三个纯函数无状态、就地展开；`lastErrorString()` 是普通外部链接函数，需链接 `libengine.a`。文件末尾还有 3 行注释掉的"将来可能加"函数（clamp / lerp / randf），目前不生效。

**调用方**：`renderer.cpp:92`（`toNDC`）、game 侧的 `circuit.cpp` / `wire.hpp` / `game.cpp`（`rgb`、`snapToGrid`）。是引擎与 game 共享的小工具层。

---

## 2. 逐函数详解

### 2.1 `toNDC(Vec2 pos, int width, int height, bool pixelMode)`（第 9–20 行）

**作用**：把 2D 坐标映射到 NDC（Normalized Device Coordinates，[-1,1] 的裁剪空间）。两个分支：

```cpp
if (pixelMode) {                              // 分支 A：像素坐标系
    out.x = (2.0f / width)  * pos.x - 1.0f;
    out.y = 1.0f - (2.0f / height) * pos.y;   // ← y 翻转
} else {                                      // 分支 B：已归一化的坐标
    float aspect = width / height;
    out.x = pos.x / aspect;                    // 只做宽高比校正
    out.y = pos.y;                             // 不翻转 y
}
```

**分支 A（pixelMode=true）逐项拆**：
- `2/width * x - 1`：x=0 → -1（屏幕左边），x=width → +1（右边）。线性映射。
- `1 - 2/height * y`：y=0 → +1（屏幕上边），y=height → -1（下边）。**减号就是 y 翻转**——因为屏幕 y 向下，NDC y 向上（OpenGL 约定）。
- 分母不检查 0：width/height 为 0 会得到 inf/NaN。

**分支 B（pixelMode=false）**：输入被假定为已经在 [-1,1] 附近、y 向上的坐标，只按宽高比压缩 x 防止圆形拉伸成椭圆。**注意这个分支不翻 y**——两个分支的 y 语义不一致，用错模式画面会上下颠倒。

### 2.2 ⚠️ 关键事实：`toNDC` 在当前渲染链里是"死代码"

这是读这个文件时最需要知道的一点，别被它误导：

- 全仓库只有 **`Renderer::toNDC`（renderer.cpp:91-93）** 调用它，而 `Renderer::toNDC` 本身是一个转发壳：`out = tools::toNDC(pos, width, height, pixelMode)`。
- **renderer 的图元函数（`Line2`/`Rect2`/`Circle2`/`Polygon2`）都不调用 `toNDC`**——它们直接把屏幕像素坐标塞进顶点数组（见 renderer.cpp:105-108, 116, 122-125, 131-139）。
- 真正生效的 y 翻转 + NDC 映射在 **GPU 侧**：`renderer.cpp:64` 的 `projection = ortho2D(0, w, h, 0)`（math.hpp 注释第 45 行也明写 `ortho2D(0,width,height,0) == 原来的 toNDC 映射`）。

**结论**：`tools::toNDC` 和 `Renderer::toNDC` 是历史遗留——曾经 CPU 侧手动转 NDC，后来改用正交投影矩阵，这条链就搁置了，但函数没删。所以：
- 改 `toNDC` 的 y 翻转逻辑**不会影响当前画面**（当前画面靠 `ortho2D`）。
- `Renderer::setPixelMode(on)` 设的 `pixelMode` 标志目前只被这个死链读取，**实际上不起作用**。
- 初次读代码时如果以为"每条线都过了 toNDC"，会完全误解坐标流。

### 2.3 `rgb(uint8_t r, uint8_t g, uint8_t b)`（第 22–24 行）

```cpp
return Vec3(r / 255.f, g / 255.f, b / 255.f);
```

把绘图常用的 0–255 整数颜色转成 GL 着色器要的 0–1 浮点 `Vec3`。`255/255.f = 1.0`，`0/255.f = 0.0`。是 game 侧用得最多的函数——addPrim 定义元件配色（`circuit.cpp:11-17`）、连线颜色（`wire.hpp:23`）、逐图元传色（`circuit.cpp:168-191`）、清屏（`game.cpp:16`）。

无校验：uint8_t 输入天然在 [0,255]，不需要。

### 2.4 `snapToGrid(const Vec2& p, float g)`（第 26–29 行）

```cpp
return Vec2(std::round(p.x / g) * g, std::round(p.y / g) * g);
```

把点吸附到间距为 `g` 的网格：先除以格距 → `round` 取最近整数格 → 乘回去。例：`p=(103, 47), g=20` → `(round(5.15)*20, round(2.35)*20) = (100, 40)`。

game 里的实际用法：`circuit.cpp:95` 鼠标世界坐标 → `snapToGrid(cur, GRID)`，让元件/导线落在整齐的电路网格上。

⚠️ 两个保护缺失：`g == 0` 除零；没 `#include <cmath>`（`std::round` 靠 `geometry.hpp`→`math.hpp` 间接带入 `<cmath>`，换编译器可能断）。

### 2.5 `lastErrorString(std::uint32_t errCode = 0xFFFFFFFF)` —— 唯一的非内联成员

**作用**：把错误码转成系统语言字符串。**参数 `errCode`**：是什么——`uint32_t` 错误码；为什么——v2.1 新增，让"先取码、后格式化"的场景能显式传码（E3-a 的 `RegisterClassExW` 分支）；传错——传了不存在的码会得到该码对应的系统文案或 `"unknown"`，传 `0xFFFFFFFF` 是哨兵，表示现场取 `GetLastError()`。注意类型故意用 `uint32_t` 而非 `DWORD`，公开头零 Win32 类型，隔离测试仍然成立。详见 `tools.cpp.dev.md` 第 2 节。

---

## 3. 问题排期

| 项 | 说明 | 建议时机 |
|---|---|---|
| `toNDC` + `Renderer::toNDC` 死链 | 图元不调用，当前靠 `ortho2D` 翻 y；留着会误导读者 | **v2-0 启动加固**：先文档标注（已做）；删/接回在 v2-2 定 |
| `pixelMode` 标志实际无效 | 只在死链里被读，`setPixelMode` 像买了保险没生效 | **v2-2 命令驱动**：设计渲染配置 schema 时决定保留或清除 |
| `toNDC` 两分支 y 语义不一致 | pixelMode 翻 y、非 pixelMode 不翻 | **v2-2**：若接回这条链，先统一语义 |
| width/height/g 为 0 除零 | 三个函数都无保护 | **v2-0**：加断言或最小夹取 |
| 缺 `<cmath>` 直接依赖 | `std::round` 靠传递包含 | **v2-0**：补 `#include <cmath>`，一行 |
| 注释掉的 clamp/lerp/randf | 占位，未实现 | 触发式：用到再解锁，不提前增加复杂度 |
