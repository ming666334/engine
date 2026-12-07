# gl.cpp 实现详解（开发者用）

> **文档版本**：v1.1 · 对应引擎 **v2（开发中）** · 更新 2026-11-30
> v1.1 变更：E1-c 新增两个函数指针 `gDeleteBuffers` / `gDeleteVertexArrays`（供 `Renderer::destroyMesh` 释放 GPU 资源），函数指针总数 32 → 34。v1.0 的其余内容（加载机制、上下文创建）仍准确。

> **这份是给你自己（引擎维护者）看的**：逐函数记录它怎么工作、为什么这么写、什么时候能调、有哪些坑。  
> 想查"我该调哪个接口"，看同目录的 `gl.cpp.api.md`。  
> 对应源码：`gfx/gl.cpp`（142 行）、`gfx/gl.hpp`（44 行）。最后核对：2026-11-28。



---

## 0. 文件总览

| 项    | 内容                                                                                  |
| ---- | ----------------------------------------------------------------------------------- |
| 职责   | 运行时加载 OpenGL 3.3 函数 + 创建核心配置上下文 + 编译着色器                                             |
| 依赖   | `<windows.h>`、`<GL/gl.h>`、`<GL/glext.h>`（均来自 WinLibs MinGW-w64，无第三方库）               |
| 谁调用它 | `platform/window.cpp` 的窗口创建流程调初始化；`gfx/renderer.cpp`、`gfx/font.cpp` 用加载好的 `gXxx` 指针 |
| 状态   | 稳定，无对象、无生命周期管理，全是全局符号                                                               |
| 符号规模 | **34 个函数指针**（v1.1 +2：`gDeleteBuffers` / `gDeleteVertexArrays`）+ 1 个宏 + 6 个函数（其中 3 个内部、3 个公开） |

**一句话**：Windows 自带的 `opengl32.dll` 只导出 OpenGL 1.1，这个文件在运行时把 3.3 的函数地址一个个"掏"出来存进 32 个 `gXxx` 指针，再用一个临时 1.1 上下文当跳板创建真正的 3.3 核心上下文。它就是你自己的 GLAD（零依赖版）。

---

## 1. 背景矛盾（不懂这个，下面全是天书）

Python 类比：`import opengl32` 这个模块只有 1.1 版的函数（`glBegin/glEnd` 那套）。你想调 `glCreateShader`，模块里压根没导出这个名字。C++ 里的解法是：拿到 dll 句柄，按字符串名字查函数地址，查到后塞进一个函数指针，以后通过这个指针调用。

Windows 的具体规矩：

- **OpenGL 1.1 的函数**：确实在 `opengl32.dll` 的导出表里 → `GetProcAddress` 能拿到。
- **1.1 之后的函数 + 扩展**：dll 不导出，只在**当前 GL 上下文**里注册 → 必须 `wglGetProcAddress` 才能拿到。

这两个规矩直接决定了 `getGLFunc` 的两级回退，也决定了"必须先建跳板上下文"这个鸡生蛋解法。

---

## 2. 文件结构

### 2.1 手写常量与类型（第 4–9 行）

```cpp
#define WGL_CONTEXT_MAJOR_VERSION_ARB    0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB    0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB     0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC, HGLRC, const int*);
```

这些 WGL 常量和类型本来在 `wglext.h` 里，手写是为了**零依赖**（不额外引一份扩展头）。`typedef` 定义的是"创建带属性上下文"那个函数的指针类型，返回值 `HGLRC`、参数 `(HDC, HGLRC, const int*)`。

### 2.2 32 个函数指针（第 14–45 行定义，gl.hpp 第 6–37 行 extern 声明）

按用途分组记忆：

