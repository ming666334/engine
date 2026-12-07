# camera.hpp 开发详解（实现视角）

> **文档版本**：v1.0 · 对应引擎 **v1（冻结）** · 更新 2026-11-28

> 位置：`engine\scene\camera.hpp` · 32 行 · header-only（声明与实现都在头文件里）
> 依赖：`<functional>`、`geometry.hpp`（间接带入 `math.hpp` 的 `Vec2`）
> 版本：v1 冻结，本文只记录现状，不改源码。

---

## 1. 一句话定位

`Camera` 是一个**极简 2D 相机**：只存「位置 `pos` + 缩放 `scale`」两个数，提供世界坐标 ↔ 屏幕坐标的互逆换算，外加一个可选的 `update` 回调让上层（game 层）注入移动/缩放逻辑。

它**不是**完整的 view 矩阵——注意第 4 节：`worldToScreen` 的输出是"以相机为原点的屏幕像素相对坐标"，既没有加窗口中心偏移，也没有做 y 翻转。真正的投影/翻转在 `renderer.cpp` 的 `ortho2D` 里。

---

## 2. 成员一览

| 成员 | 访问 | 类型 | 作用 |
|---|---|---|---|
| `pos` | public | `Vec2` | 相机在世界里的位置（世界坐标单位） |
| `scale` | public | `Vec2`→`float` | 缩放倍率，>1 放大，<1 缩小 |
| `onUpdate` | private | `std::function<void(Camera&, float)>` | 上层注入的每帧更新回调 |

**关键设计**：`pos`/`scale` 是 public，上层可以直接读写（`cam.cpp:16-17` 直接改 `c.pos.x/y`，`:27-28` 直接改 `c.scale`）。引擎不提供 setter，也不做范围校验——校验是上层的事（见 4.3）。

---

## 3. 逐成员详解

### 3.1 `Camera()`（第 10 行）——默认构造

```cpp
Camera() : pos(0, 0), scale(1.0f) {}
```

相机在世界原点、缩放 1.0（1 世界单位 = 1 屏幕像素）。`game.hpp:11` 的 `Camera cam;` 走的就是这个。

### 3.2 `Camera(float x, float y, float scale = 1.0f)`（第 11 行）

带参构造，第三个参数默认 1.0f，所以 `Camera(100, 50)` 也合法。目前代码里没人用它（全是默认构造后直接改成员），但接口留着。

### 3.3 `worldToScreen(const Vec2& world) const`（第 13–16 行）

```cpp
return Vec2((world.x - pos.x) * scale, (world.y - pos.y) * scale);
```

**两步**：先减相机位置（把世界原点平移到相机处，即"这个点相对相机在哪"），再乘缩放。

- `scale = 1`：世界点 `(300, 200)`、相机在 `(100, 50)` → 屏幕 `(200, 150)`，即这个点在相机右 200 像素、下 150 像素。
- `scale = 2`：同样是 `(400, 300)`，距离被放大一倍 → 视觉上"放大"了。

**注意缩放方向**：`*scale` 不是 `/scale`。`scale=2` 时世界里的 1 像素间隔在屏幕上变成 2 像素，所以物体看起来变大——这符合直觉（游戏里 `scale` 越大越近/越大）。cam.cpp 的滚轮逻辑也是这么用的。

**它是 const 方法**：不改相机状态，纯换算。

### 3.4 `screenToWorld(const Vec2& screen) const`（第 18–21 行）

```cpp
return Vec2((screen.x / scale) + pos.x, (screen.y / scale) + pos.y);
```

是 3.3 的**严格逆运算**：

```
worldToScreen:  s = (w - p) * k
screenToWorld:  w = s / k + p
```

代入验证：`p=(100,50), k=2, w=(300,200)` → `s=(400,300)`；再 `w'=(400/2+100, 300/2+50)=(300,200)` ✓ 回到原值。

**实际用途是"反查鼠标指到世界的哪里"**——`circuit.cpp:94` 把鼠标屏幕坐标转成世界坐标，才能在正确的世界位置放元件/选中节点。这是编辑器类应用的标准套路。

