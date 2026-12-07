# gl 模块对外接口（用户侧）

> **文档版本**：v1.1 · 对应引擎 **v2（开发中）** · 更新 2026-11-30
> v1.1 变更：E1-c 新增两个函数指针 `gDeleteBuffers` / `gDeleteVertexArrays`（`Renderer::destroyMesh` 用），加载时机与调用约定同其它 `gXxx`。

> 这份只记录**引擎外部能用的东西**——即 `gfx/gl.hpp` 暴露的接口。上层（game / 未来的编辑器）按这份调用即可，不需要知道函数是怎么加载的。
> 实现原理、内部步骤、坑见同目录的 `gl.cpp.dev.md`。
> 头文件：`gfx/gl.hpp`。最后核对：2026-11-28。

---

## 1. 使用前提

1. `#include "gfx/gl.hpp"`（它已包含 `<GL/gl.h>` 和 `<GL/glext.h>`，不用自己再引）。
2. **所有 `gXxx` 都是函数指针变量，加载完成前不能用**（调用空指针直接崩）。加载由 `platform/window.cpp` 创建窗口时完成，上层通常不需要自己调初始化函数。
3. 所有 `gXxx` 的调用约定是 `WINAPI`（即 `__stdcall`），参数和原生 OpenGL 函数完全一致——看名字就知道怎么用：`gBindBuffer(...)` 对应 `glBindBuffer(...)`。
4. 当前上下文由 `create_context_attribsARB()` 内部 `wglMakeCurrent` 设好，之后全引擎共用一个上下文，上层不用自己切换。

---

## 2. 公开函数（3 个）

### 2.1 `set_pixel_format`

```cpp
void set_pixel_format(HDC hdc);
```

| 项 | 说明 |
|---|---|
| 作用 | 告诉 Windows 这个窗口要用 OpenGL，并设定像素格式（32 位颜色 / 24 位深度 / 8 位模板 / 双缓冲） |
| 参数 | `hdc` — 窗口设备上下文 |
| 返回 | 无（当前不检查失败） |
| 调用时机 | 窗口创建拿到 HDC 后、建 GL 上下文前。**每个窗口只能调一次** |
| 注意 | 由 `window.cpp` 在 `create()` 里调用；上层应用一般不直接调 |

---

### 2.2 `create_context_attribsARB`

```cpp
HGLRC create_context_attribsARB(HDC hdc, int major, int minor);
```

| 项 | 说明 |
|---|---|
| 作用 | 创建 OpenGL 上下文并**立即设为当前上下文**；内部自动完成 GL 函数加载 |
| `hdc` | 已经 `set_pixel_format` 过的 HDC |
| `major` / `minor` | GL 版本，如 `3` / `3` |
| 返回 | `HGLRC` 上下文句柄；失败返回 `NULL`（会弹错误窗） |
| 调用时机 | `set_pixel_format` 之后，窗口初始化阶段 |
| 注意 | 创建的是**核心模式**上下文（无旧固定管线，必须用 GLSL 着色器）。上下文的销毁由调用方在窗口析构时负责（`wglDeleteContext`） |

---

### 2.3 `compileShader`

```cpp
unsigned int compileShader(GLenum type, const char* src);
```

| 项 | 说明 |
|---|---|
| 作用 | 创建并编译一个着色器（顶点或片元） |
| `type` | `GL_VERTEX_SHADER` 或 `GL_FRAGMENT_SHADER` |
| `src` | GLSL 源码字符串，以 `\0` 结尾；首行 `#version` 要和上下文版本一致（当前是 `#version 330 core`） |
| 返回 | 着色器对象 ID（`GLuint`）。**注意：编译失败时也返回 ID，不返回 0**，失败信息以弹窗显示 |
| 注意 | 只负责"创建 + 编译"；`attach` / `link` / `delete` 由调用方自己管理 |

最小用法（概念性）：

```cpp
unsigned int vs = compileShader(GL_VERTEX_SHADER,   vertexSrc);
unsigned int fs = compileShader(GL_FRAGMENT_SHADER, fragmentSrc);
// 后续用 gCreateProgram / gAttachShader / gLinkProgram / gUseProgram 组装
```

---

## 3. GL 函数指针（32 个，extern）

这些是运行时加载的 OpenGL 3.3 函数入口，签名与原生 GL 一致。**上层画东西就靠它们**。

### 3.1 着色器与程序（13 个）