| 组       | 指针                                                                                                                                                                                                                      | 个数 |
| ------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -- |
| 着色器与程序  | `gCreateShader` `gShaderSource` `gCompileShader` `gGetShaderiv` `gGetShaderInfoLog` `gDeleteShader` `gCreateProgram` `gAttachShader` `gLinkProgram` `gGetProgramiv` `gGetProgramInfoLog` `gDeleteProgram` `gUseProgram` | 13 |
| 缓冲与顶点布局 | `gGenBuffers` `gBindBuffer` `gBufferData` `gGenVertexArrays` `gBindVertexArray` `gEnableVertexAttribArray` `gVertexAttribPointer`                                                                                       | 7  |
| uniform | `gGetUniformLocation` `gUniform3f` `gUniform1f` `gUniform2f` `gUniform1i` `gUniformMatrix4fv`                                                                                                                           | 6  |
| 纹理      | `gGenTextures` `gBindTexture` `gTexImage2D` `gTexSubImage2D` `gActiveTexture` `gTexParameteri`                                                                                                                          | 6  |

**关键认知**：这些是**函数指针变量**，不是函数。名字和签名与原生 OpenGL 函数一一对应，调用方式也完全一样（`gBindBuffer(...)` 就像 `glBindBuffer(...)`），只是地址是运行时填进去的。

### 2.3 公开 vs 内部

| 符号                                | 在 gl.hpp 声明？ | 性质                        |
| --------------------------------- | ------------ | ------------------------- |
| 32 个 `gXxx` 指针                    | ✅ extern     | 公开，全引擎共用                  |
| `compileShader`                   | ✅            | 公开                        |
| `set_pixel_format`                | ✅            | 公开                        |
| `create_context_attribsARB`       | ✅            | 公开                        |
| `getGLFunc` / `loadGL` / `get_gl` | ❌            | 内部（虽未加 `static`，但不应被外部调用） |
| `GLOAD` 宏                         | ❌            | 仅本文件用                     |

---

## 3. 逐函数详解

### 3.1 `getGLFunc` —— 取函数地址的两级回退（第 49–54 行）

```cpp
void* getGLFunc(const char* name);
```

| 项   | 内容                                              |
| --- | ----------------------------------------------- |
| 参数  | `name`：精确的 GL 函数名字符串，大小写敏感，如 `"glCreateShader"` |
| 返回  | `void*`：函数地址；两级都取不到返回 `NULL`                    |
| 调用者 | 只被 `GLOAD` 宏间接调用，外部不要直接用                        |

**内部步骤**：

1. `wglGetProcAddress(name)` —— 问**当前上下文**有没有这个扩展函数。拿到就直接返回（覆盖 1.1+ 的函数）。
2. 没拿到 → `GetModuleHandleA("opengl32.dll")` 拿模块句柄 → `GetProcAddress(h, name)` 问 dll 本身（覆盖 1.1 的核心函数）。
3. 还没有 → `NULL`。

**为什么这个顺序**见第 1 节。一个 `if` 就覆盖了两个版本来源，这是全文件最简洁的"魔法"。

**坑**：

- `wglGetProcAddress` 依赖 `wglMakeCurrent` 建立的当前上下文；没有当前上下文时它可能返回一个**假的合法指针**（老驱动的怪癖），所以调用前务必确认上下文已就绪。
- 返回值是无类型 `void*`，必须强转成具体函数指针类型才能调；`GLOAD` 宏负责这件事。
- 取不到时没有报错，直接返回 `NULL`；上层也不检查，后续调用会崩。当前隐含假设是"目标机器驱动支持 GL 3.3"。

---

### 3.2 `GLOAD` 宏 —— 一行填一个指针（第 57 行）

```cpp
#define GLOAD(var, glname)  var = (decltype(var))getGLFunc(glname)
```

| 项        | 内容                               |
| -------- | -------------------------------- |
| `var`    | 第 14–45 行的某个全局函数指针变量             |
| `glname` | 字符串字面量形式的真实 GL 函数名               |
| 作用       | 把查到的地址强转成 `var` 自己的类型，再赋值给 `var` |

`decltype(var)` 是 C++11 的类型推导：拿 `var` 的声明类型当强转目标，省去手写 32 遍又长又容易写错的函数指针类型。纯粹的语法糖，没有运行时开销。只在 `loadGL()` 内部使用。

---

### 3.3 `loadGL` —— 一次性填满 32 个指针（第 59–72 行）

```cpp
void loadGL();
```

