# Renderer 对外接口（v2 · E1-c Mesh + E1-b1 shader）

> **文档版本**：v2.2 · 对应引擎 **v2（开发中）** · 更新 2026-12-01
> v2.2 变更：E1-b2b 落地——`MeshVertex` 加 `Vec2 uv`（24 → 32 字节）；shader 加 UV 通道 + `sampler2D uTexture` 采样；新增 `initDefaultTexture()`（1×1 白纹理，texture==0 时绑定）；`Material::texture` 语义写定。收尾性能基准数据见 dev 文档第 13 节。
> v2.1 变更：E1-b1 落地——shader 版本行按平台生成（桌面 `330 core` / GLES `300 es`，源码主体共用）；`Renderer::init` 新增 `bool gles = false` 参数；开启深度测试（`fill` 清 `GL_DEPTH_BUFFER_BIT`，3D 绘制开、2D 绘制关）。
> v2.0 变更：E1-c 新增 retained 绘制路径——`MeshHandle` / `MeshVertex` / `Material` / `MeshEntry` 四个类型，`createMesh()` / `drawMesh()` / `destroyMesh()` 三个函数；顶点 shader 的 `gl_Position` 从 `vec4(aPos.xy, 0.0, 1.0)` 改为 `vec4(aPos, 1.0)`（让 z 穿过去）。原 2D immediate-mode 接口全部保留，v1 文档见 `renderer.cpp.api.md`（冻结）。
> 头文件：`gfx/renderer.hpp`。最后核对：2026-12-01。

---

## 1. 两套绘制路径并存

| 路径 | 接口 | 顶点从哪来 | 何时上传 GPU | 用途 |
|---|---|---|---|---|
| immediate（v1 保留） | `drawShape` + `Line2/Rect2/...` | 每次调用现拼 float 数组 | 每次绘制都 `gBufferData` | game 侧 2D 电路图（已冻结） |
| **retained（E1-c 新增）** | `createMesh` → `drawMesh` → `destroyMesh` | 调用方构造 `MeshVertex[]` | **只在 createMesh 时上传一次** | editor 的 3D 场景 |

两套共用同一个 `shaderProgram` 和同一组 uniform（`uMVP` / `uColor`）。因此 **shader 的改动会影响双方**——E1-c 把 `aPos.xy` 改成 `aPos`，2D 顶点 z 恒为 0，行为不变（已回归验证）。

---

## 2. 新增类型

```cpp
using MeshHandle = uint64_t;   // 0 = 无效；单调递增、不回收

struct MeshVertex {
    Vec3 pos;      // 偏移  0 字节，3 个 float
    Vec3 normal;   // 偏移 12 字节，3 个 float
    Vec2 uv;       // 偏移 24 字节，2 个 float（E1-b2b 新增）
};                 // sizeof = 32 字节，标准布局

struct Material {
    Vec4     baseColor;    // E1 只用 rgb 三分量，alpha 恒为 1（shader 是 vec3 uColor）
    uint64_t texture = 0;  // 资源 id；0 = 用 1×1 白纹理（乘 1，纯色不变）；非 0 = 调用方须已绑纹理到 unit 0
};

struct MeshEntry {         // 渲染器内部用，上层一般不碰
    GLuint vao = 0, vbo = 0;
    int vertexCount = 0;
    GLenum mode = GL_TRIANGLES;
};
```

**顶点布局**：`MeshVertex` 是 8 个连续 float（pos 3 / normal 3 / uv 2），**stride = 32 字节**。GPU 侧 attribute 0 = pos、1 = normal、2 = uv。createMesh 里 stride 用 `sizeof(MeshVertex)`、偏移用 `offsetof(MeshVertex, uv)` 取，不写死数字——所以 b2b 从 24 加到 32 字节时 Mesh 代码一行没改，已上传的 Mesh 也自动适配。

2D 的 VAO 只有 attribute 0；aNormal / aUV 读到默认 `(0,0,0)`，fragment 的零法线 early-return 让 2D 走纯色分支，不会被采样影响。

---

## 3. 三个新函数

### `MeshHandle createMesh(const MeshVertex* verts, int vertexCount, GLenum mode = GL_TRIANGLES)`

**作用**：把 CPU 里的一份顶点数组一次性上传显存，返回编号（handle）供以后反复绘制。

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `verts` | 指向连续 `MeshVertex` 数组的指针 | 空指针 → `LOG_ERROR`，返回 0；指向已释放内存 → 读到垃圾数据 |
| `vertexCount` | **顶点个数**（不是 float 数、不是字节数），上传字节数 = `vertexCount * sizeof(MeshVertex)` | ≤0 → `LOG_ERROR`，返回 0；写大 → 越界读 |
| `mode` | 图元拓扑：`GL_TRIANGLES`（每 3 顶点一三角形）/ `GL_TRIANGLE_FAN` 等 | 无效枚举 → 绘制阶段静默不出图 |

