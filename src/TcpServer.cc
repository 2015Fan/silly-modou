// ============================================================================
// 文件：TcpServer.cc
// 作用：TcpServer 的实现 —— 新连接的创建、连接表的增删、启动流程
//
// 【线程视角（很重要）】
//   - newConnection / removeConnectionInLoop / connections_ 的增删：都在 mainLoop 线程；
//   - TcpConnection 的读写回调：都在它所属的 subLoop（ioLoop）线程；
//   - 所以 removeConnection 可能在各 subLoop 线程里被调到，它用 runInLoop 把
//     “删连接”这个动作投回 mainLoop 线程去做（保证 connections_ 只被一个线程碰）。
// ============================================================================
#include "TcpServer.h"

#include <strings.h>

#include <functional>
#include <iostream>

#include "Logger.h"

// 检查 mainLoop 非空
EventLoop* CheckLoopNotNull(EventLoop* loop)
{
    if (loop == nullptr)
    {
        LOG_FATAL("%s:%s:%d mainLoop is null \n", __FILE__, __FUNCTION__, __LINE__);
    }
    return loop;
}

TcpServer::TcpServer(EventLoop* loop, const InetAddress& listenAddr, const std::string& nameArg,
                     Option option)
    : loop_(CheckLoopNotNull(loop)),
      ipPort_(listenAddr.toIpPort()),  // 记下本机监听的 ip:port，后面给连接起名用
      name_(nameArg),
      acceptor_(new Acceptor(loop, listenAddr)),
      threadPool_(new EventLoopThreadPool(loop, name_)),
      connectionCallback_(),
      messageCallback_(),
      started_(0),
      nextConnId_(1)
{
    (void)option;  // 学习版未实现 reusePort 开关：Acceptor 里固定开启 SO_REUSEPORT
    // Acceptor 收到新连接后会调 TcpServer::newConnection
    acceptor_->setNewConnectionCallback(
        std::bind(&TcpServer::newConnection, this, std::placeholders::_1, std::placeholders::_2));
}

TcpServer::~TcpServer()
{
    // 遍历所有连接：把 map 里那一份 shared_ptr 复位，只留局部 conn 一份；
    // 然后让连接所属的 ioLoop 执行 connectDestroyed（从 epoll 摘掉 Channel）
    // conn 出了循环体就析构，连接对象随之释放
    for (auto& item : connections_)
    {
        TcpConnectionPtr conn(item.second);
        item.second.reset();

        conn->getLoop()->runInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
    }
}

// 设置 subLoop 线程数
void TcpServer::setThreadNum(int num)
{
    threadPool_->setThreadNum(num);
}

// 启动服务器（started_++ == 0 保证只生效一次）
void TcpServer::start()
{
    if (started_++ == 0)
    {
        threadPool_->start(threadInitCallback_);  // 1) 启动所有 subLoop 线程
        loop_->runInLoop([this]() { acceptor_->listen(); });  // 2) 开始 listen + 注册 EPOLLIN
    }
}

// Acceptor 接受了一个新连接（在 mainLoop 线程里被调用）
void TcpServer::newConnection(int sockfd, const InetAddress& peerAddr)
{
    // 1) 轮询挑一个 subLoop 来负责这条连接
    EventLoop* ioLoop = threadPool_->getNextLoop();

    // 2) 给连接起名：EchoServer-127.0.0.1:8888#1（服务器名 - 本机ip:port # 序号）
    char buf[64] = {0};
    snprintf(buf, sizeof(buf), "-%s#%d", ipPort_.c_str(), nextConnId_);
    ++nextConnId_;
    std::string connName = name_ + buf;

    LOG_INFO("TcpServer::newConnection() connName = %s, sockfd = %d, peerAddr = %s",
             connName.c_str(), sockfd, peerAddr.toIpPort().c_str());

    // 3) 用 getsockname 拿到本端地址（这条连接在本机这一侧的 ip:port）
    sockaddr_in local;
    ::bzero(&local, sizeof(local));

    socklen_t len = sizeof(local);
    if (::getsockname(sockfd, (sockaddr*)&local, &len))
    {
        LOG_ERROR("TcpServer::newConnection() getsockname sockfd:%d fail \n", sockfd);
    }
    InetAddress localAddr(local);

    // 4) 创建 TcpConnection，并放进连接表（shared_ptr 存一份）
    TcpConnectionPtr conn(new TcpConnection(ioLoop, connName, sockfd, localAddr, peerAddr));
    connections_[connName] = conn;

    // 5) 把用户设置的回调转给这条连接
    conn->setConnectionCallback(connectionCallback_);
    conn->setMessageCallback(messageCallback_);
    conn->setWriteCompleteCallback(writeCompleteCallback_);

    // 6) 连接关闭时，回调 TcpServer::removeConnection
    conn->setCloseCallback(std::bind(&TcpServer::removeConnection, this, std::placeholders::_1));
    // 7) 让连接的 ioLoop 执行“连接建立”（开始监听可读 + 通知用户连接建立）
    ioLoop->runInLoop(std::bind(&TcpConnection::connectEstablished, conn));
}

// TcpConnection 关闭时被调用（可能在任意 ioLoop 线程）→ 把删除动作转回 mainLoop
void TcpServer::removeConnection(const TcpConnectionPtr& conn)
{
    loop_->runInLoop(std::bind(&TcpServer::removeConnectionInLoop, this, conn));
}

// 真正从连接表里删除（mainLoop 线程）
void TcpServer::removeConnectionInLoop(const TcpConnectionPtr& conn)
{
    LOG_INFO("TcpServer::removeConnectionInLoop[%s] - connName %s\n", name_.c_str(),
             conn->name().c_str());

    connections_.erase(conn->name());
    // 让连接的 ioLoop 去收尾（从 epoll 摘掉 Channel），丢进任务队列异步执行
    EventLoop* ioLoop = conn->getLoop();
    ioLoop->queueInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
}
