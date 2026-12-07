#define UNICODE
#define _UNICODE
#include <windows.h>
#include "window.hpp"
#include "gl_internal.hpp"

struct Window::Impl {
    Window* owner;  // ← 反向指针，方便在 WndProc 里访问 Window 成员
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC hglrc = NULL;
    int ctxMajor = 3, ctxMinor = 3;
    int width = 0, height = 0;
    Vec2 m_pos;
    bool pixelMode = false;
    bool keys[256] = {false};
    int wheelAccum = 0;
    std::chrono::time_point<std::chrono::high_resolution_clock> _lastTime;
    float dt = 0.0f;
    bool _hasLastTime = false;
    std::vector<Event> eventQueue;
    std::function<void(Window& win)> userDraw;
    std::function<void(Window& win)> userUpdate;

    explicit Impl(Window* o) : owner(o) {}
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);  // 三个 Win32 类型全关在 .cpp
    bool handleMsg(UINT, WPARAM, LPARAM);
    void get_width_and_height(HWND);
};

Window::Window() : impl_(new Impl(this)) {}  // 分配impl_，并传入 this 反向指针

Window::~Window() {
    delete impl_;
    impl_ = nullptr;
}

void Window::getEvents(std::vector<Event>& out) {
    out.swap(impl_->eventQueue);
}

void Window::getMousePos(Vec2& out_p_pos) const {
    out_p_pos = impl_->m_pos;
}

void Window::pixelToCurrent(Vec2& p_pos, Vec2& out_pos) const {
    float aspect = (float)impl_->width / (float)impl_->height;
    if (impl_->pixelMode) {
        out_pos = p_pos;                                           // 像素模式：绘制函数期待像素，原样
    } else {
        out_pos.x = ((2.0f * p_pos.x) / (float)impl_->width  - 1.0f) * aspect;   // NDC 模式：像素 → NDC
        out_pos.y = 1.0f - (2.0f * p_pos.y) / (float)impl_->height;   // y 翻转（像素向下 → NDC 向上）
    }
}

void Window::updateDeltaTime() {
    using namespace std::chrono;
    auto now = high_resolution_clock::now();
    if (!impl_->_hasLastTime) {                 // 第一帧：没有上一帧可减，dt 给 0
        impl_->_lastTime = now;
        impl_->_hasLastTime = true;
        impl_->dt = 0.0f;
        return;
    }
    impl_->dt = duration<float>(now - impl_->_lastTime).count();   // tick 差 → 秒
    impl_->_lastTime = now;
    if (impl_->dt > 0.05f) {
        impl_->dt = 0.05f;
        LOG_WARN << "DeltaTime 超出限制: " << impl_->dt;
    }         // clamp：切后台回来别让 dt 爆炸
}

bool Window::create(int w, int h, const wchar_t* title, int nCmdShow, bool borderless) {
    WNDCLASS wc{};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = Impl::WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = TEXT("EngineWindow");
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);   // ← 类光标设成箭头：覆盖等待光标，边框窗口边缘缩放光标仍由 DefWindowProc 自动处理
    auto result = RegisterClass(&wc);
    if (!result) {
        LOG_ERROR << "注册类失败: " << tools::lastErrorString();
        return false;
    }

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

    impl_->hwnd = CreateWindow(TEXT("EngineWindow"), title,
                        style, x, y, w, h, NULL, NULL,
                        GetModuleHandle(NULL), (LPVOID)this);

    if (!impl_->hwnd) {
        LOG_ERROR << "创建窗口失败: " << tools::lastErrorString();
        return false;
    }

    impl_->hdc = GetDC(impl_->hwnd);
    if (!impl_->hdc) {
        LOG_WARN << "获取设备上下文失败: " << tools::lastErrorString();
        return false;
    }
    auto pixel_format_result = set_pixel_format(impl_->hdc);
    if (!pixel_format_result) {
        LOG_ERROR << "设置像素格式失败: " << tools::lastErrorString();
        return false;
    }

    impl_->hglrc = create_context_attribsARB(impl_->hdc, impl_->ctxMajor, impl_->ctxMinor);
    if (!impl_->hglrc) { 
        LOG_ERROR << "创建 OpenGL 上下文失败: ";
        return false; 
    }

    renderer.init(impl_->ctxMajor, impl_->ctxMinor);
    text.init(impl_->ctxMajor, impl_->ctxMinor);

    ShowWindow(impl_->hwnd, nCmdShow);
    UpdateWindow(impl_->hwnd);

    // 关键：必须在 ShowWindow+UpdateWindow 之后才取客户区尺寸，
    // 否则窗口尚未完成布局，GetClientRect 可能返回 0 / 默认尺寸，
    // 导致 text.setSize 拿到错误 height，toNDC 把字推到屏幕边/屏外。
    impl_->get_width_and_height(impl_->hwnd);
    renderer.setSize(impl_->width, impl_->height);
    renderer.setPixelMode(impl_->pixelMode);
    text.setSize(impl_->width, impl_->height);
    text.setPixelMode(impl_->pixelMode);
    glViewport(0, 0, impl_->width, impl_->height);

    LOG_INFO << "窗口创建成功: " << impl_->width << "x" << impl_->height << ", OpenGL " << impl_->ctxMajor << "." << impl_->ctxMinor << ", pixelMode=" << (impl_->pixelMode ? "true" : "false");
    return true;
}

