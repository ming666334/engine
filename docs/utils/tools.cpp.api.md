# tools.cpp 对外接口（使用者视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 只记录 `tools.cpp` 实现的、经 `tools.hpp` 暴露给用户的内容。内部 Win32 细节见 `tools.cpp.dev.md`。

声明：`utils/tools.hpp`　实现：`utils/tools.cpp`　配套：`tools.hpp.api.md`（工具箱全部接口）、`tools.cpp.dev.md`（实现详解）

---

## 1. `tools::lastErrorString()`

```cpp
#include "tools.hpp"
std::string lastErrorString(std::uint32_t errCode = 0xFFFFFFFF);
```

**作用**：把错误码转成可读字符串返回。引擎日志里 Win32 调用失败后的错误详情全靠它。

**参数 `errCode`（可选）**：是什么——`std::uint32_t` 错误码；默认 `0xFFFFFFFF` 是哨兵，函数内部现场取 `GetLastError()`；为什么要有——失败 API 后若要先做别的调用（如构造日志流）再格式化，last-error 可能已被改写，此时先存码再显式传入；传错——传无关码会打印别的文案误导排查，传 `0xFFFFFFFF` 触发默认现场取码。类型是 `uint32_t` 不是 `DWORD`，公开头不含 Win32 类型。

**返回**：`std::string`，系统语言文案；取不到消息时为 `"unknown"`。

```cpp
// 典型用法：紧邻失败 API，中间不插别的调用
if (!CreateWindowW(...)) {
    LOG_ERROR << "创建窗口失败: " << tools::lastErrorString();
}
```

⚠️ **约束**：不传 `errCode`（默认哨兵）时，必须在失败 API 之后**立刻**调用——内部第一行就是 `GetLastError()`，中间插入别的调用会打印无关错误（最常见"操作成功完成"）。若无法紧邻，就在失败 API 后先 `GetLastError()` 存码，之后显式传入：
```cpp
DWORD code = GetLastError();                  // 紧邻失败 API
LOG_ERROR << "注册失败: " << tools::lastErrorString(code);  // 隔几行也安全
```

---

## 2. 使用者的隔离保证

include `tools.hpp` 不会把 `windows.h` 拖进来——Win32 API 全关在 `tools.cpp` 内部。这层隔离由 `tests/tools_test.cpp` 的编译期检查守住：公开头一旦重新引入 `windows.h`，测试直接编译失败。

因此 `toNDC` / `rgb` / `snapToGrid` / `lastErrorString` 这一组工具函数可在任何 C++17 编译单元里 include，不必关心底层是不是 Windows。
