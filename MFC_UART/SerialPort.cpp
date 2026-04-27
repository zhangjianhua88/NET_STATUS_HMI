#include "pch.h"
#include "SerialPort.h"
#include "DeviceCard.h"
#include "LogHelper.h"

//CRITICAL_SECTION g_csSerialRecv;

CSerialPort::CSerialPort()
{
    InitializeCriticalSection(&m_csSerialRecv);
}

CSerialPort::~CSerialPort()
{
    Close();
    DeleteCriticalSection(&m_csSerialRecv);
}

// 打开串口
BOOL CSerialPort::Open(int nPort, int nBaud, char cParity, int nDataBits, int nStopBits)
{
    Close(); // 先关闭已有串口
    m_nPort = nPort;

    // 拼接串口名
    CString strPort;
    strPort.Format(_T("\\\\.\\COM%d"), nPort);

    // 打开串口（重叠I/O模式）
    m_hCom = CreateFile(strPort, GENERIC_READ | GENERIC_WRITE,
        0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
    if (m_hCom == INVALID_HANDLE_VALUE)
    {
        CString strContent;
        strContent.Format(_T("串口COM%d打开失败"), nPort);
        LOG_ERROR(_T("SerialPort"), strContent);
        return FALSE;
    }
    // 配置串口参数
    DCB dcb = { 0 };
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(m_hCom, &dcb) || !SetCommState(m_hCom, &dcb))
    { 
        Close(); 
        CString strContent;
        strContent.Format(_T("串口COM%d获取配置失败"), nPort);
        LOG_ERROR(_T("SerialPort"), strContent);
        m_bOpened = FALSE;
        return FALSE; 
    }

    dcb.BaudRate = nBaud;
    dcb.Parity = (cParity == 'N') ? NOPARITY : ((cParity == 'O') ? ODDPARITY : EVENPARITY);
    dcb.ByteSize = nDataBits;
    dcb.StopBits = (nStopBits == 1) ? ONESTOPBIT : TWOSTOPBITS;
    dcb.fBinary = TRUE;
    dcb.fParity = TRUE;

    // 设置超时
    COMMTIMEOUTS timeouts = { 0 };
    timeouts.ReadIntervalTimeout = 100;
    timeouts.ReadTotalTimeoutMultiplier = 100;
    timeouts.ReadTotalTimeoutConstant = 100;
    timeouts.WriteTotalTimeoutMultiplier = 100;
    timeouts.WriteTotalTimeoutConstant = 100;
    SetCommTimeouts(m_hCom, &timeouts);

    // 清空缓冲区
    PurgeComm(m_hCom, PURGE_TXCLEAR | PURGE_RXCLEAR);

    // 创建异步事件
    m_osRead.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    m_osWrite.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!m_osRead.hEvent || !m_osWrite.hEvent) 
    { 
        Close();
        CString strContent;
        strContent.Format(_T("串口COM%d创建异步事件失败"), nPort);
        LOG_ERROR(_T("SerialPort"), strContent);
        return FALSE;
    }

    // 启动接收线程
    m_bThreadRunning = TRUE;
    m_hRecvThread = CreateThread(NULL, 0, RecvThread, this, 0, NULL);
    m_bOpened = TRUE;
    CString strSucc;
    strSucc.Format(_T("串口COM%d打开成功，波特率：%d"), nPort, nBaud);
    LOG_INFO(_T("SerialPort"), strSucc);
    return TRUE;
}

