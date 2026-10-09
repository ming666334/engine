#pragma once

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <functional>
#include <vector>
#include <chrono>
#include "geometry.hpp"
#include "text.hpp"
#include "renderer.hpp"
#include <GL/gl.h>
#include <GL/glext.h>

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
    HWND hwnd = nullptr;
    HDC hdc;
    HGLRC hglrc = NULL;
    int ctxMajor = 3, ctxMinor = 3;
    int width, height;
    Vec2 m_pos;
    bool pixelMode = false;        // true=像素坐标, false=NDC 坐标
    bool keys[256] = {false};
    int wheelAccum = 0;
    std::chrono::time_point<std::chrono::high_resolution_clock> _lastTime;
    float dt = 0.0f;
    bool  _hasLastTime = false;

    std::vector<Event> eventQueue;

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    bool handleMsg(UINT, WPARAM, LPARAM);
    std::function<void(Window& win)> userDraw;
    std::function<void(Window& win)> userUpdate;
    void get_width_and_height(HWND hwnd);

public:
    Renderer renderer;
    Text text;
    bool create(int w, int h, LPCWSTR title, int nCmdShow = SW_SHOWNORMAL, bool borderless = false);
    void pollEvents();
    void set_openGL_version(int maj, int min);
    void draw();
    void update();
    void setDraw(std::function<void(Window& win)> fn);
    void setUpdate(std::function<void(Window& win)> fn);
    void setPixelMode(bool on);
    bool isPixelMode() const { return pixelMode; }
    bool isKeysDown(int vk) const;
    void getEvents(std::vector<Event>& out);
    void getMousePos(Vec2& out_p_pos) const;   // 一次性拿出 x,y
    void pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const;
    void updateDeltaTime();
    float getDeltaTime() const { return dt; }
    int getWheelDelta(); // 滚轮
    int get_width() const {return width;}
    int get_height() const {return height;}
};
