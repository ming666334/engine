#pragma once
#include "gl.hpp"
#include "font.hpp"
#include "tools.hpp"
#include "arena.hpp"
#include "array.hpp"
#include <string>
#include <sstream>
#include <vector>

using MeshHandle = uint64_t;   // 0 无效；单调递增、不回收（和 entity id 同一规矩）

struct MeshVertex {  // 基础信息
    Vec3 pos;   //偏移0，3个float
    Vec3 normal;    //偏移12，3个float
    Vec2 uv;      // 顶点纹理坐标
};

struct Material {  // 材质信息
    Vec4 baseColor;  // 基础颜色
    uint64_t texture = 0;  // 纹理资源 id，0 表示无纹理
};

struct MeshEntry {
    GLuint vao = 0, vbo = 0;  // 顶点数组对象、顶点缓冲对象
    int vertexCount = 0;      // 顶点数量
    GLenum mode = GL_TRIANGLES;  // 绘制模式
};

class Renderer {
private:
    int width = 0, height = 0;
    bool pixelMode = false;
    GLuint defaultTexture_ = 0;
    uint64_t nextMeshId_ = 1;  // 下一个 mesh id，0 表示无效
    FlatMap<MeshHandle, MeshEntry> meshes_;  // mesh id -> mesh entry
    Arena scratch;  // 临时内存池，用于 drawShape() 等函数的临时顶点数组
    Vec3 lightDir_ = Vec3(0, 0, 1);  // 光源方向，单位向量
    Vec3 lightColor_ = Vec3(1, 1, 1);  // 光源颜色
    Vec3 ambient_ = Vec3(0.25f, 0.25f, 0.25f);  // 环境光颜色

    void init_VAO_read3();

public:
    // 单色渲染资源（原 gl.cpp 全局，现变成员）
    GLuint VAO = 0, VBO = 0, shaderProgram = 0; 
    GLint uTextureLoc = -1;
    GLint uColorLoc = -1, uAspectLoc = -1, uMvpLoc = -1;
    GLint uModelLoc = -1, uLightDirLoc = -1, uLightColorLoc = -1, uAmbientLoc = -1;
    Mat4   projection;
    Mat4   view = identity();

    void init(int major, int minor, bool gles = false);
    void initDefaultTexture();  // 初始化默认纹理（白色 1x1 纹理）
    void setSize(int w, int h);
    void setPixelMode(bool on);
    void setView(const Mat4& v);
    void setLight(const Vec3& dir, const Vec3& color, const Vec3& ambient);

    void fill(Vec3 color);
    void drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color);
    void toNDC(Vec2 pos, Vec2& out_pos);
    void Line2(Vec2 pos1, Vec2 pos2, Vec3 color, float thickness = 4.0f);
    void Rect2(Vec2 pos,float w,float h,Vec3 color);
    void Circle2(Vec2 pos,float radius,int segments,Vec3 color);
    void Triangle2(Vec2 pos1,Vec2 pos2,Vec2 pos3,Vec3 color);
    void Polygon2(Vec2 pos,const Vec2* pts,int pc,Vec3 color);

    MeshHandle createMesh(const MeshVertex* verts, int vertexCount, GLenum mode = GL_TRIANGLES);
    void drawMesh(MeshHandle h, const Mat4& mvp, const Mat4& model, const Material& mat);
    void destroyMesh(MeshHandle h);
};