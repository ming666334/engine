# cmake -S F:/projects/engine -B F:/projects/engine/build -G "MinGW Makefiles"

cmake_minimum_required(VERSION 3.16)  # 声明所需最低版本；低于它直接报错，避免用了新语法却不知道
project(win3_engine LANGUAGES CXX)  # 声明项目名和语言，CXX 表示 C++，C 表示 C，CXX 和 C 都可以写

set(CMAKE_CXX_STANDARD 17)  # 设置 C++ 标准为 C++17
set(CMAKE_CXX_STANDARD_REQUIRED ON)  # 设置 C++ 标准为必需，编译器不支持则报错
set(CMAKE_CXX_EXTENSIONS OFF)  # 关闭编译器扩展，保证代码可移植性

if(NOT CMAKE_BUILD_TYPE)  # 如果没有指定构建类型，则默认设置为 Debug
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)  # 设置默认构建类型为 Debug
endif()

add_library(engine STATIC  # 添加一个静态库 target，名为 engine
    platform/window.cpp
    gfx/gl.cpp
    gfx/renderer.cpp
    gfx/font.cpp
    gfx/text.cpp
    core/log.cpp
    core/entity.cpp
    core/arena.cpp
    utils/tools.cpp
)

target_include_directories(engine PUBLIC  # 设置 engine target 的包含目录，PUBLIC 表示对外可见
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/core
    ${CMAKE_SOURCE_DIR}/gfx
    ${CMAKE_SOURCE_DIR}/platform
    ${CMAKE_SOURCE_DIR}/scene
    ${CMAKE_SOURCE_DIR}/utils
)

target_compile_options(engine PRIVATE -Wall -Wextra)  # 设置 engine target 的编译选项，PRIVATE 表示仅对 engine target 可见
target_link_libraries(engine PUBLIC opengl32 gdi32)  # 设置 engine target 的链接库，PUBLIC 表示对外可见

include(CTest)  # 引入 CTest 支持，自动定义 BUILD_TESTING 开关（默认 ON）
if(BUILD_TESTING)  # 如果 BUILD_TESTING 开启，则添加测试 target
    set(HEADER_TESTS  
        flat_map_test perspective_test vec3_test
        lookat_test rotate_test wiring_test tools_test camera3d_test
    )                                                # 定义测试 target 列表（tools_test 校验 e2b2a 隔离 + 工具函数）
    foreach(t IN LISTS HEADER_TESTS)                 # 遍历测试 target 列表
        add_executable(${t} tests/${t}.cpp)          # 添加测试 target，源文件为 tests/${t}.cpp
        target_link_libraries(${t} PRIVATE engine)   # 设置测试 target 的链接库为 engine，PRIVATE 表示仅对测试 target 可见
        add_test(NAME ${t} COMMAND ${t})             # 添加测试，名称为 ${t}，命令为 ${t} 可执行文件
    endforeach()
endif()
