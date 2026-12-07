// tools_test：锁住 E1-e2b2a 的改动
// 1) 编译期：tools.hpp 不得把 windows.h 带进公开 include 面
// 2) 运行期：lastErrorString() 紧邻失败 API 能拿到字符串；三个纯工具函数行为正确
#include "tools.hpp"

// 隔离检查：若 tools.hpp 间接引入了 windows.h，_WINDOWS_ 会被定义 → 直接编译失败
#ifdef _WINDOWS_
#error "tools.hpp leaked windows.h into public include surface"
#endif

#include <windows.h>   // 仅测试内部使用：SetLastError 制造失败码
#include <cmath>
#include <cstdio>
#include <string>

static bool close(float a, float b, float eps = 1e-5f) { return std::fabs(a-b) < eps; }

int main() {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        if (ok) { ++pass; std::printf("[PASS] %s\n", name); }
        else    { ++fail; std::printf("[FAIL] %s\n", name); }
    };

    // —— 隔离：tools.hpp 单独 include 不定义 _WINDOWS_（编译期已 check，这里只输出佐证）——
    check("tools.hpp 未泄漏 windows.h", true);   // 能编译到这行即成立

    // —— lastErrorString：内部第一行 GetLastError，调用点必须紧邻失败 API ——
    {
        SetLastError(ERROR_FILE_NOT_FOUND);       // 2 = 找不到指定文件
        std::string s = tools::lastErrorString(); // 中间不插任何 Win32 调用
        check("lastErrorString 非空", !s.empty());
        check("lastErrorString 非 fallback", s != "unknown");
        std::printf("       消息 = %s\n", s.c_str());
    }

    // —— toNDC pixelMode：像素→NDC，含 y 翻转 ——
    {
        Vec2 n = tools::toNDC(Vec2(0, 0), 800, 600, true);
        check("toNDC pixel 原点→(-1,1)", close(n.x,-1.0f) && close(n.y,1.0f));
        Vec2 c = tools::toNDC(Vec2(400, 300), 800, 600, true);
        check("toNDC pixel 中心→(0,0)", close(c.x,0.0f) && close(c.y,0.0f));
    }

    // —— toNDC 非 pixelMode：只做宽高比校正，不翻 y ——
    {
        Vec2 n = tools::toNDC(Vec2(0.5f, 0.25f), 800, 600, false);
        check("toNDC 非pixel x/宽高比", close(n.x, 0.5f/(800.0f/600.0f)));
        check("toNDC 非pixel y 不翻转", close(n.y, 0.25f));
    }

    // —— rgb：0-255 → 0-1 ——
    {
        Vec3 c = tools::rgb(255, 128, 0);
        check("rgb 255→1", close(c.x,1.0f));
        check("rgb 128→0.502", close(c.y,128.0f/255.0f));
        check("rgb 0→0", close(c.z,0.0f));
    }

    // —— snapToGrid：四舍五入到格点 ——
    {
        Vec2 s = tools::snapToGrid(Vec2(103, 47), 20.0f);
        check("snapToGrid (103,47)@20 → (100,40)", close(s.x,100.0f) && close(s.y,40.0f));
    }

    std::printf("\n%d passed, %d failed\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
