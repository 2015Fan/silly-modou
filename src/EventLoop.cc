// ============================================================================
// 文件：EventLoop.cc
// 作用：EventLoop 的实现 —— Reactor 主循环、跨线程唤醒、任务队列
//
// 【一条建议的阅读顺序】
//   EventLoop() 构造 → loop() 主循环 → poll() 返回后 handleEvent → doPendingFunctors()
//   再回头看 runInLoop() / queueInLoop() / wakeup() 的跨线程配合
// ============================================================================
#include "EventLoop.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include "Channel.h"
#include "Logger.h"
#include "Poller.h"

// 防止一个线程创建多个 EventLoop（one loop per thread）：
// thread_local 每个线程各有一份，记录“这个线程当前的那个 EventLoop”。
thread_local EventLoop* t_loopInThisThread = nullptr;

// 默认 Poller 的 epoll_wait 超时时间（毫秒）：
// 即使没有任何事件，最多睡 10 秒也会醒一次（顺便执行 pendingFunctors_ 等）。
const int kPollTimeMs = 10000;

// 创建 eventfd（跨线程唤醒用的“闹钟”）：
//   EFD_NONBLOCK：非阻塞，读的时候没数据就返回 EAGAIN 而不是卡住
//   EFD_CLOEXEC ：fork 后 exec 时自动关闭，避免 fd 泄漏到子进程
int createEventfd()
{
    int evtfd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (evtfd < 0)
    {
        LOG_FATAL("Eventfd Error:%d \n", errno);
    }
    return evtfd;
}

EventLoop::EventLoop()
    : looping_(false),
      quit_(false),
      threadId_(CurrentThread::tid()),          // 记住“我是在哪个线程被创建的”
      poller_(Poller::newDefaultPoller(this)),  // 默认创建 EPollPoller
      wakeupFd_(createEventfd()),
      wakeupChannel_(new Channel(this, wakeupFd_)),
      callingPendingFunctors_(false)
{
    LOG_DEBUG("EventLoop created %p in thread %d \n", this, threadId_);
    // 一个线程只能有一个 EventLoop
    if (t_loopInThisThread)
    {
        LOG_FATAL("Another EventLoop %p exists in this thread %d \n", (void*)t_loopInThisThread,
                  threadId_);
    }
    else
    {
        t_loopInThisThread = this;
    }

    // wakeupChannel_ 只关心“可读”：别人往 eventfd 写数据后，epoll 就通知本 loop
    wakeupChannel_->setReadCallback(std::bind(&EventLoop::handleRead, this));
    wakeupChannel_->enableReading();  // 注册进 epoll（EPOLLIN）
}

EventLoop::~EventLoop()
{
    LOG_DEBUG("EventLoop %p of thread %d destructs in thread %d \n", this, threadId_,
              CurrentThread::tid());
    t_loopInThisThread = nullptr;   // 本线程可以再创建新的 EventLoop 了
    wakeupChannel_->disableAll();   // 从 epoll 摘掉
    wakeupChannel_->remove();
    ::close(wakeupFd_);             // 关掉 eventfd
}

// Reactor 主循环：EventLoop 的核心（必须在创建它的线程里调用！）
void EventLoop::loop()
{
    looping_ = true;
    quit_ = false;
    LOG_INFO("EventLoop %p start looping \n", (void*)this);

    while (!quit_)
    {
        activeChannels_.clear();

        // 1) 睡在 epoll_wait 上等事件（最多等 kPollTimeMs）；返回时 activeChannels_ 里是就绪 Channel
        pollReturnTime_ = poller_->poll(kPollTimeMs, &activeChannels_);

        // 2) 逐个分发事件：Channel 会根据 revents_ 去调读/写/关闭/错误回调
        for (Channel* channel : activeChannels_)
        {
            channel->handleEvent(pollReturnTime_);
        }

        // 3) 执行“别的线程投递进来”的任务（比如跨线程 send、跨线程删除连接等）
        doPendingFunctors();
    }
    LOG_INFO("EventLoop %p stop looping \n", (void*)this);
    looping_ = false;
}

// 请求退出 loop()：
// 如果是在其他线程调的，loop 线程可能正睡在 epoll_wait 里，要 wakeup() 把它叫醒
void EventLoop::quit()
{
    quit_ = true;
    if (!isInLoopThread())
    {
        wakeup();
    }
}

// 在 loop 线程里执行 cb：如果当前就在 loop 线程，直接执行；否则放到任务队列里等 loop 线程执行
void EventLoop::runInLoop(Functor cb)
{
    if (isInLoopThread())
    {
        cb();
    }
    else
    {
        queueInLoop(std::move(cb));
    }
}

// 把任务放入 pendingFunctors_ 队列（线程安全）
void EventLoop::queueInLoop(Functor cb)
{
    {
        // 加锁只保护 vector 的 push_back，出了大括号就解锁
        std::lock_guard<std::mutex> lock(mutex_);
        pendingFunctors_.emplace_back(std::move(cb));
    }

    // 什么时候需要 wakeup() 叫醒 loop 线程？
    //   1) 调用者不是 loop 线程：loop 线程可能正在 epoll_wait 上睡觉，不叫醒就不会执行新任务；
    //   2) 调用者就是 loop 线程，但正在执行 doPendingFunctors()：
    //      本轮的任务列表已经 swap 出去了，新加的任务要等下一轮；不叫醒的话下一轮 epoll_wait
    //      可能直接睡满 10 秒才回来，所以也要往 eventfd 写一下让它立刻返回。
    if (!isInLoopThread() || callingPendingFunctors_)
    {
        wakeup();
    }
}

// 往 eventfd 写 8 字节（uint64_t 的 1）→ wakeupFd_ 变可读 → epoll_wait 立刻返回
void EventLoop::wakeup()
{
    uint64_t one = 1;
    ssize_t n = ::write(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one))
    {
        LOG_ERROR("EventLoop::wakeup() writes %ld bytes instead of 8 \n", n);
    }
}

// 把 Channel 的加入/修改 转给 Poller（epoll_ctl）
void EventLoop::updateChannel(Channel* channel)
{
    poller_->updateChannel(channel);
}

// 把 Channel 的移除 转给 Poller
void EventLoop::removeChannel(Channel* channel)
{
    poller_->removeChannel(channel);
}

// wakeupChannel_ 的读回调：把 eventfd 里的 8 字节读走（不清空的话会一直可读）
void EventLoop::handleRead()
{
    uint64_t one = 1;
    ssize_t n = ::read(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one))
    {
        LOG_ERROR("EventLoop::handleRead() reads %ld bytes instead of 8 \n", n);
    }
}

// 执行 pendingFunctors_ 里的所有任务
void EventLoop::doPendingFunctors()
{
    std::vector<Functor> functors;
    callingPendingFunctors_ = true;  // 告诉别人：我正在执行任务队列

    {
        // swap 技巧：把队列里的任务“整锅端走”到局部变量 functors，
        // 加锁时间只有一次 swap（很短）；真正执行回调期间不持锁：
        //   - 其他线程可以继续往 pendingFunctors_ 里加任务（不会阻塞）
        //   - 回调里再调用 queueInLoop 也不会因为同一把锁死锁
        std::lock_guard<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }

    for (const Functor& functor : functors)
    {
        functor();
    }
    callingPendingFunctors_ = false;
}
