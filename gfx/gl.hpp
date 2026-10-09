#pragma once
#include <GL/gl.h>
#include <GL/glext.h>


extern GLuint  (WINAPI *gCreateShader)(GLenum);
extern void    (WINAPI *gShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
extern void    (WINAPI *gCompileShader)(GLuint);
extern void    (WINAPI *gGetShaderiv)(GLuint, GLenum, GLint*);
extern void    (WINAPI *gGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void    (WINAPI *gDeleteShader)(GLuint);
extern GLuint  (WINAPI *gCreateProgram)(void);
extern void    (WINAPI *gAttachShader)(GLuint, GLuint);
extern void    (WINAPI *gLinkProgram)(GLuint);
extern void    (WINAPI *gGetProgramiv)(GLuint, GLenum, GLint*);
extern void    (WINAPI *gGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
extern void    (WINAPI *gDeleteProgram)(GLuint);
extern void    (WINAPI *gUseProgram)(GLuint);
extern void    (WINAPI *gGenBuffers)(GLsizei, GLuint*);
extern void    (WINAPI *gBindBuffer)(GLenum, GLuint);
extern void    (WINAPI *gBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
extern void    (WINAPI *gGenVertexArrays)(GLsizei, GLuint*);
extern void    (WINAPI *gBindVertexArray)(GLuint);
extern void    (WINAPI *gEnableVertexAttribArray)(GLuint);
extern void    (WINAPI *gVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
extern GLint  (WINAPI *gGetUniformLocation)(GLuint, const GLchar*);
extern void   (WINAPI *gUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
extern void (WINAPI *gUniform1f)(GLint, GLfloat);
extern void    (WINAPI *gGenTextures)(GLsizei, GLuint*);
extern void    (WINAPI *gBindTexture)(GLenum, GLuint);
extern void    (WINAPI *gTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
extern void    (WINAPI *gTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
extern void    (WINAPI *gActiveTexture)(GLenum);
extern void    (WINAPI *gTexParameteri)(GLenum, GLenum, GLint);
extern void    (WINAPI *gUniform1i)(GLint, GLint);
extern void   (WINAPI *gUniform2f)(GLint, GLfloat, GLfloat);
extern void (WINAPI *gUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);

unsigned int compileShader(GLenum type, const char* src); 


// 对外暴露的 GL 初始化函数（实现见 gl.cpp）
void set_pixel_format(HDC hdc);
HGLRC create_context_attribsARB(HDC hdc, int major, int minor);