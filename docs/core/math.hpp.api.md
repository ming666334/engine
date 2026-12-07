# math.hpp 对外接口（用户侧 / 引擎使用者视角）

> **文档版本**：v2.4 · 对应引擎 **v2（开发中）** · 更新 2026-11-30
> v2.4 变更：E1-c 新增 `Vec4`（`float x,y,z,w`，两个构造函数），供 `Material::baseColor` 使用；无运算方法，纯数据载体。
> v2.3 变更：E1-a 收官——新增 `rotateX()` / `rotateY()`（3D 绕 X/Y 轴旋转），19 项测试通过；**E1-a 3/3 完成**（perspective / Vec3+lookAt / rotateXYZ）。
> v2.2 变更：E1-a 新增 `lookAt()`（3D 视图矩阵，世界→相机空间），26 项测试通过；修类型表 Vec3 残留旧描述与 4.3 节的 Python 类比。
> v2.1 变更：E1-a 补齐 `Vec3` 五个运算（`-` / `dot` / `length` / `normalized` / `cross`），为 `lookAt` 铺路，16 项测试通过。
> v2.0 变更：E1-a 新增 `perspective()`（3D 透视投影），供 E1 的 3D 相机与编辑器视口使用。其余 v1 接口不变。

> 只记录 `core/math.hpp` 暴露的类型和函数——game 层 / 编辑器 / camera / renderer / text 能合法使用的全部内容。本文件是 header-only（约 121 行），`#include "math.hpp"` 即用，无链接步骤。内部实现细节见 `math.hpp.dev.md`。

声明文件：`core/math.hpp`　依赖：`#include <cmath>`（标准库）

---

## 1. 类型速查

| 类型 | 数据 | 用途 |
|---|---|---|
| `Vec2` | `float x, y` | 2D 点/向量/方向，引擎主力类型 |
| `Vec3` | `float x, y, z` | 3D 点/向量：v2.1 补齐了 `-`/`dot`/`length`/`normalized`/`cross`，供 `lookAt` 用 |
| `Vec4` | `float x, y, z, w` | v2.4 新增，纯数据载体（无运算方法）：`Material::baseColor` 用 |
| `Mat4` | `float m[16]` | 4×4 变换矩阵，**列主序**，直接喂给 OpenGL |
| `constexpr float PI` | `3.14159...f` | 角度/弧度换算 |

---

## 2. `Vec2`

```cpp
struct Vec2 {
    float x, y;
    Vec2();                          // (0,0)
    Vec2(float x, float y);
    Vec2 operator+(const Vec2& o) const;   // 分量加
    Vec2 operator-(const Vec2& o) const;   // 分量减
    Vec2 operator*(float s) const;         // 缩放（只有 Vec2*float，没有 float*Vec2）
    bool operator==(const Vec2& o) const;  // 精确比较，无 epsilon
    bool operator!=(const Vec2& o) const;
    float length() const;                  // √(x²+y²)
    Vec2 normalized() const;               // 单位向量；零向量返回 (0,0) 不崩溃
    float dot(const Vec2& o) const;        // x*o.x + y*o.y
};
```

要点：
- **值语义**：所有运算符返回新 `Vec2`，不改原对象。
- **乘法顺序**：写 `dir * 2.0f`，不能写 `2.0f * dir`（没有反向重载）。
- **`==` 是精确浮点比较**：浮点误差下可能不可靠，命中判定优先用 `geometry.hpp` 的 `contains`/`intersects`。
- **`normalized()` 零安全**：零向量返回 `(0,0)`，不用先判长度。

---

## 3. `Vec3`（了解即可）

```cpp
struct Vec3 {
    float x, y, z;
    Vec3(); Vec3(float x, float y, float z);
    Vec3 operator+(const Vec3& o) const;   // 分量加
    Vec3 operator-(const Vec3& o) const;   // 分量减（v2.1 补）
    Vec3 operator*(float s) const;         // 只有 Vec3*float
    float dot(const Vec3& o) const;        // 点乘（v2.1 补）
    float length() const;                  // √(x²+y²+z²)（v2.1 补）
    Vec3 normalized() const;               // 单位向量，零向量安全（v2.1 补）
    Vec3 cross(const Vec3& o) const;       // 叉积，垂直两者的向量（v2.1 补）
};
```

