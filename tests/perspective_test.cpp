// 临时测试：验证 engine/core/math.hpp 的 perspective()
// 不进仓库。列主序 m[列*4+行]，矩阵乘向量逐行做点积。
#include "math.hpp"
#include <cmath>
#include <cstdio>
#include <initializer_list>

struct V4 { float x, y, z, w; };

static V4 transform(const Mat4& M, float x, float y, float z) {
    const float* m = M.data();
    V4 o;
    o.x = m[0]*x + m[4]*y + m[8]*z  + m[12];
    o.y = m[1]*x + m[5]*y + m[9]*z  + m[13];
    o.z = m[2]*x + m[6]*y + m[10]*z + m[14];
    o.w = m[3]*x + m[7]*y + m[11]*z + m[15];
    return o;
}

static bool close(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) < eps;
}

int main() {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok, float got, float want) {
        if (ok) { ++pass; std::printf("[PASS] %-40s got=%.5f want=%.5f\n", name, got, want); }
        else    { ++fail; std::printf("[FAIL] %-40s got=%.5f want=%.5f\n", name, got, want); }
    };

    const float fov = PI * 0.5f;   // 90°
    const float nearZ = 1.0f, farZ = 10000.0f;
    Mat4 P = perspective(fov, 1.0f, nearZ, farZ);

    // 1) w = -z_view：相机前方 z 为负，w 应为正
    {
        V4 c = transform(P, 3, 4, -50);
        check("w == -z_view", close(c.w, 50.0f, 1e-2f), c.w, 50.0f);
    }

    // 2) near 平面 z=-near → NDC z = -1
    {
        V4 c = transform(P, 0, 0, -nearZ);
        float ndcZ = c.z / c.w;
        check("near plane NDC z", close(ndcZ, -1.0f), ndcZ, -1.0f);
    }

    // 3) far 平面 z=-far → NDC z = +1
    {
        V4 c = transform(P, 0, 0, -farZ);
        float ndcZ = c.z / c.w;
        check("far plane NDC z", close(ndcZ, 1.0f), ndcZ, 1.0f);
    }

    // 4) 中间点 NDC z 落在 (-1,1) 且单调递增（越远越靠 +1）
    {
        float prev = -2.0f;
        bool mono = true;
        for (float d : {2.0f, 10.0f, 100.0f, 1000.0f}) {
            V4 c = transform(P, 0, 0, -d);
            float ndcZ = c.z / c.w;
            if (!(ndcZ > prev && ndcZ > -1.0f && ndcZ < 1.0f)) mono = false;
            prev = ndcZ;
        }
        check("mid depths in (-1,1) and increasing", mono, mono ? 1.0f : 0.0f, 1.0f);
    }

    // 5) fov=90°, aspect=1：视野边缘 x=d 处 NDC x = +1
    {
        float d = 100.0f;
        V4 c = transform(P, d, 0, -d);
        float ndcX = c.x / c.w;
        check("x edge at fov90/aspect1", close(ndcX, 1.0f), ndcX, 1.0f);
        V4 c2 = transform(P, 0, d, -d);
        check("y edge at fov90/aspect1", close(c2.y / c2.w, 1.0f), c2.y / c2.w, 1.0f);
    }

    // 6) 近大远小：同样 x=10 的物体，距离 20 的 NDC x 应大于距离 100 的
    {
        V4 nearP = transform(P, 10, 0, -20);
        V4 farP  = transform(P, 10, 0, -100);
        float a = nearP.x / nearP.w, b = farP.x / farP.w;
        check("near bigger than far", a > b, a, b);
    }

    // 7) aspect=2：水平边缘 x = 2*d 才到 NDC +1
    {
        Mat4 P2 = perspective(fov, 2.0f, nearZ, farZ);
        float d = 100.0f;
        V4 c = transform(P2, 2*d, 0, -d);
        check("aspect=2 horizontal edge", close(c.x / c.w, 1.0f), c.x / c.w, 1.0f);
    }

    // 8) 符号检查：m[10], m[14] 应为负（near<far 时）
    {
        check("m[10] negative", P.data()[10] < 0, P.data()[10], -1.0002f);
        check("m[14] negative", P.data()[14] < 0, P.data()[14], -2.0002f);
    }

    std::printf("\n%d passed, %d failed\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
