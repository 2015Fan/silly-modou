// ============================================================================
// 文件：tests/test_echo.cc
// 作用：最小可运行的 EchoServer 示例 —— 收到什么就原样返回什么（验证整个库的“总装”
//
// 【怎么跑】
//   1. 先编译：cmake -S . -B build && cmake --build build -j4
//   2. 运行服务端：./build/bin/test_echo      （监听 127.0.0.1:8888）
//   3. 另开一个终端：nc 127.0.0.1 8888
//      随便输入一行回车，服务端会把同样的内容发回来
//
// 【阅读重点：用户使用这个库的完整姿势】
//   定义回调 → 传给 server_ → setThreadNum → start() → loop.loop() 阻塞住
// ============================================================================
#include "TcpServer.h"
#include "EventLoop.h"
#include "InetAddress.h"
#include "Logger.h"

#include <functional>
#include <iostream>
#include <string>

class EchoServer
{
public:
    EchoServer(EventLoop *loop, const InetAddress &addr, const std::string &name)
        : loop_(loop), server_(loop, addr, name)
    {
        // 连接建立/断开回调
        server_.setConnectionCallback(
            std::bind(&EchoServer::onConnection, this, std::placeholders::_1));
        // 可读消息回调
        server_.setMessageCallback(
            std::bind(&EchoServer::onMessage, this, std::placeholders::_1,
                      std::placeholders::_2, std::placeholders::_3));
        // 0 表示单线程（所有连接都在主 loop）；>0 表示开启 subloop 线程池
        server_.setThreadNum(3);
    }

    void start() { server_.start(); }

private:
    // 连接建立 / 断开时被调用（在连接所属的 loop 线程里）
    void onConnection(const TcpConnectionPtr &conn)
    {
        if (conn->connected())
            LOG_INFO("有新的连接: %s", conn->peerAddress().toIpPort().c_str());
        else
            LOG_INFO("连接关闭: %s", conn->peerAddress().toIpPort().c_str());
    }

    // 收到对端数据时被调用（在连接所属的 loop 线程里）
    void onMessage(const TcpConnectionPtr &conn, Buffer *buf, Timestamp time)
    {
        std::string msg = buf->retrieveAllAsString();   // 取走缓冲区全部数据
        LOG_INFO("在 %s 收到 %zu 字节: %s", time.toString().c_str(), msg.size(), msg.c_str());
        conn->send(msg);                                // 原样回显
    }

    EventLoop *loop_;
    TcpServer server_;
};

int main()
{
    EventLoop loop;                   // 主线程的 EventLoop（mainLoop）
    InetAddress addr(8888);           // 监听 127.0.0.1:8888
    EchoServer server(&loop, addr, "EchoServer");
    server.start();                   // 启动：开始 listen；创建 3 个 subLoop 线程
    loop.loop();                      // 事件循环启动，阻塞在这里（直到 quit）
    return 0;
}
