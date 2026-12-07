# camera.hpp 对外接口（使用者视角）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 这是给**引擎使用者**看的：只列 `camera.hpp` 暴露的公开接口，不写内部实现。
> 实现细节见 `camera.hpp.dev.md`。v1 冻结。

---

## 1. 类型速查

```cpp
#include "camera.hpp"

struct Camera {
    Vec2  pos;    // public：相机在世界的位置，可直接读写
    float scale;  // public：缩放，>1 放大，<1 缩小

    Camera();
    Camera(float x, float y, float scale = 1.0f);

    Vec2 worldToScreen(const Vec2& world) const;
    Vec2 screenToWorld(const Vec2& screen) const;

    void setUpdate(std::function<void(Camera&, float)> fn);
    void update(float dt);
};
```

依赖：`geometry.hpp`（提供 `Vec2`）与 `<functional>`（提供 `std::function`）。

---

## 2. 接口参数表

| 接口 | 参数 | 返回 | 说明 |
|---|---|---|---|
| `Camera()` | — | — | 位置 `(0,0)`、缩放 `1.0` |
| `Camera(x, y, scale=1)` | 世界坐标 x/y，缩放 | — | 带参构造 |
| `worldToScreen(world)` | 世界坐标 | 屏幕相对坐标 | `(world - pos) * scale` |
| `screenToWorld(screen)` | 屏幕相对坐标 | 世界坐标 | `screen / scale + pos`，与上者互逆 |
| `setUpdate(fn)` | `void(Camera&, float)` 回调 | — | 注入每帧更新逻辑，回调收到相机引用和 dt |
| `update(dt)` | 帧间隔秒 | — | 调一次注册的回调；未注册则空操作 |

---

## 3. 典型用法

### 3.1 鼠标命中测试（screen → world）

```cpp
Camera cam;                              // 默认 (0,0), scale=1
Vec2 mouse; win.getMousePos(mouse);      // 屏幕像素坐标
Vec2 world = cam.screenToWorld(mouse);   // 反查鼠标指到世界的哪里
if (hitTest(world)) { /* 选中元件 */ }
```

### 3.2 注册每帧更新（world 侧的移动/缩放）

```cpp
cam.setUpdate([&](Camera& c, float dt) {
    if (keys['W']) c.pos.y -= 300 * dt;   // pos 是 public，直接改
    c.scale = std::clamp(c.scale, 0.1f, 10.0f);  // 引擎不夹范围，自己夹
});

// 在自己的 update 阶段调一次（引擎不会自动调；game 层经 Window::setUpdate 挂进主循环）
cam.update(dt);
```

### 3.3 把相机接进绘制（game 层现用写法）

相机不会自己作用于绘制，要把 pos/scale 编成 view 矩阵传给 renderer 和 text：

```cpp
Mat4 view = multiply(scale2D(cam.scale, cam.scale),
                     translate2D(-cam.pos.x, -cam.pos.y));  // 右先左后 = scale*(v-pos)
renderer.setView(view);
text.setView(view);
```

### 3.4 以鼠标为锚点缩放（game 层现用写法）

```cpp
Vec2 worldBefore = cam.screenToWorld(mouse);
cam.scale = std::clamp(cam.scale * pow(1.15f, notches), 0.1f, 10.0f);
cam.pos = worldBefore - mouse / cam.scale;   // 缩放后鼠标仍指着同一个世界点
```

---

## 4. 使用注意

1. **坐标空间**：`worldToScreen` 返回的是**以相机为原点的屏幕像素相对坐标**——不含窗口中心偏移、不含 y 翻转。y 翻转/投影由 renderer 的 `ortho2D(0,w,h,0)` 在 GPU 侧完成。别把这个返回值当成 NDC 或窗口绝对像素。
2. **相机要手动接进绘制**：`pos`/`scale` 不会自动进入 renderer 的矩阵。上层每帧自己构造 `view = multiply(scale, translate)` 传给 `renderer.setView()` / `text.setView()`（见 3.3）。这个矩阵和 `worldToScreen` 是同一变换的两种写法。
3. **`update(dt)` 要自己触发**：引擎主循环只驱动 `Window`，不会自动更新相机。game 层的做法是把自己的 update 通过 `win.setUpdate(...)` 挂进主循环，在里面调 `cam.update(dt)`。
4. **`scale == 0` 会除零**：`screenToWorld` 无保护，`scale` 又是 public，使用者自己保证 `scale > 0`（现用 game 层夹在 `[0.1, 10]`）。
5. **回调捕获引用**：`setUpdate` 传入的 lambda 若按引用捕获外部对象，需保证那些对象的寿命长于 `Camera`。
6. **与 `Window::setUpdate` 不同**：Window 版签名是 `void(Window&)`（无 dt），Camera 版是 `void(Camera&, float)`（有 dt）。
