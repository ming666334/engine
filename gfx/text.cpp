#include "text.hpp"

static uint32_t utf8_next(const char*& p) {
    uint8_t c = (uint8_t)*p;
    if (c == 0) return 0;
    if (c < 0x80) { p++; return c; }                            // 1 字节 ASCII
    if ((c & 0xE0) == 0xC0) {                                   // 2 字节
        uint32_t cp = ((c & 0x1F) << 6) | ((uint8_t)p[1] & 0x3F);
        p += 2; return cp;
    }
    uint32_t cp = ((c & 0x0F) << 12) | (((uint8_t)p[1] & 0x3F) << 6) | ((uint8_t)p[2] & 0x3F); // 3 字节(中文)
    p += 3; return cp;
}

std::string text_vert(int major, int minor) {
    std::ostringstream oss;
    oss << "#version "<< (major * 100 + minor * 10) << " core\n"
        << "layout(location = 0) in vec2 aPos;\n"
        << "layout(location = 1) in vec2 aTex;\n"
        << "uniform mat4 uMVP;\n"
        << "uniform mat4 uModel;\n"
        << "out vec2 vTex;\n"
        << "void main() {\n"
        << "    vTex = aTex;\n"
        << "    gl_Position = uMVP * uModel * vec4(aPos, 0.0, 1.0);\n"  // aPos 是 vec2，合法
        << "}";
    return oss.str();
}

std::string text_fragment(int major, int minor) {
    std::ostringstream oss;
    oss << "#version "<< (major * 100 + minor * 10) << " core\n"
        << "in vec2 vTex;\n"
        << "uniform sampler2D uAtlas;\n"
        << "uniform vec3 uColor;\n"
        << "out vec4 FragColor;\n"
        << "void main() {\n"
        << "    float a = texture(uAtlas, vTex).r;\n"
        << "    if (a < 0.02) discard;\n"
        << "    FragColor = vec4(uColor, a);\n"
        << "}";
    return oss.str();
}

void Text::init(int major, int minor) {
    std::string vertexSrc = text_vert(major, minor);
    std::string fragmentSrc = text_fragment(major, minor);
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
        LOG_ERROR << "着色器程序链接失败: " << buf;
    } else {
        LOG_INFO << "着色器编译链接成功: " << vertexSrc.size() << " bytes 顶点, " << fragmentSrc.size() << " bytes 片段";
    }
    gDeleteShader(vs);
    gDeleteShader(fs);

    gGenVertexArrays(1, &VAO);
    gGenBuffers(1, &VBO);
    gBindVertexArray(VAO);
    gBindBuffer(GL_ARRAY_BUFFER, VBO);

    gVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    gEnableVertexAttribArray(0);

    gVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    gEnableVertexAttribArray(1);

    gBindVertexArray(0);

    uAtlas = gGetUniformLocation(shaderProgram, "uAtlas");
    uColor = gGetUniformLocation(shaderProgram, "uColor");
    uMvp   = gGetUniformLocation(shaderProgram, "uMVP");
    uModel = gGetUniformLocation(shaderProgram, "uModel");

    if (!atlas.init(L"Microsoft YaHei", 48)) {
        LOG_ERROR << "字体图集初始化失败";
    }
    
}

void Text::setSize(int w, int h) { 
    width = w; height = h; 
    projection = ortho2D(0.0f, (float)w, (float)h, 0.0f);
}
void Text::setPixelMode(bool on)    { pixelMode = on; }

void Text::setView(const Mat4& v) { view = v; }

