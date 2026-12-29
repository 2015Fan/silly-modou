// ============================================================================
// 文件：Buffer.h
// 作用：网络库的收发缓冲区（muduo 风格 Buffer 的精简学习版）
//
// 【小白导读】
// 一次 read() 不一定读到完整的一条消息（TCP 是字节流），所以必须先把读到的
// 字节存起来，让业务层自己判断“够不够一条完整消息”。同理，一次 write()
// 也可能因为内核发送缓冲区满了而只写出去一部分，剩下的也要先存起来，
// 等 fd 可写（EPOLLOUT）时再继续发。这两件事都靠 Buffer。
//
// 【内存布局（非常重要，理解了这张图 Buffer 就懂一半）】
//
//   +---+------------------+-------------------+-----------------+
//   |   |  prependable     |   readable        |   writable      |
//   |   |  可前插区         |  可读区（待处理）  |   可写区         |
//   +---+------------------+-------------------+-----------------+
//   0   readerIndex_        readerIndex_ ..     writerIndex_ ..  buffer_.size()
//    ^                       writerIndex_                         ^
//    |                         ^                                  |
//    kCheapPrepend(8)          |  peek() 从这里读                 | beginWrite() 从这里写
//
//   - readerIndex_：下一个要读出去的位置；它前面的 [0, readerIndex_) 是“已读过的空闲区”，
//     可以借给协议头做“前插”（prepend），所以叫 prependable。
//   - writerIndex_：下一个要写进来的位置。
//   - readableBytes() = writerIndex_ - readerIndex_（还欠业务层处理的数据量）
//   - writableBytes() = buffer_.size() - writerIndex_（还能直接追加多少）
//
// 【为什么读数据用 readFd（readv）而不是 read】
// readFd 一次系统调用可以同时往“Buffer 的可写区”和“栈上的 extrabuf”两处写：
// 当 Buffer 只剩一点空间时，多出来的数据先落到 extrabuf，再 append 进来，
// 避免“读一半、扩容、再读一次”的麻烦。详见 Buffer.cc。
// ============================================================================
#pragma once

#include <algorithm>
#include <string>
#include <vector>

class Buffer
{
public:
    static const size_t kCheapPrepend = 8;    // 头部默认预留 8 字节（够塞常见的小协议头）
    static const size_t kInitialSize = 1024;  // 初始可写大小 1KB

    // 构造：除了 initialSize 字节可用空间外，再多留 kCheapPrepend 字节给前插区
    explicit Buffer(size_t initialSize = kInitialSize)
        : buffer_(kCheapPrepend + initialSize),
          readerIndex_(kCheapPrepend),
          writerIndex_(kCheapPrepend)
    {
    }

    // 可读字节数
    size_t readableBytes() const
    {
        return writerIndex_ - readerIndex_;
    }

    // 还能直接写入的字节数
    size_t writableBytes() const
    {
        return buffer_.size() - writerIndex_;
    }

    // 读指针前面还有多少空闲字节（可用来前插）
    size_t prependableBytes() const
    {
        return readerIndex_;
    }

    // 可读数据的起始地址（配合 peek + readableBytes 读取）
    const char* peek() const
    {
        return begin() + readerIndex_;
    }

    // 从可读区“消费掉” len 字节（移动读下标即可，不真的删内存）
    void retrieve(size_t len)
    {
        if (len < readableBytes())
        {
            readerIndex_ += len;  // 只读走了一部分
        }
        else
        {
            retrieveAll();  // 读走的不小于可读量：全部复位
        }
    }

    // 全部读走：两个下标都回到 kCheapPrepend（重置到初始状态）
    void retrieveAll()
    {
        readerIndex_ = kCheapPrepend;
        writerIndex_ = kCheapPrepend;
    }

    // 把可读区全部取成 std::string（业务层最常用）
    std::string retrieveAllAsString()
    {
        return retrieveAsString(readableBytes());
    }

    // 把可读区前 len 字节取成 std::string 并消费掉
    std::string retrieveAsString(size_t len)
    {
        std::string result(peek(), len);
        retrieve(len);
        return result;
    }

    // 保证后面还能写进 len 字节（不够就让 makeSpace 扩容 / 挪数据）
    void ensureWritableBytes(size_t len)
    {
        if (len > writableBytes())
        {
            makeSpace(len);
        }
    }

    // 追加数据：先确保空间足够，再拷贝，最后把写下标往后移
    void append(const char* data, size_t len)
    {
        ensureWritableBytes(len);
        std::copy(data, data + len, beginWrite());
        writerIndex_ += len;
    }

    // 可写区起始地址（给 readFd 的 readv 用）
    char* beginWrite()
    {
        return begin() + writerIndex_;
    }
    const char* beginWrite() const
    {
        return begin() + writerIndex_;
    }

    // 从 fd 读数据到 Buffer 里（实现在 Buffer.cc，用 readv 做到“一次系统调用”）
    // 返回值和 read 一样：>0 读到的字节数；0 对端关闭；<0 出错（错误码写进 saveErrno）
    ssize_t readFd(int fd, int* saveErrno);

    // 把 Buffer 的可读数据写到 fd 里（写不完的由上层留着下次再写）
    ssize_t writeFd(int fd, int* saveErrno);

private:
    // 取 vector 首地址（空 vector 时 &*begin() 是未定义行为，本类 buffer_ 永远非空）
    char* begin()
    {
        return &*buffer_.begin();
    }
    const char* begin() const
    {
        return &*buffer_.begin();
    }

    // 空间不够时整理 / 扩容：
    //   情况 1：前面的 prependable 空闲区 + 尾部 writable 区 加起来都不够放 len
    //           → 直接扩容到 writerIndex_ + len（只增不减，避免反复分配）
    //   情况 2：够放 → 把可读数据整体搬到 kCheapPrepend 处（“挪一次”，回收前面的空洞）
    void makeSpace(size_t len)
    {
        if (writableBytes() + prependableBytes() < len + kCheapPrepend)
        {
            buffer_.resize(writerIndex_ + len);
        }
        else
        {
            size_t readable = readableBytes();
            // 目标地址小于等于源地址，std::copy 从左到右拷贝不会覆盖还没读的数据
            std::copy(begin() + readerIndex_, begin() + writerIndex_, begin() + kCheapPrepend);
            readerIndex_ = kCheapPrepend;
            writerIndex_ = readerIndex_ + readable;
        }
    }

    std::vector<char> buffer_;  // 真正存字节的连续内存
    size_t readerIndex_;        // 读下标
    size_t writerIndex_;        // 写下标
};
