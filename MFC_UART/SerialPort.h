#pragma once
#include <afxwin.h>
#include <windows.h>
#include <mutex>            
#include <cstdint>         


#define WM_SERIAL_RAW_DATA (WM_USER + 100)
#define WM_SERIAL_HW_EVENT  (WM_USER + 102)

// 提取常量定义
const int SERIAL_BUF_MAX_LEN = 1024;
const BYTE SERIAL_FRAME_HEAD = 0xA5;        // 帧头
const BYTE SERIAL_FRAME_TAIL = 0xAA;        // 帧尾


// 串口原始数据结构体
struct RawSerialData {
    int len;                                  // 帧长度
    unsigned char buf[SERIAL_BUF_MAX_LEN];    // 帧数据
};

// 设备状态信息结构体
struct DeviceStatusInfo {
    BOOL bValid;                // 数据是否有效
    BYTE DataCmd;               // 数据指令（0x00/0x01/0x10/0x11）
    WORD DeviceAddr;            // 设备地址
    BYTE Temperature;           // 温度值（0x00类型）
    CHAR rssi;                  // 信号强度（0x00类型）
    BYTE DeviceStatus;          // 设备状态（0x01类型）
    WORD NumDeviceListEntries;  // 设备列表条目数
    BYTE LedStatus;             // LED状态（0x11类型）
};

class CSerialPort
{
public:
    CSerialPort();
    ~CSerialPort();

    
    BOOL Open(int nPort, int nBaud = 115200, char cParity = 'N', int nDataBits = 8, int nStopBits = 1); // 打开串口
    void Close();                                                                                       // 关闭串口
    int SendData(const unsigned char* pData, int nLen);                                                 // 发送字节数组
    int SendData(const char* pData, int nLen);                                                          // 发送char数组
    BOOL IsOpen() const { return m_bOpened; }                                                           // 判断串口是否打开
    void SetRecvWnd(HWND hWnd) { m_hRecvWnd = hWnd; }                                                   // 设置接收窗口
    void SetEventWnd(CWnd* pWnd) { m_pEventWnd = pWnd; }                                                // 事件回调窗口
    HANDLE GetComHandle() const { return m_hCom; }                                                      // 暴露串口句柄
    int GetPortNum() const { return m_nPort; }
    BOOL IsRecvThreadRunning() const { return m_bThreadRunning; }
    ULONGLONG GetValidFrameCount() const;                                                               // 获取有效帧总数

private:
    // 串口核心变量（归类排列，补充注释）
    BOOL m_bOpened = FALSE;                        // 串口打开状态标记
    HANDLE m_hCom = INVALID_HANDLE_VALUE;          // 串口句柄
    CWnd* m_pEventWnd = nullptr;                   // 事件回调窗口
    OVERLAPPED m_osRead = { 0 };                   // 重叠读取结构（直接初始化）
    OVERLAPPED m_osWrite = { 0 };                  // 重叠写入结构（直接初始化）
    HWND m_hRecvWnd = NULL;                        // 接收数据的窗口句柄
    HANDLE m_hRecvThread = NULL;                   // 接收线程句柄
    BOOL m_bThreadRunning = FALSE;                 // 线程运行状态
    CRITICAL_SECTION m_csSerialRecv;               // 移除全局临界区，改为类成员

    int  m_nPort = 5;

    // 有效帧计数器+互斥锁（线程安全）
    ULONGLONG m_ullValidFrameCount = 0;   
    mutable std::mutex m_frameCountMutex; 

    // 串口接收线程（静态函数）
    static DWORD WINAPI RecvThread(LPVOID lpParam);
};
