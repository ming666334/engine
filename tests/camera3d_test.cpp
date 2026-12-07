// camera3d_test：E1-d 3D 相机对象，纯数学测试（不依赖 GL）
#include "camera3d.hpp"
#include <cmath>
#include <cstdio>

static bool close(float a, float b, float eps = 1e-4f) { return std::fabs(a-b) < eps; }
static bool vclose(const Vec3& v, float x, float y, float z) {
    return close(v.x,x) && close(v.y,y) && close(v.z,z);
}
static void printv(const char* tag, const Vec3& v) {
    std::printf("  %s = (%.4f, %.4f, %.4f)\n", tag, v.x, v.y, v.z);
}

// 列主序矩阵 × 点 (x,y,z,1)，返回齐次 clip 坐标（w 单独给出）
static Vec3 transformPoint(const Mat4& m, const Vec3& p, float& out_w) {
    float v[4] = {p.x, p.y, p.z, 1.0f};
    float r[4] = {};
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 4; ++k)
            r[row] += m.m[k*4+row] * v[k];
    out_w = r[3];
    return Vec3(r[0], r[1], r[2]);
}

int main() {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        if (ok) { ++pass; std::printf("[PASS] %s\n", name); }
        else    { ++fail; std::printf("[FAIL] %s\n", name); }
    };

    Camera3D cam;

    // —— 默认状态 ——
    check("[1] 默认 target 原点", vclose(cam.target, 0,0,0));
    check("[2] 默认 distance=500", close(cam.distance, 500.0f));
    check("[3] 默认 yaw/pitch=0", close(cam.yaw,0) && close(cam.pitch,0));
    check("[4] 默认 fovY=PI/4", close(cam.fovY, PI/4.0f));
    check("[5] 默认 aspect=16/9", close(cam.aspect, 16.0f/9.0f));

    // —— getEye 球坐标三例 ——
    {
        Vec3 eye = cam.getEye();
        check("[6] yaw=0,pitch=0 → eye 在 +Z", vclose(eye, 0, 0, cam.distance));
        printv("eye(yaw=0,pitch=0)", eye);
    }
    {
        Camera3D c; c.pitch = PI/4.0f;
        Vec3 eye = c.getEye();
        check("[7] pitch=45° → eye.y>0", eye.y > 0);
        check("[8] pitch=45° → 长度仍=distance", close(eye.length(), c.distance));
    }
    {
        Camera3D c; c.yaw = PI/2.0f;
        Vec3 eye = c.getEye();
        check("[9] yaw=90° → eye 在 +X", eye.x > 0 && close(eye.z, 0));
    }
    {
        Camera3D c; c.target = Vec3(10,20,30);
        Vec3 eye = c.getEye();
        check("[10] target 平移加到 eye", vclose(eye, 10, 20, 30+c.distance));
    }

    // —— setPitch clamp ±89° ——
    {
        Camera3D c; c.setPitch(PI/2.0f);            // +90° → 夹到 89°
        float lim = 89.0f * PI / 180.0f;
        check("[11] setPitch(+90°) → 89°", close(c.pitch, lim));
        check("[12] clamp 后 up 不退化", std::fabs(std::cos(c.pitch)) > 1e-3f);
    }
    {
        Camera3D c; c.setPitch(-PI/2.0f);
        float lim = 89.0f * PI / 180.0f;
        check("[13] setPitch(-90°) → -89°", close(c.pitch, -lim));
    }
    {
        Camera3D c; c.setPitch(0.3f);
        check("[14] 范围内不夹", close(c.pitch, 0.3f));
    }

    // —— view：target 应落在 (0,0,-distance) ——
    {
        Mat4 v = cam.view();
        float w;
        Vec3 t = transformPoint(v, cam.target, w);
        check("[15] view 把 target 送到 -Z", vclose(t, 0, 0, -cam.distance));
        check("[16] view 变换 w=1", close(w, 1.0f));
        Vec3 e = transformPoint(v, cam.getEye(), w);
        check("[17] view 把 eye 送到原点", vclose(e, 0, 0, 0));
        printv("target in view space", t);
    }

    // —— projection：near → z=-1，far → z=+1（读 cam 自己的值，不写死）——
    {
        Mat4 p = cam.projection();
        float w;
        Vec3 n = transformPoint(p, Vec3(0,0,-cam.nearZ), w);
        check("[18] near → NDC z=-1", close(n.z/w, -1.0f));
        Vec3 f = transformPoint(p, Vec3(0,0,-cam.farZ), w);
        check("[19] far → NDC z=+1", close(f.z/w, 1.0f));
        std::printf("       near=%.3f far=%.3f\n", cam.nearZ, cam.farZ);
    }

    // —— viewProjection == multiply(P, V) 逐元素 ——
    {
        Mat4 vp = cam.viewProjection();
        Mat4 manual = multiply(cam.projection(), cam.view());
        bool same = true;
        for (int i = 0; i < 16; ++i) if (!close(vp.m[i], manual.m[i])) same = false;
        check("[20] viewProjection == P*V", same);
    }

    // —— 组合：target 经 VP 后 NDC z 在 [-1,1] ——
    {
        Mat4 vp = cam.viewProjection();
        float w;
        Vec3 n = transformPoint(vp, cam.target, w);
        check("[21] target 经 VP 落在视锥内", w > 0 && n.z/w > -1.0f && n.z/w < 1.0f);
    }

    // —— E1-f：屏幕点 → 世界射线 ——
    {
        const int W = 800, H = 600;
        Camera3D c;
        c.aspect = (float)W / H;

        // [22] 射线起点 = eye
        Ray center = c.screenPointToRay(Vec2(W/2.0f, H/2.0f), W, H);
        check("[22] ray.origin == getEye()", vclose(center.origin, c.getEye().x, c.getEye().y, c.getEye().z));

        // [23] 方向是单位向量
        check("[23] ray.direction 已归一化", close(center.direction.length(), 1.0f));

        // [24] 中心像素射线穿过 target（与 eye→target 同向）
        Vec3 toTarget = (c.target - c.getEye()).normalized();
        check("[24] 中心射线指向 target", close(center.direction.dot(toTarget), 1.0f));

        // [25][26] 左右半屏 x 分量符号
        Ray left  = c.screenPointToRay(Vec2(W*0.25f, H/2.0f), W, H);
        Ray right = c.screenPointToRay(Vec2(W*0.75f, H/2.0f), W, H);
        check("[25] 左半屏射线 x<0", left.direction.x < 0);
        check("[26] 右半屏射线 x>0", right.direction.x > 0);

        // [27][28] 上下半屏 y 分量符号（屏幕 y 向下 → 上半屏射线朝 +Y）
        Ray top    = c.screenPointToRay(Vec2(W/2.0f, H*0.25f), W, H);
        Ray bottom = c.screenPointToRay(Vec2(W/2.0f, H*0.75f), W, H);
        check("[27] 上半屏射线 y>0", top.direction.y > 0);
        check("[28] 下半屏射线 y<0", bottom.direction.y < 0);

        // [29] yaw=90°：相机在 +X 看向原点，中心射线应指向 -X
        Camera3D c90; c90.yaw = PI/2.0f; c90.aspect = (float)W / H;
        Ray r90 = c90.screenPointToRay(Vec2(W/2.0f, H/2.0f), W, H);
        check("[29] yaw=90° 中心射线指向 -X", r90.direction.x < -0.99f);

        // [30] 往返测试：世界点 → VP 投影 → 像素 → 射线 → 必须穿过原点
        Vec3 P(10, 5, 20);
        float w;
        Vec3 clip = transformPoint(c.viewProjection(), P, w);
        Vec3 ndc(clip.x/w, clip.y/w, clip.z/w);
        Vec2 pixel((ndc.x + 1.0f) * W * 0.5f, (1.0f - ndc.y) * H * 0.5f);
        Ray back = c.screenPointToRay(pixel, W, H);
        Vec3 op = P - back.origin;
        Vec3 dev = op.cross(back.direction);       // 平行则叉积为零
        check("[30] 投影→拾取往返一致", dev.length() < 1e-3f && op.dot(back.direction) > 0);
        std::printf("       P=(%.1f,%.1f,%.1f) pixel=(%.1f,%.1f) cross_len=%.6f\n",
                    P.x, P.y, P.z, pixel.x, pixel.y, dev.length());
    }

    std::printf("\n%d passed, %d failed\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
