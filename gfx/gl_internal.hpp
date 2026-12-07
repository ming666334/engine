#pragma once
#include <windows.h>   // 内部头允许 Win32：它不进公开 include 面
bool set_pixel_format(HDC hdc);
HGLRC create_context_attribsARB(HDC hdc, int major, int minor);
