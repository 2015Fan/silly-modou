// ============================================================================
// 文件：Logger.cc
// 作用：简易同步日志的实现 —— 单例 + 打到标准输出
// ============================================================================
#include "Logger.h"

#include <iostream>

#include "Timestamp.h"

// 单例：C++11 保证 static 局部变量只初始化一次，并且初始化过程线程安全（magic static）
Logger& Logger::instance()
{
    static Logger logger;
    return logger;
}

// 记录“本条日志的级别”（LOG_INFO 等宏在 log 之前会先调它）
void Logger::setLogLevel(int logLevel)
{
    logLevel_ = logLevel;
}

// 输出一条日志： [级别]时间 : 消息
// 例：[INFO]2026/12/27 21:18:53 : EventLoop start looping
void Logger::log(std::string msg)
{
    // 1) 先打级别前缀
    switch (logLevel_)
    {
    case INFO:
        std::cout << "[INFO]";
        break;
    case DEBUG:
        std::cout << "[DEBUG]";
        break;
    case ERROR:
        std::cout << "[ERROR]";
        break;
    case FATAL:
        std::cout << "[FATAL]";
        break;
    default:
        break;
    }

    // 2) 再打时间 + 消息
    std::cout << Timestamp::now().toString() << " : " << msg << std::endl;
}
