# renderer.cpp v2 实现详解（E1-c Mesh + E1-b1 shader）

> **文档版本**：v2.3 · 对应引擎 **v2（开发中）** · 更新 2026-12-01
> v2.3 变更：E1-b2b 落地——`MeshVertex` 加 `Vec2 uv`（24 → 32 字节）、shader UV 通道 + 纹理采样、新增 `initDefaultTexture()`、纹理绑定约定写定。第 12 节记实现详解与 6 项验证、踩坑 9、第 13 节记收尾性能基准（方案 D 未到切换时机）。
> v2.2 变更：E1-b2a 落地——shader 加 `aNormal` + 全局方向光 + 方案 C 法线逆转置；`drawMesh` 加 `model` 参数；fragment 加 `precision highp float`；新增 `setLight()`。第 9 节记方案 C 决策（D 备用）、第 11 节记实现详解与 5 项验证。
> v2.1 变更：E1-b1——shader 版本行按平台生成、init 加 `gles` 参数、深度测试三处改动（`init` 开 / `fill` 清深度位 / `drawShape` 关 `drawMesh` 开）；新增实测踩坑 5（drawShape 误开深度测试）。v1 的 2D 实现详解见 `renderer.cpp.dev.md`（冻结版，仍准确描述 2D 路径）。
> v2.0 变更：E1-c 新增 retained Mesh 路径，三个函数 + 四个类型；共享 shader 的 `gl_Position` 改为 `vec4(aPos, 1.0)`。
> 对应源码：`gfx/renderer.cpp`（288 行）、`gfx/renderer.hpp`（71 行）。最后核对：2026-12-01。

---

## 0. 这一轮改了什么（总览）

| 文件 | 改动 | 行号 |
|---|---|---|
| `renderer.hpp` | `using MeshHandle = uint64_t` | 11 |
| | `struct MeshVertex { Vec3 pos; Vec3 normal; }` | 13–16 |
| | `struct Material { Vec4 baseColor; uint64 texture=0; }` | 18–21 |
| | `struct MeshEntry { vao/vbo/vertexCount/mode }` | 23–27 |
| | 私有 `nextMeshId_=1` + `FlatMap<MeshHandle,MeshEntry> meshes_` | 33–34 |
| | 三个函数声明 | 60–62 |
| `renderer.cpp` | shader `vec4(aPos.xy, 0.0, 1.0)` → `vec4(aPos, 1.0)` | 10 |
| | `createMesh` | 167–196 |
| | `drawMesh` | 198–212 |
| | `destroyMesh` | 214–223 |
| `core/math.hpp` | 新增 `struct Vec4`（为 `Material::baseColor`） | 37–41 |
| `gfx/gl.hpp/.cpp` | 新增 `gDeleteBuffers` / `gDeleteVertexArrays` 函数指针 + GLOAD | 39–40 / 46–47 / 74 |

**E1-b1 增量（v2.1）**：

| 文件 | 改动 | 行号 |
|---|---|---|
| `renderer.hpp` | `init(int, int, bool gles = false)` | 46 |
| `renderer.cpp` | `glslVersionLine()`（static） | 4–9 |
| | `buildVertexShader` / `buildFragmentShader` 加 `gles` 参数，版本行改用 `glslVersionLine` | 11–31 |
| | `init` 加 `glEnable(GL_DEPTH_TEST)` + `gles` 转发 | 52–55 |
| | `drawShape` 开头 `glDisable(GL_DEPTH_TEST)` | 91 |
| | `fill` 清 `GL_COLOR_BUFFER_BIT \| GL_DEPTH_BUFFER_BIT` | 105 |
| | `drawMesh` 开头 `glEnable(GL_DEPTH_TEST)` | 208 |

---

## 1. 为什么把 Mesh 放进 renderer，不新建 mesh.cpp

