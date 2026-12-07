# camera3d.hpp 开发详解（实现视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 位置：`engine\scene\camera3d.hpp` · 50 行 · header-only（`struct Ray` + `struct Camera3D`，全部 inline）
> 依赖：`math.hpp`（`Vec3` / `Mat4` / `PI` / `lookAt` / `perspective` / `multiply`）、`tools.hpp`（`toNDC`：屏幕像素 → NDC）
> 本轮：E1-f 3D 拾取射线落地（`Ray` + `Camera3D::screenPointToRay`）。near/far 默认值改回 E0.5 拍板的 1/10000。与 2D `camera.hpp` 并存，互不影响。

---

## 1. 定位

球坐标轨道相机（orbit camera）：只存「注视点 + 距离 + yaw/pitch」五个量，算出 eye 位置和两个矩阵（V / P），合成 VP 直接喂给 `Renderer::drawMesh` 的 `mvp` 参数。反向再提供一条「屏幕像素 → 世界射线」（`screenPointToRay`），供 editor 选择系统做 ray-AABB / ray-triangle 相交。

**归属边界**（11-30 拍板）：相机对象（状态 + 矩阵）在 engine/scene；输入驱动（拖拽 / WASD / 跟随）在 editor/game 各自侧——3D 相机**不放** `onUpdate` 回调（2D `Camera` 有，是历史遗留，不推广）。四元数留给 Final_goal 的自由飞行相机，另开一块。

**为什么球坐标而非欧拉角/四元数**：编辑器视口是固定角度轨道相机，两角足够；pitch 用 `setPitch()` clamp 到 ±89°，绕开 pitch=±90° 时 `lookAt` 的 `up.cross(back)` 退化（实测零向量）。四元数的长处（无奇点 / slerp）此处用不上。

---

## 2. 成员一览

| 成员 | 类型 | 默认值 | 作用 |
|---|---|---|---|
| `target` | `Vec3` | `(0,0,0)` | 注视点（世界坐标，厘米） |
| `distance` | `float` | `500.0f` | eye 到 target 的距离（厘米 = 5m） |
| `yaw` | `float` | `0.0f` | 方位角（弧度），绕 +Y 轴，0 = 相机在 +Z |
| `pitch` | `float` | `0.0f` | 俯仰角（弧度），写入应经 `setPitch()` clamp |
| `fovY` | `float` | `PI/4` | 垂直视野角（45°） |
| `aspect` | `float` | `16/9` | 宽高比，**调用方必须跟随窗口实际宽高** |
| `nearZ` | `float` | `1.0f` | 近平面 1cm（E0.5 拍板，见第 5 节） |
| `farZ` | `float` | `10000.0f` | 远平面 100m（同上） |

全部 public、无 setter（除 pitch）——沿用引擎"public 数据成员 + 上层直接读写"的既有风格，校验交给调用方。

---

## 3. 逐函数详解

### 3.1 `Camera3D()`（第 14 行，default）

**作用**：用成员初值构造相机。**参数**：无。默认 target 原点、distance 500（5m）、正对 -Z 方向、45° FOV。

### 3.2 `setPitch(float v)`（第 16–19 行）

**作用**：设置 pitch 并夹到 `[-89°, +89°]`，避开 `lookAt` 的 up//back 退化。
**参数**：
- `v`：俯仰角（弧度）。是什么——相机抬头/低头的角度；为什么要有——调用方（editor 拖拽）算出任意角度，必须在这里收口；传错——传 `PI/2`（90°）会被夹到 89°（约 1.5533 rad），这是设计行为不是 bug；传 NaN 会绕过两个比较原样存下，调用方须保证传有效数。

⚠️ `pitch` 是 public，直接赋值 `cam.pitch = PI/2` 可绕过 clamp——此时 `view()` 会退化（11-30 实测 `lookAt` 平行边界返回零向量）。第一版按"engine 不做过度防御"处理，测试锁住这个已知边界。

### 3.3 `getEye() const`（第 21–25 行）

**作用**：球坐标 → 世界坐标，算出相机眼睛位置。
**参数**：无。读 `target/distance/yaw/pitch`。

