// ============================================================================
// 文件：EPollPoller.cc
// 作用：EPollPoller 的实现 —— 把 epoll 的三个系统调用包成 Poller 接口
//
// 【建议阅读顺序】
//   1. updateChannel()：根据 Channel 的 index_（在不在 epoll 里 / 关心事件是否为空）
//      决定调 epoll_ctl 的 ADD、MOD 还是 DEL
//   2. poll()：epoll_wait 等事件 → fillActiveChannels() 把就绪事件翻译成 Channel*
//   3. update()：真正调用 epoll_ctl 的地方（把 fd 和 events 登记进/改出 epoll）
// ============================================================================
#include "EPollPoller.h"

#include <unistd.h>

#include <cstring>

#include "Channel.h"
#include "Logger.h"

namespace
{
// Channel::index_ 的三个取值（只在本文件内部用）：
const int kNew = -1;      // 还没加入 epoll
const int kAdded = 1;     // 已加入 epoll
const int kDeleted = 2;   // 之前加过，后来被 EPOLL_CTL_DEL 掉了
}  // namespace

// 构造：创建 epoll 实例。EPOLL_CLOEXEC：fork 出的子进程 exec 时自动关闭这个 fd
EPollPoller::EPollPoller(EventLoop* loop)
    : Poller(loop), epollfd_(::epoll_create1(EPOLL_CLOEXEC)), events_(kInitEventListSize)
{
    if (epollfd_ < 0)
    {
        LOG_FATAL("EPollPoller::EPollPoller");
    }
}

EPollPoller::~EPollPoller()
{
    ::close(epollfd_);
}

// 等事件：睡在 epoll_wait 上最多 timeoutMs 毫秒
// 返回本次 poll 的时间戳（EventLoop 会把它当 receiveTime 传给 Channel 的读回调）
Timestamp EPollPoller::poll(int timeoutMs, ChannelList* activeChannels)
{
    LOG_INFO("func=%s timeoutMs = %d", __FUNCTION__, timeoutMs);

    // epoll_wait 把就绪事件写进 events_ 数组，返回写了几条（numEvents）
    int numEvents =
        ::epoll_wait(epollfd_, &*events_.begin(), static_cast<int>(events_.size()), timeoutMs);

    int savedErrno = errno;         // 万一后面日志操作改了 errno，先存起来
    Timestamp now = Timestamp::now();

    if (numEvents > 0)
    {
        LOG_INFO("epoll_wait numEvents = %d", numEvents);
        // 把 events_[0..numEvents) 翻译成 Channel* 放进 activeChannels（供 EventLoop 分发）
        fillActiveChannels(numEvents, activeChannels);

        // 数组被塞满了：说明可能还有更多事件没取出来，下次把它扩大一倍
        if (static_cast<size_t>(numEvents) == events_.size())
        {
            events_.resize(events_.size() * 2);
        }
    }
    else if (numEvents == 0)
    {
        LOG_INFO("%s timeout! no events happened!", __FUNCTION__);
    }
    else
    {
        // 出错：EINTR（被信号打断）不算错，直接忽略；其他错误才打日志
        if (savedErrno != EINTR)
        {
            errno = savedErrno;
            LOG_ERROR("EPollPoller::poll()");
        }
    }
    {
        LOG_INFO("epoll_wait numEvents = %d", numEvents);
    }
    return now;
}

// 把 Channel 的“关心事件”变化同步到 epoll
// 核心就是维护 index_ 状态机：
//   不在 epoll（kNew / kDeleted）→ ADD（kNew 还要登记到 channels_ 表里）
//   已在 epoll（kAdded）→ 关心事件为空就 DEL 并标记 kDeleted；否则 MOD 修改事件集合
void EPollPoller::updateChannel(Channel* channel)
{
    const int index = channel->index();
    LOG_INFO("func=%s fd = %d events = %d index = %d", __FUNCTION__, channel->fd(),
             channel->events(), index);

    if (index == kNew || index == kDeleted)
    {
        if (index == kNew)
        {
            channels_[channel->fd()] = channel;  // fd → Channel 登记到表里
        }
        channel->set_index(kAdded);
        update(EPOLL_CTL_ADD, channel);  // 没在 epoll 里 → ADD
    }
    else
    {
        // index == kAdded：已经在 epoll 里
        if (channel->isNoneEvent())
        {
            // 不再关心任何事件 → 从 epoll 摘掉（但 map 里保留，下次还能直接 ADD）
            update(EPOLL_CTL_DEL, channel);
            channel->set_index(kDeleted);
        }
        else
        {
            // 只是修改关心的事件（比如 从 只读 变成 读+写）→ MOD
            update(EPOLL_CTL_MOD, channel);
        }
    }
}

// 彻底移除一个 Channel：从 map 删掉 + 如果还在 epoll 里就 DEL + index 回到 kNew
void EPollPoller::removeChannel(Channel* channel)
{
    int fd = channel->fd();
    channels_.erase(fd);

    LOG_INFO("func=%s => fd = %d", __FUNCTION__, fd);

    int index = channel->index();
    if (index == kAdded)
    {
        update(EPOLL_CTL_DEL, channel);
    }
    channel->set_index(kNew);
}

// 把 epoll_event 数组里前 numEvents 条就绪事件翻译成 Channel*
// 关键：epoll_event.data.ptr 在 update() 里存的就是 Channel*，这里直接强转回来
void EPollPoller::fillActiveChannels(int numEvents, ChannelList* activeChannels) const
{
    for (int i = 0; i < numEvents; ++i)
    {
        Channel* channel = static_cast<Channel*>(events_[i].data.ptr);
        channel->set_revents(events_[i].events);  // 记录“这次发生了哪些事件”
        activeChannels->push_back(channel);       // 放进活跃列表，等 EventLoop 分发
    }
}

// 真正调用 epoll_ctl 的地方
// EPOLL_CTL_ADD / EPOLL_CTL_MOD 失败是致命错误（FATAL 直接退出）；
// EPOLL_CTL_DEL 失败（比如 fd 已经关了）只打 ERROR，不终止进程
void EPollPoller::update(int operation, Channel* channel)
{
    epoll_event event;
    memset(&event, 0, sizeof event);

    int fd = channel->fd();

    event.events = channel->events();  // 关心的事件集合
    event.data.fd = fd;                // 备用：也可以从 fd 反查
    event.data.ptr = channel;          // 关键：把 Channel* 指针存进 epoll 事件里

    if (::epoll_ctl(epollfd_, operation, fd, &event) < 0)
    {
        if (operation == EPOLL_CTL_DEL)
        {
            LOG_ERROR("epoll_ctl op = %d fd = %d", operation, fd);
        }
        else
        {
            LOG_FATAL("epoll_ctl op = %d fd = %d", operation, fd);
        }
    }
}
