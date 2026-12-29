# ============================================================================
# src/CMakeLists.txt —— 网络库主体（静态库 src_lib）
#
# 除了线程相关的 CurrentThread.cc / Thread.cc（在顶层 CMake 里编成
# thread_runtime），其余 15 个实现都放在这里，最终打包成 libsrc_lib.a。
# 链接顺序：src_lib → thread_runtime → Threads（pthread）。
# ============================================================================
add_library(src_lib STATIC
    Acceptor.cc        # 监听套接字：listen + accept
    Buffer.cc          # 收发缓冲区：readFd / writeFd
    Channel.cc         # 事件通道：事件与回调的打包、事件分发
    DefaultPoller.cc   # Poller 工厂：默认返回 EPollPoller
    EPollPoller.cc     # epoll 封装：epoll_create1 / epoll_ctl / epoll_wait
    EventLoop.cc       # 事件循环：poll → handleEvent → doPendingFunctors
    EventLoopThread.cc # 带 EventLoop 的后台线程
    EventLoopThreadPool.cc  # subLoop 线程池（轮询分配连接）
    InetAddress.cc     # IPv4 地址封装
    Logger.cc          # 简易同步日志
    Poller.cc          # Poller 基类公共实现
    Socket.cc          # socket fd 的 RAII 封装
    TcpConnection.cc   # 一条 TCP 连接：读、写、状态机
    TcpServer.cc       # TCP 服务器：Acceptor + 线程池 + 连接表
    Timestamp.cc       # 时间戳
)

# 让所有依赖 src_lib 的目标都能找到 include/ 下的头文件
target_include_directories(src_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
# 依赖 thread_runtime（提供 Thread / CurrentThread）和 pthread
target_link_libraries(src_lib PUBLIC thread_runtime Threads::Threads)