void Window::pollEvents() {
    MSG msg{};
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {   // ← 一帧清空整个队列
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

LRESULT CALLBACK Window::Impl::WndProc(HWND hwnd, UINT msg, WPARAM wP, LPARAM lP) {
    Window* self = nullptr;
    if (msg == WM_CREATE) {
        CREATESTRUCT* cs = (CREATESTRUCT*)lP;
        self = (Window*) cs -> lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    } else {
        self = (Window*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }
    if (self && self -> impl_ -> handleMsg(msg, wP, lP)) return 0;
    return DefWindowProc(hwnd, msg, wP, lP);
}

bool Window::Impl::handleMsg(UINT msg, WPARAM wP, LPARAM lP) {
    switch (msg) {
        case WM_DESTROY:
            if (hglrc) {                       // ← 释放 GL 上下文
                wglMakeCurrent(NULL, NULL);
                wglDeleteContext(hglrc);
                LOG_INFO << "OpenGL 上下文已释放";
                hglrc = NULL;
            }
            eventQueue.push_back({EventType::QUIT, 0, 0, Vec2()});
            return true;
        case WM_PAINT: {                      // ← 系统要求重绘
            owner -> draw();
            ValidateRect(hwnd, NULL);
            return true;
        }
        case WM_SIZE: {                           // 窗口尺寸变了
            int w = LOWORD(lP);                    // 低16位 = 新宽
            int h = HIWORD(lP);                    // 高16位 = 新高
            if (w > 0 && h > 0) {
                glViewport(0, 0, w, h);            // ← 关键：让 OpenGL 视口跟客户区同步
                owner->renderer.setSize(w, h);
                owner->text.setSize(w, h);
            }
            get_width_and_height(hwnd);
            LOG_DEBUG << "窗口尺寸变更: " << w << "x" << h;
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
    int d = impl_->wheelAccum;
    impl_->wheelAccum = 0;     // 读走即清零，下一帧重新累计
    return d;
}

void Window::Impl::get_width_and_height(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);              // 把客户区尺寸写进 rc
    width = rc.right;                       // 客户区宽度（像素）
    height = rc.bottom;
}

void Window::setDraw(std::function<void(Window& win)> fn) {
    impl_->userDraw = fn;
}

void Window::setUpdate(std::function<void(Window& win)> fn) {
    impl_->userUpdate = fn;
}

void Window::draw() {
    if (impl_->userDraw) impl_->userDraw(*this);
    SwapBuffers(impl_->hdc);
}

void Window::update() {
    if (impl_->userUpdate) impl_->userUpdate(*this);
}

bool Window::isKeysDown(int vk) const {
    if (vk < 0 || vk > 256) return false;
    return impl_->keys[vk];
}

void Window::set_openGL_version(int maj, int min) {
    impl_->ctxMajor = maj;
    impl_->ctxMinor = min;
}

void Window::setPixelMode(bool on) { 
    impl_->pixelMode = on; 
    renderer.setPixelMode(on);
    text.setPixelMode(on);
}

bool Window::isPixelMode() const {
    return impl_->pixelMode;
}

float Window::getDeltaTime() const {
    return impl_->dt;
}

int Window::get_width() const {
    return impl_->width;
}

int Window::get_height() const {
    return impl_->height;
}
