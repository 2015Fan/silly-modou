// ============================================================================
// 文件：Channel.h
// 作用：把 “一个 fd + 关心的事件 + 事件发生时的回调” 打包成一个对象
//
// 【小白导读】
// Reactor 模型里，epoll 只管告诉你“fd 3 可读了”，它并不知道该调用哪个函数。
// Channel 就是中间那层翻译：它登记 fd 3 关心 EPOLLIN，并挂上 readCallback_，
// 当 EventLoop 从 epoll 拿到“fd 3 可读”后，找到对应 Channel 调用 handleEvent()，
// handleEvent() 再根据具体事件去调 readCallback_ / writeCallback_ ...
//
// 【成员速记】
//   loop_    ：我属于哪个 EventLoop（所有操作都转给它做）
//   fd_      ：我包的是哪个 fd（不负责关闭，只是“借用”）
//   events_  ：我目前关心哪些事件（EPOLLIN / EPOLLOUT ...，由 enableXxx 修改）
//   revents_ ：Poller 返回的“这次真的发生了哪些事件”
//   index_   ：我在 epoll 里的状态，EPollPoller.cc 里约定 -1=未加入 1=已加入 2=已删除
//   tie_     ：weak_ptr，用来解决“Channel 还在，但它所属的 TcpConnection 已经没了”的问题
//   callbacks：读 / 写 / 关闭 / 出错 四个回调，由拥有者（如 TcpConnection）注册
//
// 【生命周期提醒（重要）】
// Channel 不拥有 fd，也不拥有“拥有它的那个对象”（比如 TcpConnection）。
// 所以它的析构函数是空的，从 epoll 里 remove 必须由拥有者显式调用 remove()。
// ============================================================================
#pragma once

#include <functional>
#include <memory>
#include <utility>

#include "Timestamp.h"
#include "noncopyable.h"

class EventLoop;

// 事件通道：把 fd、感兴趣的事件和回调打包，由 Poller 通知、EventLoop 分发
class Channel : noncopyable
{
public:
    using EventCallback = std::function<void()>;              // 无参回调（写 / 关闭 / 出错）
    using ReadEventCallback = std::function<void(Timestamp)>;  // 读回调带“收到数据的时间”

    Channel(EventLoop* loop, int fd);
    ~Channel();

    // 事件总入口：由 EventLoop 调用，内部再分发到各个具体回调
    void handleEvent(Timestamp receiveTime);

    // 四个回调的注册接口（用 std::move 把 std::function 搬进来，少一次拷贝）
    void setReadCallback(ReadEventCallback cb) { readCallback_ = std::move(cb); }
    void setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
    void setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }
    void setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }

    // 绑定“所属对象”的生命周期：传入一个 shared_ptr（通常是 TcpConnection 的 shared_from_this()）
    // 以后 handleEvent 会先 weak_ptr::lock() —— 锁不到说明对象已经析构，就不再回调
    void tie(const std::shared_ptr<void>& obj);

    int fd() const { return fd_; }
    int events() const { return events_; }                 // 当前关心的事件集合
    void set_revents(int revents) { revents_ = revents; }  // Poller 返回后写入“实际发生的事件”

    // 修改关心的事件集合，每次修改都会 update() 同步给 Poller（epoll_ctl）
    void enableReading() { events_ |= kReadEvent; update(); }
    void disableReading() { events_ &= ~kReadEvent; update(); }
    void enableWriting() { events_ |= kWriteEvent; update(); }
    void disableWriting() { events_ &= ~kWriteEvent; update(); }
    void disableAll() { events_ = kNoneEvent; update(); }  // 什么都不关心（会从 epoll 摘掉）

    bool isNoneEvent() const { return events_ == kNoneEvent; }
    bool isReading() const { return events_ & kReadEvent; }
    bool isWriting() const { return events_ & kWriteEvent; }

    // index_：EPollPoller 用它记“本 Channel 在 epoll 里的状态”（-1 新 / 1 已加 / 2 已删）
    int index() { return index_; }
    void set_index(int index) { index_ = index; }

    // one loop per thread：该 Channel 归属的 EventLoop
    EventLoop* ownerLoop() { return loop_; }

    // 从 Poller（epoll）里注销自己 —— 由拥有者显式调用，Channel 析构不会自动调
    void remove();

private:
    void update();  // 把 events_ 的变化同步给 EventLoop → Poller

    // 真正干活的函数：检查 revents_，分别调用 read / write / close / error 回调
    void handleEventWithGuard(Timestamp receiveTime);

    static const int kNoneEvent;   // 0：不关心任何事件
    static const int kReadEvent;   // EPOLLIN | EPOLLPRI：关心可读
    static const int kWriteEvent;  // EPOLLOUT：关心可写

    EventLoop* loop_;
    const int fd_;
    int events_;
    int revents_;
    int index_;
    std::weak_ptr<void> tie_;  // 观察“所属对象”是否还活着（不延长生命期）
    bool tied_;                // 是否调用过 tie()
    ReadEventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback closeCallback_;
    EventCallback errorCallback_;
};
