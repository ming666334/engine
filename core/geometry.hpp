#pragma once
#include "math.hpp"

struct Circle;
struct Rect {
    float x, y, w, h;
    Rect(Vec2 pos, float _w, float _h) {x = pos.x; y = pos.y; w = _w; h = _h;}
    bool contains(const Vec2& p) const {
        return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h; 
    }
    bool intersects(const Rect& o) const {
        return x < o.x + o.w && x + w > o.x && 
                y < o.y + o.h && y + h > o.y;
    }
    bool intersects(const Circle& o) const;
};

struct Circle {
    Vec2 c; float r;
    Circle(Vec2 pos, float _r) {c = pos; r = _r;}
    bool contains(const Vec2& p) const {
        Vec2 d = c - p;
        return d.dot(d) <= r * r;
    }
    bool intersects(const Circle& o) const {
        Vec2 d = c - o.c;
        float rr = r + o.r;
        return d.dot(d) <= rr * rr;
    }
    bool intersects(const Rect& o) const {
        float nx = (c.x < o.x) ? o.x : ((c.x > o.x + o.w) ? o.x + o.w : c.x);
        float ny = (c.y < o.y) ? o.y : ((c.y > o.y + o.h) ? o.y + o.h : c.y);
        Vec2 d = c - Vec2(nx, ny);
        return d.dot(d) <= r * r;
    }
};

inline bool Rect::intersects(const Circle& o) const {
    return o.intersects(*this);
}