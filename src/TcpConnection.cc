// ============================================================================
// 文件：TcpConnection.cc
// 作用：TcpConnection 的实现 —— 一条连接的读、写、关闭、错误处理
//
// 【先把一条连接的数据流记住】
//   收到数据：epoll 说 connfd 可读 → Channel 调 handleRead()
//             → inputBuffer_.readFd() 读进来 → 调用户 MessageCallback(conn, &inputBuffer_, time)
//               → 用户在回调里 buf->retrieveAllAsString() 取走数据、处理业务
//   发送数据：用户 conn->send(msg) → sendInLoop()
//             → 先直接 ::write；写不完的放 outputBuffer_ 并 enableWriting()
//             → 等 epoll 说可写 → handleWrite() 继续写 outputBuffer_
// ============================================================================
#include "TcpConnection.h"

#include <errno.h>
#include <functional>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <strings.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Channel.h"
#include "EventLoop.h"
#include "Logger.h"
#include "Socket.h"

// 检查传入的 loop 非空（空指针属于编程错误，直接 FATAL）
static EventLoop* CheckLoopNotNull(EventLoop* loop)
{
    if (loop == nullptr)
    {
        LOG_FATAL("%s:%s:%d TcpConnection Loop is null \n", __FILE__, __FUNCTION__, __LINE__);
    }
    return loop;
}

TcpConnection::TcpConnection(EventLoop* loop, const std::string& nameArg, int sockfd,
                             const InetAddress& localAddr, const InetAddress& peerAddr)
    : loop_(CheckLoopNotNull(loop)),
      name_(nameArg),
      state_(kConnecting),                 // 刚 accept 出来：正在连接（还没走 connectEstablished）
      socket_(new Socket(sockfd)),         // 接管 connfd（析构时 close）
      channel_(new Channel(loop, sockfd)), // 给 connfd 建 Channel（后声明，析构时先析构）
      localAddr_(localAddr),
      peerAddr_(peerAddr),
      highWaterMark_(64 * 1024 * 1024)     // 高水位默认 64MB
{
    // 把 Channel 的四个事件回调挂到本连接的处理函数上（bind 会保存 this 指针）
    channel_->setReadCallback(std::bind(&TcpConnection::handleRead, this, std::placeholders::_1));
    channel_->setWriteCallback(std::bind(&TcpConnection::handleWrite, this));
    channel_->setCloseCallback(std::bind(&TcpConnection::handleClose, this));
    channel_->setErrorCallback(std::bind(&TcpConnection::handleError, this));

    LOG_INFO("TcpConnection %s created", name_.c_str());
    socket_->setKeepAlive(true);  // 开启 TCP 保活探测
}

TcpConnection::~TcpConnection()
{
    LOG_INFO("TcpConnection %s destroyed", name_.c_str());
}

// 用户调用：半关闭连接（不再发数据）。转成在 loop 线程里执行
void TcpConnection::shutdown()
{
    if (state_ == kConnected)
    {
        setState(kDisconnecting);  // 先标记“正在关闭”
        loop_->runInLoop(std::bind(&TcpConnection::shutdownInLoop, this));
    }
}

// 真正做半关闭的地方（必须在 loop 线程里）
void TcpConnection::shutdownInLoop()
{
    // 如果当前还在写（outputBuffer_ 里还有数据没发完），先不关；
    // handleWrite() 把 buffer 写完后会检查 state_ == kDisconnecting，再调这里
    if (!channel_->isWriting())
    {
        socket_->shutdownWrite();  // shutdown(SHUT_WR)：发 FIN
    }
}

// 由 TcpServer 在 ioLoop 线程里调用：连接正式建立
void TcpConnection::connectEstablished()
{
    setState(kConnected);
    // 给 Channel 挂一个 weak_ptr 观察“我自己”：防止回调执行时本对象已经析构
    channel_->tie(shared_from_this());
    channel_->enableReading();  // 开始关心 connfd 的可读事件（EPOLLIN）

    connectionCallback_(shared_from_this());  // 通知用户：连接建立
}

// 由 TcpServer 在连接从 connections_ 删除后调用：连接销毁收尾
void TcpConnection::connectDestroyed()
{
    if (state_ == kConnected)
    {
        setState(kDisconnected);
        channel_->disableAll();                      // 从 epoll 摘掉所有关心的事件
        connectionCallback_(shared_from_this());     // 通知用户：连接断开
    }
    channel_->remove();  // 从 Poller 的 fd→Channel 表里移除
}

// connfd 可读：读数据 → 交给业务回调
void TcpConnection::handleRead(Timestamp receiveTime)
{
    int savedErrno = 0;
    ssize_t n = inputBuffer_.readFd(channel_->fd(), &savedErrno);
    if (n > 0)
    {
        // 真正把数据交给用户：conn、缓冲区（用户自己 retrieve 取数据）、收到时间
        messageCallback_(shared_from_this(), &inputBuffer_, receiveTime);
    }
    else if (n == 0)
    {
        // read 返回 0：对端关闭了连接（发来了 FIN）
        handleClose();
    }
    else
    {
        // 读出错（EAGAIN 一般已在上层处理掉；这里统一记录错误并走错误处理）
        errno = savedErrno;
        LOG_ERROR("TcpConnection::handleRead");
        handleError();
    }
}