**v2.1 补齐说明**：v1 时 Vec3 只有 `+`/`*`，是给 3D 留的半成品；E1 的 `lookAt` 需要减/叉积/归一化/点乘，故一次补齐。仍**没有 `==`**（精确浮点比较在 3D 里更容易踩坑，需要时自己加容差）、没有 `float*Vec3` 反向重载、没有 `operator+=`。

**`cross` 的方向（最容易写反）**：`cross(a,b)` 得到一个同时垂直于 a、b 的向量，方向按右手定则，**且 `cross(a,b) = −cross(b,a)`**。lookAt 里 `cross(up, back)` 的顺序决定 right 轴指向右还是左，写反整个世界左右镜像。`(a×b)·a == 0` 可自测垂直性。

**验证状态**：2026-11-30 临时测试 `D:\work\vec3_test.cpp`（不进仓库）16 项全过——含叉积方向（x×y=+z）、反序取负、垂直性、长度、`normalized` 零向量安全，以及 lookAt 三轴正交场景。

---

## 3.5 `Vec4`（v2.4 新增）

```cpp
struct Vec4 {
    float x, y, z, w;
    Vec4();                              // (0,0,0,0)
    Vec4(float x, float y, float z, float w);
};
```

**作用**：给 `Material::baseColor` 提供带 alpha 的颜色载体，也是后续 3D 齐次坐标的备用类型。当前是**纯数据载体**——没有 `+` / `dot` / `normalized` 等任何运算方法（用不上就不加，保持最小）。

| 参数 | 是什么 / 传错会怎样 |
|---|---|
| 四个 `float` | 依次是 x/y/z/w。颜色场景下 w 就是 alpha；当前 shader 只读 rgb，w 传什么都无效 |

**注意**：E1 的 `drawMesh` 只把 `baseColor.x/.y/.z` 送进 `vec3 uColor`，alpha 会被丢弃（fragment shader 恒 `vec4(uColor, 1.0)`）。等 E1-b 把 shader 的 `uColor` 升成 `vec4` 后 alpha 才生效。

---

## 4. `Mat4` 与矩阵函数

### 4.1 `struct Mat4`

```cpp
struct Mat4 {
    float m[16];                 // 列主序：m[col*4+row]
    float* data();               // 传给 glUniformMatrix4fv 的指针
    const float* data() const;
};
```

⚠️ **没有构造函数**：必须写 `Mat4 r{};`（大括号清零），**不要写 `Mat4 r;`**——那是未初始化内存。全部 6 个函数都返回已构造好的 Mat4，使用者通常只接收返回值，不自己裸建。

**列主序约定**：内存布局 `m[col*4+row]`，和 OpenGL / GLSL `mat4` 一致，`data()` 可配 `GL_FALSE`（不转置）直接上传。

### 4.2 十个函数

```cpp
Mat4 identity();                                    // 单位矩阵
Mat4 ortho2D(float left, float right, float bottom, float top);  // 2D 正交投影 → NDC
Mat4 perspective(float fovY, float aspect, float nearZ, float farZ);  // 3D 透视投影 → NDC（v2 新增）
Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up);    // 3D 视图矩阵，世界→相机空间（v2 新增）
Mat4 translate2D(float x, float y);                 // 平移
Mat4 scale2D(float x, float y);                     // 缩放
Mat4 rotateX(float angle);                          // 绕 X 轴旋转（v2 新增）
Mat4 rotateY(float angle);                          // 绕 Y 轴旋转（v2 新增）
Mat4 rotateZ(float angle);                          // 绕 Z 轴旋转（angle 单位：弧度）
Mat4 multiply(const Mat4& a, const Mat4& b);        // 矩阵乘法：a*b = 先 b 后 a
```

**参数与语义表**

