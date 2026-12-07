# entity.hpp 对外接口（使用者视角）

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 这是给**引擎使用者**（game 层或未来编辑器）看的：只列 `entity.hpp` 暴露的东西，不写内部实现。
> 实现细节见 `entity.hpp.dev.md`。

---

## 1. 接口一览

```cpp
#include "entity.hpp"   // 提供 namespace entity + Id 类型

namespace entity {
    using Id = std::uint64_t;   // 0 = 无效哨兵，永不发出

    Id   create();        // 发新号 + 标记存活
    void destroy(Id id);  // 标记失效；id 永不复用
    bool alive(Id id);    // 查询是否仍有效
    bool restore(Id id);  // 撤销删除：复活旧 id；返回是否真的复活了
}
```

**进库方式**：实现在 `core/entity.cpp`，已加入 `makefile` 的 `SRCS`，编进 `libengine.a`。使用者链接引擎库即可，无需额外源文件。

---

## 2. 四个函数

### 2.1 `create()` → `Id`

发放一个新 id 并标记存活。从 1 开始递增，**永不复用**。

```cpp
entity::Id wire = entity::create();   // 通常是 1, 2, 3...
```

### 2.2 `destroy(Id)`

把 id 标记为失效。多次调用同一个 id 是**幂等**的（删不存在的号无害）。

### 2.3 `alive(Id)` → `bool`

查询 id 当前是否有效。`id == 0` 直接返回 false。已删除、从未存在过的号都返回 false——本函数**不区分**这两种情况。

### 2.4 `restore(Id)` → `bool`

撤销删除时调用：把一个已失效但曾发过的 id 重新标记为存活。

| 情况 | 返回值 |
|---|---|
| 成功复活 | `true` |
| id 从未发过（含 `0`） | `false` |
| id 本来就存活（重复 restore） | `false` |

第三条是实现细节决定的：`insert(...).second` 在元素已存在时返回 false。命令系统可以用这个 bool 判断"恢复是否真的发生了"。

---

## 3. 典型用法：撤销删除

```cpp
// 删除时，命令记录 id
entity::Id removed = wireId;
entity::destroy(removed);
cmd.undoData = removed;

// 撤销时，复活原 id —— 引用关系不用改
if (entity::restore(cmd.undoData)) {
    // 确实复活了，重建对象内容并挂回这个 id
}
```

**为什么用稳定 id 而不是数组下标**：删掉中间元素后，后面元素会前移，`wires[3]` 就指向了别人；裸指针在 delete 后变悬垂。稳定 id 在删除后明确失效，且撤销时能把**原 id** 还回去，命令里存的引用始终有效。

---

## 4. 注意事项

- **单线程**：当前实现无锁，不要跨线程调用；线程边界阶段（v2-4）再考虑加锁。
- **id 不区分"已删除"和"从未存在"**：`alive()` 对两者都返回 false。若将来命令系统需要精确诊断，可加 `everExisted(id)`（判据 `id != 0 && id < counter()`，但 `counter()` 目前不是公开 API）。
- **不要手动构造 id**：只用 `create()` 的返回值；手写的数字既可能越界也可能撞上未发号区间。
- **`Id` 是 64 位**：按每秒 100 万个 id 算，约 58 万年才发完，"浪费 id"不是问题，所以选择永不复用。