⚠️ **`scale == 0` 会除零**。由于 `scale` 是 public 且引擎不校验，理论上外部可把它设成 0（上层的 `cam.cpp:28` 做了 `clamp(0.1, 10)` 保护，但那是 game 层的约定，不是引擎保证）。

### 3.5 `setUpdate(std::function<void(Camera&, float)> fn)`（第 23–25 行）

把回调存进 `onUpdate`。这是引擎的**依赖注入点**：引擎定义"每帧要更新相机"这个时机，但具体怎么更新（WASD？滚轮？手柄？）由上层决定。

**和 `Window::setUpdate` 的区别**（同名但签名不同，别混）：

| | `Window::setUpdate` | `Camera::setUpdate` |
|---|---|---|
| 签名 | `void(Window&)` | `void(Camera&, float)` |
| dt | 无 | 有（第 2 参） |
| 调用处 | `Window` 的主循环 | 上层手动调 `cam.update(dt)` |

### 3.6 `update(float dt)`（第 27–29 行）

```cpp
if (onUpdate) { onUpdate(*this, dt); }
```

有回调就调，把**相机自身的引用**和 `dt` 传进去——所以回调里 `cam.pos.x += ...` 改的就是这个相机。

注意：**引擎不会自动调 `update`**，由上层在自己的 update 阶段显式调用。当前 game 层在 `Game::update`（game.cpp:21）里调了 `cam.update(w.getDeltaTime())`——通过 `win.setUpdate(...)` 挂进主循环，所以它**是每帧跑的**，接线完整。

---

## 4. 坐标空间：这个相机到底做了什么、没做什么

这是读这个文件时最容易误解的地方。三个空间要分清：

```
① 世界坐标 (world)           元件在"电路画布"上的位置，可无限延伸
      │  worldToScreen: (w - pos) * scale
      ▼
② 屏幕像素坐标 (screen)       原点在相机处（不是窗口左上角！），y 向下
      │  renderer 的顶点数组直接用这个；GPU 侧 ortho2D(0,w,h,0) 完成 y 翻转 + NDC 映射
      ▼
③ NDC [-1,1]                 由投影矩阵在 GPU 里算，CPU 不插手
```

**两个"没做"要记住**：

1. **没加窗口中心偏移**。`worldToScreen` 返回的是相对相机的屏幕坐标，不是"窗口第几像素"。当前 game 把所有图元都这么画，等于默认相机原点就在窗口左上角（0,0），这在 `game.cpp` 的铺满窗口编辑器里正好能用。
2. **没做 y 翻转**。`tools::toNDC`（见 `docs/utils/tools.hpp.dev.md`）才是做 y 翻转的，但那条链目前是死的——真正生效的是 `renderer.cpp:64` 的 `ortho2D(0, w, h, 0)`。

### 4.1 和 renderer 的配合现状（重要：相机通过 view 矩阵接入）

引擎不会自动读 `Camera`——是 **game 层在 `Game::update`（game.cpp:22-25）把相机的 pos/scale 编成 view 矩阵**，再喂给 renderer 和 text：

```cpp
Mat4 view = multiply(scale2D(cam.scale, cam.scale),        // 先缩放
                     translate2D(-cam.pos.x, -cam.pos.y)); // 后平移（先作用）
w.renderer.setView(view);
w.text.setView(view);
```

按 `multiply` "右先左后"的语义，顶点实际经历 `scale · translate · v` = `scale*(v - pos)` —— **正好等于 `worldToScreen` 的公式**。也就是说 `Camera::worldToScreen` 和 game 构造的 view 矩阵是同一变换的两种写法：

- **CPU 侧手算**：`cam.worldToScreen(w)` —— 用于逻辑判断（可见区域、命中测试）
- **GPU 侧矩阵**：`view = multiply(S, T)` 进 `drawShape` 的 `mvp` —— 用于真正绘制

然后 `drawShape`（renderer.cpp:80）做 `mvp = multiply(projection, view)`，`projection = ortho2D(0,w,h,0)` 完成 y 翻转 + NDC 映射。text.cpp:110 同理。

