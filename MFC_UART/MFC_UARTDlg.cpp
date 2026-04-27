/*
******************************************************************
通过串口与多个下位机设备通信，获取设备列表（包含短地址、MAC 地址）；
以可视化卡片形式展示设备信息（在线状态、温度、RSSI、LED 状态等）；
支持窗口大小自适应、滚动条控制、设备状态实时更新（在线 / 离线、LED 开关）；
包含完整的资源管理（串口连接、设备卡片创建 / 删除、内存释放）和日志记录功能
*******************************************************************
*/

#include "pch.h"
#include "framework.h"
#include "MFC_UART.h"
#include "MFC_UARTDlg.h"
#include "afxdialogex.h"
#include "LogHelper.h" 

CMFCUARTDlg* g_pMainDlg = nullptr; // 全局指针初始化

#ifdef _DEBUG
#define new DEBUG_NEW	// 调试模式下启用 DEBUG_NEW，帮助定位内存泄漏
#endif

// 关于对话框
class CAboutDlg : public CDialogEx
{
public:
	CAboutDlg() : CDialogEx(IDD_ABOUTBOX) {}

protected:
	virtual void DoDataExchange(CDataExchange* pDX) { CDialogEx::DoDataExchange(pDX); }; 
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()

// 主对话框实现
IMPLEMENT_DYNAMIC(CMFCUARTDlg, CDialogEx)

CMFCUARTDlg::CMFCUARTDlg(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_MFC_UART_DIALOG, pParent)		// 调用父类构造函数
	, m_evtDeviceListRecv(FALSE, FALSE)				// 初始化事件为未触发（用于等待设备列表响应）
{
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);	// 初始化图标变量
	m_nScrollPos = 0;								// 初始化滚动位置
	m_nTotalContentHeight = 0;						// 初始化总高度
}

CMFCUARTDlg::~CMFCUARTDlg()
{
	// 销毁定时器（防止内存泄漏）
	if (::IsWindow(m_hWnd))
	{
		KillTimer(ID_POLL_TIMER);			
		KillTimer(ID_SERIAL_CHECK_TIMER);
	}
	// 关闭串口
	m_serialPort.Close();
	// 清理卡片
	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		delete m_arrDeviceCards[i];
	}
	m_arrDeviceCards.RemoveAll();
}

void CMFCUARTDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

//消息映射
BEGIN_MESSAGE_MAP(CMFCUARTDlg, CDialogEx)
	/*
	Windows 系统命令消息
	触发场景：用户操作窗口的系统菜单（比如点击最大化 / 最小化 / 关闭按钮）
	绑定的处理函数：CMFCUARTDlg::OnSize(UINT nType, int cx, int cy)
	*/
	ON_WM_SYSCOMMAND()	

	/*
	窗口绘制消息
	触发场景：窗口首次显示时；窗口被遮挡后重新显示时；调用 Invalidate() 强制刷新界面时
	绑定的处理函数：CMFCUARTDlg::OnPaint()
	*/
	ON_WM_PAINT()

	/*
	拖拽图标查询消息
	触发场景：窗口最小化后，用户拖拽任务栏中的程序图标时
	绑定的处理函数：CMFCUARTDlg::OnQueryDragIcon()
	*/
	ON_WM_QUERYDRAGICON()

	/*
	定时器消息
	触发场景：调用 SetTimer() 启动定时器后，到达设定的时间间隔时
	绑定的处理函数：CMFCUARTDlg::OnTimer(UINT_PTR nIDEvent)
	*/
	ON_WM_TIMER()

	/*
	窗口大小变化消息
	触发场景：用户拖拽窗口边框调整大小、点击最大化 / 还原按钮时
	绑定的处理函数：CMFCUARTDlg::OnSize(UINT nType, int cx, int cy)
	*/
	ON_WM_SIZE()

	/*
	垂直滚动条消息
	触发场景：用户操作窗口的垂直滚动条（点击上 / 下箭头、拖动滑块、翻页），或滚动鼠标滚轮时
	绑定的处理函数：CMFCUARTDlg::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
	*/
	ON_WM_VSCROLL()

	/*
	窗口关闭消息
	触发场景：用户点击窗口的关闭按钮（X）、调用 PostMessage(WM_CLOSE) 时
	绑定的处理函数：CMFCUARTDlg::OnClose()
	*/
	ON_WM_CLOSE()

	/*
	自定义消息（不是 Windows 系统自带的）
	触发场景：串口接收线程收到数据后，给主窗口发送这个自定义消息
	绑定的处理函数：CMFCUARTDlg::OnSerialRawData(WPARAM wParam, LPARAM lParam)
	*/
	ON_MESSAGE(WM_SERIAL_RAW_DATA, &CMFCUARTDlg::OnSerialRawData)

