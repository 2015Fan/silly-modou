// ============================================================================
// 文件：CurrentThread.cc
// 作用：CurrentThread 命名空间的实现 —— 线程局部缓存 tid
// ============================================================================
#include "CurrentThread.h"

namespace CurrentThread
{
    // __thread：GCC 的线程局部存储，每个线程都有一份独立的 t_cachedTid，
    // 初值 0 表示“这个线程还没取过 tid”。
    __thread int t_cachedTid = 0;

    void cacheTid()
    {
        if (t_cachedTid == 0)
        {
            // SYS_gettid：Linux 内核给每个线程分配的全局 tid（和 ps -L 里看到的一致）
            // 用 syscall 直接调，拿到的是内核视角的线程号，日志/调试时最可靠。
            t_cachedTid = static_cast<int>(::syscall(SYS_gettid));
        }
    }
}  // namespace CurrentThread
