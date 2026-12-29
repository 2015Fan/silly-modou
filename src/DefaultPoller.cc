// ============================================================================
// 文件：DefaultPoller.cc
// 作用：工厂函数 Poller::newDefaultPoller 的实现 —— 决定用哪种 IO 复用实现
//
// 目前只有 EPollPoller 一种实现；如果环境变量 MUDUO_USE_POLL 被设置，
// 这里直接返回 nullptr（学习版没实现 poll 版本，属于占位）。
// ============================================================================
#include "Poller.h"

#include <cstdlib>

#include "EPollPoller.h"
#include "EventLoop.h"

Poller* Poller::newDefaultPoller(EventLoop* loop)
{
    if (::getenv("MUDUO_USE_POLL"))
    {
        return nullptr;
    }
    else
    {
        return new EPollPoller(loop);
    }
}