| 项       | 内容                                             |
| ------- | ---------------------------------------------- |
| 参数 / 返回 | 无 / 无                                          |
| 前置条件    | **调用时必须有 current GL context**，否则 1.1+ 的函数全部取不到 |
| 调用者     | 只被 `get_gl()` 调用一次（在跳板上下文 `makeCurrent` 之后）    |

**内部逻辑**：32 条 `GLOAD` 调用，按用途分组排列（着色器/程序 → 缓冲/VAO → uniform → 纹理），和 `gl.hpp` 的声明顺序一致。

**坑**：

- 写的是全局指针，**不是线程安全的**。设计上只在启动时调一次，渲染循环里绝不要重调。
- 函数地址在"跳板上下文"下取出，跳板销毁后依然可用——同一进程同一驱动，地址有效。这是 `get_gl()` 能工作的前提。
- 增删 GL 函数时，`gl.cpp` 的定义、`gl.hpp` 的 extern 声明、本文件的 `loadGL()` 三处必须同步，否则链接期或运行期出错。

---

### 3.4 `compileShader` —— 编译单个着色器（第 75–88 行，公开）

```cpp
unsigned int compileShader(GLenum type, const char* src);
```

| 项      | 内容                                                                                                      |
| ------ | ------------------------------------------------------------------------------------------------------- |
| `type` | `GL_VERTEX_SHADER` 或 `GL_FRAGMENT_SHADER`                                                               |
| `src`  | GLSL 源码 C 字符串（`\0` 结尾）。首行 `#version` 必须与上下文版本匹配，renderer 里按 `major*100+minor*10` 拼成 `#version 330 core` |
| 返回     | `GLuint` 着色器对象 ID                                                                                       |
| 前置条件   | `loadGL()` 已完成（`gCreateShader` 等指针可用）                                                                   |

**内部步骤**：

1. `s = gCreateShader(type)` 创建空对象。
2. `gShaderSource(s, 1, srcs, NULL)` 塞源码。第 3 个参数 `NULL` 表示长度由 `\0` 自动推断。
3. `gCompileShader(s)` 编译。
4. `gGetShaderiv(s, GL_COMPILE_STATUS, &ok)` 查结果。
5. `!ok` → `gGetShaderInfoLog` 取最多 512 字节错误 → `MessageBoxA` 弹窗显示。

**坑 / 设计债**：

- **失败时仍返回那个 shader 的 ID，不返回 0**，也不 `gDeleteShader`。调用方若想静默处理错误，必须自己查 `GL_COMPILE_STATUS`；当前设计依赖弹窗提示。
- 用 `MessageBoxA` 报错会阻塞主线程，不适合后台/无窗口场景。等引擎接入 runtime log 系统时，这里要改成写日志。
- 不负责 attach / link / delete；调用方自己管理程序对象。

---

### 3.5 `set_pixel_format` —— 告诉 Windows 这个窗口要 OpenGL（第 90–100 行，公开）

```cpp
void set_pixel_format(HDC hdc);
```

| 项     | 内容                                                                          |
| ----- | --------------------------------------------------------------------------- |
| `hdc` | 目标窗口的设备上下文（Win32 `GetDC` 得到）                                                |
| 返回    | `void`，**不检查成败**                                                            |
| 调用时机  | 窗口创建拿到 HDC 之后、`wglCreateContext` 之前。由 `platform/window.cpp` 的 `create()` 调用 |

**设置的字段及含义**：

| 字段                   | 值                                                              | 含义                          |
| -------------------- | -------------------------------------------------------------- | --------------------------- |
| `nSize` / `nVersion` | `sizeof(...)` / `1`                                            | Windows 要求填的固定头             |
| `dwFlags`            | `PFD_DRAW_TO_WINDOW \| PFD_SUPPORT_OPENGL \| PFD_DOUBLEBUFFER` | 画到窗口 + 支持 OpenGL + 双缓冲（防闪烁） |
| `iPixelType`         | `PFD_TYPE_RGBA`                                                | RGBA 颜色模式（非调色板）             |
| `cColorBits`         | `32`                                                           | 颜色缓冲 32 位                   |
| `cDepthBits`         | `24`                                                           | 深度缓冲 24 位                   |
| `cStencilBits`       | `8`                                                            | 模板缓冲 8 位                    |
| `iLayerType`         | `PFD_MAIN_PLANE`                                               | 主平面                         |

