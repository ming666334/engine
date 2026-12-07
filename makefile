# engine/makefile —— 把引擎自身编成静态库 libengine.a
# 只编译引擎代码，不碰任何游戏逻辑。游戏侧用根目录的 makefile 链接本库。
CXX      = g++
OPT     ?= -Og -g  # 发布时 mingw32-make clean && mingw32-make OPT="-O2 -DNDEBUG"
CXXFLAGS = -std=c++17 -Wall -Wextra $(OPT) -MMD -MP -I. -Icore -Igfx -Iplatform -Iscene -Iutils

# 引擎需要编译的源文件（camera/geometry/tools 是纯头文件，不在此列）
SRCS = platform/window.cpp gfx/gl.cpp gfx/renderer.cpp gfx/font.cpp gfx/text.cpp core/log.cpp core/entity.cpp core/arena.cpp utils/tools.cpp
OBJS = $(SRCS:.cpp=.o)
DEPS = $(OBJS:.o=.d)
LIB  = libengine.a

all: $(LIB)

$(LIB): $(OBJS)
	ar rcs $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(DEPS)

clean:
	rm -f $(OBJS) $(DEPS) $(LIB) app.exe window.exe