END_MESSAGE_MAP()

// 初始化对话框
BOOL CMFCUARTDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	// 设置系统菜单
	CMenu* pSysMenu = GetSystemMenu(FALSE);
	if (pSysMenu)
	{
		CString strAboutMenu;
		if (strAboutMenu.LoadString(IDS_ABOUTBOX) && !strAboutMenu.IsEmpty())
		{
			pSysMenu->AppendMenu(MF_SEPARATOR);
			pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
		}
	}

	// 设置图标
	SetIcon(m_hIcon, TRUE);
	SetIcon(m_hIcon, FALSE);

	// 获取当前窗口样式
	LONG lStyle = GetWindowLong(m_hWnd, GWL_STYLE);
	lStyle |= WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME;
	SetWindowLong(m_hWnd, GWL_STYLE, lStyle);
	SetWindowPos(NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);

	// 初始化日志（可选：自定义日志路径）
	// CLogHelper::GetInstance().SetLogPath(_T("D:\Desktop\MFC\MFC_UART\MFC_UART\Logs"));

	LOG_INFO(_T("MainDlg"), _T("Start program initialization"));

	// 打开串口
	BOOL bOpen = m_serialPort.Open(5, 115200);
	if (!bOpen)
	{
		AfxMessageBox(_T("Serial port opening failed! Please check if the serial port is not connected or is being used by another program."));
		m_serialPort.Close();
		EndDialog(IDCANCEL);

		return TRUE;
	}
	m_bSerialConnected = TRUE;
	m_serialPort.SetRecvWnd(GetSafeHwnd());

	SetTimer(ID_SERIAL_CHECK_TIMER, 1000, NULL);

	// 创建LED按钮窗口
	CRect ledWndRect(0, 0, GetSystemMetrics(SM_CXSCREEN), TOP_FIXED_HEIGHT);
	m_wndLedButton.Create(this, ledWndRect);

	// 传递串口对象引用给子窗口
	m_wndLedButton.SetSerialPort(m_serialPort);

	// 发送设备列表指令
	LOG_INFO(_T("MainDlg"), _T("Send the instruction to obtain the list of devices"));
	if (GetDeviceList())
	{
		m_csDeviceData.Lock();
		INT_PTR nTotalDevice = m_arrDeviceItems.GetSize();
		m_csDeviceData.Unlock();

		if (nTotalDevice == 0)
		{
			LOG_WARN(_T("MainDlg"), _T("The device list retrieval is empty"));
		}
	}
	else
	{
		LOG_ERROR(_T("MainDlg"), _T("Timeout or failure in obtaining the device list"));
	}

	RefreshDeviceCardsLayout();

	m_bSerialReady = TRUE;

	LOG_INFO(_T("MainDlg"), _T("Program initialization completed"));

	return TRUE;
}

// MAC地址格式化工具函数（8字节转XX:XX:XX:XX:XX:XX:XX:XX）
CString FormatMacAddress(const unsigned char* pMac, int nLen)
{
	CString strMac;
	if (!pMac || nLen != 8)
	{
		strMac = _T("Invalid MAC address");
		return strMac;
	}
	strMac.Format(_T("%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X"),
		pMac[0], pMac[1], pMac[2], pMac[3],
		pMac[4], pMac[5], pMac[6], pMac[7]);
	return strMac;
}

