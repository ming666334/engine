#pragma once
#include "gl.hpp"
#include "font.hpp"
#include "tools.hpp"
#include <sstream>
#include <unordered_set>


class Text
{
private:
    FontAtlas atlas;
    int width = 0, height = 0;
    bool pixelMode = false;
    Mat4 projection;
    Mat4 view = identity(); 
public:
    GLuint VAO = 0, VBO = 0, shaderProgram = 0;
    GLint uAtlas = -1, uColor = -1;
    GLint uMvp = -1, uModel = -1;

    void init(int major, int minor);
    void setSize(int w, int h);
    void setPixelMode(bool on);
    void setView(const Mat4& v);
    void drawText(const char* text, Vec2 pos, Vec3 color, const float tracking = 4.0f, const float scale = 1.0f, float angle = 0.0f);
    Vec2 measure(const char* text, const float tracking = 4.0f, const float scale = 1.0f);                    // 取字符串整体矩形尺寸 (宽, 高)，对应 pygame 的 font.size()
    void drawTextCentered(const char* text, Vec2 center, Vec3 color, const float tracking = 4.0f, const float scale = 1.0f, float angle = 0.0f);  // 以 center 为中心绘制，对应 pygame 的 rect.center = (x,y)
};

