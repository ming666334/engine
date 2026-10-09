#pragma once
#include "gl.hpp"
#include "font.hpp"
#include "tools.hpp"
#include <string>
#include <sstream>
#include <vector>


class Renderer {
private:
    int width = 0, height = 0;
    bool pixelMode = false;

    void init_VAO_read3();

public:
    // 单色渲染资源（原 gl.cpp 全局，现变成员）
    GLuint VAO = 0, VBO = 0, shaderProgram = 0;
    GLint  uColorLoc = -1, uAspectLoc = -1, uMvpLoc = -1;
    Mat4   projection;
    Mat4   view = identity();

    void init(int major, int minor);
    void setSize(int w, int h);
    void setPixelMode(bool on);
    void setView(const Mat4& v);

    void fill(Vec3 color);
    void drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color);
    void toNDC(Vec2 pos, Vec2& out_pos);
    void Line2(Vec2 pos1, Vec2 pos2, Vec3 color, float thickness = 4.0f);
    void Rect2(Vec2 pos,float w,float h,Vec3 color);
    void Circle2(Vec2 pos,float radius,int segments,Vec3 color);
    void Triangle2(Vec2 pos1,Vec2 pos2,Vec2 pos3,Vec3 color);
    void Polygon2(Vec2 pos,const Vec2* pts,int pc,Vec3 color);
};