| 函数 | 关键参数 | 语义 / 陷阱 |
|---|---|---|
| `ortho2D` | 四条边界 | 把 `[left,right]×[bottom,top]` 映射到 NDC `[-1,1]²`。**要 y 翻转就传 `ortho2D(0, w, h, 0)`**（bottom=h, top=0 反着传是刻意的） |
| `perspective` | fovY（弧度）, aspect（宽/高）, nearZ, farZ | 3D 透视投影（近大远小）。**相机前方是 −Z，视锥 z 范围 `[−farZ, −nearZ]`**；单位=厘米。引擎默认值 nearZ=1 / farZ=10000。参数不叫 `near/far` 是为了避开 Windows 宏。详见 4.4 |
| `lookAt` | eye（相机位置）, target（看向的点）, up（大致朝上） | 3D 视图矩阵 V：把世界搬到相机空间。结果满足 eye→原点、target→(0,0,−距离)。up 只需大致方向，函数内部正交化。详见 4.5 |
| `translate2D` | x, y（像素/世界单位） | 平移量放在 `m[12]/m[13]` |
| `scale2D` | x, y 缩放系数 | 只缩 x/y，z 不动 |
| `rotateX` | angle（**弧度**，右手定则） | 绕 X 轴转：Y-Z 平面在动、X 轴固定。`+90°` 把 `(0,1,0)`→`(0,0,1)`、`(0,0,1)`→`(0,−1,0)`。详见 4.6 |
| `rotateY` | angle（**弧度**，右手定则） | 绕 Y 轴转：X-Z 平面在动、Y 轴固定。**符号与 X/Z 相反**（`+90°` 把 `(1,0,0)`→`(0,0,−1)`、`(0,0,1)`→`(1,0,0)`）——右手定则下 X 转向 −Z，不是笔误。详见 4.6 |
| `rotateZ` | angle（**弧度**） | 2D 屏幕平面用：数学坐标逆时针为正；**屏幕坐标（y向下）下视觉相反**，想"正角度=视觉逆时针"要传 `-angle`（text.cpp 就是这么做的） |
| `multiply` | a, b | **`a*b` 造出的组合变换 = 先做 b、再做 a**。参数越靠右，越先作用于顶点。详见下方 4.3 |

角度换算用 `PI`：`rotateZ(degrees * PI / 180.0f)`。三个 `rotate` 函数只改对应两轴，第三轴固定；组合旋转用 `multiply`（顺序敏感，见 4.3）。

### 4.3 `multiply(a, b)` 的顺序（最容易懵，单独讲）

**一句话**：`multiply(a, b)` 返回的矩阵作用到顶点上时，**b 先发生、a 后发生**。

把矩阵当成"搬动点的动作"，`multiply(a,b)` 就是造一个"先做 b、再做 a"的合并动作：

```cpp
// 想让点依次经历：平移 T → 缩放 S，写成 multiply(S, T)
Mat4 both = multiply(S, T);      // 从右往左读：先 T 后 S
Vec3 out = /* both 作用于点 */;   // 等价于先把点平移，再把结果缩放
```

- 为什么右边先？因为 OpenGL 用**列向量**：`A·B·v = A·(B·v)`，紧贴 v 的 B 先乘。`multiply` 只是把 `(A·B)` 预合成一个矩阵，不影响这个顺序。
- 数值验证：`v=(3,4)`，`T`=右移10、`S`=放大2 → `multiply(S,T)` 得 `(26,8)`（先平移后缩放）；`multiply(T,S)` 得 `(16,8)`（先缩放后平移）。**参数交换，结果不同**。
- 想让顶点依次经历 A→B→C，代码**反着写**：`multiply(C, multiply(B, A))`。
- 详细推导（含 `text.cpp` 的 T·R·T 拆解）见 `math.hpp.dev.md` 的 4.6 节。

### 4.4 `perspective(fovY, aspect, nearZ, farZ)` —— 3D 透视投影（v2 新增）

把视锥体里的点投影到 NDC `[-1,1]³`，**近大远小**。和 `ortho2D`（正交，远近一样大）是第 4 站的两种实现。

```cpp
Mat4 P = perspective(PI * 0.5f, 16.0f/9.0f, 1.0f, 10000.0f);
// fovY = 垂直视野角（弧度），90° 写 PI*0.5f
// aspect = 宽 / 高，宽屏要传真实比例，否则画面被拉伸
// nearZ / farZ = 视锥近远平面（厘米）；引擎默认 1 / 10000
```

**契约与陷阱**：