Mesh 要复用 renderer 的 `shaderProgram` 和 `uMvpLoc` / `uColorLoc`。拆成独立文件就得让两边互相 include，或者把 uniform 位置传来传去。让它成为 renderer 管的一类资源，改动最小。

代价是 renderer 现在同时管 immediate（2D）和 retained（3D）两条路径，文件变长。E1-b 改 shader 时若觉得臃肿再拆不迟，现在不为假想问题动结构。

---

## 2. 顶点布局：attribute 0 = pos，attribute 1 = normal

```cpp
gBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(MeshVertex), verts, GL_STATIC_DRAW);
gVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)0);
gVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)offsetof(MeshVertex, normal));
gEnableVertexAttribArray(0);
gEnableVertexAttribArray(1);
```

- `MeshVertex` 是标准的"两个 Vec3 拼在一起"：6 个 float、24 字节，无填充。`sizeof` / `offsetof` 而不是硬写 24 / 12——以后加 UV 字段不会漏改。
- **stride 的单位是字节**（24），不是 float 个数（6）。这是 `gVertexAttribPointer` 第 5 个参数最容易犯的错。
- 当前 shader 只有 `layout(location=0) in vec3 aPos`，**没有** location=1。启用一个没有对应 active attribute 的通道是合法的，GL 只是不读它。E1-b 在 shader 里补 `layout(location=1) in vec3 aNormal;` 后，已创建的 Mesh 一行都不用改——这就是提前占位的价值。

---

## 3. 逐函数详解

### 3.1 `createMesh`（167–196 行）

**作用 + 参数**见 v2 api 文档第 3 节。实现步骤：

1. 输入防御：`vertexCount<=0 || verts==nullptr` → `LOG_ERROR`，返回 0。
2. `MeshHandle id = nextMeshId_++`——单调发号，0 留作无效值。
3. **`GLuint vao=0, vbo=0;` 局部变量**（关键，见第 4 节坑 1）→ `gGenVertexArrays` / `gGenBuffers` → 绑定 → `gBufferData(..., GL_STATIC_DRAW)`。用 `GL_STATIC_DRAW` 而不是 2D 的 `GL_DYNAMIC_DRAW`：Mesh 一次上传反复画，符合静态用法。
4. 两条 attribute（见第 2 节）→ `gBindVertexArray(0)` 解绑。
5. 填 `MeshEntry{vao, vbo, vertexCount, mode}` → `meshes_.insert(id, entry)` → 返回 id。

`FlatMap::insert` 在 key 已存在时返回 `nullptr`，但 id 单调递增不会重复，所以这里没检查返回值。

### 3.2 `drawMesh`（198–212 行）

1. `h==0` 直接 return；`meshes_.find(h)` 为空 → `LOG_ERROR` 后 return。
2. `gUseProgram` → `gBindVertexArray(entry->vao)`——注意只绑 VAO，不再 `gBindBuffer`：VBO 和 attribute 状态已经记录在 VAO 里。这正是 retained 比 immediate 少一次状态设置的地方。
3. `gUniformMatrix4fv(uMvpLoc, ...)` + `gUniform3f(uColorLoc, mat.baseColor.x/.y/.z)`。
4. `glDrawArrays(entry->mode, 0, entry->vertexCount)`——顶点数直接取 `MeshEntry`，不用像 2D 那样 `nFloats/3` 换算。

**不叠加 `projection/view`**：MVP 由上层算好传进来。这条边界是 editor 与 engine 解耦的核心（editor 自持对象模型，只把 `MeshHandle + Mat4` 交给 engine）。

### 3.3 `destroyMesh`（214–223 行）

`h==0` 或查不到 → 静默 return（幂等）→ `gDeleteBuffers` / `gDeleteVertexArrays` → `meshes_.erase(h)`。

删除顺序：先 buffer 后 array，两者互不依赖，但按"先内容后容器"的顺序写更清晰。

---

## 4. 实测踩坑记录（E1-c）

