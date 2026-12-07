#pragma once
#include "geometry.hpp"
#include "flat_map.hpp"
#include <GL/gl.h>
#include <cstdint>
#include <vector>
#include "log.hpp"

#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_ACTIVE_TEXTURE
#define GL_ACTIVE_TEXTURE 0x84E0
#endif

static const int ATLAS_W = 1024, ATLAS_H = 1024;  //图集大小

struct Glyph {
    Vec2 uv0;        // 纹理左上角 (u, v)
    Vec2 uv1;        // 纹理右下角 (u, v)
    int w, h;        // 字形像素宽高
    int bearingY;    // 基线到字形顶部的偏移
    int advance;     // 光标前进量（像素）
    int page;        // 属于哪个图集
};

class FontAtlas {
    // std::vector<GLuint> pages;       // 图集列表 OpenGL 纹理对象句柄（GPU 上的那张 1024² 图）
    // HDC    hdc = nullptr;           // 内存 DC：GDI 画字的"画布"（离屏，不显示到屏幕）
    // HFONT  font = nullptr;          // GDI 字体对象（告诉 DC 用雅黑、48px）
    // int    curX = 0, curY = 0;      // 图集"下一个字形往哪贴"的游标（打包算法的指针）
    // int    rowH = 0;                // 当前行最高，换行时 curY 往下跳这么多是
    // FlatMap<uint64_t, Glyph> cache;  // 已生成的字形：码点→Glyph
    // HBITMAP bmp = nullptr;   // 给 hdc 垫的 1×1 位图，防 GetGlyphOutlineW 崩溃

    // 为适配多平台，改造为 PImpl 模式：把 GDI 相关的 Win32 头和成员隐藏在 cpp 里，免得外部 include windows.h，这里只声明指针
    struct Impl;                       // 这里只声明指针
    Impl* impl_ = nullptr;             // 让 FontAtlas 的构造/析构函数在 cpp 里实现，避免 windows.h 泄漏到外部

    void rasterize(uint32_t cp, std::vector<uint8_t>& out, int& w, int& h, int& adv, int& bearingY);
    void uploadToAtlas(const uint8_t* pixels, int w, int h, Vec2 pos, GLuint target);
    void create_textures();

public:
    float cellW = 0;
    FontAtlas();
    ~FontAtlas();                       // 释放 GDI 资源 + 删纹理
    FontAtlas(const FontAtlas&) = delete;  // 禁止拷贝
    FontAtlas& operator=(const FontAtlas&) = delete;
    bool init(const wchar_t* name = L"Microsoft YaHei", int size = 96); // 建 GDI 环境 + 空 GL_RED 纹理
    Glyph* getGlyph(uint32_t cp);       // 命中返回；否则光栅 + blit
    void bindPage(int page) const;
};