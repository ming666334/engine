// 临时测试：验证 lookAt 视图矩阵（不进仓库）
#include "math.hpp"
#include <cstdio>
#include <cmath>

static int pass = 0, fail = 0;
static void check(const char* name, bool ok, float got = 0, float expect = 0) {
    if (ok) { ++pass; }
    else { ++fail; std::printf("  FAIL %-46s got=%.5f expect=%.5f\n", name, got, expect); }
}
static bool close(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

// 列主序矩阵 × 点，带透视除法（w=1 时即普通变换）
static Vec3 transform(const Mat4& M, const Vec3& v) {
    float x = M.m[0]*v.x + M.m[4]*v.y + M.m[8]*v.z  + M.m[12];
    float y = M.m[1]*v.x + M.m[5]*v.y + M.m[9]*v.z  + M.m[13];
    float z = M.m[2]*v.x + M.m[6]*v.y + M.m[10]*v.z + M.m[14];
    float w = M.m[3]*v.x + M.m[7]*v.y + M.m[11]*v.z + M.m[15];
    return Vec3(x/w, y/w, z/w);
}
static Vec3 row0(const Mat4& M) { return Vec3(M.m[0], M.m[4], M.m[8]); }   // right
static Vec3 row1(const Mat4& M) { return Vec3(M.m[1], M.m[5], M.m[9]); }   // up'
static Vec3 row2(const Mat4& M) { return Vec3(M.m[2], M.m[6], M.m[10]); }  // back

int main() {
    std::printf("=== lookAt 视图矩阵测试 ===\n");

    // 场景 1：标准相机 eye=(0,0,500) 看向原点
    {
        Mat4 V = lookAt(Vec3(0,0,500), Vec3(0,0,0), Vec3(0,1,0));
        Vec3 o = transform(V, Vec3(0,0,0));
        check("标准: 原点 -> (0,0,-500)", close(o.x,0)&&close(o.y,0)&&close(o.z,-500), o.z, -500);
        Vec3 e = transform(V, Vec3(0,0,500));
        check("标准: eye -> 原点", close(e.x,0)&&close(e.y,0)&&close(e.z,0), e.length(), 0);
        Vec3 p = transform(V, Vec3(10,20,100));
        check("标准: (10,20,100) -> (10,20,-400)", close(p.x,10)&&close(p.y,20)&&close(p.z,-400), p.z, -400);
        Vec3 px = transform(V, Vec3(50,0,400));
        check("标准: 右方物体相机 x 为正", px.x > 0, px.x, 50);
        Vec3 py = transform(V, Vec3(0,50,400));
        check("标准: 上方物体相机 y 为正", py.y > 0, py.y, 50);
        Vec3 r = row0(V), u = row1(V), b = row2(V);
        check("标准: right=(1,0,0)", close(r.x,1)&&close(r.y,0)&&close(r.z,0), r.x, 1);
        check("标准: up'=(0,1,0)", close(u.x,0)&&close(u.y,1)&&close(u.z,0), u.y, 1);
        check("标准: back=(0,0,1)", close(b.x,0)&&close(b.y,0)&&close(b.z,1), b.z, 1);
    }

    // 场景 2：相机不在轴上
    {
        Vec3 eye(100,50,200), target(10,20,30);
        Mat4 V = lookAt(eye, target, Vec3(0,1,0));
        float dist = (eye - target).length();
        Vec3 t = transform(V, target);
        check("偏移: target -> (0,0,-dist)", close(t.x,0)&&close(t.y,0)&&close(t.z,-dist), t.z, -dist);
        Vec3 e = transform(V, eye);
        check("偏移: eye -> 原点", close(e.x,0)&&close(e.y,0)&&close(e.z,0), e.length(), 0);
    }

    // 场景 3：三轴正交（斜视相机）
    {
        Mat4 V = lookAt(Vec3(100,100,100), Vec3(0,0,0), Vec3(0,1,0));
        Vec3 r = row0(V), u = row1(V), b = row2(V);
        check("正交: |right|=1", close(r.length(),1), r.length(), 1);
        check("正交: |up'|=1", close(u.length(),1), u.length(), 1);
        check("正交: |back|=1", close(b.length(),1), b.length(), 1);
        check("正交: right·up'=0", close(r.dot(u),0), r.dot(u), 0);
        check("正交: right·back=0", close(r.dot(b),0), r.dot(b), 0);
        check("正交: up'·back=0", close(u.dot(b),0), u.dot(b), 0);
        Vec3 t = transform(V, Vec3(0,0,0));
        check("正交: target -> -dist", close(t.z, -Vec3(100,100,100).length()), t.z, -Vec3(100,100,100).length());
    }

    // 场景 4：组合 P × V
    {
        Mat4 P = perspective(PI/2, 1.0f, 1.0f, 10000.0f);
        Mat4 V = lookAt(Vec3(0,0,500), Vec3(0,0,0), Vec3(0,1,0));
        Mat4 VP = multiply(P, V);
        Vec3 c0 = transform(VP, Vec3(0,0,0));
        check("PV: 原点在屏幕中心", close(c0.x,0)&&close(c0.y,0), c0.x, 0);
        check("PV: 原点深度在 (-1,1)", c0.z>-1&&c0.z<1, c0.z, 0);
        Vec3 cx = transform(VP, Vec3(500,0,0));
        check("PV: fov90 边缘 x=500 -> NDC +1", close(cx.x,1), cx.x, 1);
        Vec3 ch = transform(VP, Vec3(250,0,0));
        check("PV: x=250 -> NDC +0.5", close(ch.x,0.5f), ch.x, 0.5f);
        Vec3 cn = transform(VP, Vec3(100,0,300));   // 距离 200
        Vec3 cf = transform(VP, Vec3(100,0,-300));  // 距离 800
        check("PV: 近大远小", cn.x > cf.x, cn.x, cf.x);
    }

    // 场景 5：up 不严格垂直于 back
    {
        Mat4 V = lookAt(Vec3(0,0,10), Vec3(0,0,0), Vec3(0,1,0.5f));
        Vec3 r = row0(V), u = row1(V), b = row2(V);
        check("斜up: right 保持水平", close(r.x,1)&&close(r.y,0)&&close(r.z,0), r.x, 1);
        check("斜up: up' ⊥ back", close(u.dot(b),0), u.dot(b), 0);
        check("斜up: |up'|=1", close(u.length(),1), u.length(), 1);
        check("斜up: up' 仍朝上", u.y > 0, u.y, 1);
    }

    // 边界观察：up // back 时退化（骨架未加保护）
    {
        Mat4 V = lookAt(Vec3(0,0,10), Vec3(0,0,0), Vec3(0,0,1));
        Vec3 r = row0(V), u = row1(V);
        std::printf("\n[边界] up//back 退化: right=(%.3f,%.3f,%.3f) up'=(%.3f,%.3f,%.3f)\n",
                    r.x,r.y,r.z, u.x,u.y,u.z);
    }

    std::printf("\n=== %d passed, %d failed ===\n", pass, fail);
    return fail ? 1 : 0;
}
