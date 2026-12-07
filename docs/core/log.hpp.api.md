# log.hpp 对外接口（使用者视角）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 这是给**引擎使用者**（game 层或未来其他上层）看的：只列 `log.hpp` 暴露的东西，不写内部实现。
> 实现细节见 `log.hpp.dev.md`。

---

## 1. 接口一览

```cpp
#include "log.hpp"   // 提供 namespace log_module + 5 个 LOG_XXX 宏

namespace log_module {
    enum class Level { Debug, Info, Warn, Error, Fatal };

    bool init(const char* filePath, Level minLevel);
    void shutdown();
    std::string wideToUtf8(const wchar_t* s);   // 宽字符串 → UTF-8（内部用，一般不必直接调）

    class Log {
    public:
        Log(const char* file, int line, Level lv);
        ~Log();
        template<typename T> Log& operator<<(const T& v);
        Log(const Log&) = delete;
        Log& operator=(const Log&) = delete;
    };
}

#define LOG_DEBUG  log_module::Log(__FILE__, __LINE__, log_module::Level::Debug)
#define LOG_INFO   ...
#define LOG_WARN   ...
#define LOG_ERROR  ...
#define LOG_FATAL  ...
```

---

## 2. 初始化与关闭

### 2.1 `init(filePath, minLevel)`

| 参数 | 说明 |
|---|---|
| filePath | 输出文件路径，如 `"engine.log"`；以**追加模式** `fopen(path, "a")` 打开 |
| minLevel | 最低输出等级，低于它的日志被丢弃。通常传 `Level::Debug` 全收 |

返回 `bool`：文件打不开返回 `false`（此时会用 `OutputDebugStringA` 报一句，不弹窗）。

**调用时机**：必须是程序**第一条**语句，早于窗口/GL 初始化——否则早期错误无处记录。

```cpp
int main() {
    if (!log_module::init("engine.log", log_module::Level::Debug)) {
        MessageBoxA(NULL, "无法打开日志文件 engine.log", "错误", MB_OK | MB_ICONERROR);
        return 1;
    }
    try {
        Game g;
        g.run();
    } catch (const std::exception& e) {
        LOG_FATAL << e.what();
    } catch (...) {
        LOG_FATAL << "Unknown fatal error";
    }
    log_module::shutdown();   // 关闭前会写一条 INFO "日志系统关闭"
    return 0;
}
```

### 2.2 `shutdown()`

关闭 `FILE*`。**调用后所有 `LOG_XXX` 都失效**（`g_file` 置空），所以只能放在程序收尾。

---

## 3. 怎么打日志

### 3.1 五个宏对应五个等级

按严重程度递增：`LOG_DEBUG` < `LOG_INFO` < `LOG_WARN` < `LOG_ERROR` < `LOG_FATAL`。

等级字符串在日志里显示为大写 `DEBUG/INFO/WARN/ERROR/FATAL`。

### 3.2 像 cout 一样用

```cpp
LOG_ERROR << "着色器编译失败: " << buf;
LOG_WARN  << "无法获取码点 " << std::hex << cp << std::dec << " 的字形";
LOG_INFO  << "Shader 编译链接成功: " << vertexSrc.size() << " bytes";
LOG_FATAL << "fatal: " << e.what();
```

任何 `operator<<` 能输出到 `std::ostringstream` 的类型都能拼（int / float / `const char*` / `std::string` / 流操纵器）。

**宽字符串也支持**：`LPCWSTR`（`const wchar_t*`）、宽字符串字面量 `L"..."`、`std::wstring` 都自动走 UTF-8 转换，日志里出文字而非地址。直接写即可：

```cpp
LOG_INFO << "字体: " << name;   // name 是 LPCWSTR，输出 Microsoft YaHei
```

内部靠 `operator<<` 里的 `if constexpr` 分流完成，调用方无需手动转码。

### 3.3 输出格式

```
2026-11-29 01:16:36.555 [ERROR] > [app/main.cpp:11] | log test: int=42 str=ok
└──────── 时间戳 ────────┘  └等级┘  └─ 文件:行号 ─┘  └─ 你 << 的内容 ─┘
```

文件/行号由 `__FILE__` / `__LINE__` 在**宏调用点**展开，所以永远指向你写 `LOG_XXX` 的那一行。

### 3.4 等级过滤

`init` 传 `Level::Warn` 时，只有 Warn/Error/Fatal 会落盘，Debug/Info 被丢弃。被丢弃的日志其 `operator<<` 直接返回，`oss_` 不拼接——**零输出开销**（除了构造一个空对象）。

---

## 4. 注意事项

- **一条日志一行**：正文里别写 `\n`，否则破坏一日志一行的格式。
- **不要在 `shutdown()` 之后打日志**：`g_file` 已置空。
- **多线程**：当前实现**没有加锁**，`fputs` 是单次调用通常原子，但多个 `<<` 之间可能交错。`engine.log` 建议单线程写，或后续加 mutex。
- **失败路径优先用 `LOG_ERROR` 而非弹窗**：v2 的方向是用日志替代 `MessageBoxA`，避免弹窗阻塞自动化/无头运行。
