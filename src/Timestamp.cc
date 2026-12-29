// ============================================================================
// 文件：Timestamp.cc
// 作用：Timestamp 的实现 —— 取当前时间 + 格式化成可读字符串
// ============================================================================
#include "Timestamp.h"

#include <time.h>

Timestamp::~Timestamp() = default;

Timestamp::Timestamp()
{
    microSecondsSinceEpoch_ = 0;
}

Timestamp::Timestamp(int64_t microSecondsSinceEpoch)
    : microSecondsSinceEpoch_(microSecondsSinceEpoch)
{
}

// 取当前时间：time(NULL) 返回秒（time_t），再乘 1e6 换算成“微秒字段”。
// 【学习提示】这样写只能精确到秒（微秒部分永远是 000000）。
// muduo 原版用 gettimeofday(&tv, NULL) 拿 tv_sec + tv_usec，才是真正的微秒精度。
Timestamp Timestamp::now()
{
    return Timestamp(static_cast<int64_t>(time(NULL)) * 1000000);
}

// 把微秒数转成 "YYYY/MM/DD HH:MM:SS" 字符串
std::string Timestamp::toString() const
{
    char buf[128] = {0};
    // 先把“去掉微秒后的秒数”存入命名变量，再取地址传给 localtime（不能对临时值取地址）
    time_t seconds = microSecondsSinceEpoch_ / 1000000;
    // localtime 返回一个指向“静态区 struct tm”的指针（多线程同时调用会互相覆盖，
    // 生产代码应改用线程安全版本 localtime_r；这里为了简单先用 localtime）
    struct tm* tm = localtime(&seconds);
    snprintf(buf, 128, "%4d/%02d/%02d %02d:%02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1,
             tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    return buf;
}