// 关闭串口
void CSerialPort::Close()
{
    // 停止接收线程
    m_pEventWnd = nullptr;
    
    if (m_hCom != INVALID_HANDLE_VALUE)
    {
        PurgeComm(m_hCom, PURGE_TXCLEAR | PURGE_RXCLEAR);
    }

    m_bThreadRunning = FALSE;

    if (m_hRecvThread)
    {
        WaitForSingleObject(m_hRecvThread, 1000);
        CloseHandle(m_hRecvThread);
        m_hRecvThread = NULL;
    }

    // 关闭串口句柄
    if (m_hCom != INVALID_HANDLE_VALUE)
    {
        // 添加日志
        CString strContent;
        strContent.Format(_T("串口COM%d关闭成功，累计接收有效帧：%llu"), m_nPort, GetValidFrameCount());
        LOG_INFO(_T("SerialPort"), strContent);

        CloseHandle(m_hCom);
        m_hCom = INVALID_HANDLE_VALUE;
    }

    // 关闭事件句柄
    if (m_osRead.hEvent) { CloseHandle(m_osRead.hEvent); m_osRead.hEvent = NULL; }
    if (m_osWrite.hEvent) { CloseHandle(m_osWrite.hEvent); m_osWrite.hEvent = NULL; }

    m_bOpened = FALSE;
}

// 发送数据（字节数组）
int CSerialPort::SendData(const unsigned char* pData, int nLen)
{
    if (m_hCom == INVALID_HANDLE_VALUE || !pData || nLen <= 0)
    {
        return 0;
    }

    DWORD dwWritten = 0;
    BOOL bRet = WriteFile(m_hCom, pData, nLen, &dwWritten, &m_osWrite);
    if (!bRet && GetLastError() == ERROR_IO_PENDING)
    {
        WaitForSingleObject(m_osWrite.hEvent, 1000);
        GetOverlappedResult(m_hCom, &m_osWrite, &dwWritten, FALSE);
    }
    return (int)dwWritten;
}

// 重载：char数组
int CSerialPort::SendData(const char* pData, int nLen)
{
    return SendData((const unsigned char*)pData, nLen);
}


