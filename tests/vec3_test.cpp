// 临时测试：验证 math.hpp 的 Vec3 新增运算（E1-a，为 lookAt 铺路）
// 不进仓库。
#include "math.hpp"
#include <cmath>
#include <cstdio>

static bool close(float a, float b, float eps = 1e-4f) { return std::fabs(a-b) < eps; }
static bool vclose(const Vec3& a, float x, float y, float z) {
    return close(a.x,x) && close(a.y,y) && close(a.z,z);
}
static void printv(const char* tag, const Vec3& a) {
    std::printf("  %s = (%.4f, %.4f, %.4f)\n", tag, a.x, a.y, a.z);
}

int main() {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        if (ok) { ++pass; std::printf("[PASS] %s\n", name); }
        else    { ++fail; std::printf("[FAIL] %s\n", name); }
    };

    Vec3 a(1,2,3), b(4,5,6);

    check("operator- 分量减", vclose(a-b, -3,-3,-3));
    check("dot 点乘", close(a.dot(b), 32.0f));

    check("length (1,2,2)=3", close(Vec3(1,2,2).length(), 3.0f));

    {
        Vec3 n = Vec3(2,3,4).normalized();
        check("normalized 长度为1", close(n.length(), 1.0f));
        check("normalized 方向不变", close(n.x/n.z, 2.0f/4.0f) && close(n.y/n.z, 3.0f/4.0f));
    }
    {
        Vec3 z(0,0,0);
        check("normalized 零向量安全", vclose(z.normalized(), 0,0,0));
    }

    {
        Vec3 c = Vec3(1,0,0).cross(Vec3(0,1,0));
        check("cross x×y = +z（方向）", vclose(c, 0,0,1));
        printv("x cross y", c);
    }
    {
        Vec3 c1 = a.cross(b), c2 = b.cross(a);
        check("cross 反序取负", vclose(c1, -c2.x, -c2.y, -c2.z));
        printv("a cross b", c1);
    }
    {
        Vec3 c = a.cross(b);
        check("cross 垂直于 a", close(c.dot(a), 0.0f));
        check("cross 垂直于 b", close(c.dot(b), 0.0f));
    }
    {
        Vec3 u(0,3,4), v(0,4,-3);   // 两者垂直：dot=12-12=0，各自长度5
        check("用例前置：u⊥v", close(u.dot(v), 0.0f) && close(u.length(),5.0f) && close(v.length(),5.0f));
        Vec3 c = u.cross(v);
        check("cross 长度 = |u||v|sin90", close(c.length(), 25.0f));
    }

    // lookAt 三轴场景：模拟 back=(0,0,1)、up=(0,1,0)，求 right 与 up'
    {
        Vec3 back = Vec3(0,0,1).normalized();
        Vec3 up   = Vec3(0,1,0);
        Vec3 right = up.cross(back).normalized();
        Vec3 up2   = back.cross(right);
        check("lookAt right 指向 +x", vclose(right, 1,0,0));
        check("lookAt up' 指向 +y", vclose(up2, 0,1,0));
        check("三轴两两垂直 right·up'", close(right.dot(up2), 0.0f));
        check("三轴两两垂直 right·back", close(right.dot(back), 0.0f));
    }

    std::printf("\n%d passed, %d failed\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
