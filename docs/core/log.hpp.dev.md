# log.hpp 实现详解

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 逐函数写行号 / 参数 / 内部步骤 / 坑 / 排期，给自己恢复上下文用。使用者视角见 `log.hpp.api.md`。

---

## 0. 一句话定位

全局运行时日志：一个 `FILE*` 句柄 + 一个最低等级门槛，通过 `LOG_XXX` 宏在调用点造临时 `Log` 对象，流式拼接内容，**析构时一次性写盘**。

---

## 1. 两个文件

| 文件 | 内容 |
|---|---|
| `core/log.hpp` | `Level` 枚举、`Log` 类声明、模板 `operator<<` 的**定义**（含 `if constexpr` 宽字符分流）、`init`/`shutdown`/`wideToUtf8` 声明、5 个宏 |
| `core/log.cpp` | 全局状态、init/shutdown、getTimeString、构造/析构、levelToString、`wideToUtf8` 实现 |

**include 分工**：`<string>` 在 hpp（声明返回 `std::string`），`<stringapiset.h>` 在 cpp（只有 `wideToUtf8` 实现用 `WideCharToMultiByte`）。谁用谁 include——hpp 曾借 `stringapiset.h` 间接给 cpp 提供 API 声明，挪走时必须先在 cpp 补上，否则 `WideCharToMultiByte was not declared`。

`makefile` 的 `SRCS` 已加入 `core/log.cpp`（v2 改动）。

---

## 2. 全局状态（log.cpp:4-5）

```cpp
Level g_minLevel = Level::Debug;
FILE* g_file = nullptr;
```

两个文件级全局变量，属于 `log_module` 命名空间（外部链接，但只在本文件用）。`g_file` 为 `nullptr` 表示未初始化或已 shutdown。

---

## 3. 初始化 / 关闭

### 3.1 `init(filePath, minLevel)`（log.cpp:7-21）

1. `fopen(filePath, "a")` 追加模式打开 → 存 `g_file`
2. 失败 → `OutputDebugStringA("无法打开日志文件\n")`，返回 false
3. 成功 → `g_minLevel = minLevel`，返回 true

**为什么失败时用 `OutputDebugStringA` 而不是 `LOG_ERROR`**：日志系统自己还没初始化，不能用自己记自己的失败（鸡生蛋）。`OutputDebugStringA` 声明在 `<debugapi.h>`（hpp 第 5 行已包含）。

### 3.2 `shutdown()`（log.cpp:23-31）

```cpp
if (g_file) {
    LOG_INFO << "日志系统关闭，日志文件已关闭";
    fclose(g_file);
    g_file = nullptr;
}
```

先写一条 INFO 再关。注意这条 INFO 覆盖了所有等级过滤（若 minLevel 高于 Info 则不会输出）。`g_file` 置空是防御：之后若误用 `LOG_XXX`，`fputs(..., nullptr)` 会 UB——当前版本**没有对 `g_file == nullptr` 做写前检查**，这是已知风险。

---

## 4. `Log` 类的生命周期（核心）

### 4.1 构造（log.cpp:54-62）

```
enabled = (lv >= g_minLevel);
if (!enabled) return;                     // 低于门槛，oss_ 保持空
oss_ << getTimeString() << " [" << levelToString(lv)
     << "] > [" << file << ":" << line << "] | ";
```

等级用 `enum class` 底层值递增（Debug=0 … Fatal=4），所以 `>=` 比较等价于" severity 够高"。

### 4.2 `operator<<`（hpp:21-33，定义在头文件！）

```cpp
template<typename T>
Log& operator<<(const T& v) {
    if (enabled) {
        if constexpr (std::is_convertible_v<T, const wchar_t*>) {
            oss_ << wideToUtf8(v);
        } else if constexpr (std::is_same_v<T, std::wstring>) {
            oss_ << wideToUtf8(v.c_str());
        } else {
            oss_ << v;
        }
    }
    return *this;
}
```

**为什么定义在 hpp 而不是 cpp**：模板必须在每个使用它的翻译单元可见。放在 cpp 会导致 `main.cpp` / `gl.cpp` 里出现 `undefined reference to operator<<<char const*>`（v2 开发中真实踩过并用 `nm` 验证：`log.o` 里构造/析构都有定义，唯独没有任何 `operator<<` 实例）。

**为什么 `if constexpr` 而不是 `if`**（真实踩过）：普通 `if` 是运行时判断，两个分支**都要实例化**——打 `LOG_INFO << "abc"` 时 `T=char[4]`，编译器仍会尝试 `wideToUtf8(v)`，报 `cannot convert 'const char*' to 'const wchar_t*'`。`if constexpr` 丢弃条件为假的分支，根本不实例化。最小复现验证过：同样函数体，普通 `if` 版本对 `"abc"` 报错，`if constexpr` 版本无错。

**为什么判断用 `is_convertible` 而非 `is_same`**：`LPCWSTR` 是 `const wchar_t*`，宽字符串字面量推导为 `wchar_t[N]`（数组衰变成指针），两者都不是 `std::wstring`。实测 `is_same<wchar_t[4], std::wstring>` = 0，`is_convertible<wchar_t[4], const wchar_t*>` = 1——所以用 `is_convertible` 才能接住 `font.cpp` 的 `<< name`。窄字符串 `is_convertible<const char*, const wchar_t*>` = 0，不会误伤。

