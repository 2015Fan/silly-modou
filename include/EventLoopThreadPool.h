// ============================================================================
// 文件：EventLoopThreadPool.h
// 作用：subLoop 线程池 —— 主从 Reactor 模型里“从 Reactor”那一组线程的管理器
//
// 【小白导读】
// 本库的并发模型是 “one loop per thread”：
//   - 1 个 mainLoop（主线程）负责 Acceptor 监听新连接；
//   - N 个 subLoop（N 个 EventLoopThread）各自跑一个 EventLoop，
//     每个新连接按 round-robin（轮询）分给其中一个 subLoop；
//   - 连接上的读写事件就全在它所属的那个 subLoop 线程里处理，不需要加锁。
//
// 本类就是创建并持有这 N 个 EventLoopThread，并保存它们的 EventLoop*：
//   threads_ ：拥有线程对象（unique_ptr）
//   loops_   ：每个线程里那个 EventLoop 的裸指针（对象本身由线程栈管理）
//   next_    ：轮询下标
//   numThreads_ == 0 时退化成单线程：getNextLoop() 永远返回 baseLoop_。
// ============================================================================
#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "EventLoop.h"
#include "EventLoopThread.h"
#include "noncopyable.h"

class EventLoopThreadPool : public noncopyable
{
public:
    using ThreadInitCallback = std::function<void(EventLoop*)>;

    // baseLoop 是主线程的 loop；nameArg 用来给子线程起名字（nameArg0、nameArg1 ...）
    EventLoopThreadPool(EventLoop* baseLoop, const std::string& nameArg);
    ~EventLoopThreadPool();

    // 设置 subLoop 线程个数（必须在 start() 之前调用）
    void setThreadNum(int numThreads)
    {
        numThreads_ = numThreads;
    }

    // 创建并启动所有 subLoop 线程；cb 会在每个线程的 EventLoop 里执行
    void start(const ThreadInitCallback& cb = ThreadInitCallback());

    // 取下一个 subLoop（轮询）；如果没有 subLoop 就返回 baseLoop_
    EventLoop* getNextLoop();

    // 返回所有 loop：没有 subLoop 时返回只含 baseLoop_ 的列表，否则返回 loops_
    std::vector<EventLoop*> getAllLoops();

    bool started() const
    {
        return started_;
    }
    const std::string& name() const
    {
        return name_;
    }

private:
    EventLoop* baseLoop_;   // 主 EventLoop（不归本类拥有）
    std::string name_;      // 线程池名字前缀
    bool started_;          // 是否已经 start()
    int numThreads_;        // subLoop 线程数
    int next_;              // 轮询下标
    std::vector<std::unique_ptr<EventLoopThread>> threads_;  // 拥有所有子线程
    std::vector<EventLoop*> loops_;                          // 子线程里 EventLoop 的指针
};
