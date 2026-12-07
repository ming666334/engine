#pragma once
#include "math.hpp"
#include "tools.hpp"

struct Ray {
    Vec3 origin;    // 射线起点
    Vec3 direction; // 射线方向（单位向量）
};

struct Camera3D {
    Vec3 target = Vec3(0, 0, 0);  // 相机注视点
    float distance = 500.0f;        // 相机距离注视点的距离（厘米）
    float yaw = 0.0f;            // 水平旋转角度（弧度）
    float pitch = 0.0f;          // 垂直旋转角度（弧度）
    float fovY = PI / 4.0f;          // 垂直视场角（弧度）,45°
    float aspect = 16.0f / 9.0f;         // 宽高比
    float nearZ = 1.0f;      // 近平面距离
    float farZ = 10000.0f;     // 远平面距离

    Camera3D() = default;   // 默认构造函数

    void setPitch(float v) {
        const float lim = 89.0f * PI / 180.0f;  // 限制 pitch 在 [-89°, 89°] 范围内，避免 gimbal lock
        pitch = v > lim ? lim : (v < -lim ? -lim : v);
    }

    Vec3 getEye() const {  // 球坐标 -> 世界坐标
        float cp = std::cos(pitch), sp = std::sin(pitch);
        float cy = std::cos(yaw), sy = std::sin(yaw);
        return target + Vec3(distance * cp * sy, distance * sp, distance * cp * cy);
    }

    Mat4 view() const { return lookAt(getEye(), target, Vec3(0, 1, 0)); }  // 世界坐标 -> 相机空间
    Mat4 projection() const { return perspective(fovY, aspect, nearZ, farZ); }  // 相机空间 -> NDC
    Mat4 viewProjection() const { return multiply(projection(), view()); }  // 合并矩阵

    Ray screenPointToRay(Vec2 pixel, int width, int height) const {
        Vec2 ndc = tools::toNDC(pixel, width, height, true);  // 像素坐标 -> NDC
        float tanHalfFovY = std::tan(fovY * 0.5f);
        Vec3 dirCam(ndc.x * aspect * tanHalfFovY, ndc.y * tanHalfFovY, -1.0f);  // NDC -> 相机空间

        Vec3 eye = getEye();
        Vec3 back = (eye - target).normalized();
        Vec3 right = Vec3(0, 1, 0).cross(back).normalized();
        Vec3 up = back.cross(right);

        Vec3 dirWorld = right * dirCam.x + up * dirCam.y + back * dirCam.z;  // 相机空间 -> 世界坐标
        return Ray{eye, dirWorld.normalized()};
    }
};