**内部逻辑**：`PIXELFORMATDESCRIPTOR pfd{}` 零初始化 → `ChoosePixelFormat(hdc, &pfd)` 让系统挑最匹配的格式 → `SetPixelFormat(hdc, ..., &pfd)` 设上去。

**坑**：

- **一个窗口（HDC）只能设一次像素格式**，Windows 不允许改。所以要放在 `create()` 而不是每帧路径里。
- 不检查 `ChoosePixelFormat` / `SetPixelFormat` 的返回值。找不到匹配格式会静默失败，后续建上下文跟着失败但报错点在后头，排查时要回头看这里。

---

### 3.6 `get_gl` —— 跳板上下文（全文件最绕的地方，第 102–116 行）

```cpp
PFNWGLCREATECONTEXTATTRIBSARBPROC get_gl(HDC hdc);
```

| 项     | 内容                                      |
| ----- | --------------------------------------- |
| `hdc` | 已设好像素格式的窗口 HDC                          |
| 返回    | `wglCreateContextAttribsARB` 的函数地址；可能为空 |
| 调用者   | 只被 `create_context_attribsARB()` 调用     |

**它解的鸡生蛋问题**：

- 想用 `wglGetProcAddress` 取高版本函数，前提是**已经有一个 GL 上下文**；
- 但想建 3.3 核心上下文，又要用到高版本函数 `wglCreateContextAttribsARB`。

**五步流程**：

1. `wglCreateContext(hdc)` —— 建一个**临时 1.1 上下文** `tempRc` 当跳板。这步只依赖 1.1 函数，一定能成。
2. `wglMakeCurrent(hdc, tempRc)` —— 把跳板设为当前上下文。
3. `wglGetProcAddress("wglCreateContextAttribsARB")` —— 在跳板下取出"正式创建函数"的地址。
4. `loadGL()` —— **在跳板下**把 32 个 `gXxx` 指针全部填好（趁有当前上下文）。
5. `wglMakeCurrent(NULL, NULL)` 解除当前 → `wglDeleteContext(tempRc)` 删掉跳板 → 返回第 3 步的地址。

**为什么第 4 步必须在跳板下做**：`wglGetProcAddress` 的结果依赖当前上下文；跳板删掉后地址依然有效，所以取一次就够。

**坑**：返回的是 WGL 的**上下文创建函数**地址，不是普通 GL 函数，不能当 `gXxx` 那样调；它下一步交给 `create_context_attribsARB()` 使用。

---

### 3.7 `create_context_attribsARB` —— 建正式 3.3 核心上下文（第 118–142 行，公开）

```cpp
HGLRC create_context_attribsARB(HDC hdc, int major, int minor);
```

| 项                 | 内容                                           |
| ----------------- | -------------------------------------------- |
| `hdc`             | 已 `set_pixel_format` 的窗口 HDC                 |
| `major` / `minor` | 目标 GL 版本。`platform/window.cpp` 默认传 `3` / `3` |
| 返回                | `HGLRC` 上下文句柄；失败返回 `NULL`                    |

**内部步骤**：

1. `get_gl(hdc)` 拿到创建函数。为空 → 弹窗 `"驱动不支持 ARB"` → 返回 `NULL`。
2. 属性数组：
   ```cpp
   int ctxAttrs[] = {
       WGL_CONTEXT_MAJOR_VERSION_ARB, major,
       WGL_CONTEXT_MINOR_VERSION_ARB, minor,
       WGL_CONTEXT_PROFILE_MASK_ARB,  WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
       0   // 结尾哨兵，必须
   };
   ```
3. `wglCreateContextAttribsARB(hdc, 0, ctxAttrs)` —— 第二参数 `0` 表示不与旧上下文共享显示列表。
4. 失败 → 弹窗 `"创建 OpenGL 上下文失败"` → 返回 `NULL`。
5. `wglMakeCurrent(hdc, hglrc)` —— **函数内部已经设为当前上下文**，调用方不用再做这一步。
6. 返回 `hglrc`。

**要点**：

