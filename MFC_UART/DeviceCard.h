#pragma once
#include <afxwin.h>
#include "SerialPort.h"

#define ID_POLL_TIMER 1001              // 计时定时器ID
#define ID_STC_MAC_ADDR 2001            // 地址静态控件ID
#define ID_STC_SHORT_ADDR 2002          // 地址静态控件ID
#define ID_STC_ONLINE_TIME 2003         // 在线时间静态控件ID
#define ID_STC_DISCONNECT_COUNT 2004    // 断开次数静态控件ID
#define ID_BTN_TURN_ON_LED 3001         // 开灯按钮ID
#define ID_BTN_TURN_OFF_LED 3002        // 关灯按钮ID

class CDeviceCard : public CStatic
{
    DECLARE_DYNAMIC(CDeviceCard)

public:
    CDeviceCard();
    virtual ~CDeviceCard();

    // 设备信息设置
    void SetDeviceInfo(CString strMacAddr, CString strShortAddr, CString strOnlineTime, int nReconnectCnt);
    void SetMacAddress(const unsigned char* pMac, int nLen);
    void SetConnected(bool bConnected);                                                
    void SetSerialPort(CSerialPort* pSerial) { m_pSerial = pSerial; }                 

    // 获取设备信息
    CString GetMacAddr() const { return m_strMacAddr; }
    CString GetShortAddr() const { return m_strShortAddr; }
    int GetDisconnectCount() const { return m_nDisconnectCount; }
    void AddDisconnectCount() { m_nDisconnectCount++; }
    BOOL GetConnected() const { return m_bIsConnected; }

    // LED按钮状态控制
    void LEDTurnOnButtons(BOOL bEnable) { m_btnTurnOnLED.EnableWindow(bEnable); }
    void LEDTurnOffButtons(BOOL bEnable) { m_btnTurnOffLED.EnableWindow(bEnable); }

    // 时间相关
    void ResetOnlineTime();
    CString GetOnlineTimeStr(); // 转换为"时:分:秒"格式

protected:
    DECLARE_MESSAGE_MAP()
    afx_msg void OnPaint();                            // 绘制卡片背景
    afx_msg HBRUSH CtlColor(CDC* pDC, UINT nCtlColor); // 控件颜色
    afx_msg void OnTimer(UINT_PTR nIDEvent);           // 定时器事件
    afx_msg void OnBtnTurnOnLED();                     // 开灯按钮点击
    afx_msg void OnBtnTurnOffLED();                    // 关灯按钮点击

private:
    // 设备状态数据
    CString m_strMacAddr;               // 设备短地址（如：xx:xx:xx:xx:xx:xx:xx:xx）
    CString m_strShortAddr;             // 设备短地址（如：0x0001）
    CString m_strOnlineTime;            // 在线时间显示文本
    int m_nDisconnectCount = 0;         // 重连次数（直接初始化）
    ULONGLONG m_dwStatusChangeTime = 0; // 状态变更时间戳
    bool m_bIsConnected = false;        // 连接状态（true=在线）
    int m_nOnlineSeconds = 0;           // 累计在线秒数
    CSerialPort* m_pSerial = nullptr;   // 串口对象指针

    // 卡片子控件
    CStatic m_stcMacAddr;               // 设备MAC地址显示控件
    CStatic m_stcShortAddr;             // 设备短地址显示控件
    CStatic m_stcOnlineTime;            // 在线时间显示控件
    CStatic m_stcDisconnectCount;       // 断开次数显示控件
    CButton m_btnTurnOnLED;             // 开灯按钮
    CButton m_btnTurnOffLED;            // 关灯按钮

    // 私有辅助函数（提取控件创建逻辑）
    void CreateChildControls();         // 创建子控件
    void UpdateChildControlsText();     // 更新子控件文本
};
