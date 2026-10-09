#include "renderer.hpp"


std::string buildVertexShader(int major, int minor) {
    std::ostringstream oss;
    oss << "#version "<< (major * 100 + minor * 10) << " core\n"
        << "layout (location = 0) in vec3 aPos;\n"
        << "uniform mat4 uMVP;\n"
        << "void main() {\n"
        << "    gl_Position = uMVP * vec4(aPos.xy, 0.0, 1.0);\n"
        << "}\n";
    return oss.str();
}

std::string buildFragmenShader(int major, int minor) {
    std::ostringstream oss;
    oss << "#version "<< (major * 100 + minor * 10) << " core\n"
        << "out vec4 FragColor;\n"
        << "uniform vec3 uColor;\n"
        << "void main() {\n"
        << "    FragColor = vec4(uColor, 1.0f);\n"
        << "}\n";
    return oss.str();
}

void Renderer::init_VAO_read3() {
    uColorLoc = gGetUniformLocation(shaderProgram, "uColor");
    uMvpLoc = gGetUniformLocation(shaderProgram, "uMVP");

    gGenVertexArrays(1, &VAO);
    gGenBuffers(1, &VBO);
    gBindVertexArray(VAO);
    gBindBuffer(GL_ARRAY_BUFFER, VBO);
    // 告诉 OpenGL：从 VBO 里按"每 3 个 float 取一个顶点"读，接到 location=0
    gVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    gEnableVertexAttribArray(0);
    gBindVertexArray(0);
}

void Renderer::init(int major, int minor) {
    std::string vertexSrc = buildVertexShader(major, minor);
    std::string fragmentSrc = buildFragmenShader(major, minor);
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
        MessageBoxA(NULL, buf, "Shader link error", MB_OK);
    }
    gDeleteShader(vs);
    gDeleteShader(fs);

    init_VAO_read3();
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

void Renderer::drawShape(GLenum mode, const float* verts, int nFloats, Vec3 color) {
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
    glClearColor(color.x, color.y, color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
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
    std::vector<float> v;
    v.push_back(pos.x); v.push_back(pos.y); v.push_back(0);

    for (int i = 0; i <= segments; i++) {
        float a = (float)i/(float)segments * PI * 2;
        Vec2 p(pos.x + cosf(a) * radius, pos.y + sinf(a) * radius);
        v.push_back(p.x);
        v.push_back(p.y);
        v.push_back(0);
    }
    drawShape(GL_TRIANGLE_FAN, v.data(), v.size(), color);
}

void Renderer::Polygon2(Vec2 pos, const Vec2* pts, int pointCount, Vec3 color) {
    std::vector<float> v;
    v.push_back(pos.x); v.push_back(pos.y); v.push_back(0);
    for (int i = 0; i < pointCount; i++) {
        v.push_back(pts[i].x); v.push_back(pts[i].y); v.push_back(0);
    }
    v.push_back(pts[0].x); v.push_back(pts[0].y); v.push_back(0);
    drawShape(GL_TRIANGLE_FAN, v.data(), v.size(), color);
}
