// ============================================================================
// 文件：Callbacks.h
// 作用：集中定义库对外 / 对内使用的回调函数类型（std::function 类型别名）
//
// 【小白导读】
// 网络库本身不关心“收到数据后业务要干什么”，它只负责在正确的时机调用
// 用户提前注册好的“函数”。这些函数就叫回调（callback）。
// 这里用 std::function 统一描述回调的“长相”（参数和返回值），
// 业务代码用 std::bind / lambda 把任意函数塞进去即可。
// 集中放在一个头文件里，是为了避免各个类互相 include 造成循环依赖。
// ============================================================================
#pragma once

#include <functional>
#include <memory>

class Buffer;
class EventLoop;
class TcpConnection;
class Timestamp;

// TcpConnection 的共享智能指针：连接的生命周期由 shared_ptr 管理
// （TcpServer 的 map、回调参数里都持有它；最后一个持有者释放时连接才析构）
using TcpConnectionPtr = std::shared_ptr<TcpConnection>;

// 连接建立 / 断开时调用（conn->connected() 为 true 表示建立，false 表示断开）
using ConnectionCallback = std::function<void(const TcpConnectionPtr&)>;

// TcpServer 内部使用：TcpConnection 关闭时通知 TcpServer 把自己从连接表里删掉
using CloseCallback = std::function<void(const TcpConnectionPtr&)>;

// 某次发送的数据全部写完（发送缓冲区清空）时调用
using WriteCompleteCallback = std::function<void(const TcpConnectionPtr&)>;

// 每个 subLoop 线程启动时调用一次（用来做线程级别的初始化）
using ThreadInitCallback = std::function<void(EventLoop*)>;

// 收到对端数据时调用：参数 = 哪条连接、数据在哪个 Buffer、收到的时间戳
using MessageCallback = std::function<void(const TcpConnectionPtr&, Buffer*, Timestamp)>;

// 发送缓冲区积压达到“高水位”阈值时调用：参数 = 哪条连接、当前积压字节数
using HighWaterMarkCallback = std::function<void(const TcpConnectionPtr&, size_t)>;
