// ============================================================================
// 文件：Channel.cc
// 作用：Channel 的实现 —— 事件关心集合的“翻译”（转给 Poller）+ 事件分发
// ============================================================================
#include "Channel.h"

#include <sys/epoll.h>

#include "EventLoop.h"

// 三个“事件集合”常量：
//   kNoneEvent  = 0                   → 什么都不关心（等于把自己从 epoll 摘掉）
//   kReadEvent  = EPOLLIN | EPOLLPRI  → 可读（EPOLLPRI 是带外/紧急数据，一并算可读）
//   kWriteEvent = EPOLLOUT            → 可写（内核发送缓冲区有空间了）
const int Channel::kNoneEvent = 0;
const int Channel::kReadEvent = EPOLLIN | EPOLLPRI;
const int Channel::kWriteEvent = EPOLLOUT;

Channel::Channel(EventLoop* loop, int fd)
    : loop_(loop),
      fd_(fd),
      events_(0),  // 初始什么都不关心
      revents_(0),
      index_(-1),  // -1 = kNew：还没有加入 epoll
      tie_(),
      tied_(false)
{
}

Channel::~Channel()
{
    // 注意：这里刻意什么都不做！
    // 从 epoll 摘除（remove）必须由拥有者显式调用；如果在这里调 remove()，
    // 万一 Channel 比 EventLoop 活得久，就会访问悬空的 loop_。
}

// 记住“所属对象”的 shared_ptr（其实是存成 weak_ptr）：只为观察对象是否还活着
void Channel::tie(const std::shared_ptr<void>& obj)
{
    tie_ = obj;
    tied_ = true;
}

// 把关心事件的变化同步给 EventLoop → Poller → epoll_ctl
void Channel::update()
{
    loop_->updateChannel(this);
}

// 从 Poller 里注销（epoll_ctl DEL + 从 fd→Channel 表里删掉）
void Channel::remove()
{
    loop_->removeChannel(this);
}

// 事件总入口：EventLoop 把 poll 返回的就绪事件逐个调到这里
void Channel::handleEvent(Timestamp receiveTime)
{
    if (tied_)
    {
        // 先 weak_ptr::lock()：锁成功说明“所属对象”（如 TcpConnection）还活着
        std::shared_ptr<void> guard = tie_.lock();
        if (guard)
        {
            handleEventWithGuard(receiveTime);
        }
        // 锁失败：对象已析构，什么都不做（避免回调悬空）
    }
    else
    {
        handleEventWithGuard(receiveTime);
    }
}

// 按 epoll 返回的 revents_ 分发到具体回调
void Channel::handleEventWithGuard(Timestamp receiveTime)
{
    // 1) EPOLLHUP 且没有 EPOLLIN：对端挂断 → 走关闭回调
    //    （如果同时有 EPOLLIN，说明还有数据可读，先读完再处理关闭）
    if ((revents_ & EPOLLHUP) && !(revents_ & EPOLLIN))
    {
        if (closeCallback_)
        {
            closeCallback_();
        }
    }

    // 2) EPOLLERR：fd 出错 → 错误回调
    if (revents_ & EPOLLERR)
    {
        if (errorCallback_)
        {
            errorCallback_();
        }
    }

    // 3) 可读（EPOLLIN / EPOLLPRI）→ 读回调，带上 poll 返回的时间
    if (revents_ & (EPOLLIN | EPOLLPRI))
    {
        if (readCallback_)
        {
            readCallback_(receiveTime);
        }
    }

    // 4) 可写（EPOLLOUT）→ 写回调
    if (revents_ & EPOLLOUT)
    {
        if (writeCallback_)
        {
            writeCallback_();
        }
    }
}
