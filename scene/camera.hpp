#pragma once
#include <functional>
#include "geometry.hpp"


struct Camera {
    Vec2 pos;
    float scale;

    Camera() : pos(0, 0), scale(1.0f) {}
    Camera(float x, float y, float scale = 1.0f) : pos(x, y), scale(scale) {}

    Vec2 worldToScreen(const Vec2& world) const {
        return Vec2((world.x - pos.x) * scale,
                    (world.y - pos.y) * scale);
    }

    Vec2 screenToWorld(const Vec2& screen) const {
        return Vec2((screen.x / scale) + pos.x,
                    (screen.y / scale) + pos.y);
    }

    void setUpdate(std::function<void(Camera&, float)> fn) {
        onUpdate = fn;
    }

    void update(float dt) {
        if (onUpdate) {onUpdate(*this, dt);}
    }
private:
    std::function<void(Camera&, float)> onUpdate;
};