### 坑 1：createMesh 误用成员 VAO/VBO（严重，已修）

第一版写成：

```cpp
gGenVertexArrays(1, &VAO);   // VAO 是 Renderer 成员，2D 专用
gGenBuffers(1, &VBO);
```

后果链：
1. 成员的 VAO/VBO 本是 `init_VAO_read3()` 为 2D 建的（stride 12，只有 attribute 0）。被 mesh 的 VAO（stride 24，attribute 0+1）覆盖后，`drawShape()` 绑到 mesh 的 VAO，拿 stride 24 去读 stride 12 的 2D 数据 → 2D 图元坐标全错。
2. 创建第二个 mesh 会再次覆盖成员；`destroyMesh` 删掉它之后，成员成了悬空句柄，下一次 2D 绘制是未定义行为。

**修法**：`createMesh` 里用局部 `GLuint vao=0, vbo=0`，全程只用局部变量。实测验证：`createMesh` 前后成员 VAO/VBO 保持 1 不变，销毁后仍为 1。

### 坑 2：shader 写成 `vec4(aPos.xy, 1.0)`（致命，已修）

`aPos.xy` 是 vec2，加一个 float 只有 3 个分量，凑不齐 vec4。GLSL 编译器报 `error C1067: too little data in type constructor`，vertex shader 编译失败 → program 链接失败 → uniform 位置全是 -1 → **2D 和 3D 一起黑屏**。

**修法**：`vec4(aPos, 1.0)`。2D 顶点的 z 恒为 0，所以行为不变，已回归验证（Rect2 仍画出 10000 个绿色像素）。

**教训**：C++ 编译通过 ≠ GLSL 编译通过。shader 源码是运行时字符串，必须实际创建 GL 上下文编译并检查 `GL_LINK_STATUS` 才算验证。

### 坑 3：类型名拼成 `MechVertex`（已修）

骨架定的是 `MeshVertex`，第一版写成 `MechVertex`。内部自洽能编译，但和文档/后续 editor 代码对不上。已统一为 `MeshVertex`。

### 坑 4：destroyMesh 对重复销毁打 LOG_ERROR（已修）

幂等约定是"静默返回"。第一版写了 `LOG_ERROR << "MeshHandle:无效输入"`，第二次销毁会刷错误日志。已改为静默；`drawMesh` 的无效 handle 仍保留 LOG_ERROR（那是真正的调用错误）。

---

## 5. 验证结果（2026-11-30，离屏测试 `D:\work\mesh_test.cpp`）

| 检查项 | 结果 |
|---|---|
| shader program `GL_LINK_STATUS` | 1（链接成功） |
| handle 单调 | h1=1, h2=2 |
| createMesh 不污染成员 VAO/VBO | 1 → 1（不变） |
| 画红色三角形读回像素 | 16040 个红像素（预期 >10000） |
| destroy 两次 + draw 无效 handle | 不崩 |
| destroy 后成员 VAO | 仍为 1 |
| **2D 回归**：createMesh 后画 Rect2 | 10000 个绿像素（2D 未被带坏） |

测试文件不进仓库，与历次 E1-a 测试同样放 `D:\work`。

---

## 7. E1-b1 实现详解（2026-12-01）

### 7.1 shader 版本行：为什么能共用一份源码

查证结论（GLSL 330 core 与 GLSL ES 3.00 规范）：`in`/`out` 关键字、`layout(location = N)` 顶点输入、自定义 `out vec4 FragColor`、`uniform mat4` 两边语法一致；`precision` 限定符在桌面被允许但无语义（本轮 shader 还没用到，b2 加光照时按 GLES 公共子集写即可）。因此只把**第一行**做成可拼，其余源码不写两份。

```cpp
static std::string glslVersionLine(int major, int minor, bool gles) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "#version %d%d%s %s\n",
                  major, minor, minor >= 10 ? "" : "0", gles ? "es" : "core");
    return buf;
}
```