// 格式化设备地址（提取辅助函数）
CString CMFCUARTDlg::FormatDeviceAddr(UINT nDevAddr)
{
	CString strAddr;
	strAddr.Format(_T("0x%04X"), nDevAddr);
	return strAddr;
}

// 计算每行显示的卡片数
int CMFCUARTDlg::CalculateColCount()
{
	CRect clientRect;
	GetClientRect(&clientRect);
	int nAvailableWidth = clientRect.Width() - CARD_START_X - 20;
	if (nAvailableWidth <= 0) return 1;

	int nSingleCardOccupy = CARD_WIDTH + CARD_GAP_X;
	int nColCount = nAvailableWidth / nSingleCardOccupy;
	return (nColCount <= 0) ? 1 : nColCount;
}

// 更新卡片位置
void CMFCUARTDlg::UpdateCardPosition(CDeviceCard* pCard, int index)
{
	if (!pCard || !pCard->GetSafeHwnd())
	{
		return;
	}
	int nColCount = CalculateColCount();
	int nRow = index / nColCount;
	int nCol = index % nColCount;

	int x = CARD_START_X + nCol * (CARD_WIDTH + CARD_GAP_X);
	int y = CARD_START_Y + nRow * (CARD_HEIGHT + CARD_GAP_Y) - m_nScrollPos;

	pCard->SetWindowPos(NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 刷新卡片布局
void CMFCUARTDlg::RefreshDeviceCardsLayout()
{
	INT_PTR nColCount = CalculateColCount();
	INT_PTR nTotalCards = m_arrDeviceCards.GetSize();
	INT_PTR nTotalRows = (nTotalCards + nColCount - 1) / nColCount;
	m_nTotalContentHeight = CARD_START_Y + (int)nTotalRows * (CARD_HEIGHT + CARD_GAP_Y) - CARD_GAP_Y;
	
	// 更新所有卡片位置
	for (int i = 0; i < nTotalCards; i++)
	{
		UpdateCardPosition(m_arrDeviceCards[i], i);
	}
	UpdateScrollBarRange();

}

// 解析设备列表数据
BOOL CMFCUARTDlg::ParseDeviceListData(const unsigned char* pData, int nLen, CArray<DeviceItem, DeviceItem>& arrDeviceItems)
{
	arrDeviceItems.RemoveAll();

	if (!pData || nLen < 5 || pData[0] != SERIAL_FRAME_HEAD || pData[nLen - 1] != SERIAL_FRAME_TAIL)
	{
		return FALSE;
	}

	unsigned char nDataLength = pData[2]; // 第三个字节：数据长度
	unsigned char nDeviceCount = pData[3]; // 第四个字节：设备个数

	// 单设备数据长度：短地址(2) + MAC地址(8) = 10字节
	const int SINGLE_DEVICE_LEN = 10;

	if (nDeviceCount * SINGLE_DEVICE_LEN + 5 != nLen)
	{
		return FALSE;
	}

	// 解析设备地址
	int nCurrentPos = 4; // 起始位置：跳过帧头(1)+长度(1) + 指令（1）+ 设备数(1)
	for (UINT i = 0; i < nDeviceCount; i++)
	{
		DeviceItem devItem;

		// 解析2字节短地址（高字节+低字节）
		devItem.shortAddr = (pData[nCurrentPos] << 8) | pData[nCurrentPos + 1];
		nCurrentPos += 2;

		// 解析8字节MAC地址
		memcpy(devItem.macAddr, pData + nCurrentPos, 8);
		nCurrentPos += 8;

		// 添加到设备列表
		arrDeviceItems.Add(devItem);
	}
	return TRUE;
}

// 更新滚动条范围
void CMFCUARTDlg::UpdateScrollBarRange()
{
	CRect clientRect;
	GetClientRect(&clientRect);
	int nClientHeight = clientRect.Height();

	SCROLLINFO si = { 0 };
	si.cbSize = sizeof(SCROLLINFO);
	si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
	si.nMin = 0;
	si.nMax = m_nTotalContentHeight;
	si.nPage = nClientHeight; 
	si.nPos = m_nScrollPos; 
	SetScrollInfo(SB_VERT, &si, TRUE);
}

// 滚动条事件
void CMFCUARTDlg::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SCROLLINFO si = { 0 };
	si.cbSize = sizeof(SCROLLINFO);
	si.fMask = SIF_ALL;
	GetScrollInfo(SB_VERT, &si);
	int nOldPos = si.nPos;

	// 更新滚动位置
	switch (nSBCode)
	{
	case SB_LINEUP: m_nScrollPos -= 20; break;
	case SB_LINEDOWN: m_nScrollPos += 20; break;
	case SB_PAGEUP: m_nScrollPos -= si.nPage; break;
	case SB_PAGEDOWN: m_nScrollPos += si.nPage; break;
	case SB_THUMBPOSITION: m_nScrollPos = nPos; break;
	case SB_THUMBTRACK: m_nScrollPos = nPos; break;
	case SB_TOP: m_nScrollPos = 0; break;
	case SB_BOTTOM: m_nScrollPos = si.nMax; break;
	}

	// 限制滚动范围
	m_nScrollPos = max(0, min(m_nScrollPos, si.nMax));

	// 更新滚动条和布局
	si.nPos = m_nScrollPos;
	si.fMask = SIF_POS;
	SetScrollInfo(SB_VERT, &si, TRUE);
	RefreshDeviceCardsLayout();

	CDialogEx::OnVScroll(nSBCode, nPos, pScrollBar);
}

// 窗口大小变化
void CMFCUARTDlg::OnSize(UINT nType, int cx, int cy)
{
	CDialogEx::OnSize(nType, cx, cy);
	if (nType == SIZE_MINIMIZED)
	{
		return;
	}

	// 当滚动条消失强制滚轮位置置顶
    INT_PTR nColCount = CalculateColCount();
	INT_PTR nTotalCards = m_arrDeviceCards.GetSize();
	INT_PTR nTotalRows = (nTotalCards + nColCount - 1) / nColCount;
    int nContentTotalHeight = CARD_START_Y + (int)nTotalRows * (CARD_HEIGHT + CARD_GAP_Y) - CARD_GAP_Y;
 
    BOOL bScrollBarDisappear = (nContentTotalHeight <= cy);

    if (bScrollBarDisappear)
    {
        m_nScrollPos = 0; 
    }

	SetTimer(ID_LAYOUT_REFRESH_TIMER, 100, NULL);
}

// 实现窗口关闭事件
void CMFCUARTDlg::OnClose()
{
	// 确保所有资源都被释放
	KillTimer(ID_SERIAL_CHECK_TIMER);
	m_serialPort.Close();

	// 清理卡片
	m_csDeviceData.Lock();
	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		delete m_arrDeviceCards[i];
	}
	m_arrDeviceCards.RemoveAll();
	m_arrDeviceItems.RemoveAll();
	m_csDeviceData.Unlock();

	// 调用基类关闭函数
	CDialogEx::OnClose();
}

