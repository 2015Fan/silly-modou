// ============================================================================
// 文件：Poller.h
// 作用：IO 多路复用的抽象基类（接口），EventLoop 只认识 Poller，不认识 epoll
//
// 【小白导读】
// 把 epoll 抽象成 Poller 有两个好处：
//   1. EventLoop 的代码只依赖接口（poll / updateChannel / removeChannel），
//      以后想换成 poll/select 实现，只要再写一个子类，EventLoop 一行不用改；
//   2. 职责清晰：Poller 只干“等事件 + 维护 fd→Channel 的表”，
//      事件分发交给 EventLoop 和 Channel。
// 目前唯一的实现是 EPollPoller（见 EPollPoller.h），由 newDefaultPoller() 创建。
// ============================================================================
#pragma once

#include <unordered_map>
#include <vector>

#include "Timestamp.h"
#include "noncopyable.h"

class Channel;
class EventLoop;

// IO 复用抽象基类：EventLoop 只依赖它，由子类提供 epoll 等具体实现
class Poller : noncopyable
{
public:
    using ChannelList = std::vector<Channel*>;  // 活跃 Channel 列表

    Poller(EventLoop* loop);
    virtual ~Poller() = default;

    // 等事件，最多等 timeoutMs 毫秒；把就绪的 Channel 追加到 activeChannels；返回本次 poll 的时间
    virtual Timestamp poll(int timeoutMs, ChannelList* activeChannels) = 0;
    // 新增或修改某个 Channel 关心的事件（对应 epoll_ctl ADD / MOD / DEL）
    virtual void updateChannel(Channel* channel) = 0;
    // 从 Poller 中彻底移除某个 Channel
    virtual void removeChannel(Channel* channel) = 0;

    // 该 Channel 是否已经登记在自己的表里
    bool hasChannel(Channel* channel) const;

    // 工厂方法：创建默认的 Poller 实现（当前返回 new EPollPoller(loop)）
    static Poller* newDefaultPoller(EventLoop* loop);

protected:
    // key: sockfd, value: 该 fd 对应的 Channel
    using ChannelMap = std::unordered_map<int, Channel*>;
    ChannelMap channels_;  // fd → Channel* 的映射表（EPollPoller 里增删它）

private:
    EventLoop* ownerLoop_;  // 属于哪个 EventLoop
};
