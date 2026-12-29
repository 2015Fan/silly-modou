// ============================================================================
// 文件：InetAddress.cc
// 作用：InetAddress 的实现 —— 主机序 / 网络序转换、IP 字符串 <-> 二进制互转
// ============================================================================
#include "InetAddress.h"

#include <arpa/inet.h>
#include <strings.h>

#include <cstddef>
#include <cstdint>
#include <cstring>  // strlen、memset、memcpy 等
#include <string>

InetAddress::InetAddress(uint16_t port, std::string ip)
{
    bzero(&addr_, sizeof(addr_));  // 先把整个结构体清零，避免残留垃圾值
    addr_.sin_family = AF_INET;    // IPv4
    addr_.sin_port = htons(port);  // 主机序端口 → 网络序（大端）
    inet_pton(AF_INET, ip.c_str(), &addr_.sin_addr);  // "127.0.0.1" → 4 字节二进制 IP
}

std::string InetAddress::toIp() const
{
    char bufip[64] = {0};
    // inet_ntop：二进制 IP → 点分十进制字符串（IPv4 字符串最多 15 字符，64 足够）
    ::inet_ntop(AF_INET, &addr_.sin_addr, bufip, sizeof(bufip));
    return bufip;
}

std::string InetAddress::toIpPort() const
{
    char bufport[64] = {0};
    ::inet_ntop(AF_INET, &addr_.sin_addr, bufport, sizeof(bufport));
    size_t end = strlen(bufport);
    uint16_t port = ntohs(addr_.sin_port);  // 网络序 → 主机序
    sprintf(bufport + end, ":%u", port);     // 在 IP 字符串末尾追加 ":端口"
    return bufport;
}

uint16_t InetAddress::toPort() const
{
    return ntohs(addr_.sin_port);
}
