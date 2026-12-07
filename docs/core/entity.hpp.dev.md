# entity.hpp 实现详解

> **文档版本**：v2.0 · 对应引擎 **v2（开发中）** · 更新 2026-11-29

> 逐函数写行号 / 参数 / 内部步骤 / 坑 / 排期，给自己恢复上下文用。使用者视角见 `entity.hpp.api.md`。

---

## 0. 一句话定位

全局稳定 id 分配器：单调递增发号 + 一张存活表，提供"发 / 毁 / 查 / 复活"四个操作。为 v2-2 命令模式（撤销重做）和 v2-5 IPC 打地基。**不持有对象**，实体容器仍由 game 层管理。

---

## 1. 两个文件

| 文件 | 内容 |
|---|---|
| `core/entity.hpp` | `Id` 类型别名 + 四个函数声明 |
| `core/entity.cpp` | 两份内部状态 + 四个函数实现 |

**进库方式**：`core/entity.cpp` 已加入 `makefile:7` 的 `SRCS`，编进 `libengine.a`。

### 1.1 为什么拆成 cpp 而不是 header-only

骨架阶段给的是 header-only（状态放函数内 `static` + `inline`）。实际落地拆成 hpp 声明 + cpp 实现，**这个选择更好**：改实现不触发所有包含者的重编。代价是必须记得把 cpp 加进 `SRCS`——踩过一次：`entity.cpp` 没进 makefile 时，编译照样过（没人调用），模拟调用方链接得到 5 个 `undefined reference to entity::...`，`nm -C libengine.a | grep entity::` 为空。这是 v2 第二次踩"源文件没进 SRCS"的坑（第一次是 `log.cpp`）。

---

## 2. 内部状态（entity.cpp:4-12）

```cpp
std::unordered_set<Id>& liveSet() {
    static std::unordered_set<Id> set;   // 存活表
    return set;
}
Id& counter() {
    static Id nextId = 1;                // 下一个待发号
    return nextId;
}
```

两个函数返回**函数内静态变量**的引用：全程序唯一实例，且首次调用才构造。落地时 `inline` 关键字被去掉——单翻译单元里 `inline` 是多余的（保留也不报错）。

- `liveSet()`：当前存活的 id 集合。只存"活着"的，删除即 `erase`。
- `counter()`：单调递增计数器，初值 1。`0` 永不发出，留作无效哨兵。它同时是"已发号上界"——`id < counter()` 等价于"这个号曾经存在过"。

Python 类比：`liveSet` 像一个 `set()`，`counter` 像 `itertools.count(1)`；区别是 C++ 得自己管生命周期和唯一性。

---

## 3. 四个函数

### 3.1 `create()`（entity.cpp:14-18）

```cpp
Id id = counter()++;       // 取当前值，再自增
liveSet().insert(id);
return id;
```

从 1 开始，永不复用。`counter()++` 是**后置自增**：表达式的值是旧值，副作用是加 1。实测连发两个号得 1、2。

### 3.2 `destroy(Id)`（entity.cpp:20-22）

```cpp
liveSet().erase(id);
```

幂等：`erase` 不存在的元素无害。`id == 0` 也不报错（0 不在表里）。

### 3.3 `alive(Id)`（entity.cpp:24-27）

```cpp
if (id == 0) return false;   // 无效哨兵短路
return liveSet().find(id) != liveSet().end();
```

**短路不是必需但合理**：0 永不被 insert，不短路也对，只是省一次哈希查找。

**语义边界**：返回 false 无法区分"曾存在但已删除"和"从未存在过"。当前够用；真要诊断可加 `everExisted(id)`。

### 3.4 `restore(Id)`（entity.cpp:29-34）

```cpp
if (id == 0 || id >= counter()) {
    return false;   // 无效哨兵或未发过号
}
return liveSet().insert(id).second;
```

**三个分支的返回值**：

| 输入 | 结果 |
|---|---|
| `id == 0` 或 `id >= counter()` | `false`——从未存在，拒绝复活 |
| 已失效但发过的 id | insert 成功，`.second == true` |
| 本来就存活的 id | insert 失败（元素已在），`.second == false` |

**为什么用 `.second` 而不是无条件 `return true`**（真实踩过）：初版写成 `insert(id); return true;`，导致重复 restore 也报成功。在命令系统里，undo 一个 delete 就是调 `restore(savedId)`；如果命令拿这个 bool 判断"恢复是否发生"，状态被污染时会静默错下去。改成 `.second` 后，重复调用返回 false，调用方能察觉异常。实测：1st restore=1 / 2nd restore=0，状态保持存活。

**为什么查 `id >= counter()`**：防止损坏的命令行传入 `restore(99999)`，把从未发过的号变成"存活"——那时 `alive(99999)` 返回 true 但根本没有对象，比直接报错更难查。`counter()` 就是已发号上界。

---

## 4. 与撤销重做的配合（设计意图）

```
create() → id=1 存活
destroy(1) → 失效        [命令入栈，存 id=1]
undo → restore(1) → 存活 [原 id 归位，命令里存的引用不变]
redo → destroy(1) → 失效
```

单调递增是这套流程成立的前提：id 1 永不复用，所以 undo 时把它放回存活表就是原实体。若换成 index+generation 的槽位复用方案，槽位被新实体占用后原 id 就恢复不了——选单调递增正是为了消除这条歧义。

---

## 5. 已知问题 / 排期

| 问题 | 说明 | 排期 |
|---|---|---|
| **无线程锁** | `unordered_set` 与 counter 跨线程访问会竞争 | v2-4 线程边界阶段加 mutex |
| **无法区分"已删除"与"从未存在"** | `alive()` 都返回 false | 需要时加 `everExisted(id)` |
| **`counter()` 未公开** | game 层想做范围校验得靠 `restore()` 的返回值间接判断 | v2-2 接命令时按实际需求决定是否公开 |
| **不持有对象** | registry 只管 id 与存活，实体数据仍在 game 的容器里 | 按主文档"全局稳定 id"的范围，这就够；若将来上 ECS 再谈 |