**结论**：Camera 是"状态容器 + 换算工具"，但它**确实通过 game 构造的 view 矩阵作用于绘制**——不是"没接进去"，也不是"引擎自动生效"，而是"上层每帧手动同步一次"。理解这一点，整个渲染链路才闭合。

### 4.2 滚轮以鼠标为锚点的缩放（game 层的数学，值得记）

`cam.cpp:23-31` 做的是"缩放时鼠标指着的世界点不动"：

```cpp
Vec2 worldBefore = c.screenToWorld(mouse);   // ① 缩放前，鼠标底下是世界哪个点
c.scale *= pow(1.15f, notches);               // ② 改缩放
c.scale = clamp(c.scale, 0.1f, 10.0f);        // ③ 夹范围
c.pos.x = worldBefore.x - mouse.x / c.scale; // ④ 反解新 pos，让同一个世界点仍落在 mouse 处
```

第 ④ 步是从 `screenToWorld` 的公式 `w = s/k + p` 反解 `p = w - s/k` 得来的。理解这个，滚动缩放时画面为什么"绕着鼠标放大"就通了。

### 4.3 生命周期与所有权

`game.cpp:46` 注入的回调 `[&](Camera& cam, float dt){ cam_update(cam, win, dt); }` **按引用捕获了 `win` 和 `cam`**。只要 `Window`/`Camera` 的寿命长于回调（它们都是 `Game` 的成员，满足），就安全。将来若把相机改成动态创建/销毁，要小心 `onUpdate` 里悬空的引用。

---

## 5. 实际调用链（查证结果）

```
game.hpp:11        Game 持有 Camera cam（默认构造）
game.cpp:46        cam.setUpdate([&](Camera& cam, float dt){ cam_update(cam, win, dt); })  注入更新回调
game.cpp:44        win.setUpdate([&](Window& w){ update(w); })  把 Game::update 挂进主循环
game.cpp:21        Game::update → cam.update(w.getDeltaTime())  ← 每帧驱动相机
game.cpp:22-25     Game::update → 构造 view 矩阵 → renderer.setView + text.setView
view/cam.cpp:6-32  cam_update：WASD 平移 pos + 滚轮以鼠标为锚点缩放 scale
editor/circuit.cpp:38-39   drawGrid：screenToWorld((0,0)) 与 screenToWorld((W,H)) → 算出可见世界区域
editor/circuit.cpp:94      update：鼠标屏幕坐标 → 世界坐标 → snapToGrid
editor/circuit.cpp:201     handleEvent：鼠标 → 世界 → connectorAt 命中测试
```

**主循环（game.cpp:47-54）**：`updateDeltaTime → pollEvents → getMousePos → handleEvents → win.update()（触发上面的 update → cam.update + setView）→ win.draw()`。相机更新在 draw 之前，顺序正确。

---

## 6. 维护注意 / 问题排期

| 项 | 说明 | 建议时机 |
|---|---|---|
| `scale == 0` 除零 | `screenToWorld` 除以 scale，public 成员无校验 | **v2-0 启动加固**：加断言/最小夹取 |
| `setUpdate` 与 `Window::setUpdate` 同名不同签名 | 容易记混 | **v2-0**：文档标注即可（已在 3.5） |
| 相机→view 矩阵的构造散在 game 层 | `game.cpp:22-25` 手写 `multiply(S,T)`，每个上层都要重写一遍 | **v2-2 命令驱动**：考虑把 `camera.viewMatrix()` 收进引擎 |
| 缩放范围校验在 game 层 | 引擎不强制，换上层就失效（`cam.cpp:28` 夹 0.1–10） | **v2-2**：设计相机命令时把约束收进引擎 |
| 回调捕获引用 | 生命周期靠上层保证（当前都长于回调，安全） | **v2-2**：多相机/动态相机时复核 |
| 无窗口中心偏移 | 当前恰好符合铺满窗口的编辑器 | 触发式：做视口/分屏时再处理 |
