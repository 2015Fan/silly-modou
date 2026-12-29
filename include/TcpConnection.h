// ============================================================================
// 文件：TcpConnection.h
// 作用：代表“一条 TCP 连接”（已 accept 出来、正在建立或已建立）
//
// 【小白导读：一条连接是怎么被管起来的】
// 一条连接有两样底层资源：socket fd（Socket）和它的事件通道（Channel）。
// TcpConnection 把它们俩合体，并负责：
//   1. 读：handleRead()    → 把 fd 里的字节读进 inputBuffer_ → 调用户 MessageCallback
//   2. 写：send()/sendInLoop() → 尽量直接 write，写不完就进 outputBuffer_，等 EPOLLOUT 再写
//   3. 状态机：kConnecting → kConnected → kDisconnecting / kDisconnected
//   4. 回调分发：连接建立、收到数据、发送完成、高水位、关闭
//
// 【状态机（记住这四条边）】
//
//   kConnecting ──connectEstablished()──▶ kConnected
//   kConnected ──shutdown()──▶ kDisconnecting ──(buffer 写完)──▶ shutdownWrite
//   kConnected / kDisconnecting ──handleClose() / connectDestroyed()──▶ kDisconnected
//
// 【生命周期（重要）】
// 继承 enable_shared_from_this：因为连接的对象要由 shared_ptr 管（TcpServer 的 map、
// 回调参数、跨线程 lambda 里都会持有 TcpConnectionPtr），这样最后一个 shared_ptr
// 释放时连接才会析构。继承它以后，类的成员函数里可以用 shared_from_this() 拿到
// 指向自己的 shared_ptr（不能直接写 shared_ptr<TcpConnection>(this)，那样会 double free）。
// Channel::tie(shared_from_this()) 则是挂一个 weak_ptr 观察自己是否还活着，
// 防止“Channel 还在、TcpConnection 已经析构”时回调悬空。
//
// 【成员声明顺序有讲究】
//   socket_ 声明在 channel_ 前面 → 析构时按反向顺序：先析构 channel_（从 epoll 摘掉），
//   再析构 socket_（close fd），顺序才安全。
// ============================================================================
#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "Buffer.h"
#include "Callbacks.h"
#include "InetAddress.h"
#include "Timestamp.h"
#include "noncopyable.h"

class Channel;
class EventLoop;
class Socket;

// 一条 TCP 连接：Socket + Channel，负责收发缓冲、状态机与用户回调
class TcpConnection : noncopyable, public std::enable_shared_from_this<TcpConnection>
{
public:
    TcpConnection(EventLoop* loop, const std::string& nameArg, int sockfd,
                  const InetAddress& localAddr, const InetAddress& peerAddr);
    ~TcpConnection();

    EventLoop* getLoop() const { return loop_; }  // 本连接归属的 subLoop（读写都在它线程里）
    const std::string& name() const { return name_; }
    const InetAddress& localAddress() const { return localAddr_; }
    const InetAddress& peerAddress() const { return peerAddr_; }

    bool connected() const { return state_ == kConnected; }

    // 发送数据（线程安全：内部会判断是否在 loop 线程，不在就走 runInLoop 投递过去）
    void send(const std::string& buf);
    // 半关闭：不再发送数据（发 FIN），但仍可以接收
    void shutdown();

    // 用户 / TcpServer 注册的回调
    void setConnectionCallback(const ConnectionCallback& cb) { connectionCallback_ = cb; }
    void setMessageCallback(const MessageCallback& cb) { messageCallback_ = cb; }
    void setWriteCompleteCallback(const WriteCompleteCallback& cb) { writeCompleteCallback_ = cb; }
    // 设置高水位回调+阈值：发送缓冲区积压达到 highWaterMark 字节时提醒业务（可用于限流）
    void setHighWaterMarkCallback(const HighWaterMarkCallback& cb, size_t highWaterMark)
    {
        highWaterMarkCallback_ = cb;
        highWaterMark_ = highWaterMark;
    }
    void setCloseCallback(const CloseCallback& cb) { closeCallback_ = cb; }

    // 连接建立 / 销毁（由 TcpServer 在 ioLoop 线程里调用）
    void connectEstablished();
    void connectDestroyed();

private:
    enum StateE
    {
        kDisconnected,   // 已断开
        kConnecting,     // 刚创建，等待 connectEstablished
        kConnected,      // 正常连接中
        kDisconnecting  // 正在关闭（调用了 shutdown，还没真正断开）
    };
    void setState(StateE state) { state_ = state; }

    // Channel 的四个回调最终落点（都在 loop 线程执行）
    void handleRead(Timestamp receiveTime);  // 可读：读进 inputBuffer_，再交给业务
    void handleWrite();                      // 可写：把 outputBuffer_ 里剩下的发出去
    void handleClose();                      // 对端关闭（read 返回 0 或 EPOLLHUP）
    void handleError();                      // 出错：用 getsockopt(SO_ERROR) 取错误码打日志

    // 真正发送/关闭的实现（必须在 loop 线程里调用）
    void sendInLoop(const void* data, size_t len);
    void shutdownInLoop();

    EventLoop* loop_;               // 所属 subLoop
    const std::string name_;        // 连接名，如 EchoServer-127.0.0.1:8888#1
    std::atomic_int state_;         // 连接状态

    std::unique_ptr<Socket> socket_;   // 拥有 connfd（先声明，后析构）
    std::unique_ptr<Channel> channel_;  // 把 connfd 注册到 loop 的 Channel（后声明，先析构）

    const InetAddress localAddr_;   // 本端地址
    const InetAddress peerAddr_;    // 对端地址

    ConnectionCallback connectionCallback_;
    MessageCallback messageCallback_;
    WriteCompleteCallback writeCompleteCallback_;
    HighWaterMarkCallback highWaterMarkCallback_;
    CloseCallback closeCallback_;

    size_t highWaterMark_;  // 高水位阈值，默认 64MB（见构造函数）

    Buffer inputBuffer_;    // 接收缓冲：handleRead 从 fd 读到这里
    Buffer outputBuffer_;   // 发送缓冲：一次没写完的字节留在这里，等 EPOLLOUT 继续写
};
