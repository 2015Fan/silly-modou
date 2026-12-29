// ============================================================================
// 文件：InetAddress.h
// 作用：封装 IPv4 的 socket 地址（内部就是一个 sockaddr_in 结构体）
//
// 【小白导读】
// 写 socket 代码时，bind / accept 都要传 sockaddr_in（family + 端口 + IP）。
// 直接操作它很啰嗦，而且端口要手动做字节序转换（网络字节序是大端）。
// InetAddress 就把“构造一个地址”和“打印地址”这两件常用的事包起来：
//   InetAddress addr(8888);              // 127.0.0.1:8888
//   InetAddress addr(8888, "0.0.0.0");   // 监听本机所有网卡
//   addr.toIpPort()                      // "127.0.0.1:8888"
//
// 记住两个字节序函数（名字很像，别记反）：
//   htons(host → network short)：主机序端口 → 网络序（放进 sockaddr_in.sin_port）
//   ntohs(network → host short)：网络序端口 → 主机序（打印出来给人看）
// ============================================================================
#pragma once

#include <netinet/in.h>

#include <string>

// 封装 socket 地址（IPv4）
class InetAddress
{
public:
    // 用端口 + IP 构造；默认 IP 是本机回环 127.0.0.1
    // 注意：端口参数是“主机字节序”，构造函数内部会 htons 成网络字节序
    explicit InetAddress(uint16_t port = 0, std::string ip = "127.0.0.1");

    // 用已经填好的 sockaddr_in 构造（accept 时内核返回的地址就是这种形式）
    explicit InetAddress(const sockaddr_in& addr) : addr_(addr)
    {
    }

    std::string toIp() const;      // 返回 "127.0.0.1" 这种点分十进制 IP
    std::string toIpPort() const;  // 返回 "127.0.0.1:8888" 这种 ip:port 形式
    uint16_t toPort() const;       // 返回主机字节序的端口号

    // 给底层 socket 系统调用用：拿 &addr_ 转成 sockaddr*
    const sockaddr_in* getSockAddr() const
    {
        return &addr_;
    }

    // accept() 返回对端地址后，用它把结果写进来
    void setSockAddr(const sockaddr_in& addr)
    {
        addr_ = addr;
    }

private:
    sockaddr_in addr_;  // 真正的 IPv4 地址结构体（sin_family / sin_port / sin_addr）
};
