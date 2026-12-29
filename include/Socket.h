// ============================================================================
// 文件：Socket.h
// 作用：对 socket fd 的 RAII 封装（构造时接管 fd，析构时自动 close）
//
// 【小白导读】
// 裸写 socket 代码容易忘记 close(fd)，或者重复 close。
// Socket 就是“把 fd 包成一个对象”：
//   - 构造：接管一个已经创建好的 fd；
//   - 析构：自动 ::close(sockfd_)；
//   - 成员函数：把 bind / listen / accept / setsockopt 这些系统调用包一层。
// 它是 noncopyable：fd 只能有一个主人，不能拷贝。
//
// 【两类 socket 都靠它】
//   监听 socket：Acceptor 里那个 acceptSocket_（socket → bind → listen）
//   连接 socket：TcpConnection 里那个 socket_（accept4 返回的 connfd）
// ============================================================================
#pragma once

#include "noncopyable.h"

class InetAddress;

// 封装 socket fd（析构时 close）
class Socket : noncopyable
{
public:
    explicit Socket(int sockfd)
        : sockfd_(sockfd)
    {
    }
    ~Socket();

    int fd() const { return sockfd_; }

    // 绑定本地地址（bind）
    void bindAddress(const InetAddress& localaddr);
    // 开始监听（listen）
    void listen();
    // 接收一个新连接：返回新连接 fd，并把对端地址写进 peeraddr（accept4 版本：直接设非阻塞 + CLOEXEC）
    int accept(InetAddress* peeraddr);

    // 关闭写端（shutdown(SHUT_WR)）：发 FIN，告诉对端“我不再发数据了”，但仍可读
    void shutdownWrite();

    // 下面四个都是 setsockopt 的小封装，on 表示打开/关闭
    void setTcpNoDelay(bool on);    // 禁用 Nagle 算法，降低小包延迟
    void setReuseAddr(bool on);     // 地址复用（TIME_WAIT 期间还能 bind 同一端口）
    void setReusePort(bool on);     // 端口复用（多个 socket 监听同一端口）
    void setKeepAlive(bool on);     // TCP 保活探测

private:
    const int sockfd_;  // 本对象拥有的 socket fd
};