// 处理自定义刷新消息（避免OnSize中直接刷新导致闪烁）
LRESULT CMFCUARTDlg::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if (message == WM_USER + 101)
	{
		RefreshDeviceCardsLayout();
		return 0;
	}
	return CDialogEx::DefWindowProc(message, wParam, lParam);
}

// 系统命令
void CMFCUARTDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == IDM_ABOUTBOX)
	{
		CAboutDlg dlgAbout;
		dlgAbout.DoModal();
	}
	else if ((nID & 0xFFF0) == SC_MINIMIZE)
	{
		
		ShowWindow(SW_MINIMIZE);
		return; 
	}
	else if ((nID & 0xFFF0) == SC_MAXIMIZE)
	{
		ShowWindow(SW_MAXIMIZE); 
		return;
	}

	CDialogEx::OnSysCommand(nID, lParam);
	
}

// 绘制对话框
void CMFCUARTDlg::OnPaint()
{
	if (IsIconic())
	{
		CPaintDC dc(this); 
		SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialogEx::OnPaint();
	}
}


// 拖拽图标
HCURSOR CMFCUARTDlg::OnQueryDragIcon()
{
	return static_cast<HCURSOR>(m_hIcon);
}

// 检查地址是否存在
BOOL CMFCUARTDlg::IsAddrExist(UINT nDevAddr)
{
	m_csDeviceData.Lock();
	BOOL bExist = FALSE;
	CString strTargetAddr = FormatDeviceAddr(nDevAddr);

	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		CDeviceCard* pCard = m_arrDeviceCards[i];
		if (pCard == NULL) continue;

		if (pCard->GetShortAddr().CompareNoCase(strTargetAddr) == 0)
		{
			bExist = TRUE;
			break;
		}
	}
	m_csDeviceData.Unlock();
	return bExist;
}

