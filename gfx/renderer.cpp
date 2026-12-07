#include "renderer.hpp"


static std::string glslVersionLine(int major, int minor, bool gles) {  // 返回 GLSL 版本行，例如 "#version 330 core" 或 "#version 300 es"
    char buf[32];
    std::snprintf(buf, 32, "#version %d %s\n", major * 100 + minor * 10, gles ? "es" : "core");
    return buf;
}

std::string buildVertexShader(int major, int minor, bool gles) {
    std::ostringstream oss;
    oss << glslVersionLine(major, minor, gles)
        << "layout (location = 0) in vec3 aPos;\n"  // 顶点属性0：接收模型局部空间的位置
        << "layout (location = 1) in vec3 aNormal;\n"  // 顶点属性1：接收模型局部空间的法线
        << "layout (location = 2) in vec2 aUV;\n"  // 顶点属性2：接收模型局部空间的纹理坐标
        << "uniform mat4 uMVP;\n"  // MVP矩阵：将顶点从模型空间变换到裁剪空间
        << "uniform mat4 uModel;\n"  // 模型矩阵：描述模型在世界中的位置、旋转和缩放
        << "out vec3 vNormal;\n"  // 输出法线：向片段着色器传递已变换的法线
        << "out vec2 vUV;\n"  // 输出纹理坐标：向片段着色器传递已变换的纹理坐标
        << "void main() {\n"
        << "    gl_Position = uMVP * vec4(aPos, 1.0);\n"  // 使用MVP矩阵计算顶点裁剪空间位置
        << "    if (dot(aNormal, aNormal) < 0.0001) {\n"  // 判断顶点法线是否为零或近零
        << "        vNormal = vec3(0.0);\n"  // 零法线直接传出零向量，避免2d图形绘制时的异常
        << "    } else {\n"
        << "        vNormal = mat3(transpose(inverse(uModel))) * aNormal;\n"  // 用法线矩阵将局部法线变换到世界空间
        << "    }\n"
        << "    vUV = aUV;\n"  // 将纹理坐标传递给片段着色器
        << "}\n";
    return oss.str();
}

std::string buildFragmentShader(int major, int minor, bool gles) {
    std::ostringstream oss;
    oss << glslVersionLine(major, minor, gles)
        << "precision highp float;\n"  // GLES ES 3.00 fragment 无默认精度，必须写；桌面允许但忽略
        << "out vec4 FragColor;\n"  // 最终颜色
        << "in vec3 vNormal;\n"  // 接收顶点着色器传入的世界空间法线
        << "in vec2 vUV;\n"  // 接收顶点着色器传入的纹理坐标
        << "uniform vec3 uLightDir;\n"  // 接收光源方向向量，用于计算漫反射光照
        << "uniform vec3 uAmbient;\n"  // 接收环境光颜色，提供物体的基础照明
        << "uniform vec3 uLightColor;\n"  // 接收光源颜色
        << "uniform vec3 uColor;\n"  // 接收物体自身颜色
        << "uniform sampler2D uTexture;\n"  // 接收纹理采样器，用于纹理映射
        << "void main() {\n"
        << "    if (dot(vNormal, vNormal) < 0.0001) {\n"  // 判断法线是否为零或近零
        << "        FragColor = vec4(uColor, 1.0f);\n"  // 零法线时直接输出物体颜色，不进行光照计算
        << "        return;\n"
        << "    }\n"
        << "    vec3 N = normalize(vNormal);\n"  // 将插值后的法线归一化
        << "    float d = max(dot(N, uLightDir), 0.0);\n"  // 计算法线与光源方向的漫反射强度，并限制为非负值
        << "    vec3 lit = uColor * (uAmbient + uLightColor * d);\n"  // 结合物体颜色、环境光和漫反射光计算光照
        << "    FragColor = vec4(lit * texture(uTexture, vUV).rgb, 1.0f);\n"  // 将光照结果与纹理颜色相乘，得到最终片段颜色
        << "}\n";
    return oss.str();
}

