#include <cstdio>
#include <cmath>
#include <initializer_list>
#include "math.hpp"

static int pass = 0, fail = 0;
static void check(const char* name, bool ok) {
    if (ok) { ++pass; printf("  PASS  %s\n", name); }
    else     { ++fail; printf("  FAIL  %s\n", name); }
}
static bool close(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }
static bool vecClose(const Vec3& a, const Vec3& b) {
    return close(a.x, b.x) && close(a.y, b.y) && close(a.z, b.z);
}

// 列主序 Mat4 × Vec3（纯旋转，平移为 0）
static Vec3 apply(const Mat4& M, const Vec3& v) {
    float x = M.m[0]*v.x + M.m[4]*v.y + M.m[8]*v.z  + M.m[12];
    float y = M.m[1]*v.x + M.m[5]*v.y + M.m[9]*v.z  + M.m[13];
    float z = M.m[2]*v.x + M.m[6]*v.y + M.m[10]*v.z + M.m[14];
    return Vec3(x, y, z);
}

int main() {
    const float H = PI * 0.5f;

    printf("[1] rotateZ 90 度：X-Y 平面在动，Z 固定\n");
    check("Z: (1,0,0) -> (0,1,0)", vecClose(apply(rotateZ(H), Vec3(1,0,0)), Vec3(0,1,0)));
    check("Z: (0,1,0) -> (-1,0,0)", vecClose(apply(rotateZ(H), Vec3(0,1,0)), Vec3(-1,0,0)));
    check("Z: 固定轴 (0,0,1) 不动", vecClose(apply(rotateZ(H), Vec3(0,0,1)), Vec3(0,0,1)));

    printf("[2] rotateX 90 度：Y-Z 平面在动，X 固定\n");
    check("X: (0,1,0) -> (0,0,1)", vecClose(apply(rotateX(H), Vec3(0,1,0)), Vec3(0,0,1)));
    check("X: (0,0,1) -> (0,-1,0)", vecClose(apply(rotateX(H), Vec3(0,0,1)), Vec3(0,-1,0)));
    check("X: 固定轴 (1,0,0) 不动", vecClose(apply(rotateX(H), Vec3(1,0,0)), Vec3(1,0,0)));

    printf("[3] rotateY 90 度：X-Z 平面在动，Y 固定（符号与另两个相反）\n");
    check("Y: (0,0,1) -> (1,0,0)", vecClose(apply(rotateY(H), Vec3(0,0,1)), Vec3(1,0,0)));
    check("Y: (1,0,0) -> (0,0,-1)", vecClose(apply(rotateY(H), Vec3(1,0,0)), Vec3(0,0,-1)));
    check("Y: 固定轴 (0,1,0) 不动", vecClose(apply(rotateY(H), Vec3(0,1,0)), Vec3(0,1,0)));
    check("Y: 负角 (1,0,0) -> (0,0,1)", vecClose(apply(rotateY(-H), Vec3(1,0,0)), Vec3(0,0,1)));

    printf("[4] 旋转不改长度（斜向量 (3,4,5)，角度 37 度）\n");
    float a = 37.0f * PI / 180.0f;
    Vec3 src(3, 4, 5);
    float len0 = std::sqrt(50.0f);
    check("rotateX 保长", close(apply(rotateX(a), src).length(), len0));
    check("rotateY 保长", close(apply(rotateY(a), src).length(), len0));
    check("rotateZ 保长", close(apply(rotateZ(a), src).length(), len0));

    printf("[5] 与 multiply 配合：R(a) * R(-a) 应还原\n");
    Vec3 p(7, -3, 11);
    check("X 逆变换", vecClose(apply(multiply(rotateX(a), rotateX(-a)), p), p));
    check("Y 逆变换", vecClose(apply(multiply(rotateY(a), rotateY(-a)), p), p));
    check("Z 逆变换", vecClose(apply(multiply(rotateZ(a), rotateZ(-a)), p), p));

    printf("[6] 组合与顺序：multiply(a,b) = 先 b 后 a\n");
    check("先X后Z: (0,1,0) -> (0,0,1)", vecClose(apply(multiply(rotateZ(H), rotateX(H)), Vec3(0,1,0)), Vec3(0,0,1)));
    check("先X后Z: (1,0,0) -> (0,1,0)", vecClose(apply(multiply(rotateZ(H), rotateX(H)), Vec3(1,0,0)), Vec3(0,1,0)));
    check("先Z后X: (1,0,0) -> (0,0,1) [顺序不同]", vecClose(apply(multiply(rotateX(H), rotateZ(H)), Vec3(1,0,0)), Vec3(0,0,1)));

    printf("\n结果：%d 通过，%d 失败\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
