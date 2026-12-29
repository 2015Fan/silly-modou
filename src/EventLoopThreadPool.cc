// ============================================================================
// 文件：EventLoopThreadPool.cc
// 作用：EventLoopThreadPool 的实现 —— 创建 N 个 subLoop 线程并轮询分配连接
// ============================================================================
#include "EventLoopThreadPool.h"

EventLoopThreadPool::EventLoopThreadPool(EventLoop* baseLoop, const std::string& nameArg)
    : baseLoop_(baseLoop),
      name_(nameArg),
      started_(false),
      numThreads_(0),
      next_(0)
{
}

EventLoopThreadPool::~EventLoopThreadPool()
{
    // 空析构即可：threads_ 是 vector<unique_ptr<EventLoopThread>>，
    // 析构时会自动删除每个 EventLoopThread → 它自己的析构会 quit + join 每个子线程
}

// 启动线程池：创建 numThreads_ 个 EventLoopThread，并取回它们的 EventLoop*
void EventLoopThreadPool::start(const ThreadInitCallback& cb)
{
    started_ = true;

    for (int i = 0; i < numThreads_; ++i)
    {
        // 线程名：name_ + 序号，比如 EchoServer0、EchoServer1 ...
        const std::string threadName = name_ + std::to_string(i);
        EventLoopThread* t = new EventLoopThread(cb, threadName);
        threads_.push_back(std::unique_ptr<EventLoopThread>(t));
        // startLoop() 会阻塞到该线程里的 EventLoop 构造完成，返回指向它的指针
        loops_.push_back(t->startLoop());
    }

    // 一个 subLoop 都不开（单线程模式）：初始化回调就直接对 baseLoop_ 调用一次
    if (numThreads_ == 0 && cb)
    {
        cb(baseLoop_);
    }
}

// 取下一个 subLoop（轮询负载均衡）：
//   - 没开线程池（loops_ 为空）→ 返回主 loop baseLoop_
//   - 否则按下标 next_ 依次返回，到尾了再绕回 0
EventLoop* EventLoopThreadPool::getNextLoop()
{
    EventLoop* loop = baseLoop_;
    if (!loops_.empty())
    {
        loop = loops_[next_];
        ++next_;
        if (static_cast<size_t>(next_) >= loops_.size())
        {
            next_ = 0;
        }
    }
    return loop;
}

// 返回所有 loop：没开线程池时返回“只含 baseLoop_ 的单元素列表”
std::vector<EventLoop*> EventLoopThreadPool::getAllLoops()
{
    if (loops_.empty())
    {
        return std::vector<EventLoop*>(1, baseLoop_);
    }
    else
    {
        return loops_;
    }
}
