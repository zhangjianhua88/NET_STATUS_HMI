#include "pch.h"
#include "DeviceCard.h"
#include "LogHelper.h"


IMPLEMENT_DYNAMIC(CDeviceCard, CStatic)

CDeviceCard::CDeviceCard()
{
    m_strOnlineTime = _T("Off-Line");
}

CDeviceCard::~CDeviceCard()
{
    // 安全释放定时器（判断窗口有效性）
    if (IsWindow(GetSafeHwnd()))
    {
        KillTimer(ID_POLL_TIMER);
    }
}

BEGIN_MESSAGE_MAP(CDeviceCard, CStatic)
    ON_WM_PAINT()
    ON_WM_CTLCOLOR()
    ON_BN_CLICKED(ID_BTN_TURN_ON_LED, &CDeviceCard::OnBtnTurnOnLED)
    ON_BN_CLICKED(ID_BTN_TURN_OFF_LED, &CDeviceCard::OnBtnTurnOffLED)
    ON_WM_TIMER()
END_MESSAGE_MAP()

// 控件颜色设置（简化逻辑）
HBRUSH CDeviceCard::CtlColor(CDC* pDC, UINT nCtlColor)
{
    if (nCtlColor == CTLCOLOR_STATIC)
    {
        pDC->SetTextColor(RGB(255, 255, 255));
        pDC->SetBkMode(TRANSPARENT);
        return (HBRUSH)GetStockObject(NULL_BRUSH);
    }
    return (HBRUSH)GetStockObject(WHITE_BRUSH);
}

