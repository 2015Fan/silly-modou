// ============================================================================
// 文件：Socket.cc
// 作用：Socket 的实现 —— bind / listen / accept4 / shutdown / setsockopt 的薄封装
// ============================================================================
#include "Socket.h"

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include "InetAddress.h"
#include "Logger.h"

Socket::~Socket()
{
    close(sockfd_);  // RAII：Socket 对象析构时自动关闭 fd
}

void Socket::bindAddress(const InetAddress& localaddr)
{
    // ::bind 的第 2 个参数要 sockaddr*，这里把 sockaddr_in* 强转过去（C 风格接口的常规做法）
    if (0 != ::bind(sockfd_, (sockaddr*)localaddr.getSockAddr(), sizeof(sockaddr_in)))
    {
        LOG_FATAL("bind sockfd:%d fail", sockfd_);
    }
}

void Socket::listen()
{
    // 第二个参数是内核排队队列的最大长度（backlog）
    if (0 != ::listen(sockfd_, 1024))
    {
        LOG_FATAL("listen sockfd:%d fail \n", sockfd_);
    }
}

// 接收一个连接：
//   accept4 比 accept 多一个 flags 参数，可直接把新 fd 设成：
//     SOCK_NONBLOCK（非阻塞）+ SOCK_CLOEXEC（exec 时关闭），省一次 fcntl 调用
//   返回新连接的 fd；peeraddr 里填上对端地址
int Socket::accept(InetAddress* peeraddr)
{
    sockaddr_in addr;
    bzero(&addr, sizeof(addr));
    socklen_t len = sizeof(addr);
    int connfd = ::accept4(sockfd_, (sockaddr*)&addr, &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (connfd >= 0)
    {
        peeraddr->setSockAddr(addr);
    }
    return connfd;
}

// 关闭写端（半关闭）：发送 FIN，对端会读到 EOF（read 返回 0）
void Socket::shutdownWrite()
{
    if (::shutdown(sockfd_, SHUT_WR))
    {
        LOG_ERROR("shutdownWrite error");
    }
}

// 下面四个都是“设一个布尔型 socket 选项”的固定套路：
//   把 on 变成 int 0/1，然后 setsockopt(fd, 层级, 选项名, &值, sizeof(值))
void Socket::setTcpNoDelay(bool on)
{
    int optval = on ? 1 : 0;
    if (0 != ::setsockopt(sockfd_, IPPROTO_TCP, TCP_NODELAY, &optval, sizeof(optval)))
    {
        LOG_ERROR("setTcpNoDelay error");
    }
}

void Socket::setReuseAddr(bool on)
{
    int optval = on ? 1 : 0;
    if (0 != ::setsockopt(sockfd_, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)))
    {
        LOG_ERROR("setReuseAddr error");
    }
}

void Socket::setReusePort(bool on)
{
    int optval = on ? 1 : 0;
    if (0 != ::setsockopt(sockfd_, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval)))
    {
        LOG_ERROR("setReusePort error");
    }
}

void Socket::setKeepAlive(bool on)
{
    int optval = on ? 1 : 0;
    if (0 != ::setsockopt(sockfd_, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval)))
    {
        LOG_ERROR("setKeepAlive error");
    }
}