**返回**：从 1 开始单调递增的编号；0 表示创建失败。**不是数组下标**，内部是 `FlatMap` 哈希查找，不能拿去索引数组。

**边界**：调用方负责顶点数据的生命周期——上传完成后 CPU 侧数组即可释放。

---

### `void drawMesh(MeshHandle h, const Mat4& mvp, const Mat4& model, const Material& mat)`

**作用**：用已上传的顶点画一遍。一帧画多次、连续画多帧，都不再传顶点数据。签名在 E1-b2a 加了 `model` 参数，完整参数表见本文第 6 节。

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `h` | `createMesh` 的返回值 | 0 → 静默返回；未找到 → `LOG_ERROR` 后返回，不崩 |
| `mvp` | **调用方算好的** P × V × M（投影 × 视图 × 模型） | 矩阵顺序写反 → 画面飞掉；函数内部**不叠加** `projection`/`view`，传什么用什么 |
| `model` | M，只给法线变换用（E1-b2a 新增） | 详见第 6 节 |
| `mat` | 材质；`baseColor.rgb` 送 `uColor`，`texture` 决定采样（E1-b2b） | alpha 被丢弃；`texture==0` 绑白纹理乘 1，非 0 时调用方须已绑纹理 |

**为什么 mvp 从外面传**：2D 的 `drawShape` 是内部 `multiply(projection, view)`——全屏一套矩阵。3D 每个物体的模型矩阵都不同，engine 不知道物体在哪，必须由上层（editor）算完传进来。这就是 `MeshHandle + Mat4` 边界在代码里的落点。

---

### `void destroyMesh(MeshHandle h)`

**作用**：释放该 Mesh 的 VAO/VBO 并从哈希表移除。

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `h` | 要销毁的编号 | 0 或重复销毁 → **静默返回**（幂等，和 `entity::destroy` 一致），不打日志 |

**必须显式调用**：VBO 在显存里，不删不会自动回收；场景编辑久了会持续涨。

**上下文丢失时**：handle 是易失的，必须全部作废重建；重建由 editor 侧 Asset 层负责，engine 第一版不管。

---

## 4. public 成员变化

无新增 public 成员。`nextMeshId_`（单调递增发号器）和 `meshes_`（`FlatMap<MeshHandle, MeshEntry>`）都是 private。原有 `VAO` / `VBO` 仍专属于 2D immediate 路径——**createMesh 不得覆盖它们**（E1-c 实测发现并已修复，见 v2 dev 文档）。

---

## 5. E1-b1：shader 版本切换与深度测试

### 5.1 `init` 签名变化

```cpp
void init(int major, int minor, bool gles = false);   // 新增第三个参数，默认 false
```

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `major` / `minor` | 上下文 GL 版本，桌面传 3/3 | 拼错版本行 → shader 编译失败（运行时字符串错误，C++ 编译发现不了） |
| `gles` | `false` → 版本行 `330 core`；`true` → `300 es`。桌面上下文传 `true` 会因 `es` profile 不匹配而编译失败 | 桌面误传 `true` → shader 链接失败 → 全黑 |

默认 `false` 保证现有 game 侧调用（两参数）不用改。shader 主体（attribute 声明、main 函数）桌面与 GLES 共用，只有版本行不同——已查证：`in`/`out`、`layout(location=N)`、`out vec4 FragColor` 在 GLSL 330 core 与 GLSL ES 3.00 两边语法一致。

### 5.2 `glslVersionLine`（renderer.cpp 内部 static 函数）

**作用**：拼出 shader 第一行，例如 `#version 330 core\n` 或 `#version 300 es\n`。

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `major` / `minor` | GL 版本，与 `init` 的同名参数一致 | 同上 |
| `gles` | 决定尾缀是 `es` 还是 `core` | 同上 |

实现用 `%d%d%s`：minor < 10 时补一个 `0`（3/3 → `330`；3/0 → `300`），minor ≥ 10 时直接拼（如真有 4/11 → `411`）。**注意**：GLSL 版本号的规范算法是 `major * 100 + minor * 10`，字符串拼法只在两个版本号都是个位数时与之一致；GL/GLES 的 minor 恒为个位数，所以实际不会出错。`minor >= 10` 那个分支是死代码。只在内部用，不对外暴露。

### 5.3 深度测试规则（重要）

| 绘制路径 | 深度测试状态 | 原因 |
|---|---|---|
| `drawMesh`（3D） | `glEnable(GL_DEPTH_TEST)` | 3D 靠深度值决定遮挡，与绘制顺序无关 |
| `drawShape` / `Line2` / `Rect2`...（2D） | `glDisable(GL_DEPTH_TEST)` | 2D 顶点 z 恒为 0，深度全相同，`GL_LESS` 会让后画的通不过；2D 靠画家算法（后画覆盖先画） |