| 项 | 说明 |
|---|---|
| 相机前方 | **−Z 方向**。调用方要保证顶点已在相机空间且 z 为负——`perspective` 只管投影，不管把世界搬到相机空间（那是 `lookAt` 的 V 矩阵，E1-b 做） |
| 可见范围 | 相机空间 z ∈ `[−farZ, −nearZ]`；near 平面映射到 NDC z=−1，far 平面映射到 +1，区间外被 GPU 裁剪 |
| 深度精度 | 由 `farZ / nearZ` 比值决定，不是绝对值。比值越大远处越容易 z-fighting。**别把 farZ 贪大**；要看得更远就同时抬 nearZ |
| 参数名 | 刻意叫 `nearZ/farZ` 而非 `near/far`——`windows.h` 里 `near/far` 是历史遗留宏（定义成空），会破坏编译 |
| 向量输入 | 必须写 `(x, y, z, 1)`（第 4 分量=1 表示点）。w 分量由矩阵输出为 `−z`，GPU 自动做透视除法，不要自己除 |

**与 MVP 的配合**（顶点依次经历 模型 → 视图 → 投影）：

```cpp
Mat4 mvp = multiply(perspective(fovY, aspect, 1.0f, 10000.0f),
                    multiply(view, model));   // 从右往左作用：model → view → projection
glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.data());
```

着色器里照旧 `gl_Position = uMVP * vec4(aPos, 1.0);`，透视除法由 GPU 在顶点着色器之后自动完成，CPU/shader 都不用写除法。

**验证状态**：2026-11-29 用 10 项临时测试通过（near/far 端点 NDC z、w=−z_view、fov/aspect 边缘、近大远小、深度单调），测试文件在 `D:\work\perspective_test.cpp`，不进仓库。

### 4.5 `lookAt(eye, target, up)` —— 3D 视图矩阵（v2 新增）

把世界坐标搬到相机空间：相机在原点、看向 −Z。它是流水线第 3 站，`perspective` 的前置——`perspective` 假设相机已在原点，真实相机却站在任意 `eye`，`lookAt` 负责消除这个差。

```cpp
Mat4 V = lookAt(Vec3(0,0,500), Vec3(0,0,0), Vec3(0,1,0));
// eye=相机位置；target=看向的点；up=大致朝上的方向
// 结果：eye 变到原点，target 变到 (0,0,-500)，相机前方物体 z 为负
```

**契约与陷阱**：

| 项 | 说明 |
|---|---|
| 输出 | 视图矩阵 V，配合 `multiply(P, V)` 生成 VP；单独作用于点得相机空间坐标 |
| up 参数 | 只需大致朝上（通常 `(0,1,0)`），函数内部用叉积重新正交化，不必严格垂直 |
| **平行边界** | `up` 与 `eye−target` 平行时（正上往下看）叉积为零 → right/up′ 退化为零向量，画面翻转。**当前版本不加保护**，调用方要避免这种姿态 |
| 叉积顺序 | 内部 `cross(up, back)`，顺序决定 right 指向右还是左，写反世界左右镜像 |
| 单位 | 向量用世界单位（厘米），不影响数值本身，只影响 eye/target 的取值含义 |

**与 perspective 的配合**：

```cpp
Mat4 V = lookAt(eye, target, Vec3(0,1,0));
Mat4 P = perspective(PI*0.5f, w/float(h), 1.0f, 10000.0f);
Mat4 vp = multiply(P, V);                 // 先 V 后 P
glUniformMatrix4fv(uVp, 1, GL_FALSE, vp.data());
```

**验证状态**：2026-11-30 用 26 项临时测试通过——标准相机（原点→(0,0,−500)、eye→原点）、斜视相机三轴正交、组合 P×V 的近大远小、up 不垂直时的正交化、以及平行时的退化行为观察。测试文件在 `D:\work\lookat_test.cpp`，不进仓库。

### 4.6 `rotateX(angle)` / `rotateY(angle)` —— 3D 绕轴旋转（v2 新增，E1-a 收官）

三个 `rotate` 是同一个模式套三遍：绕哪根轴转，哪根轴就固定为 1，另外两根轴做 2D 旋转。矩阵里只有 4 个格子在动。