// 串口接收线程（异步读取）
DWORD WINAPI CSerialPort::RecvThread(LPVOID lpParam)
{
    CSerialPort* pSerial = (CSerialPort*)lpParam;
    if (pSerial == nullptr || pSerial->m_hCom == INVALID_HANDLE_VALUE)
    {
        LOG_ERROR(_T("SerialPort"), _T("接收线程启动失败：串口句柄无效"));
        return 1;
    }

    // 提取常量（帧解析相关配置）
    const int BUF_SIZE = 512;                   // 单次读取缓冲区大小
    const int RESERVE_LEN = 50;                 // 缓存溢出时保留的尾部字节数
    const int MIN_FRAME_LEN = 4;                // 最小帧长度：（A5 + len + cmd + AA）
    const int FRAME_HEAD_OFFSET = 0;            // 帧头在帧内的偏移
    const int FRAME_LEN_OFFSET = 1;             // 长度字段在帧内的偏移
    const int FRAME_DATA_START_OFFSET = 2;      // 数据区起始偏移

    BYTE buf[BUF_SIZE] = { 0 };                 // 单次读取临时缓冲区
    BYTE frameBuf[SERIAL_BUF_MAX_LEN] = { 0 };  // 帧拼接缓存（总缓存）
    int frameBufLen = 0;                        // 帧缓存当前有效长度
    DWORD dwRead = 0;                           // 实际读取字节数

    ResetEvent(pSerial->m_osRead.hEvent);       // 重置重叠I/O事件

    while (pSerial->m_bThreadRunning && pSerial->m_hCom != INVALID_HANDLE_VALUE)
    {
        dwRead = 0;
        memset(buf, 0, sizeof(buf));
        BOOL bReadOK = FALSE;

        // 异步读取串口数据
        BOOL bRet = ReadFile(pSerial->m_hCom, buf, sizeof(buf), &dwRead, &pSerial->m_osRead);
        if (bRet && dwRead > 0)
        {
            bReadOK = TRUE;
        }
        else if (!bRet && GetLastError() == ERROR_IO_PENDING)
        {
            // 异步读取挂起，等待事件触发
            DWORD dwWait = WaitForSingleObject(pSerial->m_osRead.hEvent, INFINITE);
            if (dwWait == WAIT_OBJECT_0 && pSerial->m_bThreadRunning)
            {
                // 获取异步读取结果
                GetOverlappedResult(pSerial->m_hCom, &pSerial->m_osRead, &dwRead, FALSE);
                bReadOK = (dwRead > 0);
            }
        }
        // 有有效数据，追加到缓存
        if (bReadOK)
        {
            // 添加接收数据日志（可选：调试用，数据量大时可注释）
            //CString strRawDataHex;
            //for (DWORD i = 0; i < dwRead; i++)
            //{
            //    strRawDataHex.AppendFormat(_T("%02X "), buf[i]);
            //}
            //CString strLogContent;
            //strLogContent.Format(_T("[接收] 串口读取原始数据：长度=%d | 内容=%s"), dwRead, strRawDataHex.GetString());
            //LOG_INFO(_T("SerialRawRead"), strLogContent);


            EnterCriticalSection(&pSerial->m_csSerialRecv);

            // 缓存溢出保护
            if (frameBufLen + dwRead >= SERIAL_BUF_MAX_LEN)
            {
                if (frameBufLen > RESERVE_LEN)
                {
                    // 保留最后50字节（防止丢失帧头），其余清空
                    memmove(frameBuf, frameBuf + frameBufLen - RESERVE_LEN, RESERVE_LEN);
                    memset(frameBuf + RESERVE_LEN, 0, SERIAL_BUF_MAX_LEN - RESERVE_LEN);
                    frameBufLen = RESERVE_LEN;
                }
                else
                {
                    // 缓存长度不足50，直接清空
                    frameBufLen = 0;
                    memset(frameBuf, 0, SERIAL_BUF_MAX_LEN);
                }
                CString strLogContent;
                strLogContent.Format(_T("串口接收缓存溢出，保留最后%d字节"), RESERVE_LEN);
                LOG_WARN(_T("SerialPort"), strLogContent);
            }

            // 追加数据到缓存
            memcpy(frameBuf + frameBufLen, buf, (int)dwRead);
            frameBufLen += (int)dwRead;

            LeaveCriticalSection(&pSerial->m_csSerialRecv);

            // 解析帧（A5开头，AA结尾），最小帧：A5+len+cmd+AA（4字节）
            while (frameBufLen >= MIN_FRAME_LEN)
            {
                // 找帧头
                int frameStart = -1;
                for (int i = 0; i < frameBufLen; i++)
                {
                    if (frameBuf[i] == SERIAL_FRAME_HEAD)
                    {
                        frameStart = i;
                        break;
                    }
                }
                if (frameStart == -1) // 无帧头，清空缓存
                {
                    CString strLogContent;
                    strLogContent.Format(_T("[帧解析] 未找到帧头(A5)，缓存长度=%d"), frameBufLen);
                    LOG_ERROR(_T("SerialParse"), strLogContent);
                    EnterCriticalSection(&pSerial->m_csSerialRecv);
                    frameBufLen = 0;
                    LeaveCriticalSection(&pSerial->m_csSerialRecv);
                    break;
                }

                // 检查是否有足够数据读取长度字段
                if (frameStart + FRAME_LEN_OFFSET + 1 > frameBufLen)
                {
                    // 长度字段不完整，等待后续数据
                    CString strLogContent;
                    strLogContent.Format(_T("[帧解析] 帧头存在但长度字段不完整，缓存长度=%d"), frameBufLen);
                    LOG_INFO(_T("SerialParse"), strLogContent);
                    break;
                }

                // 提取帧长度（假设长度字段是1字节，代表整个帧的总长度）
                BYTE frameTotalLenFromData = frameBuf[frameStart + FRAME_LEN_OFFSET];
                // 验证长度合法性：至少大于等于最小帧长，且不超过缓存剩余长度
                if (frameTotalLenFromData < MIN_FRAME_LEN || (frameStart + frameTotalLenFromData) > frameBufLen)
                {
                    // 长度非法，跳过当前帧头，继续查找下一个帧头
                    CString strLogContent;
                    strLogContent.Format(_T("[帧解析] 帧长度非法：解析长度=%d，缓存剩余=%d"), frameTotalLenFromData, frameBufLen - frameStart);
                    LOG_ERROR(_T("SerialParse"), strLogContent);

                    EnterCriticalSection(&pSerial->m_csSerialRecv);
                    memmove(frameBuf, frameBuf + frameStart + 1, frameBufLen - frameStart - 1); 
                    frameBufLen -= (frameStart + 1);
                    memset(frameBuf + frameBufLen, 0, SERIAL_BUF_MAX_LEN - frameBufLen);
                    LeaveCriticalSection(&pSerial->m_csSerialRecv);

                    continue;
                }

                // 验证帧尾（AA）：检查理论帧尾位置的字节是否为帧尾
                int frameEndPos = frameStart + frameTotalLenFromData - 1;   // 计算帧尾位置：帧起始 + 帧长度 - 1（最后 1 字节）
                if (frameBuf[frameEndPos] != SERIAL_FRAME_TAIL)
                {
                    // 帧尾不匹配，跳过当前帧头
                    CString strLogContent;
                    strLogContent.Format(_T("[帧解析] 帧尾不匹配：理论位置=%d，值=0x%02X，缓存长度=%d"),frameEndPos, frameBuf[frameEndPos], frameBufLen);
                    LOG_ERROR(_T("SerialParse"), strLogContent);

                    EnterCriticalSection(&pSerial->m_csSerialRecv);
                    memmove(frameBuf, frameBuf + frameStart + 1, frameBufLen - frameStart - 1); 
                    frameBufLen -= (frameStart + 1);
                    memset(frameBuf + frameBufLen, 0, SERIAL_BUF_MAX_LEN - frameBufLen);
                    LeaveCriticalSection(&pSerial->m_csSerialRecv);

                    continue;
                }

                // 提取完整帧，转发到主线程
                int validFrameLen = frameTotalLenFromData;
                if (pSerial->m_hRecvWnd)
                {
                    RawSerialData* pRawData = new RawSerialData{ 0 };
                    pRawData->len = validFrameLen;
                    memcpy(pRawData->buf, frameBuf + frameStart, validFrameLen);
                    DWORD_PTR  dwResult = 0;
                    LRESULT lr = SendMessageTimeout(
                        pSerial->m_hRecvWnd,
                        WM_SERIAL_RAW_DATA,
                        pRawData->len,
                        (LPARAM)pRawData,
                        SMTO_ABORTIFHUNG | SMTO_NORMAL,
                        500, // 超时时间500ms，避免线程长时间阻塞
                        &dwResult
                    );
                    if (lr == 0)
                    {
                        CString strLogContent;
                        strLogContent.Format(_T("数据转发到主线程失败，帧丢失！长度=%d"), validFrameLen);
                        LOG_ERROR(_T("SerialPort"), strLogContent);
                        delete pRawData;    // 转发失败，释放内存
                        pRawData = nullptr;
                    }
                }

                // 累加有效帧计数
                std::lock_guard<std::mutex> lock(pSerial->m_frameCountMutex);
                pSerial->m_ullValidFrameCount++;


                // 清理缓存
                EnterCriticalSection(&pSerial->m_csSerialRecv);
                int remainLen = frameBufLen - (frameStart + validFrameLen);
                if (remainLen > 0)
                {
                    memmove(frameBuf, frameBuf + frameStart + validFrameLen, remainLen);
                    memset(frameBuf + remainLen, 0, SERIAL_BUF_MAX_LEN - remainLen);
                }
                frameBufLen = remainLen;
                LeaveCriticalSection(&pSerial->m_csSerialRecv);
            }            
        }
    }

    ResetEvent(pSerial->m_osRead.hEvent);

    // 清空缓存
    EnterCriticalSection(&pSerial->m_csSerialRecv);
    memset(frameBuf, 0, SERIAL_BUF_MAX_LEN);
    frameBufLen = 0;
    LeaveCriticalSection(&pSerial->m_csSerialRecv);

    LOG_INFO(_T("SerialPort"), _T("串口接收线程正常退出"));
    return 0;
}

// 获取有效帧总数（线程安全）
ULONGLONG CSerialPort::GetValidFrameCount() const
{
    std::lock_guard<std::mutex> lock(m_frameCountMutex); // 加锁保证线程安全
    return m_ullValidFrameCount;
}
