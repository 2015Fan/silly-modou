// ============================================================================
// 文件：EventLoopThread.h
// 作用：“一个自带 EventLoop 的后台线程” —— 线程池里的每个 subLoop 线程就是它
//
// 【小白导读】
// 用法：
//   EventLoopThread t;
//   EventLoop* loop = t.startLoop();   // 阻塞到线程把 EventLoop 造好，再把指针返回给你
//
// 线程内部（threadFunc）：
//   在栈上构造 EventLoop（它的生命周期 = 线程函数的生命周期）→ 执行初始化回调 cb →
//   加锁告诉外面“loop_ 在这里”并 notify → 进入 loop.loop() 死循环 → 退出后 loop_=nullptr
//
// 为什么要 cond_ + mutex_：主线程必须等子线程把 EventLoop 构造完才能拿指针，
// 属于典型的“生产者（子线程）通知消费者（主线程）”同步。
// ============================================================================
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "EventLoop.h"
#include "Thread.h"
#include "noncopyable.h"

class EventLoopThread : public noncopyable
{
public:
    using ThreadInitCallback = std::function<void(EventLoop*)>;  // 线程启动时的初始化回调

    // cb 会在新线程里、EventLoop 构造完之后被调用（可为空）
    EventLoopThread(const ThreadInitCallback& cb = ThreadInitCallback(),
                    const std::string& name = std::string());
    ~EventLoopThread();  // 退出 loop 并 join 线程

    // 启动线程，并等待线程里的 EventLoop 构造完成，返回它的指针
    EventLoop* startLoop();

private:
    void threadFunc();  // 线程入口：造 EventLoop → 通知主线程 → 跑 loop.loop()

    EventLoop* loop_;            // 线程里那个 EventLoop 的地址（线程退出后置回 nullptr）
    bool exiting_;               // 是否要退出
    Thread thread_;              // 底层线程封装
    std::mutex mutex_;           // 配合 cond_ 保护 loop_ 的可见性
    std::condition_variable cond_;  // 等 loop_ 被赋值
    ThreadInitCallback callback_;   // 初始化回调
};
