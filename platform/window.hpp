#pragma once

#include <functional>
#include <vector>
#include <chrono>
#include "geometry.hpp"
#include "text.hpp"
#include "renderer.hpp"

namespace EventType {          // 事件种类编号
    const int QUIT = 0;
    const int KEYDOWN = 1;
    const int KEYUP = 2;
    const int MOUSEBUTTONDOWN = 3;
    const int MOUSEBUTTONUP = 4;
    const int MOUSEMOTION = 5;
}

struct Event {
    int type = 0;     // 哪类事件 (EventType::KEYDOWN 等)
    int key = 0;      // 仅 KEYDOWN/KEYUP 用: 键码, 如 VK_LEFT
    int button = 0;   // 仅鼠标用: 1=左键 3=右键 2=中键
    Vec2 pos;         // 仅鼠标用: 点击位置(像素)
};

class Window
{
private:
    struct Impl;
    Impl* impl_ = nullptr;

public:
    Renderer renderer;
    Text text;

    Window();
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;


    bool create(int w, int h, const wchar_t* title, int nCmdShow = 1, bool borderless = false);
    void pollEvents();
    void set_openGL_version(int maj, int min);
    void draw();
    void update();
    void setDraw(std::function<void(Window& win)> fn);
    void setUpdate(std::function<void(Window& win)> fn);
    void setPixelMode(bool on);
    bool isPixelMode() const;
    bool isKeysDown(int vk) const;
    void getEvents(std::vector<Event>& out);
    void getMousePos(Vec2& out_p_pos) const;   // 一次性拿出 x,y
    void pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const;
    void updateDeltaTime();
    float getDeltaTime() const ;
    int getWheelDelta(); // 滚轮
    int get_width() const ;
    int get_height() const ;
};
