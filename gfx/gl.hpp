#pragma once
#include <GL/gl.h>
#include <GL/glext.h>
#include "log.hpp"

#if defined(_WIN32)
    #define ENGINE_CALL __stdcall
#else
    #define ENGINE_CALL
#endif

extern GLuint  (ENGINE_CALL *gCreateShader)(GLenum);
extern void    (ENGINE_CALL *gShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
extern void    (ENGINE_CALL *gCompileShader)(GLuint);
extern void    (ENGINE_CALL *gGetShaderiv)(GLuint, GLenum, GLint*);
extern void    (ENGINE_CALL *gGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void    (ENGINE_CALL *gDeleteShader)(GLuint);
extern GLuint  (ENGINE_CALL *gCreateProgram)(void);
extern void    (ENGINE_CALL *gAttachShader)(GLuint, GLuint);
extern void    (ENGINE_CALL *gLinkProgram)(GLuint);
extern void    (ENGINE_CALL *gGetProgramiv)(GLuint, GLenum, GLint*);
extern void    (ENGINE_CALL *gGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void    (ENGINE_CALL *gDeleteProgram)(GLuint);
extern void    (ENGINE_CALL *gUseProgram)(GLuint);
extern void    (ENGINE_CALL *gGenBuffers)(GLsizei, GLuint*);
extern void    (ENGINE_CALL *gBindBuffer)(GLenum, GLuint);
extern void    (ENGINE_CALL *gBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
extern void    (ENGINE_CALL *gGenVertexArrays)(GLsizei, GLuint*);
extern void    (ENGINE_CALL *gBindVertexArray)(GLuint);
extern void    (ENGINE_CALL *gEnableVertexAttribArray)(GLuint);
extern void    (ENGINE_CALL *gVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
extern GLint  (ENGINE_CALL *gGetUniformLocation)(GLuint, const GLchar*);
extern void   (ENGINE_CALL *gUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
extern void (ENGINE_CALL *gUniform1f)(GLint, GLfloat);
extern void    (ENGINE_CALL *gGenTextures)(GLsizei, GLuint*);
extern void    (ENGINE_CALL *gBindTexture)(GLenum, GLuint);
extern void    (ENGINE_CALL *gTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
extern void    (ENGINE_CALL *gTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
extern void    (ENGINE_CALL *gActiveTexture)(GLenum);
extern void    (ENGINE_CALL *gTexParameteri)(GLenum, GLenum, GLint);
extern void    (ENGINE_CALL *gUniform1i)(GLint, GLint);
extern void   (ENGINE_CALL *gUniform2f)(GLint, GLfloat, GLfloat);
extern void (ENGINE_CALL *gUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
extern void (ENGINE_CALL *gDeleteBuffers)(GLsizei n, const GLuint *buffers);
extern void (ENGINE_CALL *gDeleteVertexArrays)(GLsizei n, const GLuint *arrays);

unsigned int compileShader(GLenum type, const char* src); 


// 对外暴露的 GL 初始化函数（实现见 gl.cpp）
// bool set_pixel_format(HDC hdc);
// HGLRC create_context_attribsARB(HDC hdc, int major, int minor);
// 这些函数在 gl_internal.hpp 里声明，gl_internal.hpp 只在 gl.cpp 和 window.cpp 里 include