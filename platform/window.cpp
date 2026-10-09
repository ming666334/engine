#include "window.hpp"
#include "gl.hpp"

void Window::getEvents(std::vector<Event>& out) {
    out.swap(eventQueue);
}

void Window::getMousePos(Vec2& out_p_pos) const {
    out_p_pos = m_pos;
}

void Window::pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const {
    float aspect = (float)width / (float)height;
    if (pixelMode) {
        out_pos = p_pos;                                           // 像素模式：绘制函数期待像素，原样
    } else {
        out_pos.x = ((2.0f * p_pos.x) / (float)width  - 1.0f) * aspect;   // NDC 模式：像素 → NDC
        out_pos.y = 1.0f - (2.0f * p_pos.y) / (float)height;   // y 翻转（像素向下 → NDC 向上）
    }
}

void Window::updateDeltaTime() {
    using namespace std::chrono;
    auto now = high_resolution_clock::now();
    if (!_hasLastTime) {                 // 第一帧：没有上一帧可减，dt 给 0
        _lastTime = now;
        _hasLastTime = true;
        dt = 0.0f;
        return;
    }
    dt = duration<float>(now - _lastTime).count();   // tick 差 → 秒
    _lastTime = now;
    if (dt > 0.05f) dt = 0.05f;          // clamp：切后台回来别让 dt 爆炸
}

bool Window::create(int w, int h, LPCWSTR title, int nCmdShow, bool borderless) {
    WNDCLASS wc{};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = TEXT("EngineWindow");
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);   // ← 类光标设成箭头：覆盖等待光标，边框窗口边缘缩放光标仍由 DefWindowProc 自动处理
    RegisterClass(&wc);

    DWORD style;
    int x, y;
    if (borderless) {                     // ← 无边框全屏分支
        w = GetSystemMetrics(SM_CXSCREEN);   // 宽高直接用屏幕真实分辨率
        h = GetSystemMetrics(SM_CYSCREEN);
        style = WS_POPUP;                  // 无边框/无标题栏
        x = 0; y = 0;
        nCmdShow = SW_SHOW;
    } else {
        style = WS_OVERLAPPEDWINDOW;       // 原来的有边框窗口
        x = CW_USEDEFAULT; y = CW_USEDEFAULT;
    }

    hwnd = CreateWindow(TEXT("EngineWindow"), title,
                        style, x, y, w, h, NULL, NULL,
                        GetModuleHandle(NULL), (LPVOID)this);

    if (!hwnd) {
        MessageBoxA(NULL, "CreateWindow failed (hwnd == NULL)", "Window", MB_OK | MB_ICONERROR);
        return false;
    }

    hdc = GetDC(hwnd);
    set_pixel_format(hdc);

    hglrc = create_context_attribsARB(hdc, ctxMajor, ctxMinor);
    if (!hglrc) { return false; }

    renderer.init(ctxMajor, ctxMinor);
    text.init(ctxMajor, ctxMinor);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // 关键：必须在 ShowWindow+UpdateWindow 之后才取客户区尺寸，
    // 否则窗口尚未完成布局，GetClientRect 可能返回 0 / 默认尺寸，
    // 导致 text.setSize 拿到错误 height，toNDC 把字推到屏幕边/屏外。
    get_width_and_height(hwnd);
    renderer.setSize(width, height);
    renderer.setPixelMode(pixelMode);
    text.setSize(width, height);
    text.setPixelMode(pixelMode);
    glViewport(0, 0, width, height);

    return true;
}

