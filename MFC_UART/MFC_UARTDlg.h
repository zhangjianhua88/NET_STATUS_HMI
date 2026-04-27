
#pragma once
#include <afxmt.h>
#include <afxwin.h>
#include <afxdlgs.h>
#include <afxcoll.h>
#include "DeviceCard.h"
#include "SerialPort.h"
#include "LedButtonWnd.h"

// 提取常量
#define ID_LAYOUT_REFRESH_TIMER 1002  // 布局刷新定时器ID
#define ID_SERIAL_CHECK_TIMER 1003	  // 串口状态检测定时器ID


// 布局常量
const int TOP_FIXED_HEIGHT = 60;      // 顶部固定区高度（放LED按钮）
const int CARD_WIDTH = 210;          // 卡片宽度
const int CARD_HEIGHT = 120;         // 卡片高度
const int CARD_GAP_X = 15;           // 卡片水平间距
const int CARD_GAP_Y = 15;           // 卡片垂直间距
const int CARD_START_X = 20;         // 卡片起始X坐标
const int CARD_START_Y = 70;         // 卡片起始Y坐标

// 设备信息结构体（包含短地址+MAC地址）
struct DeviceItem
{
	UINT shortAddr;                  // 2字节短地址
	unsigned char macAddr[8];        // 8字节MAC地址
};

// MAC地址格式化工具函数
CString FormatMacAddress(const unsigned char* pMac, int nLen);

class CMFCUARTDlg : public CDialogEx
{
	DECLARE_DYNAMIC(CMFCUARTDlg)
public:
	CMFCUARTDlg(CWnd* pParent = nullptr);
	virtual ~CMFCUARTDlg();

	// 核心处理函数
	void HandleSerialDisconnect();																					// 串口断开处理函数
	void HandleCommonData(const DeviceStatusInfo& devInfo);															// 常规数据处理
	void HandleLedData(const DeviceStatusInfo& devInfo);															// LED数据处理
	void RefreshDeviceCardsLayout();																				// 布局刷新函数
	void UpdateScrollBarRange();																					// 更新滚动条范围的函数
	BOOL GetDeviceList();																							// 获取设备列表
	BOOL ParseDeviceListData(const unsigned char* pData, int nLen, CArray<DeviceItem, DeviceItem>& arrDeviceItems);	// 解析设备列表数据
	BOOL IsAddrExist(UINT nDevAddr);																				// 检查地址是否存在
	BOOL AddNewDeviceCards(const CArray<DeviceItem, DeviceItem>& arrNewItems);										// 添加设备卡片
	BOOL DeleteDeviceCard(UINT nDevAddr);																			// 删除设备卡片

protected:
	virtual void DoDataExchange(CDataExchange* pDX);
	HICON m_hIcon;
	BOOL m_bSerialConnected = FALSE;
	BOOL m_bSerialReady = FALSE;

	// 消息映射函数
	virtual BOOL OnInitDialog();																			// 主窗口初始化
	afx_msg void OnSysCommand(UINT nID, LPARAM lParam);														// 系统命令
	afx_msg void OnPaint();																					// 绘制对话框
	afx_msg HCURSOR OnQueryDragIcon();																		// 拖拽图标
	afx_msg LRESULT OnSerialRawData(WPARAM wParam, LPARAM lParam);											// 串口数据处理
	afx_msg void OnTimer(UINT_PTR nIDEvent);																// 定时器事件
	afx_msg void OnSize(UINT nType, int cx, int cy);														// 窗口大小变化
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);								// 滚动条事件
	afx_msg void OnClose();																					// 窗口关闭事件
	virtual LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam);								// 处理自定义刷新消息
	
	// LED按钮独立窗口
	CLedButtonWnd m_wndLedButton;																			

	DECLARE_MESSAGE_MAP()

private:
	// 辅助函数
	CDeviceCard* FindCardByAddr(CString strAddr);			// 根据设备地址找到对应的卡片
	int CalculateColCount();								// 计算每行显示的卡片数
	void UpdateCardPosition(CDeviceCard* pCard, int index); // 更新卡片位置
	CString FormatDeviceAddr(UINT nDevAddr);				// 格式化设备地址

	// 核心变量
	CArray<CDeviceCard*, CDeviceCard*> m_arrDeviceCards;    // 设备卡片数组
	CArray<DeviceItem, DeviceItem> m_arrDeviceItems;        // 设备列表（短地址+MAC地址）
	CSerialPort m_serialPort;                               // 串口对象
	int m_nScrollPos = 0;                                   // 滚动条位置
	int m_nTotalContentHeight = 0;                          // 内容总高度
	CEvent m_evtDeviceListRecv{ FALSE, FALSE };             // 设备列表接收事件
	CArray<UINT, UINT> m_arrDeviceAddrs;                    // 设备地址列表
	CCriticalSection m_csDeviceData;                        // 设备数据临界区

	// 控件变量
	CButton m_btnOpenAllLed;								// 打开所有LED按钮
	CButton m_btnCloseAllLed;								// 关闭所有LED按钮
};