void Renderer::init_VAO_read3() {
    uColorLoc = gGetUniformLocation(shaderProgram, "uColor");
    uMvpLoc = gGetUniformLocation(shaderProgram, "uMVP");
    uModelLoc = gGetUniformLocation(shaderProgram, "uModel");
    uLightDirLoc = gGetUniformLocation(shaderProgram, "uLightDir");
    uLightColorLoc = gGetUniformLocation(shaderProgram, "uLightColor");
    uAmbientLoc = gGetUniformLocation(shaderProgram, "uAmbient");
    uTextureLoc = gGetUniformLocation(shaderProgram, "uTexture");
    if (uColorLoc == -1 || uMvpLoc == -1 || uModelLoc == -1 || uLightDirLoc == -1 || uLightColorLoc == -1 || uAmbientLoc == -1 || uTextureLoc == -1) {
        LOG_ERROR << "获取 uniform 位置失败: uColorLoc=" << uColorLoc << ", uMvpLoc=" << uMvpLoc << ", uModelLoc=" << uModelLoc << ", uLightDirLoc=" << uLightDirLoc << ", uLightColorLoc=" << uLightColorLoc << ", uAmbientLoc=" << uAmbientLoc << ", uTextureLoc=" << uTextureLoc;
    } else {
        LOG_INFO << "获取 uniform 位置成功: uColorLoc=" << uColorLoc << ", uMvpLoc=" << uMvpLoc << ", uModelLoc=" << uModelLoc << ", uLightDirLoc=" << uLightDirLoc << ", uLightColorLoc=" << uLightColorLoc << ", uAmbientLoc=" << uAmbientLoc << ", uTextureLoc=" << uTextureLoc;
    }

    gGenVertexArrays(1, &VAO);
    gGenBuffers(1, &VBO);
    gBindVertexArray(VAO);
    gBindBuffer(GL_ARRAY_BUFFER, VBO);
    // 告诉 OpenGL：从 VBO 里按"每 3 个 float 取一个顶点"读，接到 location=0
    gVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    gEnableVertexAttribArray(0);
    gBindVertexArray(0);
}

void Renderer::init(int major, int minor, bool gles) {
    glEnable(GL_DEPTH_TEST);  // 启用深度测试，避免 2D 图形绘制时 Z 顺序错误
    std::string vertexSrc = buildVertexShader(major, minor, gles);
    std::string fragmentSrc = buildFragmentShader(major, minor, gles);
    unsigned int vs = compileShader(GL_VERTEX_SHADER, vertexSrc.c_str());
    unsigned int fs = compileShader(GL_FRAGMENT_SHADER, fragmentSrc.c_str());
    shaderProgram = gCreateProgram();
    gAttachShader(shaderProgram, vs);
    gAttachShader(shaderProgram, fs);
    gLinkProgram(shaderProgram);
    int ok = 0;
    gGetProgramiv(shaderProgram, GL_LINK_STATUS, &ok);
    if (!ok) {
        char buf[512];
        gGetProgramInfoLog(shaderProgram, 512, NULL, buf);
        LOG_ERROR << "Shader 链接失败: " << buf;
    } else {
        LOG_INFO << "Shader 编译链接成功: " << vertexSrc.size() << " bytes vertex, " << fragmentSrc.size() << " bytes fragment";
    }
    gDeleteShader(vs);
    gDeleteShader(fs);

    init_VAO_read3();
    initDefaultTexture();  // 初始化默认纹理（白色 1x1 纹理）
}

void Renderer::setSize(int w, int h) {
    width = w, height = h;
    projection = ortho2D(0, (float)w, (float)h, 0);
}

void Renderer::setPixelMode(bool on) {
    pixelMode = on;
}

void Renderer::setView(const Mat4& v) {
    view = v;
}

void Renderer::setLight(const Vec3& dir, const Vec3& color, const Vec3& ambient) {
    lightDir_ = dir;
    lightColor_ = color;
    ambient_ = ambient;
}