- `WGL_CONTEXT_CORE_PROFILE_BIT_ARB` = 核心模式，**没有旧固定管线**。这就是 `renderer.cpp` 必须自己写 GLSL 着色器的根本原因。
- 函数**不负责销毁上下文**；窗口析构时由 `platform/window.cpp` 调 `wglDeleteContext`。
- 属性数组的 `0` 哨兵是规范要求的结尾标记，漏掉会读到野内存。

---

## 4. 完整初始化时序（背下这张图，文件就通了）

```
platform/window.cpp::create()
  │
  ├─ set_pixel_format(hdc)                       [gl.cpp]
  │      ChoosePixelFormat → SetPixelFormat
  │
  └─ create_context_attribsARB(hdc, 3, 3)        [gl.cpp]
         │
         ├─ get_gl(hdc)
         │    ├─ wglCreateContext          ← 跳板 1.1
         │    ├─ wglMakeCurrent(hdc, tempRc)
         │    ├─ wglGetProcAddress("wglCreateContextAttribsARB")
         │    ├─ loadGL()                  ← 32 个 gXxx 指针就绪
         │    ├─ wglMakeCurrent(NULL, NULL)
         │    └─ wglDeleteContext(tempRc)  ← 跳板退休
         │
         ├─ wglCreateContextAttribsARB(hdc, 0, ctxAttrs)  ← 正式 3.3 core
         └─ wglMakeCurrent(hdc, hglrc)

此后 renderer.cpp / font.cpp 直接调用 gXxx 指针，不再碰加载逻辑。
```

---

## 5. 已知债与维护注意

> **排期前提（2026-11-28 用户拍板）**：当前引擎冻结为 **v1**，只写文档、只熟悉代码，**不改任何代码**。下面所有问题都排到熟悉完成后的 v2 迭代，按阶段处理。

| 项         | 说明                                             | 未来怎么改                               | 建议修复时机                                      |
| --------- | ---------------------------------------------- | ----------------------------------- | ------------------------------------------- |
| 无 NULL 检查 | 32 个指针填完后不校验，驱动缺函数会在调用点崩溃                      | 加一次校验，缺什么报什么                        | **v2-0 启动加固**：成本极低，换机器/换驱动时最先受益             |
| 弹窗报错      | `MessageBoxA` 打断流程，无日志留存                       | 接入引擎 runtime log 系统                 | **v2-1 基建**：和 runtime log 系统一起做，log 是基建的一部分 |
| 全局可变状态    | 函数指针是全局变量，多线程写不安全                              | 只在启动初始化；多线程渲染时只读即可                  | **v2-4 插线程边界前**：复核"启动写一次、之后只读"即可，大概率不用改     |
| 三处同步      | 新增 GL 函数要同步 `gl.cpp` 定义、`gl.hpp` 声明、`loadGL()` | 考虑用宏表一次性生成                          | **v2-3 渲染优化**：batching 时会新加不少 GL 函数，那时顺手改   |
| 手写 WGL 常量 | 零依赖的代价，驱动新常量要自己加                               | 若将来引入 `wglext.h` 可替换                | **触发式**：真要用新 WGL 扩展才动，不单独排期                 |
| 上下文销毁      | 本文件只建不删                                        | **已由 `window.cpp` 的 `WM_DESTROY` 完成**（`wglMakeCurrent(NULL,NULL)` + `wglDeleteContext`），不是遗漏 | **v2-2 复核**：单窗口已闭环；多窗口/重建时连同 `hdc` 的 `ReleaseDC` 一起复核 |

**阶段代号对齐**（整个引擎统一用这套，renderer 文档沿用）：

- **v1（当前，冻结）**：熟悉代码 + 补文档，零代码改动
- **v2-0 启动加固**：NULL 检查、边界校验、清理过期注释
- **v2-1 基建**：runtime log 系统 + registry（路线图第一步）
- **v2-2 命令驱动**：单线程 Cmd/Event 跑通；补资源销毁
- **v2-3 渲染优化**：batching（顶点缓冲 + 帧末 flush）
- **v2-4 线程边界**：插线程，复核全局只读约束
- **v2-5 远期**：IPC / 新扩展
