// ============================================================================
// 文件：CurrentThread.h
// 作用：获取“当前线程”的线程号（tid），并做了一次线程局部缓存
//
// 【小白导读】
// 后面 EventLoop 要判断“我现在是不是在 loop 所在的那个线程里”，
// 靠的就是比较 CurrentThread::tid() 和 EventLoop 创建时记下的 threadId_。
// 每次调用系统调用拿 tid 有开销，所以每个线程第一次用的时候取一次，
// 缓存在 __thread（GCC 的线程局部存储：每个线程各有一份）变量里。
//
// 小知识：getpid() 拿到的是进程号，pthread_self() 拿到的是用户态线程库的编号，
// 而 Linux 内核调度的线程号要靠 syscall(SYS_gettid) 拿，它才是 /proc 里那个 tid。
// ============================================================================
#pragma once

#include <sys/syscall.h>  // SYS_gettid：syscall 的编号
#include <unistd.h>

namespace CurrentThread
{
    // 每个线程独立一份的缓存：0 表示还没取过
    extern __thread int t_cachedTid;

    // 调用 ::syscall(SYS_gettid) 把当前线程的 tid 填进 t_cachedTid
    void cacheTid();

    // 取当前线程 tid：没缓存过就先缓存
    inline int tid()
    {
        // __builtin_expect(表达式, 0) 告诉编译器“它大概率是 0（几乎总是已缓存）”，
        // 让编译器把“走缓存”的分支排成顺序执行，属于性能优化小技巧。
        if (__builtin_expect(t_cachedTid == 0, 0))
        {
            cacheTid();
        }
        return t_cachedTid;
    }
}  // namespace CurrentThread