`%d%d%s` 三段的含义：major + minor + 补零（minor 是一位数时补 `0`，让 `3/0` 拼出 `300` 而不是 `30`），再接 profile。这个拼法在 major、minor 都是个位数时结果正确——它恰好等于 GLSL 的版本号算术 `major * 100 + minor * 10`。

用户落码时把骨架写死的 `%d%d0` 改成按 `minor >= 10` 判断补零。核对结论：**这个分支是死代码，且逻辑不成立**——GL/GLES 规范的 minor 恒为个位数（OpenGL 4.6 之后是 5.0，不存在 4.11；GLES 3.2 之后是 3.3），走不到；万一真传 `minor=11`，拼出的 `411` 也不符合 GLSL 规则，正确值应是 `4*100 + 11*10 = 510`。所以"更稳"的说法不成立，实测通过只说明个位数版本都对。

更简洁严谨的写法是直接算：`snprintf(buf, sizeof(buf), "#version %d %s\n", major * 100 + minor * 10, gles ? "es" : "core");`。当前实现保留即可，不必为假想版本改。

`init(major, minor, gles = false)` 把 `gles` 转发给两个 build 函数。默认参数保证 game 侧两参数调用不变。

### 7.2 深度测试三处改动与画家算法冲突

| 位置 | 改动 | 为什么 |
|---|---|---|
| `init` 第 53 行 | `glEnable(GL_DEPTH_TEST)` | 全局打开深度测试 |
| `fill` 第 105 行 | `glClear(COLOR \| DEPTH)` | 每帧清深度缓冲，否则跨帧残留 |
| `drawShape` 第 91 行 | `glDisable(GL_DEPTH_TEST)` | 2D 顶点 z=0，深度全等，必须退回画家算法 |
| `drawMesh` 第 208 行 | `glEnable(GL_DEPTH_TEST)` | 3D 靠深度决定遮挡，与顺序无关 |

`glEnable` / `glDisable` 是 GL 1.0 函数，`opengl32.dll` 直接导出，和 `glClear` 一样直接调，**不需要 `GLOAD` 函数指针**。这是它们与 shader/VBO 类函数（必须运行时取地址）的根本区别。

### 7.3 坑 5：drawShape 误开深度测试（实测发现，已修）

第一版 `drawShape` 写成 `glEnable(GL_DEPTH_TEST)`。实测两个重叠 2D 矩形（大红先画、小绿后画）：

```
未修：绿 0 像素，红 24000       ← 后画的绿全被丢弃
已修：绿 4800，红 19201          ← 绿正确盖在红上
```

根因：`ortho2D` 把所有 2D 顶点映射到同一 NDC z，深度值全等于 0.5。默认 `GL_LESS` 比较下，后画的绿 `0.5 < 0.5` 为假 → 被丢弃。2D 图元之间没有深度差异，深度测试在这里只有坏处。

**教训**：3D 与 2D 混在同一 renderer 里时，深度测试状态必须**按绘制路径切换**，不能全局一开了之。

---

## 8. 验证结果

### E1-b1（2026-12-01，离屏测试 `D:\work\shader_b1_test.cpp`）

| 检查项 | 结果 |
|---|---|
| shader `GL_LINK_STATUS` | 1 |
| 版本行：vs/fs × (3,3,false) / (3,0,true) | 均正确输出 `330 core` / `300 es` |
| 深度遮挡：近红先画、远绿后画 | 红 2777 像素，绿 0（近的挡住远的） |
| 2D 画家算法：大红先画、小绿后画 | 绿 4800、红 19201（后画的绿盖住红） |

测试文件不进仓库，与历次 E1 测试同样放 `D:\work`。

### E1-c（2026-11-30，见第 5 节）

（表格保留，见上文）

---

## 9. 法线变换方案：C 现在用，D 留作性能瓶颈时切（2026-12-01 拍板）