// 添加卡片
BOOL CMFCUARTDlg::AddNewDeviceCards(const CArray<DeviceItem, DeviceItem>& arrNewItems)
{
	m_csDeviceData.Lock();
	BOOL bAdd = FALSE;
	INT_PTR nTotalNewAddrs = arrNewItems.GetSize();
	if (nTotalNewAddrs == 0)
	{
		m_csDeviceData.Unlock();
		return bAdd;
	}

	int nColCount = CalculateColCount();
	int nAddedCount = 0;

	// 遍历地址，创建卡片
	for (int i = 0; i < nTotalNewAddrs; i++)
	{
		DeviceItem devItem = arrNewItems[i];
		UINT nAddr = devItem.shortAddr;
		if (IsAddrExist(nAddr))
		{
			continue;
		}

		INT_PTR nTotalCards = m_arrDeviceCards.GetSize();
		INT_PTR nRow = nTotalCards / nColCount;
		INT_PTR nCol = nTotalCards % nColCount;

		int x = CARD_START_X + (int)nCol * (CARD_WIDTH + CARD_GAP_X);
		int y = CARD_START_Y + (int)nRow * (CARD_HEIGHT + CARD_GAP_Y);

		// 创建卡片
		CDeviceCard* pNewCard = new CDeviceCard();
		pNewCard->Create(_T(""),WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
			CRect(x, y, x + CARD_WIDTH, y + CARD_HEIGHT), this, 10000 + (int)nTotalCards); 

		// 设置卡片信息（默认离线状态）
		CString strShortAddr = FormatDeviceAddr(nAddr);
		CString strMacAddr = FormatMacAddress(devItem.macAddr, 8);
		CString strOnline = _T("Off-Line");
		int nReconnect = 0;
		pNewCard->SetDeviceInfo(strMacAddr, strShortAddr, strOnline, nReconnect);
		pNewCard->SetSerialPort(&m_serialPort);

		m_arrDeviceCards.Add(pNewCard);
		bAdd = TRUE;
		nAddedCount++;

		// 添加日志
		CString strContent;
		strContent.Format(_T("Create device card: [short address = %s] | [MAC address = %s]"), strShortAddr.GetString(), strMacAddr.GetString());
		LOG_INFO(_T("MainDlg"), strContent);
	}

	if (nAddedCount > 0)
	{
		CString strContent;
		strContent.Format(_T("A total of %d device cards have been created."), nAddedCount);
		LOG_INFO(_T("MainDlg"), strContent);
	}

	m_csDeviceData.Unlock();
	RefreshDeviceCardsLayout();
	return bAdd;
}

// 查找卡片
CDeviceCard* CMFCUARTDlg::FindCardByAddr(CString strAddr)
{
	m_csDeviceData.Lock();
	CDeviceCard* pFoundCard = NULL;
	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		CDeviceCard* pCard = m_arrDeviceCards[i];
		if (pCard && pCard->GetShortAddr().CompareNoCase(strAddr) == 0)
		{
			pFoundCard = pCard;
			break;
		}
	}
	m_csDeviceData.Unlock();
	return pFoundCard;
}

