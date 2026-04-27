#pragma once
#include <afxwin.h>
#include <fstream>
#include <mutex>
#include <ctime>
#include <string>
#include <queue>
#include <thread>
#include <condition_variable>

// 日志级别
enum class LogLevel
{
    INFO,    // 普通信息
    WARN,    // 警告
    ERRORS   // 错误
};

// 日志项结构体（异步队列存储）
struct LogItem
{
    LogLevel level;
    CString module;
    CString content;
    CString timeStr; // 预存时间，避免异步写入时时间偏差
};

class CLogHelper
{
public:
    // 获取单例实例（确保全局唯一）
    static CLogHelper& GetInstance()
    {
        static CLogHelper instance;
        return instance;
    }

    // 写入日志（仅入队，不阻塞）
    void WriteLog(LogLevel level, const CString& strModule, const CString& strContent);

    // 设置日志文件保存路径（默认程序运行目录）
    void SetLogPath(const CString& strPath) { m_strLogPath = strPath; }

    // 停止日志线程（程序退出时调用）
    void StopLogThread();

private:
    CLogHelper();
    ~CLogHelper();

    // 禁止拷贝
    CLogHelper(const CLogHelper&) = delete;
    CLogHelper& operator=(const CLogHelper&) = delete;

    // 异步日志写入线程函数
    void LogWriterThread();

    // 获取当前时间字符串（格式：YYYY-MM-DD HH:MM:SS）
    CString GetCurrentTimeStr();

    // 获取日志文件名
    CString GetLogFileName(const CString& prefix, const CString& ext);

    // 宽字符串转UTF-8字符串（核心：解决Unicode乱码）
    std::string WStringToUTF8(const std::wstring& wstr);

    // 单次写入文件（封装重复逻辑）
    bool WriteToFile(const CString& strFileName, const std::string& strContent, bool bIsFirstWrite);

    // ========== 成员变量 ==========
    CString m_strLogPath;                  // 日志文件路径
    std::mutex m_logMutex;                 // 队列锁
    std::queue<LogItem> m_logQueue;        // 日志队列
    std::condition_variable m_logCV;       // 条件变量
    std::thread m_logThread;               // 异步写入线程
    bool m_bThreadRunning = true;          // 线程运行标记
};

// 日志宏定义（简化调用）
#define LOG_INFO(module, content) CLogHelper::GetInstance().WriteLog(LogLevel::INFO, module, content)
#define LOG_WARN(module, content) CLogHelper::GetInstance().WriteLog(LogLevel::WARN, module, content)
#define LOG_ERROR(module, content) CLogHelper::GetInstance().WriteLog(LogLevel::ERRORS, module, content)