| 指针 | 对应原生函数 | 用途 |
|---|---|---|
| `gCreateShader` | `glCreateShader` | 创建着色器对象，返回 ID |
| `gShaderSource` | `glShaderSource` | 设置着色器源码 |
| `gCompileShader` | `glCompileShader` | 编译着色器 |
| `gGetShaderiv` | `glGetShaderiv` | 查询着色器状态（如 `GL_COMPILE_STATUS`） |
| `gGetShaderInfoLog` | `glGetShaderInfoLog` | 取编译错误日志 |
| `gDeleteShader` | `glDeleteShader` | 删除着色器对象 |
| `gCreateProgram` | `glCreateProgram` | 创建程序对象 |
| `gAttachShader` | `glAttachShader` | 把着色器附加到程序 |
| `gLinkProgram` | `glLinkProgram` | 链接程序 |
| `gGetProgramiv` | `glGetProgramiv` | 查询程序状态（如 `GL_LINK_STATUS`） |
| `gGetProgramInfoLog` | `glGetProgramInfoLog` | 取链接错误日志 |
| `gDeleteProgram` | `glDeleteProgram` | 删除程序对象 |
| `gUseProgram` | `glUseProgram` | 启用某个程序用于绘制 |

### 3.2 缓冲与顶点布局（7 个）

| 指针 | 对应原生函数 | 用途 |
|---|---|---|
| `gGenBuffers` | `glGenBuffers` | 生成 VBO 名字 |
| `gBindBuffer` | `glBindBuffer` | 绑定 VBO |
| `gBufferData` | `glBufferData` | 上传顶点/索引数据到 GPU |
| `gGenVertexArrays` | `glGenVertexArrays` | 生成 VAO 名字 |
| `gBindVertexArray` | `glBindVertexArray` | 绑定 VAO |
| `gEnableVertexAttribArray` | `glEnableVertexAttribArray` | 启用顶点属性通道 |
| `gVertexAttribPointer` | `glVertexAttribPointer` | 描述顶点内存布局（当前 renderer 用 3 个 float = 1 个顶点） |

### 3.3 uniform（6 个）

| 指针 | 对应原生函数 | 用途 |
|---|---|---|
| `gGetUniformLocation` | `glGetUniformLocation` | 按名字取 uniform 位置 |
| `gUniform1f` | `glUniform1f` | 设置 float uniform |
| `gUniform2f` | `glUniform2f` | 设置 vec2 uniform |
| `gUniform3f` | `glUniform3f` | 设置 vec3 uniform（当前用来传颜色） |
| `gUniform1i` | `glUniform1i` | 设置 int uniform（当前用来传纹理单元） |
| `gUniformMatrix4fv` | `glUniformMatrix4fv` | 设置 mat4 uniform（当前用来传 MVP 矩阵） |

### 3.4 纹理（6 个）

| 指针 | 对应原生函数 | 用途 |
|---|---|---|
| `gGenTextures` | `glGenTextures` | 生成纹理名字 |
| `gBindTexture` | `glBindTexture` | 绑定纹理 |
| `gTexImage2D` | `glTexImage2D` | 上传纹理数据（创建纹理存储） |
| `gTexSubImage2D` | `glTexSubImage2D` | 更新已有纹理的局部数据（字体图集用） |
| `gActiveTexture` | `glActiveTexture` | 选择当前纹理单元 |
| `gTexParameteri` | `glTexParameteri` | 设置纹理采样/过滤参数 |

---

## 4. 典型使用顺序（引擎初始化 + 一帧绘制的骨架）

```cpp
// 初始化（window.cpp 已代劳，这里示意顺序）
set_pixel_format(hdc);
create_context_attribsARB(hdc, 3, 3);   // 内部已 loadGL + makeCurrent

// 绘制一帧（renderer.cpp 的做法）
gUseProgram(program);
gBindVertexArray(vao);
gBindBuffer(GL_ARRAY_BUFFER, vbo);
gBufferData(GL_ARRAY_BUFFER, bytes, vertices, GL_DYNAMIC_DRAW);
gUniformMatrix4fv(uMVP, 1, GL_FALSE, mvp);
gUniform3f(uColor, r, g, b);
glDrawArrays(GL_TRIANGLES, 0, vertexCount);

// 销毁（window 析构时）
wglDeleteContext(hglrc);
```

---

## 5. 不要直接用的内部符号

以下符号存在于 `gl.cpp`，但**没有在 `gl.hpp` 声明**，不属于对外接口，不要调用：

| 符号 | 原因 |
|---|---|
| `getGLFunc` | 内部取址函数，依赖当前上下文的状态 |
| `loadGL` | 会重写全局函数指针，只能在初始化时调一次 |
| `get_gl` | 内部跳板逻辑的返回值，只服务于 `create_context_attribsARB` |
| `GLOAD` 宏 | 仅 `gl.cpp` 内部使用 |