// 删除卡片
BOOL CMFCUARTDlg::DeleteDeviceCard(UINT nDevAddr)
{
	m_csDeviceData.Lock(); 
	BOOL bDeleted = FALSE;
	CString strTargetAddr = FormatDeviceAddr(nDevAddr);

	int nFoundIndex = -1; 
	CDeviceCard* pCard = NULL;

	// 遍历数组：同时找卡片对象 + 记录索引
	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		pCard = m_arrDeviceCards[i];
		if (pCard && pCard->GetShortAddr().CompareNoCase(strTargetAddr) == 0)
		{
			nFoundIndex = i;
			break;
		}
	}

	if (nFoundIndex != -1)
	{
		pCard->DestroyWindow();
		delete pCard;
		pCard = nullptr;
		m_arrDeviceCards.RemoveAt(nFoundIndex);
		bDeleted = TRUE;

		// 添加日志
		CString strContent;
		strContent.Format(_T("Delete device card: [short address = %s]"), strTargetAddr.GetString());
		LOG_WARN(_T("MainDlg"), strContent);
	}
	else
	{
		CString strContent;
		strContent.Format(_T("Failed to delete the device card: Device [short address = %s] not found"), strTargetAddr.GetString());
		LOG_WARN(_T("MainDlg"), strContent);
	}

	m_csDeviceData.Unlock();
	RefreshDeviceCardsLayout();
	return bDeleted;
}

// 发送获取设备列表指令
BOOL CMFCUARTDlg::GetDeviceList()
{
	m_csDeviceData.Lock();
	m_arrDeviceItems.RemoveAll();
	m_csDeviceData.Unlock();
	m_evtDeviceListRecv.ResetEvent();

	// 发送指令获取设备数量和地址信息
	unsigned char hexCmd[] = { 0xA5, 0x08, 0x10, 0x00, 0x00, 0x00, 0x00, 0xAA };
	int nSent = m_serialPort.SendData(hexCmd, sizeof(hexCmd));

	if (nSent != sizeof(hexCmd))
	{
		LOG_ERROR(_T("MainDlg"), _T("Failed to send the device list command"));
		return FALSE;
	}

	// 等待响应
	DWORD dwTotalWait = 0;
	const DWORD dwMaxWait = 2000;
	const DWORD dwStepWait = 50;
	BOOL bEventTriggered = FALSE;

	while (dwTotalWait < dwMaxWait)
	{
		DWORD dwRet = WaitForSingleObject(m_evtDeviceListRecv, dwStepWait);
		if (dwRet == WAIT_OBJECT_0)
		{
			bEventTriggered = TRUE;
			break;
		}

		// 处理消息列队
		MSG msg;
		while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
		dwTotalWait += dwStepWait;
	}
	return bEventTriggered;
}

