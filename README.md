# silly moduo · 傻子学习版 moduo 核心

- 什么？！大佬讲解moduo太复杂看不懂，那看来必须菜鸡教菜鸡。
- 孩子如果你学不明白moduo那么你来对地方了。
- 配合绝对清晰的讲解流程，当然是你豆姐写的，不过是我辛苦调教实操出来的。

## 这是啥

→ 个人理解的 myModuo，整理成独立的学习仓库;  
→ 代码逻辑保持原样，只额外加了**详细中文注释**（每个文件开头都有“傻子导读”）、`README.md`、`.gitignore`;  
→ 减了同步日志、时间戳秒级精度、没有 TimerQueue / AsyncLogging 等，这太麻烦了。  

## 整体架构

```
                    mainLoop（主线程的 EventLoop）
                    ├── Acceptor（监听 fd → Channel → 注册到 epoll）
                    │      └─ accept 到 connfd → TcpServer::newConnection
                    ├── EventLoopThreadPool（N 个 subLoop 线程）
                    │      ├── EventLoopThread 0 → EventLoop
                    │      ├── EventLoopThread 1 → EventLoop
                    │      └── EventLoopThread 2 → EventLoop
                    └── connections_：连接名 → TcpConnectionPtr

  一条连接 = TcpConnection
    ├── Socket（connfd，析构自动 close）
    ├── Channel（把 connfd 注册进 subLoop 的 epoll）
    ├── inputBuffer_ / outputBuffer_（收 / 发缓冲）
    └── 回调：连接回调 / 消息回调 / 写完成回调 / 高水位回调 / 关闭回调
```

一次完整的事件流：

```
epoll_wait 返回
  → EPollPoller::poll() 把就绪事件填进 activeChannels_
  → EventLoop::loop() 逐个 channel->handleEvent(t)
  → Channel 按 revents 调 read / write / close / error 回调
  → TcpConnection::handleRead() → inputBuffer_.readFd() → 用户 MessageCallback
  → EventLoop::doPendingFunctors() 执行跨线程投递的任务
```

## 核心概念速查

| 概念 | 一句话 |
|---|---|
| `noncopyable` | 禁止拷贝基类（`= delete`） |
| `Buffer` | 收发缓冲区：`vector` + 读写下标 + prepend 预留区 |
| `Channel` | “fd + 关心的事件 + 回调”的打包，事件分发入口 |
| `Poller` / `EPollPoller` | IO 复用抽象基类 / epoll 实现（ADD·MOD·DEL + epoll_wait） |
| `EventLoop` | Reactor 主循环 + eventfd 唤醒 + pendingFunctors 任务队列 |
| `EventLoopThread` / `EventLoopThreadPool` | one loop per thread 的线程封装 / subLoop 线程池 |
| `Socket` / `Acceptor` | socket fd 的 RAII 封装 / 监听 + accept 新连接 |
| `TcpConnection` / `TcpServer` | 一条连接（状态机 + 收发缓冲）/ 对外服务器类 |
| `Logger` | 简易同步日志（printf 风格宏，输出 `[级别]时间 : 消息`） |
| `Timestamp` / `InetAddress` / `CurrentThread` | 时间戳 / IPv4 地址 / 当前线程 tid |

## 目录结构

```
.
├── CMakeLists.txt        # 顶层 CMake（C++11，thread_runtime + src + tests）
├── include/              # 18 个头文件（每个都有详细注释）
│   ├── noncopyable.h  Callbacks.h  CurrentThread.h  Thread.h
│   ├── Timestamp.h  InetAddress.h  Buffer.h  Channel.h
│   ├── Poller.h  EPollPoller.h  EventLoop.h
│   ├── EventLoopThread.h  EventLoopThreadPool.h
│   ├── Socket.h  Acceptor.h  TcpConnection.h  TcpServer.h  Logger.h
├── src/                  # 17 个实现（+ src/CMakeLists.txt）
├── tests/
│   └── test_echo.cc      # 最小 EchoServer 示例
├── .clang-format
└── .gitignore
```

## 建议阅读顺序（由简到繁）

1. **约定**：`noncopyable.h`、`Callbacks.h`
2. **基础工具**：`Timestamp`、`InetAddress`、`CurrentThread`、`Buffer`（重点看懂 Buffer.h 的三下标图）
3. **Reactor 骨架**：`Channel` → `Poller` → `EPollPoller` → `EventLoop`（重点：`loop()` 的三步循环）
4. **线程模型**：`Thread` → `EventLoopThread` → `EventLoopThreadPool`
5. **TCP 服务器**：`Socket` → `Acceptor` → `TcpConnection` → `TcpServer`（重点：`newConnection` 流水线、连接状态机）
6. **用户视角**：`tests/test_echo.cc` 和 `Logger`

## 编译运行（Linux / WSL，g++）

```bash
cmake -S . -B build
cmake --build build -j4
./build/bin/test_echo          # 监听 127.0.0.1:8888
# 另开一个终端：
nc 127.0.0.1 8888              # 输入一行回车，会看到原样回显
```

## 这个学习版的简化点（对照 muduo 原版）

- `Logger` 是同步 printf 风格、直接写 `std::cout`，没有 LogStream / LogFile / AsyncLogging，多线程输出可能交错；
- `Timestamp::now()` 用 `time(NULL)` 取整到秒（微秒位永远是 0）；
- 没有 `TimerQueue` / `runAfter` / `runEvery` 定时器；
- 没有 `forceClose` / `maxConnections` / EMFILE 时预留 idleFd 等生产级加固；
- `Acceptor` 固定开启 `SO_REUSEPORT`，`TcpServer::Option` 只是占位；
- 只支持 epoll（`DefaultPoller` 里 `MUDUO_USE_POLL` 分支返回空指针）。

## 声明

仅供学习交流。
