// ============================================================================
// 文件：noncopyable.h
// 作用：禁止拷贝的基类 —— 网络库里的“不可复制”约定
//
// 【小白导读】
// 网络库里的很多对象（EventLoop、Channel、TcpConnection、TcpServer ...）
// 都和“某个线程 / 某个 fd / 某个回调”绑定在一起：
//   - EventLoop 只能属于一个线程；
//   - Channel 只代表一个 fd 的注册信息；
//   - TcpConnection 由 shared_ptr 管理生命周期。
// 如果允许它们被拷贝，就会出现两个对象操作同一个 fd、同一份状态的问题
// （例如析构两次、close 两次、回调地址错乱）。
// 所以约定：这些类都私有继承 noncopyable，让编译器在编译期就禁止拷贝。
//
// 【怎么用】
//   class Foo : noncopyable { ... };   // 之后写 Foo b = a; 会编译报错
//
// 【原理】
// C++11 的 = delete 把拷贝构造和拷贝赋值“删除掉”，任何拷贝都会编译失败；
// 构造和析构是 protected，意味着 noncopyable 自己不能被单独实例化，
// 只允许派生类在构造 / 析构时调用它。
// ============================================================================
#pragma once

class noncopyable
{
public:
    // 删除拷贝构造与拷贝赋值：禁止“按值复制”和“赋值”
    noncopyable(const noncopyable&) = delete;
    noncopyable& operator=(const noncopyable&) = delete;

protected:
    // 只给派生类使用：派生类构造 / 析构时会自动调用
    noncopyable() = default;
    ~noncopyable() = default;
};
