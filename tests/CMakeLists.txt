# ============================================================================
# tests/CMakeLists.txt —— 示例程序 test_echo
#
# 生成的可执行文件在 build/bin/test_echo。
# 用法：先运行 ./build/bin/test_echo（监听 127.0.0.1:8888），
#       另开终端用 nc 127.0.0.1 8888 连上，输入什么就会原样回显什么。
# ============================================================================
add_executable(test_echo test_echo.cc)
target_link_libraries(test_echo PRIVATE src_lib)