// 串口数据处理
LRESULT CMFCUARTDlg::OnSerialRawData(WPARAM wParam, LPARAM lParam)
{
	int nFrameLen = (int)wParam;
	RawSerialData* pRawData = (RawSerialData*)lParam;
	DeviceStatusInfo devInfo = { 0 };
	devInfo.bValid = FALSE;

	BOOL bNeedDelete = TRUE;

	//CString strRecvFrameHex;
	//if (pRawData && pRawData->buf && nFrameLen > 0)
	//{
	//	for (int i = 0; i < nFrameLen; i++)
	//	{
	//		strRecvFrameHex.AppendFormat(_T("%02X "), pRawData->buf[i]);
	//	}
	//}
	//CString strLogContent;
	//strLogContent.Format(_T("[处理] 主线程收到串口帧：长度=%d | 内容=%s"), nFrameLen, strRecvFrameHex.GetString());
	//LOG_INFO(_T("MainThreadRecv"), strLogContent);


	// 基础校验
	if (!pRawData || nFrameLen < 4 || pRawData->len != nFrameLen || !pRawData->buf ||
		pRawData->buf[0] != SERIAL_FRAME_HEAD || pRawData->buf[nFrameLen - 1] != SERIAL_FRAME_TAIL)
	{
		LOG_ERROR(_T("MainThreadRecv"), _T("Base verification failed! Frame length = %d | Frame header = 0x%02X | Frame tail = 0x%02X"),
			nFrameLen,
			(pRawData && pRawData->buf) ? pRawData->buf[0] : 0,
			(pRawData && pRawData->buf && nFrameLen > 0) ? pRawData->buf[nFrameLen - 1] : 0);
		bNeedDelete = FALSE; // 后续统一释放，避免重复delete
		goto Exit; // 跳转到统一释放逻辑
	}

	// 解析数据指令
	devInfo.DataCmd = pRawData->buf[2];
	switch (devInfo.DataCmd)
	{
	case 0x10: // 设备列表
	{
		CArray<DeviceItem, DeviceItem> arrNewItems;
		if (ParseDeviceListData(pRawData->buf, nFrameLen, arrNewItems))
		{
			m_csDeviceData.Lock();
			m_arrDeviceItems.RemoveAll();
			m_arrDeviceItems.Copy(arrNewItems);
			m_csDeviceData.Unlock();

			AddNewDeviceCards(arrNewItems);
			m_evtDeviceListRecv.SetEvent();	
		}
		devInfo.bValid = TRUE;
		break;
	}
	case 0x00: // 在线/温度/RSSI
		if (nFrameLen >= 8)
		{
			devInfo.DeviceAddr = (pRawData->buf[3] << 8) | pRawData->buf[4];
			devInfo.Temperature = pRawData->buf[5];
			devInfo.rssi = (CHAR)pRawData->buf[6];
			devInfo.bValid = TRUE;
		}
		break;
	case 0x01: // 设备状态
		if (nFrameLen >= 8)
		{
			devInfo.DeviceAddr = (pRawData->buf[3] << 8) | pRawData->buf[4];
			devInfo.DeviceStatus = pRawData->buf[5];
			devInfo.bValid = TRUE;
		}
		break;
	case 0x11: // LED状态
		if (nFrameLen >= 8)
		{
			devInfo.DeviceAddr = (pRawData->buf[3] << 8) | pRawData->buf[4];
			devInfo.LedStatus = pRawData->buf[5];
			devInfo.bValid = TRUE;
		}
		break;
	default: 
		devInfo.bValid = FALSE;
		LOG_WARN(_T("MainThreadRecv"), _T("Unknown data instruction = 0x%02X | Frame content = %s"),devInfo.DataCmd, strRecvFrameHex.GetString());
		break;
	}

	// 处理数据
	if (devInfo.bValid)
	{
		if (devInfo.DataCmd == 0x11)
		{
			HandleLedData(devInfo);
		}
		else if (devInfo.DataCmd != 0x10) 
		{
			HandleCommonData(devInfo);
		}
	}

Exit:
	// 统一释放内存（避免泄漏）
	if (bNeedDelete && pRawData)
	{
		delete pRawData;
		pRawData = nullptr; 
	}
	return 0;
}

void CMFCUARTDlg::HandleCommonData(const DeviceStatusInfo& devInfo)
{
	CString strTemp;
	CString strRssi;
	CString strLogContent;
	CString strDevAddr = FormatDeviceAddr(devInfo.DeviceAddr);
	CDeviceCard* pCard = FindCardByAddr(strDevAddr);
	if (!pCard)
	{
		return;
	}

	switch (devInfo.DataCmd)
	{
	case 0x00: // 在线/温感/RSSI
		pCard->SetConnected(TRUE);
		
		strTemp.Format(_T("Temperature: %d ℃"), devInfo.Temperature);		
		strRssi.Format(_T("RSSI: %d dBm"), devInfo.rssi);		
		strLogContent.Format(_T("Device [short address = %s] online - %s | %s"), strDevAddr.GetString(), strTemp.GetString(), strRssi.GetString());
		LOG_INFO(_T("DeviceStatus"), strLogContent);
		break;

	case 0x01: 
		if (devInfo.DeviceStatus == 0x01) // 设备离线
		{
			pCard->SetConnected(FALSE);
			pCard->ResetOnlineTime();
			pCard->AddDisconnectCount();
			int nDisconnect = pCard->GetDisconnectCount();
			pCard->SetDeviceInfo(pCard->GetMacAddr(), strDevAddr, _T("Disconnected."), nDisconnect);
		}

		if (devInfo.DeviceStatus == 0x10) // 设备解除关联
		{
			CString strContent;
			strContent.Format(_T("Device [short address = %s] remove the association"), strDevAddr.GetString());
			LOG_INFO(_T("DeviceStatus"), strContent);

			DeleteDeviceCard(devInfo.DeviceAddr);
		}
		break;

	case 0x02:
		pCard->SetConnected(TRUE);
		break;

	default:
		LOG_WARN(_T("HandleCommonData"), _T("Unsupported instruction type: 0x%02X"), devInfo.DataCmd);
		break;
	}
}

