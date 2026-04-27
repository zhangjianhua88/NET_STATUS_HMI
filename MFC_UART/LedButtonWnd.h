#pragma once
#include <afxwin.h>
#include "SerialPort.h"

// 按钮ID
#define ID_LED_BUTTON_WND       4001                // LED按钮窗口ID
#define ID_BTN_OPEN_ALL_LED     4002                // 打开所有LED按钮ID
#define ID_BTN_CLOSE_ALL_LED    4003                // 关闭所有LED按钮ID

// 按钮尺寸/位置常量
#define BTN_OPEN_POS_X          20                  // 开灯按钮X坐标
#define BTN_OPEN_POS_Y          10                  // 开灯按钮Y坐标
#define BTN_CLOSE_POS_X         180                 // 关灯按钮X坐标
#define BTN_CLOSE_POS_Y         10                  // 关灯按钮Y坐标
#define BTN_WIDTH               150                 // 按钮宽度
#define BTN_HEIGHT              30                  // 按钮高度
#define WND_BG_COLOR            RGB(230, 230, 230)  // 窗口背景色


class CLedButtonWnd : public CWnd
{
    DECLARE_DYNAMIC(CLedButtonWnd)
public:
    CLedButtonWnd() = default;
    ~CLedButtonWnd() override = default;

    // 核心接口：设置串口对象（供主对话框调用）
    void SetSerialPort(CSerialPort& serialPort) { m_pSerialPort = &serialPort; }

    // 创建按钮窗口（参数：父窗口、窗口位置大小）
    BOOL Create(CWnd* pParent, const CRect& rect);

protected:
    CButton m_btnOpenAllLed;                // 打开所有LED按钮
    CButton m_btnCloseAllLed;               // 关闭所有LED按钮
    CSerialPort* m_pSerialPort = nullptr;   // 串口对象指针（指向主对话框的串口）

    // 消息处理
    afx_msg void OnPaint();
    afx_msg void OnOpenAllLedClick();
    afx_msg void OnCloseAllLedClick();
    DECLARE_MESSAGE_MAP()

private:
    CWnd* m_pMainDlg = nullptr;             // 指向主对话框，用于发送消息
};