void Renderer::drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color) {
    glDisable(GL_DEPTH_TEST);  // 2D 图形绘制时禁用深度测试，避免因深度导致先绘制的图消失
    gUseProgram(shaderProgram);                       // this->hwnd 成员，drawShape 能直接访问
    gBindVertexArray(VAO);
    gBindBuffer(GL_ARRAY_BUFFER, VBO);
    gBufferData(GL_ARRAY_BUFFER, nFloats*sizeof(float), verts, GL_DYNAMIC_DRAW);
    Mat4 mvp = multiply(projection, view);
    gUniformMatrix4fv(uMvpLoc, 1, GL_FALSE, mvp.data());
    gUniform3f(uColorLoc, color.x, color.y, color.z);
    glDrawArrays(mode, 0, nFloats/3);
}

void Renderer::fill(Vec3 color) {
    scratch.clear();  // 清空临时内存池，释放所有临时顶点数组
    glClearColor(color.x, color.y, color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::toNDC(Vec2 pos, Vec2& out_pos) {
    out_pos = tools::toNDC(pos, width, height, pixelMode);
}

void Renderer::Line2(Vec2 pos1, Vec2 pos2, Vec3 color, float thickness) {
    Vec2 d = {pos2.x - pos1.x, pos2.y - pos1.y};
    float len = std::sqrt(d.x*d.x + d.y*d.y);
    if (len < 1e-4f) return;                  // 零长线不画
    Vec2 n = {-d.y/len, d.x/len};              // 单位法线（垂直于线段）
    float hw = thickness * 0.5f;               // 半宽
    Vec2 a1 = {pos1.x + n.x*hw, pos1.y + n.y*hw};
    Vec2 a2 = {pos1.x - n.x*hw, pos1.y - n.y*hw};
    Vec2 b1 = {pos2.x + n.x*hw, pos2.y + n.y*hw};
    Vec2 b2 = {pos2.x - n.x*hw, pos2.y - n.y*hw};
    float v[] = {
        a1.x, a1.y, 0,  b1.x, b1.y, 0,  a2.x, a2.y, 0,
        a2.x, a2.y, 0,  b1.x, b1.y, 0,  b2.x, b2.y, 0,
    };
    drawShape(GL_TRIANGLES, v, 18, color);
    // 圆头(round cap)：两端各补一个填充圆，任何折线连接点自动无缝（拐角/端点不再有缝）
    Circle2(pos1, hw, 24, color);
    Circle2(pos2, hw, 24, color);
}

void Renderer::Triangle2(Vec2 pos1, Vec2 pos2, Vec2 pos3, Vec3 color) {
    float v[] = {pos1.x, pos1.y, 0, pos2.x, pos2.y, 0, pos3.x, pos3.y, 0};
    drawShape(GL_TRIANGLES, v, 9, color);
}

void Renderer::Rect2(Vec2 pos, float w, float h, Vec3 color) {
    Vec2 pos2(pos.x + w, pos.y + h);
    float v[] = {
        pos.x, pos.y, 0,  pos2.x, pos.y, 0,  pos.x, pos2.y, 0,
        pos2.x, pos2.y, 0,  pos2.x, pos.y, 0,  pos.x, pos2.y, 0,
    };
    drawShape(GL_TRIANGLES, v, 18, color);
}

void Renderer::Circle2(Vec2 pos, float radius, int segments, Vec3 color) {
    size_t nFloats = (segments + 2) * 3;  // 圆心 + segments 个顶点 + 封闭回圆心
    float* mem = scratch.alloc<float>(nFloats);
    Array<float> v(mem, nFloats);
    v.push(pos.x); v.push(pos.y); v.push(0);

    for (int i = 0; i <= segments; i++) {
        float a = (float)i/(float)segments * PI * 2;
        Vec2 p(pos.x + cosf(a) * radius, pos.y + sinf(a) * radius);
        v.push(p.x);
        v.push(p.y);
        v.push(0);
    }
    drawShape(GL_TRIANGLE_FAN, v.data(), v.size(), color);
}

void Renderer::Polygon2(Vec2 pos, const Vec2* pts, int pointCount, Vec3 color) {
    size_t nFloats = (pointCount + 2) * 3;  // 中心 + pointCount 个顶点 + 封闭回中心
    float* mem = scratch.alloc<float>(nFloats);
    Array<float> v(mem, nFloats);
    v.push(pos.x); v.push(pos.y); v.push(0);
    for (int i = 0; i < pointCount; i++) {
        v.push(pts[i].x);
        v.push(pts[i].y);
        v.push(0);
    }
    v.push(pts[0].x); v.push(pts[0].y); v.push(0);
    drawShape(GL_TRIANGLE_FAN, v.data(), v.size(), color);
}

MeshHandle Renderer::createMesh(const MeshVertex* verts, int vertexCount, GLenum mode) {
    if (vertexCount <= 0 || verts == nullptr) {
        LOG_ERROR << "createMesh: 无效输入,vertexCount=" << vertexCount << ", verts=" << (void*)verts;
        return 0;  // 无效输入
    }
    MeshHandle id = nextMeshId_++;
    GLuint vao = 0, vbo = 0;
    
    gGenVertexArrays(1, &vao);
    gGenBuffers(1, &vbo);
    gBindVertexArray(vao);
    gBindBuffer(GL_ARRAY_BUFFER, vbo);
    gBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(MeshVertex), verts, GL_STATIC_DRAW);

    gVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)0);
    gVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)offsetof(MeshVertex, normal));
    gVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), (void*)offsetof(MeshVertex, uv));
    gEnableVertexAttribArray(0);
    gEnableVertexAttribArray(1);
    gEnableVertexAttribArray(2);
    gBindVertexArray(0);

    MeshEntry entry;
    entry.vao = vao;
    entry.vbo = vbo;
    entry.mode = mode;
    entry.vertexCount = vertexCount;

    meshes_.insert(id, entry);

    return id;
}