// 处理LED数据
void CMFCUARTDlg::HandleLedData(const DeviceStatusInfo& devInfo)
{
	CString strDevAddr = FormatDeviceAddr(devInfo.DeviceAddr);
	CDeviceCard* pCard = FindCardByAddr(strDevAddr);
	if (!pCard)
	{
		return;
	}

	if (devInfo.LedStatus == 0x00) // 关灯状态
	{
		pCard->LEDTurnOnButtons(TRUE);
		pCard->LEDTurnOffButtons(FALSE);
	}
	else if (devInfo.LedStatus == 0x01) // 开灯状态
	{
		pCard->LEDTurnOnButtons(FALSE);
		pCard->LEDTurnOffButtons(TRUE);
	}
}

// 串口断开处理函数
void CMFCUARTDlg::HandleSerialDisconnect()
{
	if (!m_bSerialConnected)
	{
		return;
	}
	m_bSerialConnected = FALSE;

	AfxMessageBox(_T("Serial port connection has been disconnected. The program is about to exit!"), MB_ICONERROR | MB_OK);

	// 安全释放资源
	KillTimer(ID_POLL_TIMER);
	KillTimer(ID_LAYOUT_REFRESH_TIMER);
	KillTimer(ID_SERIAL_CHECK_TIMER);

	m_serialPort.Close();

	m_csDeviceData.Lock();
	for (int i = 0; i < m_arrDeviceCards.GetSize(); i++)
	{
		delete m_arrDeviceCards[i];
	}
	m_arrDeviceCards.RemoveAll();
	m_arrDeviceItems.RemoveAll();
	m_csDeviceData.Unlock();

	// 安全退出程序
	PostMessage(WM_CLOSE);
	// 强制退出（备用，仅在PostMessage无效时使用）
	// PostQuitMessage(0);
}

// 定时器事件
void CMFCUARTDlg::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == ID_LAYOUT_REFRESH_TIMER)
	{
		KillTimer(ID_LAYOUT_REFRESH_TIMER);
		RefreshDeviceCardsLayout();
		return;
	}
	else if (nIDEvent == ID_SERIAL_CHECK_TIMER)
	{
		// 未建立串口连接，直接返回
		if (!m_bSerialConnected || !m_serialPort.IsOpen() || m_serialPort.GetComHandle() == INVALID_HANDLE_VALUE)
		{
			HandleSerialDisconnect();
			return;
		}

		else if (nIDEvent == ID_SERIAL_CHECK_TIMER)
		{
			// 未连接/串口未打开/句柄无效，直接触发断开
			if (!m_bSerialConnected || !m_serialPort.IsOpen() || m_serialPort.GetComHandle() == INVALID_HANDLE_VALUE)
			{
				LOG_WARN(_T("MainDlg"), _T("Serial port detection: Invalid handle / Serial port not opened"));
				HandleSerialDisconnect();
				return;
			}

			// 通过ClearCommError检测串口内核状态
			COMSTAT comStat = { 0 };
			DWORD dwErrors = 0;
			BOOL bComState = ClearCommError(m_serialPort.GetComHandle(), &dwErrors, &comStat);
			if (!bComState || dwErrors != 0)
			{
				// ClearCommError失败/串口有错误码，判定为串口断开
				LOG_ERROR(_T("MainDlg"), _T("Serial port connection has been disconnected!"));
				HandleSerialDisconnect();
				return;
			}

			// 检测串口对象的运行状态（防止线程挂死导致的逻辑断开）
			if (!m_serialPort.IsRecvThreadRunning())
			{
				LOG_ERROR(_T("MainDlg"), _T("Serial port disconnected: The receiving thread has stopped running."));
				HandleSerialDisconnect();
				return;
			}

			return;
		}
	}
	CDialogEx::OnTimer(nIDEvent);
}