void Window::pollEvents() {
    MSG msg{};
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {   // ← 一帧清空整个队列
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wP, LPARAM lP) {
    Window* self = nullptr;
    if (msg == WM_CREATE) {
        CREATESTRUCT* cs = (CREATESTRUCT*)lP;
        self = (Window*) cs -> lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    } else {
        self = (Window*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }
    if (self && self -> handleMsg(msg, wP, lP)) return 0;
    return DefWindowProc(hwnd, msg, wP, lP);
}

bool Window::handleMsg(UINT msg, WPARAM wP, LPARAM lP) {
    switch (msg) {
        case WM_DESTROY:
            if (hglrc) {                       // ← 释放 GL 上下文
                wglMakeCurrent(NULL, NULL);
                wglDeleteContext(hglrc);
                hglrc = NULL;
            }
            eventQueue.push_back({EventType::QUIT, 0, 0, Vec2()});
            return true;
        case WM_PAINT: {                      // ← 系统要求重绘
            draw();
            ValidateRect(hwnd, NULL);
            return true;
        }
        case WM_SIZE: {                           // 窗口尺寸变了
            int w = LOWORD(lP);                    // 低16位 = 新宽
            int h = HIWORD(lP);                    // 高16位 = 新高
            if (w > 0 && h > 0) {
                glViewport(0, 0, w, h);            // ← 关键：让 OpenGL 视口跟客户区同步
                renderer.setSize(w, h);
                text.setSize(w, h);
            }
            get_width_and_height(hwnd);
            return true;
        }
        case WM_KEYDOWN: {
            if ((int)wP < 256) keys[(int)wP] = true;
            eventQueue.push_back({EventType::KEYDOWN, (int)wP, 0, Vec2()});
            return true;
        }
        case WM_KEYUP: {
            if ((int)wP < 256) keys[(int)wP] = false;
            eventQueue.push_back({EventType::KEYUP, (int)wP, 0, Vec2()});
            return true;
        }
        case WM_SYSKEYDOWN: {                          // Alt 等系统键走这里
            if ((int)wP < 256) keys[(int)wP] = true;
            eventQueue.push_back({EventType::KEYDOWN, (int)wP, 0, Vec2()});
            return true;
        }
        case WM_SYSKEYUP: {
            if ((int)wP < 256) keys[(int)wP] = false;
            eventQueue.push_back({EventType::KEYUP, (int)wP, 0, Vec2()});
            return true;
        }
        case WM_MOUSEMOVE: {
            m_pos.x = (int)(short)LOWORD(lP);   // 低16位 = 客户区 x（像素）
            m_pos.y = (int)(short)HIWORD(lP);   // 高16位 = 客户区 y（像素，向下为正）
            eventQueue.push_back({EventType::MOUSEMOTION, 0, 0, m_pos});
            return true;
        }
        case WM_LBUTTONDOWN: {
            if ((int)wP < 256) keys[(int)wP] = true;
            eventQueue.push_back({EventType::MOUSEBUTTONDOWN, 0, 1, m_pos});
            return true;
        }
        case WM_LBUTTONUP: {
            if ((int)wP < 256) keys[(int)wP] = false;
            eventQueue.push_back({EventType::MOUSEBUTTONUP, 0, 1, m_pos});
            return true;
        }
        case WM_RBUTTONDOWN: {
            if ((int)wP < 256) keys[(int)wP] = true;
            eventQueue.push_back({EventType::MOUSEBUTTONDOWN, 0, 3, m_pos});
            return true;
        }
        case WM_RBUTTONUP: {
            if ((int)wP < 256) keys[(int)wP] = false;
            eventQueue.push_back({EventType::MOUSEBUTTONUP, 0, 3, m_pos});
            return true;
        }
        case WM_MBUTTONDOWN: {
            if ((int)wP < 256) keys[(int)wP] = true;
            eventQueue.push_back({EventType::MOUSEBUTTONDOWN, 0, 2, m_pos});
            return true;
        }
        case WM_MBUTTONUP: {
            if ((int)wP < 256) keys[(int)wP] = false;
            eventQueue.push_back({EventType::MOUSEBUTTONUP, 0, 2, m_pos});
            return true;
        }
        case WM_MOUSEWHEEL: {
            wheelAccum += GET_WHEEL_DELTA_WPARAM(wP);   // 上滚 +120，下滚 -120
            return true;
        }
        case WM_KILLFOCUS:
            for (int i = 0; i < 256; i++) {
                keys[i] = false;
            }
            m_pos = Vec2();
            return true;
        default:
            // eventQueue.push_back({-1, 0, 0, m_pos});
            return false;
    }
}

int Window::getWheelDelta() {
    int d = wheelAccum;
    wheelAccum = 0;     // 读走即清零，下一帧重新累计
    return d;
}

void Window::get_width_and_height(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);              // 把客户区尺寸写进 rc
    width = rc.right;                       // 客户区宽度（像素）
    height = rc.bottom;
}

void Window::setDraw(std::function<void(Window& win)> fn) {
    userDraw = fn;
}

void Window::setUpdate(std::function<void(Window& win)> fn) {
    userUpdate = fn;
}

void Window::draw() {
    if (userDraw) userDraw(*this);
    SwapBuffers(hdc);
}

void Window::update() {
    if (userUpdate) userUpdate(*this);
}

bool Window::isKeysDown(int vk) const {
    if (vk < 0 || vk > 256) return false;
    return keys[vk];
}

void Window::set_openGL_version(int maj, int min) {
    ctxMajor = maj;
    ctxMinor = min;
}

void Window::setPixelMode(bool on) { 
    pixelMode = on; 
    renderer.setPixelMode(on);
    text.setPixelMode(on);
}
