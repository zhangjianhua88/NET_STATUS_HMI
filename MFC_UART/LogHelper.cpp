#include "pch.h"
#include "LogHelper.h"
#include <direct.h>
#include <windows.h>
#include <locale>
#include <stdexcept>

CLogHelper::CLogHelper()
{
    // 默认日志路径：程序运行目录下的 Logs 文件夹
    TCHAR szPath[MAX_PATH] = { 0 };
    GetCurrentDirectory(MAX_PATH, szPath);
    m_strLogPath = szPath;
    m_strLogPath += _T("\\Logs");

    // 创建Logs文件夹（不存在则创建）
    if (_taccess(m_strLogPath, 0) == -1)
    {
        if (_tmkdir(m_strLogPath) != 0)
        {
            m_strLogPath = szPath;  // 文件夹创建失败，降级到程序根目录
        }
    }

    // 启动异步日志写入线程
    m_logThread = std::thread(&CLogHelper::LogWriterThread, this);
}

CLogHelper::~CLogHelper()
{
    StopLogThread();
}

void CLogHelper::StopLogThread()
{
    // 停止线程（安全退出）
    {
        std::lock_guard<std::mutex> lock(m_logMutex);
        m_bThreadRunning = false;
    }
    m_logCV.notify_one(); // 唤醒线程

    if (m_logThread.joinable())
    {
        m_logThread.join(); // 等待线程退出
    }
}

CString CLogHelper::GetCurrentTimeStr()
{
    time_t now = time(nullptr);
    tm tmNow;
    localtime_s(&tmNow, &now);

    CString strTime;
    strTime.Format(_T("%04d-%02d-%02d %02d:%02d:%02d"),
        tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday,
        tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec);
    return strTime;
}

CString CLogHelper::GetLogFileName(const CString& prefix, const CString& ext)
{
    time_t now = time(nullptr);
    tm tmNow;
    localtime_s(&tmNow, &now);

    CString strFileName;
    strFileName.Format(_T("%s_%04d%02d%02d.%s"),
        prefix, tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday, ext);

    return m_strLogPath + _T("\\") + strFileName;
}

std::string CLogHelper::WStringToUTF8(const std::wstring& wstr)
{
    if (wstr.empty()) return "";

    int nLen = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, NULL, 0, NULL, NULL);
    if (nLen <= 0) return "";

    std::vector<char> buf(nLen);
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, buf.data(), nLen, NULL, NULL);
    return std::string(buf.data());
}

bool CLogHelper::WriteToFile(const CString& strFileName, const std::string& strContent, bool bIsFirstWrite)
{
    FILE* pFile = nullptr;
    errno_t err = _tfopen_s(&pFile, strFileName, _T("ab+"));
    if (err != 0 || !pFile)
    {
        // 写入失败日志（控制台输出，避免死循环）
        OutputDebugString(_T("Failed to open the log file: ") + strFileName + _T("\r\n"));
        return false;
    }

    try
    {
        // 首次写入加UTF8 BOM
        if (bIsFirstWrite)
        {
            fseek(pFile, 0, SEEK_END);
            long lSize = ftell(pFile);
            if (lSize == 0)
            {
                unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
                fwrite(bom, 1, 3, pFile);
            }
        }

        // 写入内容（避免length-1越界）
        if (!strContent.empty())
        {
            fwrite(strContent.c_str(), 1, strContent.length(), pFile);
        }
    }
    catch (...)
    {
        fclose(pFile);
        return false;
    }

    fclose(pFile); // 必关句柄，避免泄漏
    return true;
}

void CLogHelper::LogWriterThread()
{
    // 提取ANSI颜色码常量（避免重复定义）
    const std::string ANSI_RESET = "\x1B[0m";
    const std::string ANSI_INFO = "\x1B[37m";
    const std::string ANSI_WARN = "\x1B[33m";
    const std::string ANSI_ERROR = "\x1B[31m";

    while (m_bThreadRunning)
    {
        // 等待队列有数据或线程退出
        std::unique_lock<std::mutex> lock(m_logMutex);
        m_logCV.wait(lock, [this]() { return !m_logQueue.empty() || !m_bThreadRunning; });

        // 线程退出且队列为空，结束
        if (!m_bThreadRunning && m_logQueue.empty())
        {
            break;
        }

        // 批量取出队列中的日志（减少IO次数）
        std::vector<LogItem> vecLogs;
        while (!m_logQueue.empty())
        {
            vecLogs.push_back(m_logQueue.front());
            m_logQueue.pop();
        }
        lock.unlock(); // 释放锁，避免阻塞写入

        // 批量写入文件
        for (const auto& item : vecLogs)
        {
            // 拼接基础日志内容
            CString strLevel;
            switch (item.level)
            {
            case LogLevel::INFO: strLevel = _T("[INFO]"); break;
            case LogLevel::WARN: strLevel = _T("[WARN]"); break;
            case LogLevel::ERRORS: strLevel = _T("[ERROR]"); break;
            }
            CString strLog;
            strLog.Format(_T("%s %-8s [%s] %s\r\n"),
                item.timeStr, strLevel, item.module, item.content);

            // 转换为UTF8
            std::string strUTF8 = WStringToUTF8(strLog.GetString());

            // 写入彩色日志（带ANSI转义码）
            std::string strAnsiColor;
            switch (item.level)
            {
            case LogLevel::INFO: strAnsiColor = ANSI_INFO; break;
            case LogLevel::WARN: strAnsiColor = ANSI_WARN; break;
            case LogLevel::ERRORS: strAnsiColor = ANSI_ERROR; break;
            }
            std::string strColorLog = strAnsiColor + strUTF8 + ANSI_RESET;

            // 简化彩色日志文件名生成
            CString strColorFile = GetLogFileName(_T("Log_Color"), _T("log"));
            WriteToFile(strColorFile, strColorLog, true);
        }
    }
}

void CLogHelper::WriteLog(LogLevel level, const CString& strModule, const CString& strContent)
{
    // 预存时间，避免异步写入时时间偏差
    LogItem item;
    item.level = level;
    item.module = strModule;
    item.content = strContent;
    item.timeStr = GetCurrentTimeStr();

    // 仅入队，不阻塞调用线程
    std::lock_guard<std::mutex> lock(m_logMutex);
    m_logQueue.push(item);
    m_logCV.notify_one(); // 唤醒写入线程
}