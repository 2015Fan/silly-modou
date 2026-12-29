// ============================================================================
// 文件：Logger.h
// 作用：最简易的同步日志（printf 风格宏），输出格式：[级别] 时间 : 消息
//
// 【小白导读】
// 这不是 muduo 原版那套 LogStream/LogFile/AsyncLogging 日志系统，而是一个
// “能打印就行”的教学版：
//   - 单例 Logger（instance() 里 static 局部变量，C++11 保证线程安全初始化）；
//   - 四个宏 LOG_INFO / LOG_ERROR / LOG_FATAL / LOG_DEBUG：
//       1) 拿单例、设置级别；2) 用 snprintf 把 printf 风格的参数格式化成 char buf[1024]；
//       3) 调 logger.log(buf) 输出到 std::cout；
//   - LOG_FATAL 打完日志直接 exit(-1)（严重错误，直接终止进程）；
//   - LOG_DEBUG 默认被关掉（编译为空），定义 MODEDEBUG 宏才生效。
//
// 【注意】
//   - 宏里使用 (...) 纯可变参数写法（C++11 下也合法），所以 LOG_ERROR("xx") 这种
//     不带格式化参数的调用不会报警告；
//   - 同步写 std::cout、没有锁，高并发多线程场景下输出会交错（学习版简化，别用于生产）。
// ============================================================================
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>

#include "noncopyable.h"

// ---------------------------------------------------------------------------
// LOG_INFO / LOG_ERROR / LOG_FATAL：可变参数宏（__VA_ARGS__ 是全部参数）
// do { ... } while (0) 是宏的经典写法：让宏展开后像一条普通语句，
// 放在 if/else 里不会因为少了花括号而出错。
// ---------------------------------------------------------------------------
#define LOG_INFO(...)                            \
    do                                           \
    {                                            \
        Logger& logger = Logger::instance();     \
        logger.setLogLevel(INFO);                \
        char buf[1024] = {0};                    \
        snprintf(buf, sizeof(buf), __VA_ARGS__); \
        logger.log(buf);                         \
    } while (0)

#define LOG_ERROR(...)                           \
    do                                           \
    {                                            \
        Logger& logger = Logger::instance();     \
        logger.setLogLevel(ERROR);               \
        char buf[1024] = {0};                    \
        snprintf(buf, sizeof(buf), __VA_ARGS__); \
        logger.log(buf);                         \
    } while (0)

#define LOG_FATAL(...)                           \
    do                                           \
    {                                            \
        Logger& logger = Logger::instance();     \
        logger.setLogLevel(FATAL);               \
        char buf[1024] = {0};                    \
        snprintf(buf, sizeof(buf), __VA_ARGS__); \
        logger.log(buf);                         \
        exit(-1);                                \
    } while (0)

// 默认不编译 DEBUG 日志；编译时加 -DMODEDEBUG 才会生效
#ifdef MODEDEBUG
#define LOG_DEBUG(...)                           \
    do                                           \
    {                                            \
        Logger& logger = Logger::instance();     \
        logger.setLogLevel(DEBUG);               \
        char buf[1024] = {0};                    \
        snprintf(buf, sizeof(buf), __VA_ARGS__); \
        logger.log(buf);                         \
    } while (0)
#else
#define LOG_DEBUG(...)
#endif

// 日志级别（宏里 setLogLevel 时用的就是这几个枚举值）
enum LogLevel
{
    INFO = 0,
    DEBUG = 1,
    ERROR = 2,
    FATAL = 3,
};

// 日志单例（简易同步版）
class Logger : noncopyable
{
public:
    static Logger& instance();          // 全局唯一实例
    void setLogLevel(int logLevel);     // 设置本条日志的级别
    void log(std::string msg);          // 真正输出：先打 [级别]，再打时间 : msg

private:
    Logger() {}   // 构造函数私有：外面只能通过 instance() 拿单例
    int logLevel_;  // 注意：没在构造函数里初始化，靠宏里先 setLogLevel 再 log 使用
};