**GLSL 内置能力查证**：`inverse()` / `transpose()` 在 GLSL 330 core 与 GLSL ES 3.00 都是内置函数，桌面/移动端公共子集都有，不需要自己写求逆。所以"没有 C++ 求逆就不能正确变换法线"这个前提不成立。

**四方案对比**：

| 方案 | 顶点共享 | 非均匀缩放 | C++ 求逆 | 接口稳定性 |
|---|---|---|---|---|
| A. CPU 烘焙世界坐标 | ✗ 每物体一份、移动重传 | ✓ | 需要 | 必改 |
| B. `mat3(model)` | ✓ | ✗ 缩放就错 | 不需要 | 以后得改 shader |
| **C. shader 内置逆转置（采用）** | ✓ | ✓ | **不需要** | **一次定死** |
| D. CPU 算 normalMatrix 传 uniform（备用） | ✓ | ✓ | 需要 | 与 C 同接口 |

**方案 C 的 shader 关键行**：`vNormal = mat3(transpose(inverse(uModel))) * aNormal;`；`drawMesh` 加 `model` 参数（只用于法线，`mvp` 仍由调用方算好）。

**为什么是 C 不是折中方案 B**：B 的"禁止缩放"是隐蔽债——压扁物体做抽屉时受光面会一半亮一半暗，很难联想到法线矩阵。B 和 C 切 D 的成本一样，选现在就正确的。

**切换到 D 的触发条件**：性能基准显示 `inverse(mat4)` 逐顶点重复计算成为瓶颈时。切换动作只有两处，**对外接口零改动**：

1. renderer 内部：`drawMesh` 里用 `model` 算 3×3 法线矩阵（这时才写 C++ 求逆），存进 `uNormalMatrix` uniform
2. shader：`mat3(transpose(inverse(uModel))) * aNormal` → `uNormalMatrix * aNormal`

`drawMesh(h, mvp, model, mat)` 签名不变，editor 侧全部调用不变——`inverse` 在 GPU 还是 CPU 算对调用方透明。这就是"选一个以后容易接 D 的方案"的落点。

**另一个查证点（影响 GLES 可用性）**：GLSL ES 3.00 的 fragment shader **没有默认 float 精度**，必须在版本行之后写 `precision highp float;`，否则移动端编译失败。桌面 GLSL 330 接受这行（允许但忽略），所以放在共用源码里，两边都能编译。

---

## 10. 遗留 / 下一步

- **E1-b2a（已完成）**：shader 加 `aNormal` + 全局方向光 + 方案 C 法线逆转置，见第 11 节。
- **E1-b2b（已完成）**：UV 字段（`MeshVertex` 24 → 32 字节）+ shader 纹理采样分支 + 默认白纹理，见第 12 节。
- **没有 EBO**：`gl.hpp` 还没有 `gDrawElements`，顶点索引靠重复顶点凑，Mesh 增强块再补。
- **纹理资源管理**：采样分支已就绪，但纹理加载/GL 对象创建/绑定归 editor Asset 层，engine E1 不碰。`Material::texture` 非 0 时调用方须自己绑到 unit 0。
- **上下文丢失**：MeshHandle 易失，重建归 editor Asset 层。E1-e（多平台）前要定好接口。
- **性能基准（已完成）**：见第 13 节。当前规模下逐顶点 `inverse` 开销极小，方案 D 未到切换时机。

---

## 11. E1-b2a 实现详解与验证（2026-12-01）

### 11.1 shader 关键行

vertex shader：
```glsl
layout (location = 1) in vec3 aNormal;
uniform mat4 uModel;
out vec3 vNormal;
...
if (dot(aNormal, aNormal) < 0.0001) {
    vNormal = vec3(0.0);
} else {
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
}
```
**那个 `if` 不能省**：2D VAO 只启用 attribute 0，aNormal 读到默认值 `(0,0,0)`；对零矩阵求逆是未定义行为，可能算出 NaN，而 NaN 的任何比较都为 false，会让 frag 的 `dot(vNormal,vNormal) < 0.0001` 拦不住，2D 画面变黑。分支让 2D 顶点根本不进 `inverse()`。

