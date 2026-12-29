// ============================================================================
// 文件：Acceptor.h
// 作用：监听者 —— 封装“监听套接字”，专门负责 accept 新连接
//
// 【小白导读】
// TcpServer 并不直接操作 listen/accept，而是交给 Acceptor：
//   Socket acceptSocket_    —— 监听 fd（socket → bind → listen 都在它身上做）
//   Channel acceptChannel_  —— 把监听 fd 注册到 mainLoop 的 epoll，关心 EPOLLIN
//   listen()                —— listen(fd) 并 enableReading()，从此“有新连接”会触发 handleRead()
//   handleRead()            —— accept() 拿到 connfd + 对端地址，回调 newConnectionCallback_
//                              （这个回调由 TcpServer 设置，用来创建 TcpConnection）
// 注意：accept 出来的 connfd 是“已连接 fd”，后面交给 TcpConnection，不再归 Acceptor 管。
// ============================================================================
#pragma once

#include <functional>

#include "Channel.h"
#include "Socket.h"
#include "noncopyable.h"

class EventLoop;
class InetAddress;

class Acceptor : noncopyable
{
public:
    // 新连接到来时的回调：参数 = 新连接的 fd、对端地址
    using NewConnectionCallback = std::function<void(int sockfd, const InetAddress&)>;

    // 构造时就已经完成 socket → setReuseAddr/Port → bind，并把 acceptChannel_ 的可读回调挂好
    Acceptor(EventLoop* loop, const InetAddress& localaddr);
    ~Acceptor();  // 把 acceptChannel_ 从 epoll 摘掉

    void setNewConnectionCallback(const NewConnectionCallback& cb)
    {
        newConnectionCallback_ = cb;
    }

    bool listenning() const
    {
        return listenning_;
    }

    // 正式开始监听：listen(fd) + 把监听 fd 注册进 epoll 关心可读
    void listen();

private:
    void handleRead();  // 监听 fd 可读 = 有新连接进来：accept 后回调 newConnectionCallback_

    EventLoop* loop_;
    Socket acceptSocket_;          // 监听 socket（拥有 listen fd）
    Channel acceptChannel_;        // 监听 fd 的 Channel（注册在 mainLoop 的 Poller 上）
    NewConnectionCallback newConnectionCallback_;
    bool listenning_;              // 是否已经开始 listen
};
