# tools.cpp 开发详解（实现视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 位置：`engine\utils\tools.cpp` · 1 个函数 · E1-e2b2a 新增。
> 存在理由：`lastErrorString()` 必须调用 `FormatMessageA` / `GetLastError` / `LocalFree` 三个 Win32 API，把它留在公开头会让每个 include `tools.hpp` 的人都被 `windows.h` 污染。拆到 `.cpp` 后，公开头只留无参声明。

---

## 1. 一句话定位

把"读当前线程错误码 → 转成可读字符串"这件**平台私有**的事关在 `.cpp` 里，对公开头只暴露 `std::string lastErrorString()`。这是引擎"公开面不出现 Win32 类型"这条规矩在工具层的落地（e2a 清签名、e2b1 清 FontAtlas 成员、e2b2a 清 tools）。

---

## 2. 逐行拆解 `lastErrorString()`

```cpp
std::string lastErrorString(std::uint32_t errCode) {
    // 默认哨兵 0xFFFFFFFF = 现场取 GetLastError；显式传码用于"紧邻失败 API
    // 先取码、之后再格式化"的场景（如 E3-a 的 RegisterClassExW 失败分支）。
    DWORD code = (errCode == 0xFFFFFFFF) ? GetLastError() : static_cast<DWORD>(errCode);
    char* buf = nullptr;
    FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPSTR)&buf, 0, nullptr);
    std::string ret(buf ? buf : "unknown");
    LocalFree(buf);
    return ret;
}
```

**作用**：把错误码转成系统语言的字符串返回。v2.1 起两种取码方式：默认哨兵现场取 last-error；显式传码用于"先取码、后格式化"。

**参数 `errCode`**：是什么——`std::uint32_t` 错误码（v2.1 新增）；为什么——调用方若需在失败 API 后立刻取码、隔几行再格式化（因为 `LOG_ERROR` 的流操作可能改写 last-error），就要显式传码；传错——传不存在的码得到 `"unknown"` 或无意义文案；传 `0xFFFFFFFF` 触发现场取码（这是哨兵，不是真实错误码）。类型用 `uint32_t` 而非 `DWORD` 是 e2b2a 约束的延续：Win32 类型只许出现在 `.cpp`。

### 2.1 每个 flag / 参数为什么这么传

| 项 | 值 | 为什么 | 传错会怎样 |
|---|---|---|---|
| 第 1 行 `GetLastError()` | 函数首行 | 很多 API 会改写 last-error；必须先存下来 | 若先调 `FormatMessageA` 再取，拿到的就是 FormatMessage 自己的码（多为 0），永远打印"操作成功" |
| `FORMAT_MESSAGE_ALLOCATE_BUFFER` | 置位 | 让系统用 `LocalAlloc` 分配缓冲区，调用方只需 `LocalFree` | 不置位就得自己预估长度、传固定 buffer，短了截断 |
| `FORMAT_MESSAGE_FROM_SYSTEM` | 置位 | 从系统消息表按错误码查文案 | 不置位且不传模块句柄 → 查不到消息 |
| `FORMAT_MESSAGE_IGNORE_INSERTS` | 置位 | 系统消息模板里的 `%1` 占位符原样忽略 | 不置位又没传 insert 参数 → 行为未定义，可能读野指针 |
| `lpSource` | `nullptr` | FROM_SYSTEM 模式下忽略 | 传了无效模块句柄可能被当 FROM_MODULE 处理 |
| `dwMessageId` | `errCode` | 刚存下来的错误码 | 传别的码 → 打印的是另一个错误 |
| `dwLanguageId` | `MAKELANGID(NEUTRAL, DEFAULT)` | 跟随系统 UI 语言（中文机上返回中文） | 传 `0` 会用线程 locale，翻译结果不可控 |
| `lpBuffer` | `(LPSTR)&buf` | ALLOCATE_BUFFER 模式要求传 `char**` 强转成 `LPSTR` | 直接传 `buf`（此时是 nullptr）→ 写入空指针崩溃 |
| `nSize` | `0` | ALLOCATE_BUFFER 模式下忽略 | 传正数也无妨，但会被忽略，易误导读者 |
| `LocalFree(buf)` | 结尾调用 | 释放系统分配的 buffer | 漏掉 → 每次报错泄漏一块内存 |

### 2.2 两个边界

- **`buf == nullptr`**（`FormatMessageA` 失败）→ 返回字符串 `"unknown"`。不抛异常、不崩；调用方永远拿到可打印内容。测试里用这个 fallback 判断"是否真的取到了消息"。
- **`LocalFree(nullptr)` 合法**：MSDN 明确允许，等于 no-op，所以 fallback 分支不用特判。

---

## 3. 调用点约定（重要）

`lastErrorString()` 内部第一行就是 `GetLastError()`，因此**调用点必须紧邻失败的 Win32 API**，中间不能插入任何可能改写 last-error 的调用（含部分 CRT 函数）。现有 8 处调用点全部遵守：

- `platform/window.cpp`：registerClass / createWindow / getDC / setPixelFormat 失败处（4 处）
- `gfx/font.cpp`：`GetGlyphOutlineW`（GGO_METRICS 与 GRAY8_BITMAP）/ `CreateFontIndirectW` / `CreateCompatibleBitmap` 失败处（4 处）

违反的后果：日志里出现"操作成功完成"或无关错误码，排查方向被带偏——这是这类无参封装最典型的坑。

---

## 4. 构建接入

两个构建系统都要把 `utils/tools.cpp` 放进源列表，否则 `lastErrorString` 只有声明没有定义，链接期报 unresolved external：

- `makefile`：`SRCS` 末尾加 `utils/tools.cpp`
- `CMakeLists.txt`：`add_library(engine STATIC ...)` 里加 `utils/tools.cpp`

---

## 5. 测试（tests/tools_test.cpp）

7 项 CTest 中的 `tools_test`：

1. 编译期隔离：`tools.hpp` 之后立刻 `#ifdef _WINDOWS_ #error`——若公开头重新引入 `windows.h`，测试直接编译失败（比运行时断言更早拦住回归）。
2. `lastErrorString()` 非空、非 fallback（用 `SetLastError(ERROR_FILE_NOT_FOUND)` 制造失败码，紧邻调用）。
3–7. `toNDC` 两分支、`rgb`、`snapToGrid` 行为回归。

---

## 6. 排期

| 项 | 说明 | 时机 |
|---|---|---|
| 错误码 fallback 只能打印 "unknown" | 排查时看不到具体码 | v2.1 已缓解：可显式传 `uint32_t` 错误码（E3-a 用此路径）；若要连数值一起打印，另加格式化函数 |
| 非 Windows 平台 | 本函数依赖 Win32；多平台时需在 `.cpp` 内 `#ifdef` 分支返回 `"unsupported"` | 编辑器上 Windows 后再做 |
