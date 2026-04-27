#include "pch.h"
#include "LedButtonWnd.h"
#include "LogHelper.h"



IMPLEMENT_DYNAMIC(CLedButtonWnd, CWnd)

// 消息映射
BEGIN_MESSAGE_MAP(CLedButtonWnd, CWnd)
    ON_WM_PAINT()
    ON_BN_CLICKED(ID_BTN_OPEN_ALL_LED, &CLedButtonWnd::OnOpenAllLedClick)
    ON_BN_CLICKED(ID_BTN_CLOSE_ALL_LED, &CLedButtonWnd::OnCloseAllLedClick)
END_MESSAGE_MAP()

// 创建LED按钮窗口
BOOL CLedButtonWnd::Create(CWnd* pParent, const CRect& rect)
{
    // 注册窗口类
    static BOOL bWndClassRegistered = FALSE;
    if (!bWndClassRegistered)
    {
        WNDCLASS wc = { 0 };
        wc.lpszClassName = _T("LedButtonWndClass");
        wc.lpfnWndProc = ::DefWindowProc;
        wc.hInstance = AfxGetInstanceHandle();
        wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        if (!AfxRegisterClass(&wc))
        {
            LOG_ERROR(_T("LedButtonWnd"), _T("LED window registration failed!"));
            return FALSE;
        }
        bWndClassRegistered = TRUE;
    }

    // 创建窗口（作为父窗口的子窗口）
    if (!CWnd::Create(_T("LedButtonWndClass"), _T("LED control"),
        WS_CHILD | WS_VISIBLE | WS_BORDER, rect, pParent, ID_LED_BUTTON_WND))
    {
        LOG_ERROR(_T("LedButtonWnd"), _T("LED window creation failed!"));
        return FALSE;
    }

    // 创建按钮
    CRect btnOpenRect(BTN_OPEN_POS_X, BTN_OPEN_POS_Y, BTN_WIDTH, BTN_OPEN_POS_Y + BTN_HEIGHT);
    m_btnOpenAllLed.Create(_T("Turn On All LED"),
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        btnOpenRect, this, ID_BTN_OPEN_ALL_LED);

    CRect btnCloseRect(BTN_CLOSE_POS_X, BTN_CLOSE_POS_Y, BTN_CLOSE_POS_X + BTN_WIDTH, BTN_CLOSE_POS_Y + BTN_HEIGHT);
    m_btnCloseAllLed.Create(_T("Turn Off All LED"),
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        btnCloseRect, this, ID_BTN_CLOSE_ALL_LED);

    // 初始化按钮状态
    if (m_pSerialPort && !m_pSerialPort->IsOpen())
    {
        m_btnOpenAllLed.EnableWindow(FALSE);
        m_btnCloseAllLed.EnableWindow(FALSE);
    }
    else
    {
        m_btnOpenAllLed.EnableWindow(TRUE);
        m_btnCloseAllLed.EnableWindow(TRUE);
    }

    return TRUE;
}

// 绘制窗口背景
void CLedButtonWnd::OnPaint()
{
    CPaintDC dc(this);
    CRect rcClient;
    GetClientRect(&rcClient);
    dc.FillSolidRect(rcClient, WND_BG_COLOR);
}

// 打开所有LED
void CLedButtonWnd::OnOpenAllLedClick()
{
    if (!m_pSerialPort || !m_pSerialPort->IsOpen())
    {
        LOG_WARN(_T("LedButtonWnd"), _T("Failed to turn on all LEDs: Serial port not initialized/opened"));
        return;
    }

    // 发送打开所有LED指令
    unsigned char hexData[] = { 0xA5, 0x08, 0x11, 0x00, 0x00, 0x11, 0x00, 0xAA };
    int dataLen = sizeof(hexData) / sizeof(hexData[0]);
    int nSent = m_pSerialPort->SendData(hexData, dataLen);

    if (nSent == dataLen)
    {
        m_btnOpenAllLed.EnableWindow(FALSE);
        m_btnCloseAllLed.EnableWindow(TRUE);
        LOG_INFO(_T("LedButtonWnd"), _T("Successfully sent the command to turn on all LEDs"));
    }
    else
    {
        LOG_ERROR(_T("LedButtonWnd"), _T("Failed to send the command to turn on all LEDs."));
    }
}

// 关闭所有LED
void CLedButtonWnd::OnCloseAllLedClick()
{
    if (!m_pSerialPort || !m_pSerialPort->IsOpen())
    {
        LOG_WARN(_T("LedButtonWnd"), _T("Failed to turn off all LEDs: Serial port not initialized/opened"));
        return;
    }

    // 发送关闭所有LED指令
    unsigned char hexData[] = { 0xA5, 0x08, 0x11, 0x00, 0x00, 0x10, 0x00, 0xAA };
    int dataLen = sizeof(hexData) / sizeof(hexData[0]);
    int nSent = m_pSerialPort->SendData(hexData, dataLen);

    if (nSent == dataLen)
    {
        m_btnOpenAllLed.EnableWindow(TRUE);
        m_btnCloseAllLed.EnableWindow(FALSE);
        LOG_INFO(_T("LedButtonWnd"), _T("Successfully sent the command to turn off all LEDs"));
    }
    else
    {
        LOG_ERROR(_T("LedButtonWnd"), _T("Failed to send the command to turn off all LEDs"));
    }
}

