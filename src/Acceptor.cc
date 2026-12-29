// ============================================================================
// 文件：Acceptor.cc
// 作用：Acceptor 的实现 —— 监听 fd 的创建、listen、accept 新连接
// ============================================================================
#include "Acceptor.h"

#include <errno.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "InetAddress.h"
#include "Logger.h"

// 创建“非阻塞 + CLOEXEC”的 TCP socket（失败直接 FATAL 退出）
static int createNonblockingOrDie()
{
    int sockfd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (sockfd < 0)
    {
        LOG_FATAL("%s:%s:%d listen socket create fail, errno:%d", __FILE__, __func__, __LINE__,
                  errno);
    }
    return sockfd;
}

Acceptor::Acceptor(EventLoop* loop, const InetAddress& localaddr)
    : loop_(loop),
      acceptSocket_(createNonblockingOrDie()),  // 1) 创建监听 socket
      acceptChannel_(loop, acceptSocket_.fd()), // 2) 给它包一个 Channel（先不关心任何事件）
      listenning_(false)
{
    // 3) 常用选项：地址复用，方便重启服务器时立刻重新 bind
    acceptSocket_.setReuseAddr(true);
    // 注意：学习版这里写死了开启 SO_REUSEPORT（TcpServer 的 Option 参数目前只是占位）
    acceptSocket_.setReusePort(true);
    // 4) 绑定监听地址（ip + port）
    acceptSocket_.bindAddress(localaddr);

    // 5) 监听 fd 可读 = 有新连接到来 → 调 handleRead()
    acceptChannel_.setReadCallback(std::bind(&Acceptor::handleRead, this));
}

Acceptor::~Acceptor()
{
    // 先让 Channel 不再关心任何事件（会从 epoll 摘掉），再从 Poller 表里删除
    acceptChannel_.disableAll();
    acceptChannel_.remove();
}

// 开始监听：listen(fd) + 把监听 fd 的可读事件注册进 epoll
void Acceptor::listen()
{
    listenning_ = true;
    acceptSocket_.listen();
    acceptChannel_.enableReading();
}

// 监听 fd 可读时的回调：有新连接进来了
void Acceptor::handleRead()
{
    InetAddress peeraddr;
    int connfd = acceptSocket_.accept(&peeraddr);  // accept4：非阻塞 + CLOEXEC
    if (connfd >= 0)
    {
        if (newConnectionCallback_)
        {
            // 交给 TcpServer 的 newConnection 去创建 TcpConnection
            newConnectionCallback_(connfd, peeraddr);
        }
        else
        {
            // 没人接管这个新连接，直接关掉，避免 fd 泄漏
            ::close(connfd);
        }
    }
    else
    {
        // accept 失败：常见的是 EAGAIN（没连接了）或 EMFILE（本进程 fd 用完了）
        LOG_ERROR("%s:%s:%d accept error, errno:%d", __FILE__, __func__, __LINE__, errno);
        if (errno == EMFILE)
        {
            LOG_ERROR("accept socket fd limit reached");
        }
    }
}
