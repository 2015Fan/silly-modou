// ============================================================================
// 文件：Buffer.cc
// 作用：Buffer 的两个“和 fd 打交道”的读写函数实现
// ============================================================================
#include "Buffer.h"

#include <errno.h>
#include <sys/uio.h>
#include <unistd.h>

// 从 fd 读数据到 Buffer（一次系统调用搞定）
//
// 【readv 是干什么的】
// readv 可以“一次读，写到多个内存块”：vec[0] 写 Buffer 的可写区，
// vec[1] 写栈上的临时数组 extrabuf（64KB）。
// 这样做的好处：即使 Buffer 只剩 10 字节空间，也能在这一次 readv 里
// 把内核读缓冲区里的数据尽量都吸出来，不会因为剩得少就“少读一点、下次再读”。
//
// 返回：>0 读到的总字节数；0 对端关闭；<0 出错（errno 写进 *saveErrno）
ssize_t Buffer::readFd(int fd, int* saveErrno)
{
    char extrabuf[65536] = {0};  // 栈上临时接球区：64KB（可写区不够时的兜底）

    struct iovec vec[2];
    const size_t writable = writableBytes();
    vec[0].iov_base = begin() + writerIndex_;  // 第一块：Buffer 的可写区
    vec[0].iov_len = writable;
    vec[1].iov_base = extrabuf;  // 第二块：栈上临时区
    vec[1].iov_len = sizeof(extrabuf);

    // 可写区比 64KB 还大时就没必要用第二块了，只传 1 个 iovec
    const int iovcnt = (writable < sizeof(extrabuf)) ? 2 : 1;
    const ssize_t n = ::readv(fd, vec, iovcnt);

    if (n < 0)
    {
        *saveErrno = errno;  // 把错误码带回去给调用方判断（比如 EAGAIN）
    }
    else if (static_cast<size_t>(n) <= writable)
    {
        writerIndex_ += n;  // 数据全在 Buffer 的可写区里，直接移动写下标
    }
    else
    {
        // Buffer 的可写区被填满了，多出来的在 extrabuf 里
        writerIndex_ = buffer_.size();   // 先标记可写区已满
        append(extrabuf, n - writable);  // 再把多出来的部分 append 进来（会自动扩容/挪动）
    }
    return n;
}

// 把 Buffer 的可读数据写到 fd
// 返回：>0 实际写出的字节数（可能少于 readableBytes，剩下的下次再写）；<0 出错
ssize_t Buffer::writeFd(int fd, int* saveErrno)
{
    ssize_t n = ::write(fd, peek(), readableBytes());
    if (n < 0)
    {
        *saveErrno = errno;
    }
    return n;
}
