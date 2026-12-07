#include "tools.hpp"
#include <windows.h>


namespace tools {
    std::string lastErrorString(std::uint32_t errCode) {
        // 默认哨兵 0xFFFFFFFF = 现场取 GetLastError；显式传码用于"紧邻失败 API
        // 先取码、之后再格式化"的场景（如 E3-a 的 RegisterClassExW 失败分支）。
        DWORD code = (errCode == 0xFFFFFFFF) ? GetLastError() : static_cast<DWORD>(errCode);
        char* buf = nullptr;
        FormatMessageA(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            code,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            (LPSTR)&buf,
            0,
            nullptr
        );
        std::string ret(buf ? buf : "unknown");
        LocalFree(buf);
        return ret;
    }
}