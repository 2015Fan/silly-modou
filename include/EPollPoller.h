// ============================================================================
// 文件：EPollPoller.h
// 作用：Poller 的 epoll 实现 —— 整个网络库“等事件”的那块底层螺丝
//
// 【小白导读】
// epoll 的三板斧在这里都出现了：
//   epoll_create1()  创建一个 epoll 实例（得到一个 epollfd_）
//   epoll_ctl()      往实例里 加 / 改 / 删 一个 fd（updateChannel / removeChannel → update）
//   epoll_wait()     等事件（poll）
// 每次 epoll_wait 醒来，会把就绪的 epoll_event 数组转成 Channel* 列表（fillActiveChannels），
// 交给 EventLoop 去逐个 handleEvent()。
//
// 【index_ 三个状态的约定】（和 EPollPoller.cc 里的 kNew / kAdded / kDeleted 对应）
//   kNew(-1)     ：刚 new 出来的 Channel，还不在 epoll 里
//   kAdded(1)    ：已经在 epoll 里注册着
//   kDeleted(2)  ：曾经注册过、后来因为“不关心任何事件”被 EPOLL_CTL_DEL 了
// 背景知识：epoll 对同一个 fd 直接 ADD 会返回 EEXIST，所以必须先看 index_ 决定用 ADD 还是 MOD。
// ============================================================================
#pragma once

#include <sys/epoll.h>

#include <vector>

#include "Poller.h"

class EPollPoller : public Poller
{
public:
    EPollPoller(EventLoop* loop);  // 里面会调 epoll_create1
    ~EPollPoller() override;       // 析构时 close(epollfd_)

    Timestamp poll(int timeoutMs, ChannelList* activeChannels) override;
    void updateChannel(Channel* channel) override;
    void removeChannel(Channel* channel) override;

private:
    static const int kInitEventListSize = 16;  // epoll_wait 的事件数组初始大小（满了会翻倍）

    // 把 events_[0, numEvents) 里的就绪事件转成 Channel* 放进 activeChannels
    void fillActiveChannels(int numEvents, ChannelList* activeChannels) const;
    // 调用 epoll_ctl：operation = EPOLL_CTL_ADD / EPOLL_CTL_MOD / EPOLL_CTL_DEL
    void update(int operation, Channel* channel);

    using EventList = std::vector<struct epoll_event>;

    int epollfd_;       // epoll_create1() 返回的句柄
    EventList events_;  // epoll_wait 的“接球区”：内核把就绪事件写到这里
};
