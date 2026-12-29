// ============================================================================
// 文件：Timestamp.h
// 作用：时间戳值类型 —— 内部用一个 64 位整数保存“自 1970-01-01 00:00:00 UTC 起的微秒数”
//
// 【小白导读】
// 为什么要自己包一个 Timestamp，而不是直接用 time_t？
//   - 统一单位：库内都用“微秒”这一个单位，比较和做加减更简单；
//   - 方便以后扩展：可以重载运算符、加单调时钟等（主项目里就有 operator<、addTime 等）。
// 当前这个学习版的 now() 只精确到秒（见 Timestamp.cc 的说明），
// 但字段本身就是微秒语义，以后换成 gettimeofday 就能获得真正的微秒精度。
// ============================================================================
#pragma once

#include <cstdint>
#include <string>

class Timestamp
{
public:
    Timestamp();   // 默认构造：0（相当于 1970 年）
    ~Timestamp();  // 值类型，析构无需做什么（= default）

    // 用“微秒数”直接构造（explicit 禁止隐式转换，避免误把整数当时间戳）
    explicit Timestamp(int64_t microSecondsSinceEpoch);

    // 返回当前墙上时钟时间
    static Timestamp now();

    // 格式化成 "YYYY/MM/DD HH:MM:SS" 字符串（日志里用）
    std::string toString() const;

private:
    int64_t microSecondsSinceEpoch_;  // 自 epoch 起的微秒数
};
