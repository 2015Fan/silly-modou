// ============================================================================
// 文件：EventLoopThread.cc
// 作用：EventLoopThread 的实现 —— 在子线程里创建并运行一个 EventLoop
// ============================================================================
#include "EventLoopThread.h"

EventLoopThread::EventLoopThread(const ThreadInitCallback& cb, const std::string& name)
    : loop_(nullptr),
      exiting_(false),
      // 注意初始化顺序要和成员声明一致：thread_ 在 mutex_/cond_/callback_ 前面。
      // 这里把线程入口绑成 threadFunc，线程名字传进去
      thread_(std::bind(&EventLoopThread::threadFunc, this), name),
      mutex_(),
      cond_(),
      callback_(cb)
{
}

EventLoopThread::~EventLoopThread()
{
    exiting_ = true;
    // 正常使用下，startLoop() 返回后 loop_ 一定非空：
    // 通知 loop 退出，然后 join 等子线程结束（子线程会走完 threadFunc 的收尾）
    if (loop_ != nullptr)
    {
        loop_->quit();
        thread_.join();
    }
}

// 启动线程，并阻塞等待子线程把 EventLoop 构造出来，返回它的指针
EventLoop* EventLoopThread::startLoop()
{
    thread_.start();  // 启动子线程（Thread::start 会等到 tid 就绪才返回）

    EventLoop* loop = nullptr;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // 等条件变量：直到子线程把 loop_ 赋值（并 notify）
        while (loop_ == nullptr)
        {
            cond_.wait(lock);  // 阻塞等待，醒来后再检查条件
        }
        loop = loop_;
    }
    return loop;
}

// 子线程的入口函数
void EventLoopThread::threadFunc()
{
    EventLoop loop;  // 在子线程栈上构造 EventLoop（生命周期 = 本线程函数）
    if (callback_)
    {
        callback_(&loop);  // 线程初始化回调（可为空）
    }
    {
        // 加锁把 loop 指针交给外面的 startLoop()，然后 notify 叫醒它
        std::lock_guard<std::mutex> lock(mutex_);
        loop_ = &loop;
        cond_.notify_one();
    }

    loop.loop();  // 进入事件循环（阻塞在这里，直到 quit()）

    // loop 退出后收尾：把 loop_ 置回空，表示“我的 loop 已经结束了”
    std::lock_guard<std::mutex> lock(mutex_);
    loop_ = nullptr;
}
