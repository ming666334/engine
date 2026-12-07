// engine/tools.hpp
#pragma once
#include <cstdint>
#include "geometry.hpp"
#include <string>

namespace tools {

// 屏幕像素坐标(左上原点,y向下) → NDC(居中原点,y向上)
inline Vec2 toNDC(Vec2 pos, int width, int height, bool pixelMode) {
    Vec2 out;
    if (pixelMode) {
        out.x = (2.0f / (float)width)  * pos.x - 1.0f;
        out.y = 1.0f - (2.0f / (float)height) * pos.y;   // 顶点 y 翻转
    } else {
        float aspect = (float)width / (float)height;
        out.x = pos.x / aspect;
        out.y = pos.y;
    }
    return out;
}

inline Vec3 rgb(uint8_t r, uint8_t g, uint8_t b) {
    return Vec3(r/255.f, g/255.f, b/255.f);
}

inline Vec2 snapToGrid(const Vec2& p, float g) {
    return Vec2(std::round(p.x / g) * g,
                std::round(p.y / g) * g);
}

// errCode 用 uint32_t 而非 DWORD：公开头不引入 windows.h（e2b2a 约束）。
// 传 0xFFFFFFFF（默认）表示"函数内部第一行取 GetLastError()"。
std::string lastErrorString(std::uint32_t errCode = 0xFFFFFFFF);

// —— 未来其他工具函数往这里加 ——
// inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
// inline Vec2  lerp(Vec2 a, Vec2 b, float t) { return Vec2{ a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t }; }
// inline float randf(float lo, float hi) { ... }

} // namespace tools
