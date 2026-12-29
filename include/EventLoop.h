// ============================================================================
// 文件：EventLoop.h
// 作用：事件循环（Reactor 的心脏）—— “one loop per thread” 里的那个 loop
//
// 【小白导读】
// 整个网络库的主循环长这样（看 EventLoop::loop()）：
//
//   while (!quit_) {
//       poller_->poll(超时时间)    // 1. 睡在 epoll_wait 上等事件
//       遍历 activeChannels_       // 2. 每个就绪的 Channel 调 handleEvent() → 业务回调
//       doPendingFunctors()        // 3. 把别的线程塞进来的任务也执行掉
//   }
//
// 【为什么要 wakeupFd_（eventfd）】
// 假设 subLoop 线程正睡在 epoll_wait 里，mainLoop 线程想让它执行一段回调
// （queueInLoop / runInLoop）。如果什么都不做，它可能要睡满 10 秒超时才会醒。
// 于是：往 eventfd 写 8 个字节 → eventfd 变可读 → epoll_wait 立刻返回 →
// loop 线程处理完事件后执行 pendingFunctors_。wakeupFd_ 就是“闹钟按钮”。
//
// 【为什么要 pendingFunctors_ + mutex_】
// 这个队列会被多个线程同时访问（其他线程 queueInLoop 塞任务，loop 线程取任务），
// 所以用 vector + mutex 保护；doPendingFunctors() 里用 swap 把队列“整锅端走”，
// 只在加锁期间交换，真正执行回调时不持锁，避免死锁和长时间占锁。
//
// 【成员速记】
//   looping_ / quit_        ：运行状态和退出标志（std::atomic 保证多线程可见）
//   threadId_               ：创建我的线程 tid —— 用来判断“当前线程是不是 loop 线程”
//   pollReturnTime_         ：最近一次 poll 返回的时间，会作为 receiveTime 传给读回调
//   poller_                 ：epoll 封装（Poller 抽象）
//   wakeupFd_ / wakeupChannel_：跨线程唤醒用的 eventfd 和它的 Channel
//   activeChannels_         ：每次 poll 返回的就绪 Channel 列表
//   callingPendingFunctors_ ：是否正在执行 pendingFunctors_（决定 queueInLoop 要不要 wakeup）
//   pendingFunctors_ / mutex_：跨线程任务队列和它的锁
// ============================================================================
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "CurrentThread.h"
#include "Timestamp.h"
#include "noncopyable.h"

class Channel;
class Poller;

class EventLoop : noncopyable
{
public:
    EventLoop();
    ~EventLoop();

    using Functor = std::function<void()>;  // 投递到 loop 里执行的任务类型

    void loop();  // 进入事件循环（阻塞，直到 quit()）
    void quit();  // 请求退出循环（可在其他线程调用）

    Timestamp pollReturnTime() const { return pollReturnTime_; }

    // 在 loop 所在线程就立即执行；否则入队并唤醒 loop 线程
    void runInLoop(Functor cb);
    // 无论当前在哪个线程，都先放入 pendingFunctors_ 队列，等 loop 线程本轮 poll 完再执行
    void queueInLoop(Functor cb);

    // 通过 wakeupFd_ 唤醒阻塞在 epoll_wait 的 loop 线程
    void wakeup();

    // 这两个是 EventLoop 对 Poller 的转发：上层（Channel）只认识 EventLoop
    void updateChannel(Channel* channel);
    void removeChannel(Channel* channel);

    bool hasChannel(Channel* channel);

    // 当前线程是不是“我”所在的线程（one loop per thread 的关键判断）
    bool isInLoopThread() const { return threadId_ == CurrentThread::tid(); }

private:
    void handleRead();          // wakeupFd_ 可读时的回调：把 eventfd 里的 8 字节读掉
    void doPendingFunctors();   // 取出并执行 pendingFunctors_ 里的任务

    std::atomic_bool looping_;  // 是否正在 loop() 中
    std::atomic_bool quit_;     // 是否要退出 loop()

    const pid_t threadId_;      // 创建本 EventLoop 的线程 tid

    Timestamp pollReturnTime_;
    std::unique_ptr<Poller> poller_;

    int wakeupFd_;                         // eventfd 的 fd
    std::unique_ptr<Channel> wakeupChannel_;  // 包着 wakeupFd_ 的 Channel（只关心可读）

    std::vector<Channel*> activeChannels_;  // poll 返回的就绪 Channel 列表

    std::atomic_bool callingPendingFunctors_;  // 是否正在执行 pendingFunctors_
    std::vector<Functor> pendingFunctors_;     // 其他线程投递进来的任务
    std::mutex mutex_;                         // 保护 pendingFunctors_
};