// 创建子控件（提取独立函数，简化SetDeviceInfo）
void CDeviceCard::CreateChildControls()
{
    // 提取控件位置常量
    const int CTRL_GAP_Y = 20;
    const int CTRL_WIDTH = 190;
    const int CTRL_HEIGHT = 15;
    const int BTN_WIDTH = 90;
    const int BTN_HEIGHT = 20;

    // 创建MAC地址控件
    m_stcMacAddr.Create(m_strMacAddr, WS_CHILD | WS_VISIBLE | SS_CENTER,
        CRect(10, 5, 10 + CTRL_WIDTH, 5 + CTRL_HEIGHT), this, ID_STC_MAC_ADDR);

    // 创建短地址控件
    m_stcShortAddr.Create(m_strShortAddr, WS_CHILD | WS_VISIBLE | SS_CENTER,
        CRect(10, 5 + CTRL_GAP_Y, 10 + CTRL_WIDTH, 5 + CTRL_GAP_Y + CTRL_HEIGHT), this, ID_STC_SHORT_ADDR);

    // 创建在线时间控件
    m_stcOnlineTime.Create(_T("Online State: ") + m_strOnlineTime, WS_CHILD | WS_VISIBLE | SS_CENTER,
        CRect(10, 5 + 2 * CTRL_GAP_Y, 10 + CTRL_WIDTH, 7.5 + 2 * CTRL_GAP_Y + CTRL_HEIGHT), this, ID_STC_ONLINE_TIME);

    // 创建断开次数控件
    CString strReconnect;
    strReconnect.Format(_T("%d"), m_nDisconnectCount);
    m_stcDisconnectCount.Create(_T("Disconnection Count: ") + strReconnect, WS_CHILD | WS_VISIBLE | SS_CENTER,
        CRect(10, 7.5 + 3 * CTRL_GAP_Y, 10 + CTRL_WIDTH, 10 + 3 * CTRL_GAP_Y + CTRL_HEIGHT), this, ID_STC_DISCONNECT_COUNT);

    // 创建开灯按钮
    m_btnTurnOnLED.Create(_T("Turn On LED"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        CRect(10, 10 + 4 * CTRL_GAP_Y, 10 + BTN_WIDTH, 15 + 4 * CTRL_GAP_Y + BTN_HEIGHT), this, ID_BTN_TURN_ON_LED);

    // 创建关灯按钮
    m_btnTurnOffLED.Create(_T("Turn Off LED"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        CRect(110, 10 + 4 * CTRL_GAP_Y, 110 + BTN_WIDTH, 15 + 4 * CTRL_GAP_Y + BTN_HEIGHT), this, ID_BTN_TURN_OFF_LED);
}

// 更新子控件文本（提取独立函数）
void CDeviceCard::UpdateChildControlsText()
{
    m_stcMacAddr.SetWindowText(m_strMacAddr);
    m_stcShortAddr.SetWindowText(m_strShortAddr);
    m_stcOnlineTime.SetWindowText(_T("Online state: ") + m_strOnlineTime);

    CString strReconnectUpdate;
    strReconnectUpdate.Format(_T("Number of disconnections: %d"), m_nDisconnectCount);
    m_stcDisconnectCount.SetWindowText(strReconnectUpdate);
}

// 设置设备信息
void CDeviceCard::SetDeviceInfo(CString strMacAddr, CString strShortAddr, CString strOnlineTime, int nReconnectCnt)
{
    m_strMacAddr = strMacAddr;       
    m_strShortAddr = strShortAddr;
    m_strOnlineTime = strOnlineTime;
    m_nDisconnectCount = nReconnectCnt;

    // 控件未创建则创建，已创建则更新文本
    if (!m_stcShortAddr.GetSafeHwnd())
    {
        CreateChildControls();
    }
    else
    {
        UpdateChildControlsText();
    }
}

// MAC地址设置（字节数组转XX:XX:XX:XX:XX:XX:XX:XX格式）
void CDeviceCard::SetMacAddress(const unsigned char* pMac, int nLen)
{
    if (!pMac || nLen != 8) // MAC固定8字节校验
    {
        m_strMacAddr = _T("Invalid MAC address");
        LOG_WARN(_T("DeviceCard"), _T("The MAC address length is incorrect. It is expected to be 8 bytes, but it is actually %d bytes."), nLen);
    }
    else
    {
        // 格式化8字节为标准MAC格式
        m_strMacAddr.Format(_T("%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X"),
            pMac[0], pMac[1], pMac[2], pMac[3],
            pMac[4], pMac[5], pMac[6], pMac[7]);
    }

    // 实时更新控件文本（如果控件已创建）
    if (m_stcMacAddr.GetSafeHwnd())
    {
        m_stcMacAddr.SetWindowText(m_strMacAddr);
    }
}

// 设置连接状态
void CDeviceCard::SetConnected(bool bConnected)
{
    if (m_bIsConnected == bConnected)
    {
        return;
    }

    m_dwStatusChangeTime = GetTickCount64();
    m_bIsConnected = bConnected;

    // 添加日志
    CString strContent;
    if (bConnected)
    {
        strContent.Format(_T("Device[short address = %s]is online"), m_strShortAddr.GetString());
        LOG_INFO(_T("DeviceStatus"), strContent);
        SetTimer(ID_POLL_TIMER, 1000, NULL);
        m_stcOnlineTime.SetWindowText(GetOnlineTimeStr());
    }
    else
    {
        strContent.Format(_T("Device[short address = %s]is offline, Cumulative disconnection times: %d"), m_strShortAddr.GetString(), m_nDisconnectCount + 1);
        LOG_WARN(_T("DeviceStatus"), strContent);
        ResetOnlineTime();
        m_stcOnlineTime.SetWindowText(_T("Online status: Disconnected"));
    }

    Invalidate();
    UpdateWindow();
}

// 绘制卡片背景色
void CDeviceCard::OnPaint()
{
    CPaintDC dc(this); 
    CRect rect;
    GetClientRect(&rect);

    // 创建背景画刷（根据连接状态选颜色）
    CBrush brush;
    if (m_bIsConnected)
    {
        brush.CreateSolidBrush(RGB(0, 200, 0));     // 在线：浅绿色
    }
    else
    {
        brush.CreateSolidBrush(RGB(180, 180, 180)); // 离线：浅灰色
    }

    // 绘制背景
    dc.FillRect(rect, &brush);

    // 绘制卡片边框（黑色实线）
    dc.Draw3dRect(rect, RGB(0, 0, 0), RGB(0, 0, 0));

    // 调用基类绘制子控件
    CStatic::OnPaint();
}

//开灯按钮点击事件
void CDeviceCard::OnBtnTurnOnLED()
{
    if (!m_bIsConnected || !m_pSerial || !m_pSerial->IsOpen())
    {
        CString strContent;
        strContent.Format(_T("Device[short address = %s]failed to turn on the lights：The device is offline or the serial port is not opened."), m_strShortAddr.GetString());
        LOG_WARN(_T("DeviceCard"), strContent);
        return;
    }

    // 解析设备地址
    CString strAddr = m_strShortAddr;
    strAddr.MakeUpper();
    strAddr.Replace(_T("0X"), _T(""));
    int nDeviceAddr = (int)_tcstoul(strAddr, NULL, 16);

    // 发送开灯指令
    unsigned char hexData[] = { 0xA5, 0x08, 0x11, (nDeviceAddr >> 8) & 0xFF, nDeviceAddr & 0xFF, 0x01, 0x00, 0xAA };
    int nSent = m_pSerial->SendData(hexData, sizeof(hexData));

    // 添加日志
    CString strContent;
    if (nSent == sizeof(hexData))
    {
        strContent.Format(_T("Device[short address = %s]successfully sent the light-on command."), m_strShortAddr.GetString());
        LOG_INFO(_T("DeviceCard"), strContent);
    }
    else
    {
        strContent.Format(_T("Device[short address = %s]failed to send the light-on command."), m_strShortAddr.GetString());
        LOG_ERROR(_T("DeviceCard"), strContent);
    }
}

//关灯按钮点击事件
void CDeviceCard::OnBtnTurnOffLED()
{
    if (!m_bIsConnected || !m_pSerial || !m_pSerial->IsOpen())
    {
        CString strContent;
        strContent.Format(_T("Device[short address = %s]failed to turn off the lights：The device is offline or the serial port is not opened."), m_strShortAddr.GetString());
        LOG_WARN(_T("DeviceCard"), strContent);
        return;
    }

    // 解析设备地址
    CString strAddr = m_strShortAddr;
    strAddr.MakeUpper();
    strAddr.Replace(_T("0X"), _T(""));
    int nDeviceAddr = (int)_tcstoul(strAddr, NULL, 16);

    // 发送关灯指令
    unsigned char hexData[] = { 0xA5, 0x08, 0x11, (nDeviceAddr >> 8) & 0xFF, nDeviceAddr & 0xFF, 0x00, 0x00, 0xAA };
    int nSent = m_pSerial->SendData(hexData, sizeof(hexData));

    // 添加日志
    CString strContent;
    if (nSent == sizeof(hexData))
    {
        strContent.Format(_T("Device[short address = %s]successfully sent the light-off command."), m_strShortAddr.GetString());
        LOG_INFO(_T("DeviceCard"), strContent);
    }
    else
    {
        strContent.Format(_T("Device[short address = %s]failed to sent the light-on command."), m_strShortAddr.GetString());
        LOG_ERROR(_T("DeviceCard"), strContent);
    }
}

// 转换在线时间为字符串
CString CDeviceCard::GetOnlineTimeStr()
{
    CString strTime;
    if (!m_bIsConnected || m_dwStatusChangeTime == 0) return strTime;

    // 计算在线时长
    ULONGLONG dwElapsed = GetTickCount64() - m_dwStatusChangeTime;
    int nHours = (int)(dwElapsed / 3600000);
    int nMinutes = (int)((dwElapsed % 3600000) / 60000);
    int nSeconds = (int)((dwElapsed % 60000) / 1000);

    strTime.Format(_T("Online time: %02d:%02d:%02d"), nHours, nMinutes, nSeconds);
    return strTime;
}

// 定时器事件
void CDeviceCard::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == ID_POLL_TIMER)
    {
        if (m_bIsConnected)
        {
            m_stcOnlineTime.SetWindowText(GetOnlineTimeStr());
        }
        else
        {
            KillTimer(ID_POLL_TIMER);
        }
    }
    CStatic::OnTimer(nIDEvent);
}

// 重置在线时间
void CDeviceCard::ResetOnlineTime()
{
    KillTimer(ID_POLL_TIMER);
    m_dwStatusChangeTime = 0; 
    m_nOnlineSeconds = 0;     
}