// connfd 可写：把 outputBuffer_ 里剩下没发完的数据继续发
void TcpConnection::handleWrite()
{
    if (channel_->isWriting())  // 只有还关心 EPOLLOUT 时才需要写
    {
        int savedErrno = 0;
        ssize_t n = outputBuffer_.writeFd(channel_->fd(), &savedErrno);
        if (n > 0)
        {
            outputBuffer_.retrieve(n);  // 把已写出的 n 字节从可读区“消费”掉
            if (outputBuffer_.readableBytes() == 0)
            {
                // 发完了：不再关心 EPOLLOUT（否则会一直触发可写事件空转）
                channel_->disableWriting();
                // 通知用户“写完成”（放到 loop 的下一次任务里执行，避免在事件回调里嵌套太多逻辑）
                if (writeCompleteCallback_)
                {
                    loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
                }
                // 如果之前调用了 shutdown() 在等着，现在数据发完了，可以发 FIN 了
                if (state_ == kDisconnecting)
                {
                    shutdownInLoop();
                }
            }
        }
        else
        {
            LOG_ERROR("TcpConnection::handleWrite");
        }
    }
    else
    {
        LOG_ERROR("TcpConnection fd=%d is down, no more writing", channel_->fd());
    }
}

// 连接关闭：read 返回 0（对端关）或 EPOLLHUP
void TcpConnection::handleClose()
{
    LOG_INFO("TcpConnection::handleClose state=%d fd=%d", (int)state_, channel_->fd());
    setState(kDisconnected);
    channel_->disableAll();  // 不再关心任何事件

    TcpConnectionPtr connPtr(shared_from_this());
    connectionCallback_(connPtr);  // 用户回调：连接断开
    closeCallback_(connPtr);       // 库内部回调：TcpServer::removeConnection（把连接从表里删掉）
}

// 出错：用 getsockopt 取真正的错误码打日志
void TcpConnection::handleError()
{
    int optaval;
    socklen_t optlen = sizeof(optaval);
    if (::getsockopt(channel_->fd(), SOL_SOCKET, SO_ERROR, &optaval, &optlen) < 0)
    {
        LOG_ERROR("TcpConnection::handleError name=%s SO_ERROR:%d", name_.c_str(), errno);
    }
    else
    {
        LOG_ERROR("TcpConnection::handleError name=%s SO_ERROR:%d", name_.c_str(), optaval);
    }
}

// 发送的核心实现（必须在 loop 线程里调用）
void TcpConnection::sendInLoop(const void* data, size_t len)
{
    ssize_t nwrote = 0;       // 已经直接写出去的字节数
    size_t remaining = len;   // 还剩多少字节没写
    bool faultError = false;  // 写时是否遇到对端已关闭类错误（EPIPE/ECONNRESET）

    if (state_ == kDisconnected)
    {
        LOG_ERROR("disconnected, give up writing");
        return;
    }

    // 情况 A：当前没有“待发送的旧数据”（没有在等 EPOLLOUT，outputBuffer_ 也是空的）
    // → 尝试直接 write 一次，能写多少写多少
    if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0)
    {
        nwrote = ::write(channel_->fd(), data, len);
        if (nwrote >= 0)
        {
            remaining = len - nwrote;
            if (remaining == 0 && writeCompleteCallback_)
            {
                // 一次就全写完了，通知用户“写完成”
                loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
            }
        }
        else
        {
            nwrote = 0;
            if (errno != EWOULDBLOCK)  // EWOULDBLOCK（=EAGAIN）不是错：内核发送缓冲暂时满了
            {
                LOG_ERROR("TcpConnection::sendInLoop");
                if (errno == EPIPE || errno == ECONNRESET)
                {
                    faultError = true;  // 对端已经关了，后面就别往 buffer 里放了
                }
            }
        }
    }

    // 情况 B：还有剩下没发出去的数据（一次没写完，或者之前本来就有积压）
    if (!faultError && remaining > 0)
    {
        size_t oldLen = outputBuffer_.readableBytes();
        // 判断“这次追加”是否刚好跨过高水位阈值：
        //   追加后 >= 阈值，且追加前 < 阈值 → 第一次越过阈值，触发回调
        if (oldLen + remaining >= highWaterMark_ && oldLen < highWaterMark_ && highWaterMarkCallback_)
        {
            loop_->queueInLoop(
                std::bind(highWaterMarkCallback_, shared_from_this(), oldLen + remaining));
        }
        // 把剩下的字节追加到发送缓冲区
        outputBuffer_.append(static_cast<const char*>(data) + nwrote, remaining);
        // 注册 EPOLLOUT：等内核发送缓冲区有空间时，epoll 通知 handleWrite() 继续写
        if (!channel_->isWriting())
        {
            channel_->enableWriting();
        }
    }
}

// 用户调用：发送数据（线程安全）
void TcpConnection::send(const std::string& buf)
{
    if (state_ == kConnected)
    {
        if (loop_->isInLoopThread())
        {
            // 就在本连接的 loop 线程里：直接发
            sendInLoop(buf.c_str(), buf.size());
        }
        else
        {
            // 跨线程发送：把 buf 拷贝进 lambda，并用 guard 保住 this 在本 loop 执行前不被析构
            // （std::bind 裸绑 this 有悬空风险：任务还没执行，连接可能已经析构）
            TcpConnectionPtr guard(shared_from_this());
            loop_->runInLoop([guard, buf]() { guard->sendInLoop(buf.data(), buf.size()); });
        }
    }
}
