# tools.hpp 对外接口（使用者视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 这是给**引擎使用者**看的：只列 `tools.hpp` 暴露的东西，不写内部实现。
> 实现细节见 `tools.hpp.dev.md` / `tools.cpp.dev.md`。

---

## 1. 接口一览

```cpp
#include "tools.hpp"   // 提供 namespace tools；不含 windows.h

namespace tools {
    Vec2 toNDC(Vec2 pos, int width, int height, bool pixelMode);
    Vec3 rgb(uint8_t r, uint8_t g, uint8_t b);
    Vec2 snapToGrid(const Vec2& p, float g);
    std::string lastErrorString(std::uint32_t errCode = 0xFFFFFFFF);  // 实现在 tools.cpp，需链接 libengine.a
}
```

include 本头**不会**引入 `windows.h`——编译期隔离检查见 `tests/tools_test.cpp`。

---

## 2. 参数与用法

### 2.1 `tools::rgb(r, g, b)` —— 最常用

| 参数 | 类型 | 说明 |
|---|---|---|
| r, g, b | `uint8_t`（0–255） | 颜色分量 |

返回 `Vec3`（每分量 0.0–1.0），可直接喂给 `Renderer` 的图元函数和 `Text::drawText` 的 color 参数。

```cpp
w.renderer.Line2(a, b, tools::rgb(255, 80, 80), 2.0f);  // 红色连线
w.renderer.fill(tools::rgb(0, 0, 0));                    // 黑色清屏
```

### 2.2 `tools::snapToGrid(p, g)`

| 参数 | 说明 |
|---|---|
| p | 待吸附的点（世界坐标） |
| g | 网格间距（如 game 里的 `GRID`） |

返回吸附到最近网格交点的 `Vec2`。

```cpp
Vec2 world = cam.screenToWorld(mouseScreen);
Vec2 snapped = tools::snapToGrid(world, GRID);
```

⚠️ `g` 必须 > 0（为 0 会除零）。

### 2.3 `tools::toNDC(pos, width, height, pixelMode)`

| 参数 | 说明 |
|---|---|
| pos | 像素模式：屏幕像素坐标；非像素模式：已归一化的坐标 |
| width, height | 视口尺寸（必须 > 0） |
| pixelMode | `true` 做像素→NDC（含 y 翻转）；`false` 只做宽高比校正 |

返回 NDC 坐标（[-1,1]）。

⚠️ **当前版本注意**：这条链在 v1 是历史遗留——renderer 的图元函数不调用它，当前画面的 y 翻转由 `ortho2D` 在 GPU 侧完成。你直接调它仍能得到正确 NDC，但改它的行为不会影响 renderer 的绘制。`pixelMode` 标志目前也不影响 renderer。详见 dev 文档 2.2 节。

### 2.4 `tools::lastErrorString()`（v2 新增）

**作用**：错误码 → 可读字符串。**参数 `errCode`**（可选）：是什么——`std::uint32_t` 错误码；默认值 `0xFFFFFFFF` 是哨兵，表示函数内部现场取 `GetLastError()`；为什么要有——"紧邻失败 API 先存码、隔几行再格式化"的场景（如 E3-a 的 `RegisterClassExW`）需要显式传码，否则 last-error 已被中间调用改写；传错——传无关错误码会打印别的系统文案，排查时误导。类型是 `uint32_t` 不是 `DWORD`，公开头不引入 Win32 类型。返回 `std::string`，取不到时为 `"unknown"`。

⚠️ 必须在失败 Win32 API 之后**立刻**调用（函数第一行就是 `GetLastError()`，中间插别的调用会读到无关错误）。完整参数表与两个边界见 `tools.cpp.api.md`。