fragment shader：
```glsl
precision highp float;   // 必须紧跟版本行，GLES ES 3.00 fragment 无默认 float 精度
...
if (dot(vNormal, vNormal) < 0.0001) {
    FragColor = vec4(uColor, 1.0);   // 2D 纯色，不参与光照
    return;
}
vec3 N = normalize(vNormal);
float d = max(dot(N, uLightDir), 0.0);
FragColor = vec4(uColor * (uAmbient + uLightColor * d), 1.0);
```
`precision` 桌面 330 接受但忽略、GLES 3.00 必需，所以能放共用源码里。

### 11.2 踩坑 6：uniform 重复声明

`renderer.hpp` 第一版把第 45 行 `GLint uColorLoc = -1, uAspectLoc = -1, uMvpLoc = -1;` 又复制了一遍，和第 46 行新加的四个 uniform 并列 → `redeclaration` 编译错误。骨架的写法是**替换**那一行（新行要包含旧三个字段），不是新增一行。已修。

### 11.3 验证结果（2026-12-01，离屏测试 `D:\work\shader_b2a_test.cpp`）

| 检查项 | 结果 |
|---|---|
| shader `GL_LINK_STATUS` | 1 |
| shader 源码含 aNormal / inverse / precision | 1 / 1 / 1 |
| 光照：朝光三角平均 R=208，背光 R=70 | 朝光明显更亮（衰减来自像素边界混合，方向正确） |
| **非均匀缩放法线**（方案 C 关键） | 单位 model R=175；`scaleX=4` R=119，符合逆转置预期（错用 `mat3(model)` 会是 ~255） |
| 2D 画家算法回归 | 绿 4801、红 19275，后画绿正确盖住红 |

第四项是选 C 不选 B 的实测证据：给 model 传 x 方向 4 倍缩放，逆转置把法线的 x 分量压小，亮度降到 119；如果按 B 的 `mat3(model)`，法线 x 分量被放大 4 倍，亮度会冲到 255 附近。

测试文件不进仓库，与历次 E1 测试同样放 `D:\work`。

---

## 12. E1-b2b 实现详解与验证（2026-12-01）

### 12.1 顶点布局 24 → 32 字节

`MeshVertex` 加 `Vec2 uv`（偏移 24），`createMesh` 加第三条 attribute：

```cpp
gVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)offsetof(MeshVertex, uv));
gEnableVertexAttribArray(2);
```

stride 用 `sizeof`、偏移用 `offsetof`（E1-c 就种下的写法），所以从 24 加到 32 字节时**这三条 attribute 一行都没改**——这是当时不硬写 `24` 的回报。测试确认 `sizeof=32`、offset `0 / 12 / 24`。

### 12.2 shader 采样三处

- vertex：`layout(location=2) in vec2 aUV; out vec2 vUV; ... vUV = aUV;`
- fragment：`in vec2 vUV; uniform sampler2D uTexture;`
- 光照行改为：`FragColor = vec4(lit * texture(uTexture, vUV).rgb, 1.0);`，其中 `lit = uColor * (uAmbient + uLightColor * d)`。

`texture()` / `sampler2D` 是 GLSL 330 core 与 GLES 3.00 公共语法；sampler 有默认精度，不用写 `precision` 限定符。2D VAO 无 attribute 2，aUV 读到 `(0,0)`，但 frag 的零法线 early-return 先返回纯色，采样分支根本不执行——安全。

### 12.3 默认白纹理的三层间接

`initDefaultTexture()` 9 行，核心是 sampler → 纹理单元 → 纹理对象三层：

