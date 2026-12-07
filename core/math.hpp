// engine/math.hpp
#pragma once
#include <cmath>

constexpr float PI = 3.14159265358979323846f;

struct Vec2 {
    float x, y;
    Vec2() : x(0), y(0) {}
    Vec2(float x, float y) : x(x), y(y) {}
    Vec2 operator+(const Vec2& o) const {return Vec2(x + o.x, y + o.y);}
    Vec2 operator-(const Vec2& o) const {return Vec2(x - o.x, y - o.y);}
    Vec2 operator*(float s) const {return Vec2(x * s, y * s);}
    bool operator==(const Vec2& o) const {
        if (x == o.x && y == o.y) return true;
        return false;
    }
    bool operator!=(const Vec2& o) const {return !(*this == o);}
    float length() const {return std::sqrt(x * x + y * y);}
    Vec2 normalized() const {float l = length(); return l > 0 ? Vec2(x / l, y / l) : Vec2();}
    float dot(const Vec2& o) const {return x * o.x + y * o.y;}
};

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float x, float y, float z) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x+o.x, y+o.y, z+o.z); }
    Vec3 operator*(float s) const       { return Vec3(x*s,   y*s,   z*s);   }
    Vec3 operator-(const Vec3& o) const { return Vec3(x-o.x, y-o.y, z-o.z); }
    float dot(const Vec3& o) const { return x*o.x + y*o.y + z*o.z; }
    Vec3 cross(const Vec3& o) const { return Vec3(y*o.z - z*o.y, z*o.x - x*o.z, x*o.y - y*o.x); }
    float length() const { return std::sqrt(x*x + y*y + z*z); }
    Vec3 normalized() const { float l = length(); return l > 0 ? Vec3(x / l, y / l, z / l) : Vec3(); }
};

struct Vec4 {
    float x, y, z, w;
    Vec4() : x(0), y(0), z(0), w(0) {}
    Vec4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
};

struct Mat4 {
    float m[16];                 // 列主序 column-major，和 OpenGL/GLSL mat4 一致
    float* data() { return m; }
    const float* data() const { return m; }
};

inline Mat4 identity() {
    Mat4 r{};
    r.m[0]=1; r.m[5]=1; r.m[10]=1; r.m[15]=1;
    return r;
}

// 2D 正交投影：把像素/世界坐标 (left..right, bottom..top) 映射到 NDC[-1,1]
// ortho2D(0,width,height,0) == 原来的 toNDC 映射（y 翻转）
inline Mat4 ortho2D(float left, float right, float bottom, float top) {
    Mat4 r{};
    float rl = 1.0f/(right-left);
    float tb = 1.0f/(top-bottom);
    r.m[0]  =  2.0f*rl;
    r.m[5]  =  2.0f*tb;
    r.m[10] = -1.0f;
    r.m[12] = -(right+left)*rl;
    r.m[13] = -(top+bottom)*tb;
    r.m[15] =  1.0f;
    return r;
}

inline Mat4 translate2D(float x, float y) {
    Mat4 r = identity();
    r.m[12] = x; r.m[13] = y;
    return r;
}

// 3D 透视投影：视锥 → NDC[-1,1]
// fovY: 垂直视野角（弧度）；aspect: 宽/高；nearZ/farZ: 视锥近远平面（本引擎单位=厘米）
inline Mat4 perspective(float fovY, float aspect, float nearZ, float farZ) {
    Mat4 r{};                                  // 已零初始化，其余 10 个位置保持 0
    float f = 1.0f / std::tan(fovY * 0.5f);    // 半视角正切的倒数
    float nmf = 1.0f / (nearZ - farZ);

    r.m[0]  =  f / aspect;                     // x 缩放：补偿宽高比
    r.m[5]  =  f;                              // y 缩放：由 fov 决定
    r.m[10] = (farZ + nearZ) * nmf;            // z 缩放
    r.m[11] = -1.0f;                           // w = -z_view（透视除法的来源）
    r.m[14] = 2.0f * farZ * nearZ * nmf;       // z 平移
    return r;
}

// 3D 视图矩阵：把世界变换到相机空间（相机在原点、看向 -Z）
// eye: 相机位置；target: 看向的点；up: 大致朝上的方向（不要求精确垂直）
inline Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
    Vec3 back  = (eye - target).normalized();        // 相机 +Z 指向背后
    Vec3 right = up.cross(back).normalized();        // 右轴
    Vec3 up2   = back.cross(right);                  // 修正后的上轴

    Mat4 r{};
    // 旋转部分：三轴作「行」（正交矩阵，行就是逆旋转）
    r.m[0]  = right.x;  r.m[4]  = right.y;  r.m[8]  = right.z;
    r.m[1]  = up2.x;    r.m[5]  = up2.y;    r.m[9]  = up2.z;
    r.m[2]  = back.x;   r.m[6]  = back.y;   r.m[10] = back.z;
    // 平移部分：把 eye 挪到原点 = -R · eye
    r.m[12] = -right.dot(eye);
    r.m[13] = -up2.dot(eye);
    r.m[14] = -back.dot(eye);
    r.m[15] = 1.0f;
    return r;
}

inline Mat4 scale2D(float x, float y) {
    Mat4 r = identity();
    r.m[0] = x; r.m[5] = y;
    return r;
}

// 绕 Z 轴（屏幕平面）旋转 angle 弧度（逆时针为正）
inline Mat4 rotateZ(float angle) {
    Mat4 r = identity();
    float c = std::cos(angle), s = std::sin(angle);
    r.m[0]=c; r.m[1]= s;
    r.m[4]=-s; r.m[5]= c;
    return r;
}

// 绕 X 轴旋转：Y-Z 平面在动，X 固定
inline Mat4 rotateX(float angle) {
    Mat4 r = identity();
    float c = std::cos(angle), s = std::sin(angle);
    r.m[5]  = c;  r.m[6]  = s;    // 第 1 列的两个格子（沿列连着写）
    r.m[9]  = -s; r.m[10] = c;    // 第 2 列的两个格子
    return r;
}

// 绕 Y 轴旋转：X-Z 平面在动，Y 固定
inline Mat4 rotateY(float angle) {
    Mat4 r = identity();
    float c = std::cos(angle), s = std::sin(angle);
    r.m[0] = c;  r.m[2] = -s;     // 第 0 列
    r.m[8] = s;  r.m[10] = c;     // 第 2 列
    return r;
}

// a*b（先算 b 再算 a，符合 MVP = P*V*M 的书写顺序）
inline Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int col=0; col<4; col++)
        for (int row=0; row<4; row++) {
            float sum = 0;
            for (int k=0; k<4; k++)
                sum += a.m[k*4+row] * b.m[col*4+k];
            r.m[col*4+row] = sum;
        }
    return r;
}

inline double distance_squared_point_to_segment(const Vec2& p, const Vec2& a, const Vec2& b) {
    Vec2 ab = b - a, ap = p - a;
    double denom = ab.dot(ab);
    double t = denom > 0 ? ap.dot(ab) / denom : 0.0;
    if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;     // clamp 到线段
    Vec2 proj = a + ab * (float)t;
    Vec2 d = p - proj;
    return (double)d.dot(d);                              // 真实距离平方(>=0)
}