```cpp
eye = target + distance * ( cos(pitch)*sin(yaw),
                            sin(pitch),
                            cos(pitch)*cos(yaw) );
```

- `yaw=0, pitch=0` → `eye = target + (0, 0, distance)`，相机在 +Z 看向 -Z。
- `yaw=+90°` → eye 在 +X；`pitch=+45°` → eye.y > 0（从上方俯视）。
- `distance <= 0` 会把相机放到 target 背后，画面反转——调用方保证 > 0。

### 3.4 `view() const`（第 27 行）

**作用**：`lookAt(getEye(), target, Vec3(0,1,0))`，世界 → 相机空间。
**参数**：无。up 固定世界 +Y；若 pitch 被直接赋值到 ±90°（绕过 setter）会退化。

### 3.5 `projection() const`（第 28 行）

**作用**：`perspective(fovY, aspect, nearZ, farZ)`，相机空间 → NDC。
**参数**：无。`aspect` 必须跟随窗口实际宽高（否则画面拉伸）；`nearZ` 不可为 0（除零）。

### 3.6 `viewProjection() const`（第 29 行）

**作用**：`multiply(projection(), view())`，即 P*V，直接作为 `drawMesh` 的 `mvp` 参数。
**参数**：无。顺序不能反（P*V*M 的书写顺序，`multiply(a,b)` 语义是"先 b 后 a"）。

⚠️ **接口边界**：`Renderer::drawMesh(h, mvp, model, mat)` 的 shader 里 `gl_Position = uMVP * aPos`，`uModel` **只用于法线**（`mat3(transpose(inverse(uModel)))`）。所以**物体的位移/旋转/缩放必须乘进 `mvp`**：传 `multiply(cam.viewProjection(), modelMatrix)`；`model` 参数仍要传（供法线变换），但它不影响顶点位置。这是渲染层的既有约定，不是相机的问题。

### 3.7 `Ray screenPointToRay(Vec2 pixel, int width, int height) const`（第 37–49 行，E1-f）

**作用**：屏幕像素 → 世界射线。返回 `Ray{origin, direction}`：`origin` = 相机 eye，`direction` 为单位向量（世界坐标）。editor 侧拿它做相交测试，交点参数 t 就是厘米为单位的真实距离。

**参数**：
- `pixel`：是什么——窗口客户区内的像素坐标，左上原点、x 向右、y 向下（Win32 鼠标消息就是这个坐标系）；为什么要有——必须做 y 翻转才能和 NDC 对上；传错——传屏幕绝对坐标（没减客户区左上角）会整体偏移；传负数或超出宽高不会崩，只是射线指向画面外。
- `width` / `height`：是什么——客户区像素宽高；为什么要有——`tools::toNDC` 要把像素归一化到 [-1,1]；传错——传 0 会除零得到 inf/NaN；与实际客户区不符会让射线偏离画面；必须与 `cam.aspect` 保持 `w/h`，否则渲染已拉伸、拾取也跟着拉伸（与画面一致但与真实比例不符）。

**四步推导**（这是 E1-f 的核心，11-30 拍板"用相机基轴反变换，不补 4×4 求逆"）：

1. `tools::toNDC(pixel, w, h, true)` → NDC `(nx, ny)`。`pixelMode=true` 走左上原点 + y 翻转那条分支——**这是 `toNDC` 第一次被真正使用**，此前它是文档标注的死链。
2. NDC → 相机空间方向：`dirCam = (nx * aspect * tan(fovY/2), ny * tan(fovY/2), -1)`。来自 `perspective()` 的逆映射：`m[0]=f/aspect`、`m[5]=f`、`1/f=tan(fovY/2)`；z 取 -1（相机看向 -Z），只是选一条方向，具体 z 值不影响归一化后的结果。
3. 相机空间 → 世界：用三个正交基轴点乘。`back=(eye-target).normalized()`、`right=up.cross(back).normalized()`、`up2=back.cross(right)`——**与 `math.hpp:94-96` 的 `lookAt` 完全同源**，保证拾取方向和渲染视图不会漂；正交基的逆就是转置，所以不需要 4×4 求逆。
4. `dirWorld.normalized()` 后返回。起点取 eye 而非近平面点——同一条射线，只是 t 从相机算起。

