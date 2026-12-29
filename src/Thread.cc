// ============================================================================
// 文件：Thread.cc
// 作用：Thread 的实现 —— std::thread 的封装 + 起跑信号量
//
// 【start() 里的信号量在干什么】
//   sem_init(&sem, 0, 0) → 计数为 0
//   新线程：先拿 tid_ = CurrentThread::tid()，再 sem_post(&sem)（计数 +1）
//   老线程：sem_wait(&sem) 一直等，直到计数变 1 才继续
// 这样能保证：start() 返回时，新线程已经真正跑起来，并且 tid_ 已经写好了。
// 如果没有这个同步，主线程马上读 tid_ 可能读到 0。
// ============================================================================
#include "Thread.h"

#include <semaphore.h>

#include "CurrentThread.h"

std::atomic_int Thread::numCreated_(0);  // 静态成员要在 .cc 里定义一次

Thread::Thread(ThreadFunc func, const std::string& name)
    : started_(false),
      func_(std::move(func)),
      joined_(false),
      tid_(0),
      thread_(nullptr),
      name_(name)
{
    setDefaultName();  // 没传名字就自动起名
}

Thread::~Thread()
{
    // 线程既启动了、又没 join 过 → 析构时让它 detach（自己跑自己的，不阻塞析构）
    // 如果 join 过，thread_ 已经结束，什么都不用做
    if (started_ && !joined_)
    {
        thread_->detach();
    }
}

void Thread::start()
{
    started_ = true;
    sem_t sem;
    sem_init(&sem, false, 0);  // 第二个参数 0：线程间共享；初值 0

    // 注意：lambda 用 [&] 捕获局部变量 sem 和 this。
    // sem_wait 会一直等到子线程 sem_post 之后才返回，所以 sem 的生命周期覆盖了子线程对它的使用。
    thread_ = std::shared_ptr<std::thread>(new std::thread([&]() {
        tid_ = CurrentThread::tid();  // 记录本线程 tid
        sem_post(&sem);               // 通知主线程：我启动好了
        func_();                      // 跑真正的线程函数（比如 EventLoopThread::threadFunc）
    }));

    sem_wait(&sem);     // 等子线程就绪
    sem_destroy(&sem);  // 用完销毁信号量
}

void Thread::join()
{
    joined_ = true;
    thread_->join();  // 阻塞直到子线程函数结束
}

void Thread::setDefaultName()
{
    int num = ++numCreated_;  // 先自增再取号：Thread1、Thread2 ...（从 1 开始）
    if (name_.empty())
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "Thread%d", num);
        name_ = buf;
    }
}