```cpp
static const unsigned char white[4] = {255,255,255,255};  // 1×1 不透明白
gGenTextures(1, &defaultTexture_);        // 申请纹理对象名（空壳）
gActiveTexture(GL_TEXTURE0);              // 选中 unit 0
gBindTexture(GL_TEXTURE_2D, defaultTexture_);  // 挂到 unit 0
gTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,white);  // 上传像素
gTexParameteri(... MIN_FILTER, GL_NEAREST);   // 必须设，否则默认要 mipmap 会出黑块
gTexParameteri(... MAG_FILTER, GL_NEAREST);
gUseProgram(shaderProgram);
gUniform1i(uTextureLoc, 0);               // 0 = 单元号，不是纹理对象名
```

`gUniform1i` 的 `0` 是**纹理单元编号**，不是 `defaultTexture_`。必须在 `init_VAO_read3()` 之后调用（要用它取到的 `uTextureLoc`）。

### 12.4 踩坑 9：拿 Asset id 当 GL 对象名绑

`drawMesh` 第一版写成 `else gBindTexture(GL_TEXTURE_2D, mat.texture)`。`mat.texture` 是资源 id（uint64，将来由 Asset 层发号），GL 纹理对象名是另一套编号，直接用会绑到错误对象。约定：**非 0 时 engine 完全不碰绑定，调用方须自己绑到 unit 0**。测试第 5 项正是靠"自己绑棋盘格 + 传 `texture=1`"验证的。

另三处落码问题：init 漏调 `initDefaultTexture()`（默认纹理永远 0）；`GLuint ... uTextureLoc = -1` 类型错（uniform 位置必须 `GLint`，`-1` 是哨兵）；`LOG_INFO` 行 `uTexture Loc` 笔误把变量名拆开。

### 12.5 验证结果（2026-12-01，离屏测试 `D:\work\shader_b2b_test.cpp`）

| 检查项 | 结果 |
|---|---|
| `sizeof(MeshVertex)` / offsets | 32 / 0-12-24 |
| shader link / aUV / sampler / texture() | 1 / 1 / 1 / 1 |
| `uTextureLoc` | 6（非 -1） |
| 白纹理回归 | 朝光 R=255（lit=1.25 截到 255，×1.0 白纹理不变） |
| **UV 棋盘格四象限** | 左下红 / 右下绿 / 左上蓝 / 右上白，全对 |
| 2D 画家算法回归 | 绿 4800、红 19200 |

第 5 项是核心：调用方自己绑 2×2 棋盘格、传 `texture=1`，engine 不插手，四象限颜色全对——证明 UV 从顶点经 attribute 2 → vUV → `texture()` 整条链路通。

---

## 13. 收尾性能基准（2026-12-01，`D:\work\perf_bench.cpp`）

**方法**：离屏隐藏窗口（320×240），`glFinish()` 同步，每档预热 3 帧后测 20 帧取平均。**局限**：wall-clock、软件/驱动混合路径，只给数量级参考，不代表真机 GPU 帧率。

**A. 顶点数 vs 帧时间**（1 draw call，含逐顶点 `inverse`）：

| 顶点数 | ms/frame |
|---|---|
| 1,000 | 0.010 |
| 10,000 | 0.024 |
| 50,000 | 0.094 |

**B. draw call 数 vs 帧时间**（每个 3 顶点）：

| draw calls | ms/frame | μs/call |
|---|---|---|
| 20 | 0.045 | 2.2 |
| 100 | 0.128 | 1.3 |
| 500 | 0.626 | 1.3 |

**结论**：顶点数涨 50 倍，帧时间只涨约 9 倍（0.010 → 0.094 ms），逐顶点 `inverse(mat4)` 在当前规模下开销极小；draw call 稳定在 ~1.3 μs/call。**方案 D（CPU 法线矩阵）未到切换时机**——第 9 节的触发条件是"逐顶点 inverse 成为瓶颈"，实测数据明确还没到。真到几千物体 / 每帧百万顶点量级再切，切换动作见第 9 节（对外接口零改动）。