⚠️ `Vec3` 没有 `operator/`，也没有 `Ray` 的构造约束；`Ray{eye, dirWorld.normalized()}` 用聚合初始化。若 `pitch` 被直接赋值到 ±90°（绕过 `setPitch`），`right` 会退化成零向量——与 `view()` 同一个已知边界。

---

## 4. 测试

### 4.1 CTest `tests/camera3d_test.cpp`（进仓库，纯数学 30 项）

默认状态 5 项；`getEye` 球坐标 5 项；`setPitch` clamp 4 项；`view` 3 项；`projection` 2 项；`viewProjection == multiply(P,V)` 1 项；组合 VP 1 项。E1-f 追加射线 9 项 [22]–[30]：origin==eye、方向归一化、中心射线穿过 target、左右半屏 x 符号、上下半屏 y 符号、`yaw=90°` 指向 -X，以及**投影→拾取往返测试**——世界点 P(10,5,20) 经 VP 投到像素 (415.1,292.5)，再从该像素发射线，交点与 P 的叉积误差仅 0.000018。near/far 断言读 `cam` 成员而非写死数值。

### 4.2 离屏渲染 `D:\work\camera3d_render_test.cpp`（不进仓库，5 项）

把 `viewProjection()` 真正喂给 `drawMesh`：近处三角形红像素 2384 / 远处（mvp 含 model 位移）860 ≈ 2.8 倍，验证近大远小；`yaw=90°` 侧看 → 0 像素；`setPitch(90°)` clamp 后画面不黑。连跑三次稳定。

### 4.3 离屏拾取 `D:\work\picking_render_test.cpp`（不进仓库，4 项，E1-f 新增）

真正锁住「渲染与拾取同源」：渲染三角形 → 把重心 (0,-4/3,0) 投影到屏幕像素 → 从该像素发射线 → 与 z=0 平面求交，交点误差 0.000001（厘米级），t=30.03；重心像素读回 RGB=(255,0,0) 确认渲染位置一致；屏幕角落射线交点距重心 20.8cm（不误拾取）。连跑三次 4/4 稳定。

**踩坑（本轮实测）**：初版把位移放在 `model` 参数、mvp 只传 `P*V`，结果 near/far 都是 2384 像素——因为 shader 的 `gl_Position` 只用 `uMVP`，`uModel` 只算法线，位移根本没作用到顶点位置。改为 `mvp = multiply(cam.viewProjection(), farModel)` 后正常。**引擎无 bug，是测试用错接口**。

---

## 5. near/far 取值说明

- **E0.5 拍板**（2026-11-29）：near=1（1cm）/ far=10000（100m），比值 1:10000。理由：厘米单位下聚焦层最小零件 1cm；超 100m 走 D10 分层。但拍板原文同时明确："这是相机参数不是约定，运行时随时改、不进场景文件"。
- **当前默认**：`nearZ=1.0f` / `farZ=10000.0f`，与拍板一致。历史：12-04 首轮落码曾写 0.1/1000（比值同为 1:10000，深度精度等价），次轮落 E1-f 时用户自行改回拍板值，偏差已消除。

---

## 6. 排期

| 项 | 说明 | 时机 |
|---|---|---|
| `pitch` public 可绕过 clamp | 直接赋值 ±90° 会让 `lookAt` 退化 | 若 editor 侧出现误用，再改 private + getter |
| `lookAt` 备用 up 退化保护 | 11-30 拍板"好加、后补"，不阻塞相机 | 仍待补 |
| ray-AABB / ray-triangle 相交 | 拾取射线只给 origin+dir，相交测试属 editor 选择系统 | editor 侧，或按需加进 `geometry.hpp` |
| 输入驱动接线 | 拖拽/WASD/跟随 | editor 侧（E2+），不进 engine |
| 四元数相机 | 自由飞行 / 平滑跟随 | Final_goal 运行时，另开一块 |