`fill()` 清屏时同时清 `GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT`，否则深度值跨帧残留，3D 物体第二帧起会互相误挡。

**踩坑**：第一版 `drawShape` 误写成 `glEnable`，实测两个重叠矩形后画的绿完全消失（只有先画的红 24000 像素），改为 `glDisable` 后绿 4800 / 红 19201，画家算法恢复。详见 v2 dev 文档第 7 节。`glEnable` / `glDisable` 是 GL 1.0 函数，`opengl32.dll` 直接导出，**不需要加 loader 函数指针**。

---

## 6. E1-b2 法线方案与接口预留（决策已定，2026-12-01）

**法线变换采用方案 C**：`drawMesh` 增加 `model` 参数，shader 里 `vNormal = mat3(transpose(inverse(uModel))) * aNormal;`。顶点可共享、支持非均匀缩放、不需要 C++ 求逆。

**性能瓶颈时切方案 D**（详见 v2 dev 文档第 9 节）：切换只改 engine 内部——renderer 用 `model` 算 3×3 法线矩阵传 `uNormalMatrix` uniform，shader 那行改成 `uNormalMatrix * aNormal;`。`drawMesh` 签名与 editor 调用**零改动**。

### `void drawMesh(MeshHandle h, const Mat4& mvp, const Mat4& model, const Material& mat)`（E1-b2a 已落地）

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `mvp` | P × V × M，给顶点位置用 | 顺序反 → 画面飞掉 |
| `model` | M，只给法线用。当前允许含旋转/平移/缩放 | 传缩放矩阵时方案 C 仍正确；方案 B 会错（这是选 C 的原因） |

两个矩阵都由调用方算，engine 不碰语义。`mvp` 里的 M 和 `model` 应一致（同一个物体的同一个变换）。

### `void setLight(const Vec3& dir, const Vec3& color, const Vec3& ambient)`（E1-b2a 已落地）

**作用**：设置全局方向光，整场景共享，不属于任何物体或材质（E0.5 已拍板）。

| 参数 | 是什么 | 传错会怎样 |
|---|---|---|
| `dir` | **指向光源**的单位向量（世界空间），`(0,0,1)` = 光从正前方照来 | 非单位向量 → 亮度溢出；传反了 → 受光面变背光面 |
| `color` | 光色 × 强度，`(1,1,1)` 白光标准强度 | `>1` 过曝；`(0,0,0)` 只剩环境光 |
| `ambient` | 环境光底色，背光面也可见 | `(0,0,0)` 背光全黑；太大 → 画面发灰没对比 |

函数内部只改成员值；三个 uniform 在 `drawMesh` 里和 `uColor` 一起设置，不依赖调用顺序。

---

## 7. E1-b2b：纹理采样与默认纹理

### `void initDefaultTexture()`（E1-b2b 已落地）

**作用**：创建一张 1×1 白色纹理绑到 unit 0，并把 sampler `uTexture` 设为读 unit 0。这样 `texture == 0` 的 Mesh 采样到 `(1,1,1)`，乘上去等于没乘，纯色画面不变。**参数**：无。在 `init()` 里 `init_VAO_read3()` 之后自动调用，调用方不用管。

**为什么不绑就出错**：shader 里有 `texture(uTexture, vUV)`，sampler 必须指向一张真实纹理，否则采样未定义（通常全黑）。白纹理就是"空贴图"的占位符。

**三层间接**（sampler → 纹理单元 → 纹理对象）：shader 的 sampler 存的是**单元编号**不是纹理对象名。函数里 `gActiveTexture(GL_TEXTURE0)` 选中 unit 0 → `gBindTexture` 把白纹理挂进去 → `gUniform1i(uTextureLoc, 0)` 告诉 sampler 读 unit 0。三句必须对上；`gUniform1i` 那个 `0` 是单元号，不是 `defaultTexture_`（后者可能是 3、5、7 任意编号）。

### 纹理绑定约定（`drawMesh`）

| `Material::texture` | engine 行为 | 调用方责任 |
|---|---|---|
| `0` | `gBindTexture(GL_TEXTURE_2D, defaultTexture_)` | 无，直接用纯色 |
| 非 `0` | **不碰任何纹理绑定** | 必须提前把自己的纹理绑到 unit 0 |

⚠️ 非 0 时绝不能把 `mat.texture`（Asset id）直接当 GLuint 纹理对象名去绑——id 和 GL 对象名是两套编号。第一版踩过这个坑（dev 文档踩坑 9）。Asset 层加载纹理、生成 GL 对象名、绑定的职责都在 editor 侧，engine E1 不碰。

**GLSL 采样行**：`FragColor = vec4(lit * texture(uTexture, vUV).rgb, 1.0);`，`texture()` / `sampler2D` 在 GLSL 330 core 与 GLES 3.00 都是公共语法，sampler 有默认精度不用额外声明。
