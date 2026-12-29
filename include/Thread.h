// ============================================================================
// 文件：Thread.h
// 作用：对 std::thread 的薄封装 —— 一个“可命名、可 join、能拿到 tid”的线程
//
// 【小白导读】
// 直接用 std::thread 也能开线程，但这个网络库还需要：
//   1. 给线程起名字（日志里一眼看出是哪个 subLoop 线程）；
//   2. 线程跑起来之后能拿到它的 tid（EventLoop 要记录“自己属于哪个线程”）；
//   3. 保证 start() 返回时，新线程已经启动并且 tid_ 已经填好。
// 所以 Thread 里用了一个信号量 sem 做“起跑同步”，详见 Thread.cc。
// ============================================================================
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>

#include "noncopyable.h"

class Thread : noncopyable
{
public:
    using ThreadFunc = std::function<void()>;  // 线程入口函数（无参无返回值）

    // 构造函数：传入线程函数和线程名；名字为空时自动起名 Thread0、Thread1 ...
    explicit Thread(ThreadFunc func, const std::string& name = std::string());
    ~Thread();

    void start();  // 启动线程
    void join();   // 等待线程结束（必须在 start 之后调用）

    bool started() const { return started_; }
    pid_t tid() const { return tid_; }  // 内核线程号（线程启动后才有值）
    const std::string& name() const { return name_; }

    static int numCreated() { return numCreated_; }  // 已创建的线程总数

private:
    void setDefaultName();  // 没给名字时自动生成 ThreadN

    bool started_;                       // 是否已经 start() 过
    ThreadFunc func_;                    // 线程要执行的函数
    bool joined_;                        // 是否已经 join() 过
    pid_t tid_;                          // 线程启动后记下的 tid
    static std::atomic_int numCreated_;  // 所有 Thread 对象共享的计数（用于自动命名）
    std::shared_ptr<std::thread> thread_;  // 底层线程对象（延迟到 start() 才创建，所以用指针）
    std::string name_;                   // 线程名
};
