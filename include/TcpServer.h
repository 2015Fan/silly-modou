// ============================================================================
// 文件：TcpServer.h
// 作用：对外提供的 TCP 服务器类 —— 把 Acceptor、线程池、连接表拼成一个能用的服务器
//
// 【小白导读：用户只需要面对 TcpServer】
//   EventLoop loop;
//   InetAddress addr(8888);
//   TcpServer server(&loop, addr, "EchoServer");
//   server.setMessageCallback(...);   // 注册业务回调
//   server.setThreadNum(3);           // 开 3 个 subLoop 线程（0 就是单线程）
//   server.start();                   // 启动：开始 listen
//   loop.loop();                      // 主线程进入事件循环
//
// 【内部由哪些东西组成】
//   acceptor_     ：负责监听 + accept，产生新连接 fd
//   threadPool_   ：管理 N 个 subLoop 线程（EventLoopThreadPool）
//   connections_  ：连接表（连接名 → TcpConnectionPtr），由主 loop 线程维护
//   ipPort_/name_ ：本机的 ip:port 和服务器名字，用来给连接起名
//
// 【一条新连接的完整流水线（mainLoop 线程）】
//   Acceptor::handleRead
//     → accept 得到 connfd → 调 TcpServer::newConnection
//       → threadPool_->getNextLoop() 选一个 subLoop
//       → new TcpConnection(ioLoop, connName, sockfd, localAddr, peerAddr)
//       → connections_[connName] = conn    （map 里存一份 shared_ptr）
//       → 给 conn 设置连接/消息/写完成/关闭回调
//       → ioLoop->runInLoop(connectEstablished)（把连接建立的动作丢给 subLoop 线程做）
// ============================================================================
#pragma once

/**
 * 用户使用 muduo 风格网络库编写服务器程序时包含的头文件集合
 */
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "Acceptor.h"
#include "Buffer.h"
#include "Callbacks.h"
#include "EventLoop.h"
#include "EventLoopThreadPool.h"
#include "InetAddress.h"
#include "TcpConnection.h"
#include "noncopyable.h"

// 对外的服务器编程使用的类
class TcpServer : noncopyable
{
public:
    using ThreadInitCallback = std::function<void(EventLoop*)>;

    // 是否开启端口复用（当前学习版里 Acceptor 写死了 setReusePort(true)，option 只是占位）
    enum Option
    {
        kNoReusePort,
        kReusePort,
    };

    // MainLoop：
    TcpServer(EventLoop* loop, const InetAddress& listenAddr, const std::string& nameArg,
              Option option = kNoReusePort);
    ~TcpServer();

    // 下面这些 setXxx 都是“保存用户回调”，真正触发在对应时机（见 TcpConnection）
    void setThreadInitCallback(const ThreadInitCallback& cb) { threadInitCallback_ = cb; }
    void setConnectionCallback(const ConnectionCallback& cb) { connectionCallback_ = cb; }
    void setMessageCallback(const MessageCallback& cb) { messageCallback_ = cb; }
    void setWriteCompleteCallback(const WriteCompleteCallback& cb) { writeCompleteCallback_ = cb; }
    // 设置 subLoop 线程数（0 = 单线程，所有连接都在主 loop）
    void setThreadNum(int numThreads);

    // 启动服务器：启动线程池 + 让 Acceptor 开始 listen（只生效一次）
    void start();

private:
    // 新连接到来（mainLoop 线程里被 Acceptor 调用）
    void newConnection(int sockfd, const InetAddress& peerAddr);
    // 连接关闭时 TcpConnection 回调进来（可能在 ioLoop 线程）→ 转回 mainLoop 执行
    void removeConnection(const TcpConnectionPtr& conn);
    // 真正从 connections_ 里删除连接（mainLoop 线程）
    void removeConnectionInLoop(const TcpConnectionPtr& conn);

    using ConnectionMap = std::unordered_map<std::string, TcpConnectionPtr>;

    EventLoop* loop_;         // mainLoop（主 Reactor），不归本类拥有
    const std::string ipPort_;  // 本机监听的 ip:port（用来拼连接名）
    const std::string name_;    // 服务器名字

    std::unique_ptr<Acceptor> acceptor_;  // 监听套接字 + Channel

    std::shared_ptr<EventLoopThreadPool> threadPool_;  // subLoop 线程池

    ConnectionCallback connectionCallback_;
    MessageCallback messageCallback_;
    WriteCompleteCallback writeCompleteCallback_;

    ThreadInitCallback threadInitCallback_;

    std::atomic_int started_;  // 用 started_++ == 0 保证 start() 只生效一次

    int nextConnId_;            // 连接编号，从 1 开始
    ConnectionMap connections_;  // 连接名 → 连接对象（mainLoop 线程独占访问）
};