void Text::drawText(const char* text, Vec2 pos, Vec3 color, const float tracking, const float scale, float angle) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gUseProgram(shaderProgram);
    gActiveTexture(GL_TEXTURE0);
    gUniform1i(uAtlas, 0);
    gUniform3f(uColor, color.x, color.y, color.z);

    // 旋转轴 = 整串中心(像素) → 转 NDC；整串共用，只在循环前算一次、设一次
    Vec2 size   = measure(text, tracking, scale);
    Vec2 center = { pos.x + size.x * 0.5f, pos.y + size.y * 0.5f };
    Mat4 model = multiply(multiply(translate2D(center.x, center.y),
                                    rotateZ(-angle)),
                                translate2D(-center.x, -center.y));
    Mat4 mvp = multiply(projection, view);
    gUniformMatrix4fv(uMvp,   1, GL_FALSE, mvp.data());
    gUniformMatrix4fv(uModel, 1, GL_FALSE, model.data());

    gBindVertexArray(VAO);
    
    const char* p = text;
    float penX = pos.x;
    float trackingS = tracking * scale;
    float lineH = atlas.cellW * scale;
    // 字形底贴文本矩形底：top = (pos.y + lineH) - h, 不用外层统一 baseline（每个字 h 可能略不同）

    while (uint32_t cp = utf8_next(p)) {
        Glyph* gl = atlas.getGlyph(cp);
        float gridW = (gl && gl->advance > 0) ? 
                        (float)gl->advance * scale :
                        atlas.cellW * 0.5f * scale;
        if (!gl) {
            static std::unordered_set<uint32_t> reported; // 只 warn 一次，避免日志刷屏
            if (reported.insert(cp).second)  // 新码点，第一次遇到
                LOG_WARN << "无法获取码点 " << std::hex << cp << std::dec << " 的字形";
            penX += gridW + trackingS;
            continue;
        }
        if (gl->w==0) { 
            penX += gridW + trackingS; 
            continue; 
        }   // 空格/不可见只前进

        atlas.bindPage(gl->page);                          // 切到该字所属图集
        float gw = (float)gl->w * scale;
        float gh = (float)gl->h * scale;
        float top    = pos.y + lineH - gh;        // 字形底贴 lineH 矩形底
        float bottom = pos.y + lineH;                       // = 字形底 = 矩形底
        float L = penX + (gridW - gw) * 0.5f, R = L + gw;

        float v[24] = {
            L, top,    gl->uv0.x, gl->uv1.y,
            R, top,    gl->uv1.x, gl->uv1.y,
            L, bottom, gl->uv0.x, gl->uv0.y,
            L, bottom, gl->uv0.x, gl->uv0.y,
            R, top,    gl->uv1.x, gl->uv1.y,
            R, bottom, gl->uv1.x, gl->uv0.y,
        };
        gBindBuffer(GL_ARRAY_BUFFER, VBO);
        gBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        penX += gridW + trackingS;
    }
    gBindVertexArray(0);
    glDisable(GL_BLEND);
}

// 取字符串整体占的矩形尺寸：宽 = 各字符格前进之和(去掉末尾多余字距)，高 = 行高。
// 必须和 drawText 用同一套 gridW / tracking 规则，这样 measure 量出来的框和绘制完全对齐。
Vec2 Text::measure(const char* text, const float tracking, const float scale) {
    const char* p = text;
    float penX = 0.0f;
    int n = 0;
    float trackingS = tracking * scale;
    float cellW = atlas.cellW * scale;
    while (uint32_t cp = utf8_next(p)) {
        Glyph* gl = atlas.getGlyph(cp);
        float gridW = (gl && gl->advance > 0) ? 
                        (float)gl->advance * scale :
                        atlas.cellW * 0.5f * scale;
        penX += gridW + trackingS;
        n++;
    }
    float w = (n > 0) ? (penX - trackingS) : 0.0f;   // 末尾多算了一个 tracking，减掉
    return Vec2(w, cellW);                    // 高 = 行高(lineH)，与 drawText 的矩形框一致
}

// 以 center 为中心绘制整串：先量出尺寸，把左上角挪到 center - size/2，再走普通 drawText。
// 对应 pygame 里的  rect = font.render(s).get_rect(); rect.center = (cx, cy); screen.blit(surf, rect)
void Text::drawTextCentered(const char* text, Vec2 center, Vec3 color, const float tracking, const float scale, float angle) {
    Vec2 size = measure(text, tracking, scale);
    Vec2 topleft = { center.x - size.x * 0.5f, center.y - size.y * 0.5f };
    drawText(text, topleft, color, tracking, scale, angle);
}