| 函数 | 动哪两根轴 | 固定轴 | `+90°`（右手定则）的效果 |
|---|---|---|---|
| `rotateX` | Y-Z | X | `(0,1,0)`→`(0,0,1)`、`(0,0,1)`→`(0,−1,0)` |
| `rotateY` | X-Z | Y | `(0,0,1)`→`(1,0,0)`、`(1,0,0)`→`(0,0,−1)` |
| `rotateZ` | X-Y | Z | `(1,0,0)`→`(0,1,0)`、`(0,1,0)`→`(−1,0,0)` |

**`rotateY` 的 `s` 符号与另两个相反**（右手定则下 X 转向 −Z），不是笔误。源码 120–136 行，列主序下标：`rotateX` 用 `m[5]/m[6]/m[9]/m[10]`，`rotateY` 用 `m[0]/m[2]/m[8]/m[10]`。三者都不改向量长度、不产生平移。

**不提供通用 `rotation(axis, angle)`**：任意轴旋转要罗德里格斯公式 + 轴归一化，属独立一块（gizmo 自由旋转时再加），当前三个独立函数认知成本最低。

**验证状态**：2026-11-30 用 19 项临时测试通过——三个轴各转 90° 落点正确（右手定则）、固定轴不动、斜向量保长、`R(a)·R(−a)` 还原、`multiply` 顺序敏感（先 X 后 Z ≠ 先 Z 后 X）。测试文件在 `D:\work\rotate_test.cpp`，不进仓库。

---

## 5. 点到线段距离（额外工具）

```cpp
inline double distance_squared_point_to_segment(
    const Vec2& p, const Vec2& a, const Vec2& b);
```

| 参数 | 说明 |
|---|---|
| `p` | 待求距离的点 |
| `a`, `b` | 线段两端点 |

- **返回**：`p` 到线段 `ab` 的**最短距离的平方**（`double`，≥0）。零长度线段（a==b）安全，返回 `|p-a|²`。
- ⚠️ 返回的是**平方值**。要和半径比较时得写 `dist2 <= r*r`，别直接和 `r` 比。
- 典型用途：点选线段、判断鼠标是否靠近一条 wire（game 侧编辑器路由会用得上）。

---

## 6. 典型用法

### 6.1 构造 MVP 并上传（renderer.cpp 的做法）

```cpp
Mat4 P = ortho2D(0, w, h, 0);          // 像素 → NDC，含 y 翻转
Mat4 V = /* 相机视图矩阵 */;
Mat4 mvp = multiply(P, V);             // 先 V 后 P
glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.data());   // GL_FALSE = 别转置，已是列主序
```

顶点着色器配合：`gl_Position = uMVP * vec4(aPos.xy, 0, 1);`

### 6.2 文字旋转的 T·R·T（text.cpp 的做法）

```cpp
// 绕整串文字中心旋转：平移到原点 → 旋转 → 平移回去
Mat4 model = multiply(multiply(translate2D(cx, cy),
                                rotateZ(-angle)),    // 负号抵消屏幕 y 翻转
                      translate2D(-cx, -cy));
```

读这种嵌套时从**最内层参数**开始理解：`translate2D(-cx,-cy)` 先作用（把中心移到原点）→ `rotateZ(-angle)` → 最后移到中心位置。

### 6.3 向量运算与距离

```cpp
Vec2 d = target - pos;
float dist = d.length();             // 真距离（开方）
Vec2 dir = d.normalized();           // 单位方向，零向量安全返回 (0,0)
float d2 = d.dot(d);                 // 距离平方（比较大小时用这个，省开方）
if (d2 <= radius * radius) { /* 命中 */ }
```

---

## 7. 使用注意（选读）

1. **`Mat4 r{};` 不能写成 `Mat4 r;`** —— 后者未初始化。
2. **列主序**：直接访问 `m[i]` 时按 `m[col*4+row]` 理解，和数学课本的 `[行][列]` 相反。
3. **`multiply(a,b)` 是"先 b 后 a"** —— 链越长越靠右越先作用，别把顺序写反。
4. **`rotatZ` 的弧度与方向** —— 单位是弧度不是度；屏幕坐标下正角度视觉是顺时针，要"逆时针"传负值。
5. **`Vec2` 无 epsilon 比较** —— `==` 精确比较浮点，临界值判断用 geometry.hpp 的几何判定或自己加容差。
6. **`distance_squared_point_to_segment` 返回平方** —— 比较时记得平方另一边。