**为什么 `= delete` 拷贝**（hpp:34-35）：`Log` 是临时对象，若被复制，副本析构时会对同一份内容二次 `fputs`。禁拷防止这类事故。

### 4.3 析构（log.cpp:64-71）

```cpp
if (!enabled) return;
oss_ << std::endl;
fputs(oss_.str().c_str(), g_file);
fflush(g_file);
```

**析构是真正的输出点**。触发时机：C++ 临时对象在"完整表达式结束"即分号处析构。所以 `LOG_ERROR << "a" << 42;` 的执行顺序是：构造（写前缀）→ `<<` 两次（攒正文）→ 分号 → 析构（一次性 fputs + fflush）。

**为什么不在 `operator<<` 里写**：`operator<<` 不知道哪段是最后一段；放析构天然保证"这条语句攒完了"，避免多次磁盘写和多线程交错。

`fflush` 每条都调：牺牲一点性能换"崩溃前日志不丢"。

---

## 5. 辅助函数

### 5.1 `getTimeString()`（log.cpp:33-52）

`system_clock::now()` → `to_time_t` → 平台 `localtime_s`（Win）/ `localtime_r`（其他）→ `put_time` 打 `%Y-%m-%d %H:%M:%S`；再从 `time_since_epoch()` 取毫秒 `duration_cast<milliseconds> % 1000`，`setw(3)+setfill('0')` 补零。返回 `"2026-11-29 01:16:36.555"` 形式。

### 5.2 `levelToString()`（log.cpp:84-93）

`switch` 映射 5 个等级到 `"DEBUG"/"INFO"/"WARN"/"ERROR"/"FATAL"`，default 返 `"UNKNOWN"`。用 switch 而非数组：漏 case 时 `-Wswitch` 会警告，更安全。

### 5.3 `wideToUtf8()`（log.cpp:35-43）

把 `LPCWSTR` 转成 UTF-8 `std::string`，供 `operator<<` 的分流分支调用。四步：

```cpp
int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr); // ① 问长度
std::string out(n, '\0');                                                     // ② 分配
WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n, nullptr, nullptr);      // ③ 真转换
out.resize(n - 1);                                                            // ④ 砍掉结尾 \0
```

**两个关键坑**（都真实踩过）：
- `nullptr + 0` 是**查询模式**，只返回"需要几个字节"（实测 `"Microsoft YaHei"` 返 16），不写数据。必须调两次。
- 第 ④ 步不能省：`-1` 让 API 连结尾 `\0` 一起转换，留着它会导致 `fputs(c_str())` 提前截断，后面的内容全丢。

实测 `L"微软雅黑"` → 12 字节 `E5 BE AE E8 BD AF E9 9B 85 E9 BB 91`，UTF-8 正确。

---

## 6. 宏（hpp:36-40）

5 个宏都形如 `log_module::Log(__FILE__, __LINE__, log_module::Level::Xxx)`。宏让 `__FILE__` / `__LINE__` 在**调用点**展开——若改成普通函数，函数体内写 `__FILE__` 永远得到 `log.cpp` 自己。

---

## 7. 在各模块的接线（v2 铺开点）

| 模块 | 位置 | 等级 | 内容 |
|---|---|---|---|
| gl | GLOAD 宏 | ERROR | 函数指针加载失败 + 函数名 |
| gl | compileShader | ERROR | 着色器编译失败 + infoLog |
| gl | create_context_attribsARB | ERROR | 扩展函数缺失 / 上下文创建失败 |
| renderer | init | ERROR/INFO | 链接失败 + infoLog / 成功 + shader 字节数 |
| renderer | init_VAO_read3 | ERROR/INFO | uniform location 获取失败/成功 |
| text | init | ERROR/INFO | 链接失败 / 成功 + 字体图集失败 |
| text | drawText | WARN | 码点无字形（`unordered_set` 去重，只报一次） |
| font | rasterize | WARN | GetGlyphOutlineW 两次调用失败 + GetErrorString |
| font | init | ERROR/INFO | 字体/位图创建失败或成功 |
| font | getGlyph / create_textures | ERROR/INFO/DEBUG | 字高越界 / 图集翻页 / 新纹理 |
| window | create | ERROR/WARN | 注册类/建窗/DC/像素格式/上下文失败 |
| game main | catch | FATAL | 未捕获异常兜底 |

---

## 8. v2 已知问题 / 排期

| 问题 | 说明 | 排期 |
|---|---|---|
| **写前不检查 `g_file`** | shutdown 后或 init 失败后用 `LOG_XXX` 会 `fputs(NULL)` UB | v2-1 收尾时加 `if (!g_file) return;` 到析构 |
| **无线程锁** | 多线程并发写可能交错 | v2-4 线程边界阶段加 mutex |
| **`std::hex` 污染** | 单条日志内 `std::hex << cp` 后需 `std::dec` 恢复；因每条独立 oss_ 不跨日志 | 已用 `<< std::dec` 配对规避 |
| ~~宽字符陷阱~~ | ~~`LPCWSTR` 进窄流打地址；查询模式只返字节数；`if` 不丢弃模板分支~~ | **已修**：`wideToUtf8` + `if constexpr` 三分支，运行时验证日志输出 `Microsoft YaHei` 文字 |
| `Log` 构造里 `enabled=false` 时未初始化 `oss_` 前缀 | 靠 `operator<<` 和析构的 `if(!enabled)` 守卫兜底，不读空 oss_ | 低优先，可不动 |
