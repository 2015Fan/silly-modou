# ============================================================================
# silly modou —— 傻瓜学习版 modou 核心 顶层 CMake
#
# 目录约定（和主项目一致）：
#   include/  放所有头文件（.h）
#   src/      放所有实现（.cc）和 src/CMakeLists.txt
#   tests/    放示例程序（test_echo.cc）和 tests/CMakeLists.txt
#   build/    构建目录（cmake -S . -B build）
# ============================================================================
cmake_minimum_required(VERSION 3.13)
project(silly-modou LANGUAGES CXX)

# ---- 编译标准：C++11，禁用编译器私有扩展 --------------------------------
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- 头文件搜索路径：所有源码都能直接 #include "xxx.h" -------------------
include_directories(${CMAKE_SOURCE_DIR}/include)

# ---- 产物输出目录：可执行文件 → build/bin，库文件 → build/lib -----------
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ---- 打开常用警告：把“可疑写法”都在编译期暴露出来 -----------------------
add_compile_options(-Wall -Wextra -Wpedantic)

# ---- pthread：Thread 里用了 std::thread / 信号量，需要链接线程库 -----------
find_package(Threads REQUIRED)

# ---- thread_runtime：只放线程相关的两个文件，单独成一个小静态库 ----------
# （CurrentThread：取 tid + 缓存；Thread：std::thread 的封装）
# 单独成库是为了分层清晰：它们不依赖网络部分，EventLoopThread 等再依赖它。
add_library(thread_runtime STATIC
    src/CurrentThread.cc
    src/Thread.cc
)
target_link_libraries(thread_runtime PUBLIC Threads::Threads)

# ---- 网络库主体 src_lib 在 src/CMakeLists.txt；示例程序在 tests/CMakeLists.txt
add_subdirectory(src)
add_subdirectory(tests)

# ---- 可选开关：打开后 LOG_DEBUG 宏才会编译（默认关闭）--------------------
option(SILLY_MODOU_ENABLE_DEBUG_LOG "Enable LOG_DEBUG macro (MODEDEBUG)" OFF)
if(SILLY_MODOU_ENABLE_DEBUG_LOG)
    target_compile_definitions(src_lib PRIVATE MODEDEBUG)
endif()