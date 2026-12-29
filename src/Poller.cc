// ============================================================================
// 文件：Poller.cc
// 作用：Poller 的公共实现（构造函数 + hasChannel）
// ============================================================================
#include "Poller.h"

#include "Channel.h"

Poller::Poller(EventLoop* loop)
    : ownerLoop_(loop)
{
}

// 判断某个 Channel 是否已经登记在本 Poller 的 fd→Channel 表里
// （防止同一个 fd 被两个 Channel 重复注册，muduo 原版里这里还会加 assert）
bool Poller::hasChannel(Channel* channel) const
{
    auto it = channels_.find(channel->fd());
    return it != channels_.end() && it->second == channel;
}
