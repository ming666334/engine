# Camera3D 对外接口（使用者视角）

> **文档版本**：v2.1 · 对应引擎 **v2（开发中）** · 更新 2026-12-04

> 只记录 `scene/camera3d.hpp` 暴露给用户的内容。内部球坐标推导、射线推导与测试细节见 `camera3d.hpp.dev.md`。
> 与 2D `Camera`（`camera.hpp.api.md`）并存：本文件是 3D 轨道相机，2D 那份继续服务现有 game。

声明：`scene/camera3d.hpp`（header-only）　配套：`camera3d.hpp.dev.md`

---

## 1. 它是什么

球坐标轨道相机：给一个注视点、一段距离、两个角度，算出 eye 与两个矩阵。典型用途是编辑器视口——绕着物体转、拉近拉远。

```cpp
#include "camera3d.hpp"

Camera3D cam;
cam.target   = Vec3(0, 0, 0);     // 看向原点
cam.distance = 500.0f;            // 距离 500cm
cam.yaw      = 0.5f;              // 水平角
cam.setPitch(0.3f);               // 垂直角（经 clamp）
cam.aspect   = (float)winWidth / winHeight;

Mat4 vp = cam.viewProjection();   // P * V
// 物体位置要乘进 mvp（见第 3 节）
r.drawMesh(mesh, multiply(vp, modelMat), modelMat, mat);
```

---

## 2. 公开成员（可直接读写）

| 成员 | 类型 | 默认 | 说明 |
|---|---|---|---|
| `target` | `Vec3` | `(0,0,0)` | 注视点，厘米 |
| `distance` | `float` | `500.0f` | eye 到 target 的距离，厘米；必须 > 0 |
| `yaw` | `float` | `0.0f` | 方位角（弧度），绕 +Y，0 = 相机在 +Z |
| `pitch` | `float` | `0.0f` | 俯仰角（弧度）；**写入请用 `setPitch()`** |
| `fovY` | `float` | `PI/4` | 垂直视野角（45°） |
| `aspect` | `float` | `16/9` | 宽高比，请设为窗口实际宽/高 |
| `nearZ` | `float` | `1.0f` | 近平面 1cm（E0.5 拍板值，可运行时改） |
| `farZ` | `float` | `10000.0f` | 远平面 100m（同上） |

引擎不做范围校验——校验是调用方的事（沿用 2D `Camera` 的风格）。

---

## 3. 函数一览（作用 + 参数）

| 函数 | 作用 | 参数 |
|---|---|---|
| `Camera3D()` | 用默认值构造相机 | 无 |
| `void setPitch(float v)` | 设俯仰角并夹到 ±89° | `v`：弧度；传 ±90° 会被夹到 ±89°（避开 `lookAt` 退化）；传 NaN 原样存入，调用方保证有效 |
| `Vec3 getEye() const` | 球坐标 → 世界坐标的相机位置 | 无；`distance<=0` 会让画面反转 |
| `Mat4 view() const` | 世界 → 相机空间（`lookAt`，固定 up=(0,1,0)） | 无 |
| `Mat4 projection() const` | 相机空间 → NDC（`perspective`） | 无；`aspect` 要跟随窗口，`nearZ` 不可为 0 |
| `Mat4 viewProjection() const` | P*V，直接给 `drawMesh` 当 mvp 的底 | 无 |
| `Ray screenPointToRay(Vec2 pixel, int width, int height) const` | 屏幕像素 → 世界射线（origin=eye，direction 单位向量） | `pixel`：客户区坐标，左上原点 y 向下；超出画面不崩，只是射线指向画面外。`width`/`height`：客户区像素宽高，必须 >0（否则除零），且要与 `cam.aspect` 保持 w/h |

配套的返回结构：

```cpp
struct Ray {
    Vec3 origin;      // 起点，世界坐标（= 相机 eye）
    Vec3 direction;   // 单位方向，世界坐标；相交参数 t 即厘米为单位的真实距离
};
```

典型用法（editor 侧选择）：

```cpp
Ray ray = cam.screenPointToRay(Vec2(mouseX, mouseY), winWidth, winHeight);
// 与场景物体做 ray-AABB / ray-triangle 相交；t 最小者即最近命中
```

⚠️ **`drawMesh` 的 mvp 必须含 model**：shader 里 `gl_Position = uMVP * aPos`，`uModel` 只用于法线变换。所以物体位移要这样传：

```cpp
Mat4 vp = cam.viewProjection();
Mat4 mvp = multiply(vp, modelMatrix);          // ← 位移乘进 mvp
r.drawMesh(mesh, mvp, modelMatrix, material);  // model 仍传，法线需要
```

---

## 4. 边界与归属

- **pitch 的 ±90°**：直接写 `cam.pitch = PI/2`（绕过 `setPitch`）会让 `lookAt` 的 `up.cross(back)` 退化成零向量，画面异常；`screenPointToRay()` 同样受影响（right 轴退化）。请用 `setPitch()`。
- **拾取只给射线，不做相交**：`screenPointToRay` 返回 origin+direction，ray-AABB / ray-triangle 相交属 editor 选择系统（或以后按需加进 `geometry.hpp`）。
- **输入驱动不在这个类里**：拖拽 / WASD / 跟随由 editor 或 game 侧实现（11-30 拍板），本类只管状态与矩阵。
- **四元数不在这里**：自由飞行相机留给 Final_goal，另开一块。
