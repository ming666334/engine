#include <windows.h>
#include "gl.hpp"

// ---- WGL 扩展：创建「核心配置文件」上下文需要的常量与函数指针类型 ----
#define WGL_CONTEXT_MAJOR_VERSION_ARB    0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB    0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB     0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
typedef HGLRC (ENGINE_CALL *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC, HGLRC, const int*);

// ---- 最小 OpenGL 加载器（替代 GLAD，零外部依赖）----
// Windows 自带的 opengl32 只导出 1.1 函数；1.1 以上的函数（着色器/VBO 等）
// 必须运行时用 wglGetProcAddress 取地址。下面这些指针就是这么来的。
GLuint  (ENGINE_CALL *gCreateShader)(GLenum);
void    (ENGINE_CALL *gShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
void    (ENGINE_CALL *gCompileShader)(GLuint);
void    (ENGINE_CALL *gGetShaderiv)(GLuint, GLenum, GLint*);
void    (ENGINE_CALL *gGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
void    (ENGINE_CALL *gDeleteShader)(GLuint);
GLuint  (ENGINE_CALL *gCreateProgram)(void);
void    (ENGINE_CALL *gAttachShader)(GLuint, GLuint);
void    (ENGINE_CALL *gLinkProgram)(GLuint);
void    (ENGINE_CALL *gGetProgramiv)(GLuint, GLenum, GLint*);
void    (ENGINE_CALL *gGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
void    (ENGINE_CALL *gDeleteProgram)(GLuint);
void    (ENGINE_CALL *gUseProgram)(GLuint);
void    (ENGINE_CALL *gGenBuffers)(GLsizei, GLuint*);
void    (ENGINE_CALL *gBindBuffer)(GLenum, GLuint);
void    (ENGINE_CALL *gBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
void    (ENGINE_CALL *gGenVertexArrays)(GLsizei, GLuint*);
void    (ENGINE_CALL *gBindVertexArray)(GLuint);
void    (ENGINE_CALL *gEnableVertexAttribArray)(GLuint);
void    (ENGINE_CALL *gVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
GLint  (ENGINE_CALL *gGetUniformLocation)(GLuint, const GLchar*);
void   (ENGINE_CALL *gUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
void (ENGINE_CALL *gUniform1f)(GLint, GLfloat);
void    (ENGINE_CALL *gGenTextures)(GLsizei, GLuint*);
void    (ENGINE_CALL *gBindTexture)(GLenum, GLuint);
void    (ENGINE_CALL *gTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
void    (ENGINE_CALL *gTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
void    (ENGINE_CALL *gActiveTexture)(GLenum);
void    (ENGINE_CALL *gTexParameteri)(GLenum, GLenum, GLint);
void    (ENGINE_CALL *gUniform1i)(GLint, GLint);
void   (ENGINE_CALL *gUniform2f)(GLint, GLfloat, GLfloat);
void (ENGINE_CALL *gUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
void (ENGINE_CALL *gDeleteBuffers)(GLsizei n, const GLuint *buffers);
void (ENGINE_CALL *gDeleteVertexArrays)(GLsizei n, const GLuint *arrays);


// 取一个 GL 函数地址：先问当前上下文，取不到再问 opengl32.dll 本身
void* getGLFunc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if (p) return p;
    HMODULE h = GetModuleHandleA("opengl32.dll");
    return h ? (void*)GetProcAddress(h, name) : NULL;
}

// GLOAD(变量, "真实GL函数名")：把地址填进对应的函数指针
#define GLOAD(var, glname)  var = (decltype(var))getGLFunc(glname); if (!var) { LOG_ERROR << "加载 OpenGL 函数 " << glname << " 失败"; }

void loadGL() {
    GLOAD(gCreateShader, "glCreateShader");        GLOAD(gShaderSource, "glShaderSource");          GLOAD(gCompileShader, "glCompileShader");
    GLOAD(gGetShaderiv, "glGetShaderiv");          GLOAD(gGetShaderInfoLog, "glGetShaderInfoLog");  GLOAD(gDeleteShader, "glDeleteShader");
    GLOAD(gCreateProgram, "glCreateProgram");      GLOAD(gAttachShader, "glAttachShader");          GLOAD(gLinkProgram, "glLinkProgram");
    GLOAD(gGetProgramiv, "glGetProgramiv");        GLOAD(gGetProgramInfoLog, "glGetProgramInfoLog");GLOAD(gDeleteProgram, "glDeleteProgram");
    GLOAD(gUseProgram, "glUseProgram");            GLOAD(gGenBuffers, "glGenBuffers");              GLOAD(gBindBuffer, "glBindBuffer");
    GLOAD(gBufferData, "glBufferData");            GLOAD(gGenVertexArrays, "glGenVertexArrays");    GLOAD(gBindVertexArray, "glBindVertexArray");
    GLOAD(gEnableVertexAttribArray, "glEnableVertexAttribArray"); GLOAD(gVertexAttribPointer, "glVertexAttribPointer");
    GLOAD(gGetUniformLocation, "glGetUniformLocation"); GLOAD(gUniform3f, "glUniform3f");
    GLOAD(gUniform1f, "glUniform1f");               GLOAD(gGenTextures, "glGenTextures");         GLOAD(gBindTexture, "glBindTexture");
    GLOAD(gTexImage2D, "glTexImage2D");           GLOAD(gTexSubImage2D, "glTexSubImage2D");
    GLOAD(gActiveTexture, "glActiveTexture");     GLOAD(gTexParameteri, "glTexParameteri");
    GLOAD(gUniform1i, "glUniform1i");             GLOAD(gUniform2f, "glUniform2f");               GLOAD(gUniformMatrix4fv, "glUniformMatrix4fv");
    GLOAD(gDeleteBuffers, "glDeleteBuffers");     GLOAD(gDeleteVertexArrays, "glDeleteVertexArrays");
}

// 编译单个着色器；失败时弹窗把 GPU 给的错误信息打印出来
unsigned int compileShader(GLenum type, const char* src) {
    unsigned int s = gCreateShader(type);
    const GLchar* srcs[1] = { src };
    gShaderSource(s, 1, srcs, NULL);
    gCompileShader(s);
    int ok = 0;
    gGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[512];
        gGetShaderInfoLog(s, 512, NULL, buf);
        LOG_ERROR << "着色器编译失败: " << buf;
    }
    return s;
}

bool set_pixel_format(HDC hdc) {
    // 像素格式
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32; pfd.cDepthBits = 24; pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    auto result = SetPixelFormat(hdc, ChoosePixelFormat(hdc, &pfd), &pfd);
    if (!result) return false;
    return true;
}

PFNWGLCREATECONTEXTATTRIBSARBPROC get_gl(HDC hdc) {
    // 1.1 临时上下文(跳板)
    HGLRC tempRc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, tempRc);
    auto wglCreateContextAttribsARB =
        (PFNWGLCREATECONTEXTATTRIBSARBPROC)(void*)wglGetProcAddress("wglCreateContextAttribsARB");

    // 在临时上下文下把 >1.1 的 GL 函数全取好
    loadGL();

    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(tempRc);

    return wglCreateContextAttribsARB;
}

HGLRC create_context_attribsARB(HDC hdc, int major, int minor) {

    PFNWGLCREATECONTEXTATTRIBSARBPROC wglCreateContextAttribsARB = get_gl(hdc);
    if (!wglCreateContextAttribsARB) {
        LOG_ERROR << "wglCreateContextAttribsARB 函数加载失败";
        return NULL;
    }
    // 正式 3.3 核心上下文
    int ctxAttrs[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, major,
        WGL_CONTEXT_MINOR_VERSION_ARB, minor,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0
    };
    HGLRC hglrc = wglCreateContextAttribsARB(hdc, 0, ctxAttrs);

    if (!hglrc) {
        LOG_ERROR << "wglCreateContextAttribsARB 创建上下文失败";
        return NULL;
    }

    wglMakeCurrent(hdc, hglrc);

    return hglrc;
}