void Renderer::drawMesh(MeshHandle h, const Mat4& mvp, const Mat4& model, const Material& mat) {
    glEnable(GL_DEPTH_TEST);  // 启用深度测试，确保 3D 模型正确遮挡
    if (h == 0) return; 

    MeshEntry* entry = meshes_.find(h);
    if (!entry) {
        LOG_ERROR << "MeshHandle:无效输入 - " << h;
        return;
    }

    gUseProgram(shaderProgram);
    gBindVertexArray(entry->vao);
    gActiveTexture(GL_TEXTURE0);
    if (mat.texture == 0) gBindTexture(GL_TEXTURE_2D, defaultTexture_);  // 如果材质没有纹理，则绑定默认白色纹理
    gUniformMatrix4fv(uMvpLoc, 1, GL_FALSE, mvp.data());
    gUniformMatrix4fv(uModelLoc, 1, GL_FALSE, model.data());
    gUniform3f(uColorLoc, mat.baseColor.x, mat.baseColor.y, mat.baseColor.z);
    gUniform3f(uLightDirLoc, lightDir_.x, lightDir_.y, lightDir_.z);
    gUniform3f(uLightColorLoc, lightColor_.x, lightColor_.y, lightColor_.z);
    gUniform3f(uAmbientLoc, ambient_.x, ambient_.y, ambient_.z);
    glDrawArrays(entry->mode, 0, entry->vertexCount);
}

void Renderer::destroyMesh(MeshHandle h) {
    if (h == 0) return; 

    MeshEntry* entry = meshes_.find(h);
    if (!entry) return;

    gDeleteBuffers(1, &entry->vbo);
    gDeleteVertexArrays(1, &entry->vao);
    meshes_.erase(h);
}

void Renderer::initDefaultTexture() {
    static const unsigned char white[4] = {255, 255, 255, 255};  // RGBA 白色像素
    gGenTextures(1, &defaultTexture_);  // 获取一个新的纹理对象 ID
    gActiveTexture(GL_TEXTURE0);  // 激活纹理单元 0，之后的操作都是对激活的纹理单元进行的
    gBindTexture(GL_TEXTURE_2D, defaultTexture_);  // 绑定默认纹理对象到 GL_TEXTURE_2D 目标
    gTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);  // 创建一个 1x1 的白色纹理，并上传到 GPU
    gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gUseProgram(shaderProgram);
    gUniform1i(uTextureLoc, 0);  // 将默认纹理绑定到纹理单元0
}