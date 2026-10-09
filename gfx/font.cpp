#include "font.hpp"
#include <windows.h>

void FontAtlas::rasterize(uint32_t cp, std::vector<uint8_t>& out,
                          int& w, int& h, int& adv, int& bearingY) {
    MAT2 mat = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
    GLYPHMETRICS gm{};

    if (GetGlyphOutlineW(hdc, cp, GGO_METRICS, &gm, 0, nullptr, &mat) == GDI_ERROR) {
        w = 0; h = 0; out.clear(); return;
    }
    w = (int)gm.gmBlackBoxX;
    h = (int)gm.gmBlackBoxY;
    adv = (int)gm.gmCellIncX;
    bearingY = (int)gm.gmptGlyphOrigin.y;

    if (w == 0 || h == 0) { out.clear(); return; }

    // GGO_GRAY8_BITMAP 每行按 4 字节对齐
    int pitch = ((w + 3) / 4) * 4;
    std::vector<uint8_t> buf((size_t)pitch * h);
    if (GetGlyphOutlineW(hdc, cp, GGO_GRAY8_BITMAP, &gm, buf.size(), buf.data(), &mat) == GDI_ERROR) {
        w = 0; h = 0; out.clear(); return;
    }

    // GGO_GRAY8_BITMAP 实际返回 0-64 灰阶（64级），线性映射到 0-255（*255/64，避免*4溢出）
    // GetGlyphOutlineW 返回自顶向下位图，glTexSubImage2D 第一行放纹理底部，
    // 需翻转行顺序，让 out[0] = 字形底部，与纹理底部对齐
    out.resize((size_t)w * h);
    for (int y = 0; y < h; y++) {
        const uint8_t* row = buf.data() + (size_t)(h - 1 - y) * pitch;
        for (int x = 0; x < w; x++) {
            out[(size_t)y * w + x] = (uint8_t)(row[x] * 255 / 64);
        }
    }
}

void FontAtlas::uploadToAtlas(const uint8_t* pixels, int w, int h, Vec2 pos, GLuint target) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);          // 紧密按 w 字节读，防错位
    glBindTexture(GL_TEXTURE_2D, target);              // 绑定 atlas 纹理
    glTexSubImage2D(GL_TEXTURE_2D, 0,               // 上传到 (x,y) 的 w×h 区
                    (int)pos.x, (int)pos.y, w, h,
                    GL_RED, GL_UNSIGNED_BYTE,
                    pixels);
}

FontAtlas::~FontAtlas() {
    if (font) DeleteObject(font);   // 释放 GDI 字体
    if (hdc)  DeleteDC(hdc);        // 释放内存 DC
    if (bmp)  DeleteObject(bmp);
    for (GLuint page : pages)  glDeleteTextures(1, &page);  // 释放 GL 纹理
    pages.clear();
}

bool FontAtlas::init(LPCWSTR name, int size) {
    hdc = CreateCompatibleDC(nullptr);  // 内存 DC

    font = CreateFontW(-size, 0, 0, 0, FW_NORMAL,
                   FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                   ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                   name);

    if (!font) {
        return false;
    }
    SelectObject(hdc, font);
    cellW = (float)(size * 1.1f);
    HDC screen = GetDC(nullptr);
    bmp = CreateCompatibleBitmap(screen, 1, 1);   // 跟着真彩屏幕走 → 32bpp 彩色位图（修复单色位图崩溃）
    ReleaseDC(nullptr, screen);
    if (!bmp) return false;
    SelectObject(hdc, bmp);

    create_textures();

    // 复位排版光标
    curX = 0;  curY = 0;  rowH = 0;
    return true;
}

Glyph* FontAtlas::getGlyph(uint32_t cp) {
    // 防御：没初始化好就别硬光栅化（配合 init 返回 false 的双重保险）
    if (!font || !hdc || pages.empty()) return nullptr;

    auto it = cache.find((uint64_t)cp);
    if (it != cache.end()) return &it->second;   // 命中缓存，直接返回

    int w, h, adv, by;
    std::vector<uint8_t> pix;
    rasterize(cp, pix, w, h, adv, by);

    Glyph g;
    g.advance = adv;  g.bearingY = by;  g.w = w;  g.h = h;

    // 空格/不可见字：没像素，只给 advance，UV 留 0
    if (w == 0 || h == 0) {
        g.uv0 = Vec2{0, 0};  g.uv1 = Vec2{0, 0};
        cache[(uint64_t)cp] = g;
        return &cache[(uint64_t)cp];
    }

    if (curX + w > ATLAS_W) { curX = 0;  curY += rowH;  rowH = 0; }  // 换行

    if (h > ATLAS_H) return nullptr;

    if (curY + h > ATLAS_H) {
        create_textures();
        curX = 0;  curY = 0;  rowH = 0;
    }

    int page = (int)pages.size() - 1;
    // glTexSubImage2D 的 yoffset 从纹理左下角算，curY 从左上角算，需翻转
    uploadToAtlas(pix.data(), w, h, Vec2((float)curX, (float)(ATLAS_H - curY - h)), pages[page]);
    g.page = page;

    // 算 UV（v 翻转：pix 第 0 行是字形顶部，GL v=0 在底部）
    g.uv0 = Vec2{ (float)curX / ATLAS_W,
                  1.0f - (float)(curY + h) / ATLAS_H };   // 左下 (v 小)
    g.uv1 = Vec2{ (float)(curX + w) / ATLAS_W,
                  1.0f - (float)curY / ATLAS_H };          // 右上 (v 大)

    curX += w + 1;                          // 留 1px 间距防渗色
    rowH  = std::max(rowH, h + 1);          // 记录本行最高

    cache[(uint64_t)cp] = g;
    return &cache[(uint64_t)cp];
}

void FontAtlas::bindPage(int page) const {
    glBindTexture(GL_TEXTURE_2D, pages[page]);
}

void FontAtlas::create_textures() {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H,
                 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);   // null=先建空纹理
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    pages.push_back(t);
}
