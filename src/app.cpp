// =====================================================================
// app.cpp —— 主应用程序窗口类实现(EP4MP)
// =====================================================================
#include "app.h"
#include "util.h"
#include "forms.h"
#include "report.h"
#include "project_file.h"
#include "theme.h"
#include "xlsx_writer.h"
#include "detail_plot.h"
#include <commctrl.h>
#include <richedit.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>

namespace
{
    constexpr int kToolbarH = 68;    // 顶部功能区工具栏高度(图标+文字大按钮)
    constexpr int kStatusH = 30;     // 底部状态栏高度(CAD 面板行)
    constexpr int kCmdH = 30;        // 底部命令栏高度(CAD 命令输入行)
    constexpr int kBufferH = 88;     // 底部固定输出缓冲区高度
    constexpr int kTreeW = 210;      // 左侧文件树宽度

    // 按字体测量文字宽度(像素)
    int textWidthPx(HFONT font, const std::wstring& s)
    {
        HDC hdc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(hdc, font);
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(hdc, s.c_str(), (int)s.size(), &sz);
        SelectObject(hdc, old);
        ReleaseDC(nullptr, hdc);
        return sz.cx;
    }

    // 选择文件夹(返回所选路径, 取消返回空串)
    std::wstring browseForFolder(HWND owner, const std::wstring& title)
    {
        BROWSEINFOW bi = {};
        bi.hwndOwner = owner;
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
        bi.lpszTitle = title.c_str();
        PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
        if (!pidl) return L"";
        wchar_t path[MAX_PATH] = { 0 };
        SHGetPathFromIDListW(pidl, path);
        CoTaskMemFree(pidl);
        return path;
    }

    // 紧凑时间戳(用于结果文件名去重): yyyyMMdd_HHmmss
    std::wstring fileStamp()
    {
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t buf[32];
        swprintf(buf, 32, L"%04d%02d%02d_%02d%02d%02d",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        return buf;
    }
}

// ---------------------------------------------------------------------
// 注册主窗口类
// ---------------------------------------------------------------------
bool TraverseApp::registerClass(HINSTANCE hInst)
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = TraverseApp::wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = appIcon();
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = className();
    return RegisterClassW(&wc) != 0;
}

// ---------------------------------------------------------------------
// 窗口过程
// ---------------------------------------------------------------------
LRESULT CALLBACK TraverseApp::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    TraverseApp* app = (TraverseApp*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        // 必须调用 DefWindowProc 完成标题设置, 否则窗口标题为空
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        app = (TraverseApp*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (app) app->onCreate(hwnd);
        return 0;
    case WM_SIZE:
        if (app) app->onSize();
        return 0;
    case WM_COMMAND:
        if (app) app->onCommand(wp);
        return 0;
    case WM_NOTIFY:
        if (app) app->onNotify(lp);
        return 0;
    case WM_DROPFILES:
        // 拖入文件: 点文件(.dat/.txt/.csv)自动展点, 工程文件(.ecppfm)直接打开
        if (app) app->onDropFiles((HDROP)wp);
        return 0;
    case WM_COPYDATA:
    {
        // 程序化"拖入文件"通道(dwData='DROP'): 自动化脚本/外部进程按同样逻辑投递文件路径
        COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lp;
        if (app && cds && cds->dwData == 0x44524F50 && cds->cbData >= sizeof(wchar_t))
        {
            std::wstring p((const wchar_t*)cds->lpData, cds->cbData / sizeof(wchar_t));
            if (!p.empty() && p.back() == L'\0') p.pop_back();
            app->onDropPath(p);
        }
        return TRUE;
    }
    case SDM_POINT_CLICK:
    case SDM_SEG_CLICK:
    case SDM_POINT_RCLICK:
    case SDM_SEG_RCLICK:
        if (app) app->onChartMsg(msg, wp);
        return 0;
    case WM_APP + 60:   // 拖入点文件后异步打开展点对话框(避免阻塞投递方)
        if (app && !app->m_dialogOpen)
        {
            app->m_dialogOpen = true;
            DetailPlotDialog dlg;
            dlg.showModal(app->m_hwnd, app->m_pendingDrop);
            app->m_dialogOpen = false;
            app->m_pendingDrop.clear();
        }
        return 0;
    case WM_PAINT:
        // 浅色简约背景: 白色菜单/功能区带 + 缓冲区带 + 命令栏带 + 状态栏带
        if (app)
        {
            int cmdTop = app->bufferTop() - kCmdH;
            paintMainBackdrop(hwnd, app->m_menuH, kToolbarH,
                              app->bufferTop(), kBufferH, cmdTop, kCmdH, kStatusH,
                              app->m_groupSeps.empty() ? nullptr : app->m_groupSeps.data(),
                              (int)app->m_groupSeps.size());
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;   // 由 WM_PAINT 统一绘制, 避免闪烁
    case WM_DRAWITEM:
    {
        // 功能区图标按钮 / CAD 状态栏面板
        const DRAWITEMSTRUCT* dis = (LPDRAWITEMSTRUCT)lp;
        int id = LOWORD(wp);
        if (id >= IDC_TRAV_PANEL && id <= IDC_VIEW_PANEL)
        {
            drawStatusPanel(hwnd, dis);
        }
        else
        {
            IconKind kind = IconKind::None;
            switch (id)
            {
            case IDC_BTN_NEW:      kind = IconKind::New; break;
            case IDC_BTN_OPEN:     kind = IconKind::Open; break;
            case IDC_BTN_SAVEPROJ: kind = IconKind::Save; break;
            case IDC_BTN_COMPUTE:  kind = IconKind::Compute; break;
            case IDC_BTN_SAVE:     kind = IconKind::Result; break;
            case IDC_BTN_CSV:      kind = IconKind::Csv; break;
            case IDC_BTN_XLSX:     kind = IconKind::Xlsx; break;
            case IDC_BTN_ITER:     kind = IconKind::Iter; break;
            case IDC_BTN_POINTS:   kind = IconKind::Points; break;
            default: break;
            }
            drawRibbonButton(hwnd, dis, kind, id == IDC_BTN_COMPUTE);
        }
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
        return onFormCtlColor(msg, wp, lp);
    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = 1380;
        mmi->ptMinTrackSize.y = 700;
        return 0;
    }
    case WM_DESTROY:
        if (app)
        {
            if (app->m_font) DeleteObject(app->m_font);
            if (app->m_resultsFont) DeleteObject(app->m_resultsFont);
            app->m_font = nullptr;
            app->m_resultsFont = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------
// 创建主窗口
// ---------------------------------------------------------------------
bool TraverseApp::create(HINSTANCE hInst, int nCmdShow)
{
    m_hwnd = CreateWindowExW(0, className(),
                             L"EP4MP — 附和导线近似平差",
                             WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 1600, 900,
                             nullptr, nullptr, hInst, this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    buildMenu(m_hwnd);
    SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, (LPARAM)appIcon());
    SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)appIcon());
    ShowWindow(m_hwnd, nCmdShow);
    UpdateWindow(m_hwnd);
    return true;
}

// ---------------------------------------------------------------------
// 顶部菜单栏(标准 Windows 菜单)
// ---------------------------------------------------------------------
void TraverseApp::buildMenu(HWND hwnd)
{
    HMENU bar = CreateMenu();

    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_FILE_NEW, L"新建导线(&N)\tCtrl+N");
    AppendMenuW(file, MF_STRING, IDM_FILE_OPEN, L"打开工程(&O)...\tCtrl+O");
    AppendMenuW(file, MF_STRING, IDM_FILE_SAVEPROJ, L"保存工程(&S)...\tCtrl+S");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_SAVERES, L"保存结果(txt)...");
    AppendMenuW(file, MF_STRING, IDM_FILE_SAVECSV, L"保存平差后完美数据(CSV)...");
    AppendMenuW(file, MF_STRING, IDM_FILE_XLSX, L"导出野外观测记录表(XLSX)...");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_EXIT, L"退出(&X)");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"文件(&F)");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_VIEW_GRAPH, L"图形视图");
    AppendMenuW(view, MF_STRING, IDM_VIEW_RESULT, L"成果视图");
    AppendMenuW(view, MF_STRING, IDM_VIEW_LOG, L"日志视图");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"视图(&V)");

    HMENU calc = CreatePopupMenu();
    AppendMenuW(calc, MF_STRING, IDM_CALC_COMPUTE, L"平差计算(&C)");
    AppendMenuW(calc, MF_STRING, IDM_CALC_ITER, L"迭代精算(&I)...");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)calc, L"计算(&C)");

    HMENU tools = CreatePopupMenu();
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_KNOWNS, L"已知点库...");
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_TERM, L"内置终端...");
    AppendMenuW(tools, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(tools, MF_STRING, IDM_TOOLS_DETAIL, L"展野外碎部点(&D)...");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)tools, L"工具(&T)");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_HELP_ABOUT, L"使用说明(&H)");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"帮助(&H)");

    SetMenu(hwnd, bar);
    DrawMenuBar(hwnd);
}

// ---------------------------------------------------------------------
// 窗口创建: 建字体与子控件
// ---------------------------------------------------------------------
void TraverseApp::onCreate(HWND hwnd)
{
    // 字体(较大字号)
    m_font = CreateFontW(-21, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    m_resultsFont = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_DONTCARE, L"宋体");

    // 测量菜单栏高度(菜单栏占客户区顶部)
    m_menuH = 24;
    {
        MENUBARINFO mbi = { sizeof(mbi) };
        if (GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi))
            m_menuH = mbi.rcBar.bottom - mbi.rcBar.top;
        if (m_menuH < 20) m_menuH = 24;
    }

    // ---- 创建顺序说明: 状态栏 STATIC 与成果区必须最先创建,
    //      保证自动化测试按"首个 Static / 首个 Edit 控件"定位时命中它们 ----
    // 状态栏
    m_status = CreateWindowExW(0, L"STATIC", L"就绪",
                               WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
                               0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_STATUS,
                               GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_status, WM_SETFONT, (WPARAM)m_font, TRUE);

    // 成果显示区(富文本: 超限标红、合格标绿; 位于"成果"标签页)
    LoadLibraryW(L"msftedit.dll");
    m_results = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                ES_MULTILINE | ES_READONLY,
                                0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_RESULTS,
                                GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_results, WM_SETFONT, (WPARAM)m_resultsFont, TRUE);
    SendMessageW(m_results, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(255, 255, 255));
    setColoredReport(L"【操作提示】\r\n"
                     L"1. 点击【新建导线】输入导线点个数(≥3), 测站图上将生成一条直线, 等间距排列导线点。\r\n"
                     L"2. 左键点击导线点或测段(或双击左侧文件树节点): 打开测站观测(ABBA)对话框, 按观测顺序录入:\r\n"
                     L"   ①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右(HR、V 按度/分/秒三栏分格输入)。\r\n"
                     L"3. 首点可直接输入起始边方位角, 或选坐标反算输入起始边终点坐标自动反算 α起。\r\n"
                     L"4. 右键点击导线点/测段: 重置; 鼠标悬停在点或边上可查看数据气泡。\r\n"
                     L"5. 【保存工程】可将整条导线保存为 .ecppfm 文件, 【打开工程】可直接恢复, 无需重设。\r\n"
                     L"6. 点击【平差计算】: 按附和导线近似平差方法计算, 结果显示在本视图。\r\n"
                     L"7. 点击【保存结果】: 将成果报告保存为 txt 文件; 【保存CSV】另存平差后完美数据。\r\n");

    // 顶部功能区工具栏(参照 AutoCAD 功能栏: 图标+文字大按钮, 按功能分组)
    struct { const wchar_t* text; int id; IconKind icon; bool groupStart; } btns[] = {
        { L"新建导线", IDC_BTN_NEW,      IconKind::New,     true  },
        { L"打开工程", IDC_BTN_OPEN,     IconKind::Open,    false },
        { L"保存工程", IDC_BTN_SAVEPROJ, IconKind::Save,    false },
        { L"平差计算", IDC_BTN_COMPUTE,  IconKind::Compute, true  },
        { L"保存结果", IDC_BTN_SAVE,     IconKind::Result,  false },
        { L"保存CSV",  IDC_BTN_CSV,      IconKind::Csv,     false },
        { L"导出记录表", IDC_BTN_XLSX,   IconKind::Xlsx,    false },
        { L"迭代精算", IDC_BTN_ITER,     IconKind::Iter,    false },
        { L"展碎部点", IDC_BTN_POINTS,   IconKind::Points,  true  },
    };
    m_groupSeps.clear();
    int x = 8;
    int by = m_menuH + 5;
    for (auto& b : btns)
    {
        if (b.groupStart && x > 8)
        {
            m_groupSeps.push_back(x - 3);
            x += 4;
        }
        int w = textWidthPx(m_font, b.text) + 22;
        if (w < 68) w = 68;
        HWND bt = CreateWindowExW(0, L"BUTTON", b.text,
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  BS_OWNERDRAW | BS_PUSHBUTTON,
                                  x, by, w, kToolbarH - 10, hwnd, (HMENU)(INT_PTR)b.id,
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(bt, WM_SETFONT, (WPARAM)m_font, TRUE);
        installButtonHover(bt);
        x += w + 6;
    }

    // 左侧文件树(导线点/测段)
    m_tree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                             TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT |
                             TVS_SHOWSELALWAYS,
                             0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_TREE,
                             GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_tree, WM_SETFONT, (WPARAM)m_font, TRUE);

    // 中部视图标签页(图形/成果/日志)
    m_tabs = CreateWindowExW(0, WC_TABCONTROLW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | TCS_FIXEDWIDTH,
                             0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_TABS,
                             GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_tabs, WM_SETFONT, (WPARAM)m_font, TRUE);
    {
        TCITEMW ti = { TCIF_TEXT };
        ti.pszText = (LPWSTR)L"图形";
        SendMessageW(m_tabs, TCM_INSERTITEMW, 0, (LPARAM)&ti);
        ti.pszText = (LPWSTR)L"成果";
        SendMessageW(m_tabs, TCM_INSERTITEMW, 1, (LPARAM)&ti);
        ti.pszText = (LPWSTR)L"日志";
        SendMessageW(m_tabs, TCM_INSERTITEMW, 2, (LPARAM)&ti);
    }

    // 测站图控件(图形视图)
    m_canvas = CreateWindowExW(0, StationDiagram::className(), L"",
                               WS_CHILD | WS_VISIBLE | WS_BORDER,
                               0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_CANVAS,
                               GetModuleHandleW(nullptr), &m_chart);
    m_chart.attach(&m_traverse, m_plane.get(), m_log, m_elev.get());

    // 日志视图(只读编辑框, 日志标签页)
    m_logView = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                WS_CHILD | WS_VSCROLL | WS_HSCROLL |
                                ES_MULTILINE | ES_READONLY,
                                0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_LOGVIEW,
                                GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_logView, WM_SETFONT, (WPARAM)m_resultsFont, TRUE);

    // 底部固定输出缓冲区(消息/命令结果, CAD 命令行上方的输出区)
    m_buffer = CreateWindowExW(0, L"EDIT", L"",
                               WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                               ES_MULTILINE | ES_READONLY,
                               0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_BUFFER,
                               GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_buffer, WM_SETFONT, (WPARAM)m_resultsFont, TRUE);
    appendBuffer(L"EP4MP 就绪。输入 help 查看命令, 或使用顶部菜单/功能区操作。");

    // 底部命令行(CAD 风格, 位于输出缓冲区与状态栏之间): "命令:" 标签 + 输入框
    {
        HWND lb = CreateWindowExW(0, L"STATIC", L"命令:", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                  0, 0, 0, 24, hwnd, (HMENU)(INT_PTR)IDC_CMD_LABEL,
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(lb, WM_SETFONT, (WPARAM)m_font, TRUE);
        m_cmdEdit = CreateWindowExW(0, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_CMD_EDIT,
                                    GetModuleHandleW(nullptr), nullptr);
        SendMessageW(m_cmdEdit, WM_SETFONT, (WPARAM)m_font, TRUE);
        m_cmdOldProc = (WNDPROC)SetWindowLongPtrW(m_cmdEdit, GWLP_WNDPROC,
                                                  (LONG_PTR)TraverseApp::cmdEditProc);
    }

    // CAD 状态栏面板(导线/标准/误差/视图, 点击可交互)
    {
        auto mkPanel = [&](int id)
        {
            HWND pn = CreateWindowExW(0, L"BUTTON", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                      BS_OWNERDRAW | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)id,
                                      GetModuleHandleW(nullptr), nullptr);
            SendMessageW(pn, WM_SETFONT, (WPARAM)m_font, TRUE);
            installButtonHover(pn);
            return pn;
        };
        m_travPanel = mkPanel(IDC_TRAV_PANEL);
        m_stdPanel = mkPanel(IDC_STD_PANEL);
        m_errPanel = mkPanel(IDC_ERR_PANEL);
        m_viewPanel = mkPanel(IDC_VIEW_PANEL);
        refreshStatusPanels();
    }

    rebuildTree();
    onSize();
    selectView(0);

    // 接受拖入文件(点文件自动展点 / 工程文件直接打开)
    DragAcceptFiles(hwnd, TRUE);
}

// ---------------------------------------------------------------------
// 布局(Windows 工业软件风格 + CAD 底部栏):
//   菜单栏 + 功能区工具栏 / 左侧文件树 + 中部标签页视图 /
//   底部固定输出缓冲区 / CAD 命令输入行 / CAD 状态栏面板
// ---------------------------------------------------------------------
void TraverseApp::onSize()
{
    if (!m_hwnd) return;
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;
    if (W <= 0 || H <= 0) return;

    int top = m_menuH + kToolbarH;      // 中部区域上沿
    int bTop = bufferTop();             // 缓冲区上沿
    int cmdTop = bTop - kCmdH;          // 命令栏上沿
    int midH = cmdTop - top;            // 中部区域高度(文件树/视图)
    if (midH < 80) midH = 80;
    int viewW = W - kTreeW;

    // 左侧文件树
    MoveWindow(m_tree, 0, top, kTreeW, midH, TRUE);

    // 中部标签页
    MoveWindow(m_tabs, kTreeW, top, viewW, midH, TRUE);
    RECT disp = { kTreeW + 1, top + 1, W - 1, cmdTop - 1 };
    TabCtrl_AdjustRect(m_tabs, FALSE, &disp);
    int cx = disp.left + 4, cy = disp.top + 2;
    int cw = disp.right - disp.left - 8;
    int chh = disp.bottom - disp.top - 4;
    if (cw < 80) cw = 80;
    if (chh < 60) chh = 60;

    // 三个视图控件重叠放置, 由 selectView 控制显示
    MoveWindow(m_canvas, cx, cy, cw, chh, TRUE);
    MoveWindow(m_results, cx, cy, cw, chh, TRUE);
    MoveWindow(m_logView, cx, cy, cw, chh, TRUE);

    // 底部固定输出缓冲区
    MoveWindow(m_buffer, kTreeW + 8, bTop + 5, viewW - 16, kBufferH - 10, TRUE);

    // CAD 命令输入行(缓冲区与状态栏之间)
    MoveWindow(GetDlgItem(m_hwnd, IDC_CMD_LABEL), 10, cmdTop + 4, 58, kCmdH - 8, TRUE);
    MoveWindow(m_cmdEdit, 70, cmdTop + 4, W - 90, kCmdH - 8, TRUE);

    // CAD 状态栏面板 + 消息区
    layoutStatusBar(W);
}

// 状态栏布局: 左侧四个交互面板 + 右侧消息区
void TraverseApp::layoutStatusBar(int W)
{
    int H = 0;
    {
        RECT rc;
        GetClientRect(m_hwnd, &rc);
        H = rc.bottom - rc.top;
    }
    int y = H - kStatusH + 3;
    int ph = kStatusH - 6;

    HWND panels[4] = { m_travPanel, m_stdPanel, m_errPanel, m_viewPanel };
    int x = 4;
    for (HWND pn : panels)
    {
        if (!pn) continue;
        std::wstring cap;
        wchar_t buf[128] = { 0 };
        GetWindowTextW(pn, buf, 128);
        cap = buf;
        int w = textWidthPx(m_font, cap) + 22;
        if (w < 70) w = 70;
        MoveWindow(pn, x, y, w, ph, TRUE);
        x += w + 2;
    }
    // 消息区占剩余宽度(CAD 状态栏右侧显示动态信息)
    int msgW = W - x - 8;
    if (msgW < 80) msgW = 80;
    MoveWindow(m_status, x, y + 4, msgW, ph - 6, TRUE);
}

// 底部缓冲区上沿 Y
int TraverseApp::bufferTop() const
{
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    return (rc.bottom - rc.top) - kStatusH - kCmdH - kBufferH;
}

// ---------------------------------------------------------------------
// 命令处理(工具按钮)
// 已有模态对话框打开时忽略重复点击, 防止对话框重入堆叠
// ---------------------------------------------------------------------
void TraverseApp::onCommand(WPARAM wp)
{
    if (m_dialogOpen) return;
    m_dialogOpen = true;
    switch (LOWORD(wp))
    {
    case IDC_BTN_NEW:
        newTraverse();
        break;
    case IDC_BTN_OPEN:
        openProject();
        break;
    case IDC_BTN_SAVEPROJ:
        saveProject();
        break;
    case IDC_BTN_COMPUTE:
        doCompute(false);
        break;
    case IDC_BTN_SAVE:
        saveResults();
        break;
    case IDC_BTN_CSV:
        saveAdjustedCsv();
        break;
    case IDC_BTN_XLSX:
        saveObservationXlsx();
        break;
    case IDC_BTN_ITER:
        runPerfectIteration();
        break;
    case IDC_BTN_LOG:
        showLog();
        break;
    case IDC_BTN_KNOWNS:
        showKnownPoints();
        break;
    case IDC_BTN_TERM:
        showTerminal();
        break;
    case IDC_BTN_HELP:
        showHelp();
        break;
    case IDC_BTN_POINTS:
        openDetailPlot();
        break;
    // ---- CAD 状态栏面板 ----
    case IDC_STD_PANEL:
        onStdPanelMenu();
        break;
    case IDC_ERR_PANEL:
        onErrPanelMenu();
        break;
    case IDC_VIEW_PANEL:
        selectView((m_curTab + 1) % 3);
        break;
    case IDC_TRAV_PANEL:
        // 导线面板: 显示提示(空导线时引导新建)
        if (m_traverse.n() < 1)
        {
            setStatus(L"尚未新建导线 — 点击【新建导线】或输入命令 new 开始");
            appendBuffer(L"提示: 输入 new <点数> 可快速新建导线");
        }
        break;
    // ---- 底部命令输入框回车 ----
    case IDC_CMD_EXEC:
        execCommandLine();
        break;
    // ---- 菜单命令 ----
    case IDM_FILE_NEW:      newTraverse(); break;
    case IDM_FILE_OPEN:     openProject(); break;
    case IDM_FILE_SAVEPROJ: saveProject(); break;
    case IDM_FILE_SAVERES:  saveResults(); break;
    case IDM_FILE_SAVECSV:  saveAdjustedCsv(); break;
    case IDM_FILE_XLSX:     saveObservationXlsx(); break;
    case IDM_FILE_EXIT:     PostMessageW(m_hwnd, WM_CLOSE, 0, 0); break;
    case IDM_VIEW_GRAPH:    selectView(0); break;
    case IDM_VIEW_RESULT:   selectView(1); break;
    case IDM_VIEW_LOG:      showLog(); break;
    case IDM_CALC_COMPUTE:  doCompute(false); break;
    case IDM_CALC_ITER:     runPerfectIteration(); break;
    case IDM_TOOLS_KNOWNS:  showKnownPoints(); break;
    case IDM_TOOLS_TERM:    showTerminal(); break;
    case IDM_TOOLS_DETAIL:  openDetailPlot(); break;
    case IDM_HELP_ABOUT:    showHelp(); break;
    case IDC_STANDARD:
    {
        // 误差评定标准切换(兼容旧下拉框路径; 当前入口为状态栏面板)
        if (!m_standardCombo) break;
        LRESULT sel = SendMessageW(m_standardCombo, CB_GETCURSEL, 0, 0);
        if (sel >= 0)
        {
            m_standardIdx = (int)sel;
            m_traverse.standardIdx = m_standardIdx;
            m_log->info(L"误差评定标准: " + limitSpecs()[m_standardIdx].name);
        }
        break;
    }
    case IDC_ERRPCT:
    {
        // 迭代精算随机误差百分比切换(兼容旧下拉框路径; 当前入口为状态栏面板)
        if (!m_errorCombo) break;
        LRESULT sel = SendMessageW(m_errorCombo, CB_GETCURSEL, 0, 0);
        if (sel >= 0)
        {
            const int pcts[] = { 0, 5, 10, 20, 30, 40, 50, 60, 80, 100 };
            m_traverse.errorPct = pcts[sel];
            m_log->info(L"随机误差幅度: " + fmtInt(m_traverse.errorPct) + L"%限差");
        }
        break;
    }
    }
    m_dialogOpen = false;
}

// ---------------------------------------------------------------------
// 控件通知: 标签页切换 + 文件树双击/右键
// ---------------------------------------------------------------------
void TraverseApp::onNotify(LPARAM lp)
{
    NMHDR* nm = (NMHDR*)lp;
    if (nm->idFrom == IDC_TABS && nm->code == TCN_SELCHANGE)
    {
        selectView((int)TabCtrl_GetCurSel(m_tabs));
        return;
    }
    if (nm->idFrom != IDC_TREE) return;
    if (nm->code != NM_DBLCLK && nm->code != NM_RETURN && nm->code != NM_RCLICK)
        return;

    HTREEITEM hitItem = TreeView_GetSelection(m_tree);
    bool right = (nm->code == NM_RCLICK);
    if (right)
    {
        // 右键: 按光标位置命中节点
        DWORD pos = GetMessagePos();
        POINT pt = { (LONG)(short)LOWORD(pos), (LONG)(short)HIWORD(pos) };
        ScreenToClient(m_tree, &pt);
        TVHITTESTINFO ht = { { pt.x, pt.y } };
        hitItem = (HTREEITEM)SendMessageW(m_tree, TVM_HITTEST, 0, (LPARAM)&ht);
        if (!hitItem || !(ht.flags & TVHT_ONITEMLABEL)) return;
    }
    if (!hitItem) return;

    TVITEMW it = {};
    it.hItem = hitItem;
    it.mask = TVIF_PARAM;
    if (!TreeView_GetItem(m_tree, &it)) return;
    LPARAM p = (LPARAM)it.lParam;
    bool seg = (p & 0x10000000) != 0;
    int idx = (int)(p & 0x0FFFFFFF);
    if (seg)
        onChartMsg(right ? SDM_SEG_RCLICK : SDM_SEG_CLICK, idx);
    else
        onChartMsg(right ? SDM_POINT_RCLICK : SDM_POINT_CLICK, idx);
}

// ---------------------------------------------------------------------
// 重建左侧文件树(导线点 + 测段)
// ---------------------------------------------------------------------
void TraverseApp::rebuildTree()
{
    if (!m_tree) return;
    SendMessageW(m_tree, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(m_tree);

    std::wstring root = L"导线工程";
    if (m_traverse.n() > 0)
        root += L"(" + fmtInt(m_traverse.n()) + L"点)";
    else
        root += L"(空)";

    TVINSERTSTRUCTW ins = {};
    ins.hParent = TVI_ROOT;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | TVIF_PARAM;
    ins.item.pszText = (LPWSTR)root.c_str();
    ins.item.lParam = -1;
    HTREEITEM rootItem = (HTREEITEM)SendMessageW(m_tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);

    for (int i = 0; i < m_traverse.n(); i++)
    {
        const TraversePoint& p = m_traverse.points()[i];
        std::wstring pt = p.name + L" — " + (p.known ? L"已知点" : L"待定点");
        if (p.known)
            pt += L" [" + fmtDouble(p.x, 3) + L", " + fmtDouble(p.y, 3) + L"]";
        ins.hParent = rootItem;
        ins.item.pszText = (LPWSTR)pt.c_str();
        ins.item.lParam = i;
        HTREEITEM ptItem = (HTREEITEM)SendMessageW(m_tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);

        if (i < m_traverse.sideCount())
        {
            std::wstring seg = L"测段→" + m_traverse.points()[m_traverse.sideEndIndex(i)].name;
            const Observation& ob = m_traverse.segs()[i];
            if (ob.hasHD || ob.hasSD || ob.hasVD)
                seg += L" (已录入)";
            ins.hParent = ptItem;
            ins.item.pszText = (LPWSTR)seg.c_str();
            ins.item.lParam = 0x10000000 | i;
            SendMessageW(m_tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
        }
    }
    TreeView_Expand(m_tree, rootItem, TVE_EXPAND);
    SendMessageW(m_tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(m_tree, nullptr, TRUE);
}

// ---------------------------------------------------------------------
// 切换标签页视图(0图形/1成果/2日志)
// ---------------------------------------------------------------------
void TraverseApp::selectView(int tab)
{
    if (tab < 0 || tab > 2) tab = 0;
    m_curTab = tab;
    if (m_tabs) TabCtrl_SetCurSel(m_tabs, tab);
    ShowWindow(m_canvas, tab == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(m_results, tab == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(m_logView, tab == 2 ? SW_SHOW : SW_HIDE);
    if (tab == 2) refreshLogView();
    if (m_viewPanel) refreshStatusPanels();
}

// 刷新日志视图文本
void TraverseApp::refreshLogView()
{
    if (!m_logView) return;
    std::wstring text = m_log ? m_log->recentText() : std::wstring(L"(无日志)");
    SetWindowTextW(m_logView, text.c_str());
    SendMessageW(m_logView, EM_SETSEL, (WPARAM)text.size(), (LPARAM)text.size());
    SendMessageW(m_logView, EM_SCROLLCARET, 0, 0);
}

// ---------------------------------------------------------------------
// 底部固定输出缓冲区: 追加一行文本(自动滚动到底)
// ---------------------------------------------------------------------
void TraverseApp::appendBuffer(const std::wstring& text)
{
    if (!m_buffer || text.empty()) return;
    // 控制缓冲区长度, 防止无限增长
    int len = (int)GetWindowTextLengthW(m_buffer);
    if (len > 40000)
    {
        SendMessageW(m_buffer, EM_SETSEL, 0, 8000);
        SendMessageW(m_buffer, EM_REPLACESEL, FALSE, (LPARAM)L"");
    }
    SendMessageW(m_buffer, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    std::wstring line = text;
    if (line.back() != L'\n') line += L"\r\n";
    SendMessageW(m_buffer, EM_REPLACESEL, FALSE, (LPARAM)line.c_str());
    SendMessageW(m_buffer, EM_SCROLLCARET, 0, 0);
}

// ---------------------------------------------------------------------
// 底部命令输入框: 子类化, 回车执行 + 上下键历史(CAD 式命令栏)
// ---------------------------------------------------------------------
LRESULT CALLBACK TraverseApp::cmdEditProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    HWND main = GetParent(h);
    TraverseApp* app = (TraverseApp*)GetWindowLongPtrW(main, GWLP_USERDATA);
    if (m == WM_KEYDOWN && app)
    {
        if (w == VK_RETURN)
        {
            PostMessageW(main, WM_COMMAND, MAKEWPARAM(IDC_CMD_EXEC, 0), 0);
            return 0;
        }
        if (w == VK_ESCAPE)
        {
            SetWindowTextW(h, L"");
            app->m_cmdHistIdx = -1;
            return 0;
        }
        if (w == VK_UP || w == VK_DOWN)
        {
            int n = (int)app->m_cmdHistory.size();
            if (n > 0)
            {
                int idx = app->m_cmdHistIdx;
                if (w == VK_UP) idx = (idx <= 0) ? n - 1 : idx - 1;
                else if (idx >= 0) idx = (idx >= n - 1) ? -1 : idx + 1;
                if (idx >= 0 && idx < n)
                {
                    SetWindowTextW(h, app->m_cmdHistory[(size_t)idx].c_str());
                    app->m_cmdHistIdx = idx;
                }
                else
                {
                    SetWindowTextW(h, L"");
                    app->m_cmdHistIdx = -1;
                }
                SendMessageW(h, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
            }
            return 0;
        }
    }
    if (app && app->m_cmdOldProc)
        return CallWindowProcW(app->m_cmdOldProc, h, m, w, l);
    return DefWindowProcW(h, m, w, l);
}

// 执行命令输入框中的一行命令
void TraverseApp::execCommandLine()
{
    if (!m_cmdEdit) return;
    wchar_t buf[1024] = { 0 };
    GetWindowTextW(m_cmdEdit, buf, 1024);
    SetWindowTextW(m_cmdEdit, L"");
    std::wstring line = trim(buf);
    if (line.empty()) return;
    m_cmdHistory.push_back(line);
    m_cmdHistIdx = -1;
    appendBuffer(L"> " + line);
    std::wstring out = execTerminalCommand(line);
    if (!out.empty()) appendBuffer(out);
    SetFocus(m_cmdEdit);
}

// ---------------------------------------------------------------------
// CAD 状态栏面板: 文字刷新
// ---------------------------------------------------------------------
void TraverseApp::refreshStatusPanels()
{
    std::wstring trav = L"导线: ";
    if (m_traverse.n() < 1)
        trav += L"空";
    else
        trav += fmtInt(m_traverse.n()) + L"点·"
                + std::wstring(m_traverse.isClosed() ? L"闭合" :
                               m_traverse.travType() == Traverse::kNetwork ? L"导线网" : L"附合");
    if (m_travPanel) SetWindowTextW(m_travPanel, trav.c_str());

    std::wstring std = L"标准: ";
    {
        const std::vector<LimitSpec>& specs = limitSpecs();
        int si = m_standardIdx;
        if (si < 0 || si >= (int)specs.size()) si = 0;
        std += specs[(size_t)si].name;
    }
    if (m_stdPanel) SetWindowTextW(m_stdPanel, std.c_str());

    std::wstring err = L"误差: ";
    err += (m_traverse.errorPct <= 0) ? L"无" : (fmtInt(m_traverse.errorPct) + L"%");
    if (m_errPanel) SetWindowTextW(m_errPanel, err.c_str());

    std::wstring view = L"视图: ";
    view += (m_curTab == 0) ? L"图形" : (m_curTab == 1) ? L"成果" : L"日志";
    if (m_viewPanel) SetWindowTextW(m_viewPanel, view.c_str());

    RECT rc;
    GetClientRect(m_hwnd, &rc);
    layoutStatusBar(rc.right - rc.left);
}

// 标准面板: 弹出选择菜单
void TraverseApp::onStdPanelMenu()
{
    const std::vector<LimitSpec>& specs = limitSpecs();
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < specs.size(); i++)
        AppendMenuW(menu, MF_STRING, 7000 + (UINT)i, specs[i].name.c_str());
    RECT r;
    GetWindowRect(m_stdPanel, &r);
    int sel = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON,
                                  r.left, r.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(menu);
    if (sel < 7000 || sel >= 7000 + (int)specs.size()) return;
    int idx = sel - 7000;
    m_standardIdx = idx;
    m_traverse.standardIdx = idx;
    m_log->info(L"误差评定标准: " + specs[(size_t)idx].name);
    refreshStatusPanels();
}

// 误差面板: 弹出选择菜单
void TraverseApp::onErrPanelMenu()
{
    struct PctOpt { const wchar_t* text; int v; };
    const PctOpt opts[] = {
        { L"无误差", 0 }, { L"5%", 5 }, { L"10%", 10 }, { L"20%", 20 },
        { L"30%", 30 }, { L"40%", 40 }, { L"50%", 50 }, { L"60%", 60 },
        { L"80%", 80 }, { L"100%", 100 },
    };
    HMENU menu = CreatePopupMenu();
    for (int i = 0; i < (int)(sizeof(opts) / sizeof(opts[0])); i++)
        AppendMenuW(menu, MF_STRING, 7100 + i, opts[i].text);
    RECT r;
    GetWindowRect(m_errPanel, &r);
    int sel = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON,
                                  r.left, r.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(menu);
    if (sel < 7100 || sel >= 7100 + (int)(sizeof(opts) / sizeof(opts[0]))) return;
    int v = opts[sel - 7100].v;
    m_traverse.errorPct = v;
    syncErrorPctCombo();
    m_log->info(L"随机误差幅度: " + fmtInt(v) + L"%限差");
    refreshStatusPanels();
}

// ---------------------------------------------------------------------
// 展野外碎部点(单独功能)
// ---------------------------------------------------------------------
void TraverseApp::openDetailPlot()
{
    // 由 onCommand 进入时 m_dialogOpen 已置位: 先释放再进入模态, 退出后恢复
    m_dialogOpen = false;
    DetailPlotDialog dlg;
    dlg.showModal(m_hwnd, L"");
    m_dialogOpen = true;
    m_log->info(L"展野外碎部点对话框已关闭");
}

// ---------------------------------------------------------------------
// 拖入文件分派: 点文件(.dat/.txt/.csv)自动展点; 工程文件(.ecppfm)直接打开
// ---------------------------------------------------------------------
void TraverseApp::onDropFiles(HDROP drop)
{
    UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    if (n == 0)
    {
        DragFinish(drop);
        return;
    }
    wchar_t path[MAX_PATH] = { 0 };
    DragQueryFileW(drop, 0, path, MAX_PATH);
    DragFinish(drop);
    onDropPath(std::wstring(path));
}

void TraverseApp::onDropPath(const std::wstring& path)
{
    if (path.empty()) return;

    std::wstring lower = path;
    for (wchar_t& c : lower) c = (wchar_t)towlower(c);
    auto ends = [&](const wchar_t* ext) -> bool
    {
        size_t el = wcslen(ext);
        return lower.size() >= el && lower.compare(lower.size() - el, el, ext) == 0;
    };

    if (ends(L".ecppfm"))
    {
        std::wstring err;
        if (applyProjectFile(path, err))
        {
            appendBuffer(L"已拖入并打开工程: " + path);
        }
        else
        {
            m_log->error(L"拖入工程打开失败: " + path + L" " + err);
            MessageBoxW(m_hwnd, (L"工程文件打开失败:\r\n" + err).c_str(),
                        L"打开工程", MB_OK | MB_ICONERROR);
        }
        return;
    }
    if (ends(L".dat") || ends(L".txt") || ends(L".csv"))
    {
        // 拖入点文件: 异步打开展碎部点窗口并载入(不阻塞投递方)
        if (m_dialogOpen)
        {
            setStatus(L"已有对话框打开, 请先关闭后再拖入文件");
            return;
        }
        m_pendingDrop = path;
        PostMessageW(m_hwnd, WM_APP + 60, 0, 0);
        m_log->info(L"拖入点文件, 正在展点: " + path);
        return;
    }
    setStatus(L"不支持的文件类型, 请拖入点文件(.dat/.txt/.csv)或工程文件(.ecppfm)");
    appendBuffer(L"拖入文件被忽略(不支持的类型): " + path);
}

// ---------------------------------------------------------------------
// 测站图点击通知
// 已有模态对话框打开时忽略排队中的点击, 防止对话框重入堆叠
// ---------------------------------------------------------------------
void TraverseApp::onChartMsg(UINT msg, WPARAM wp)
{
    if (m_dialogOpen) return;
    m_dialogOpen = true;
    int i = (int)wp;
    // 索引越界保护(导线尚未建立或索引无效时忽略)
    if (i < 0 || i >= m_traverse.n())
    {
        m_dialogOpen = false;
        return;
    }
    if ((msg == SDM_SEG_CLICK || msg == SDM_SEG_RCLICK) && i >= m_traverse.sideCount())
    {
        m_dialogOpen = false;
        return;
    }
    if (msg == SDM_POINT_CLICK)
    {
        // 左键点击导线点: 打开测站观测(ABBA)对话框
        TraversePoint& pt = m_traverse.points()[i];
        bool hasFore = i < m_traverse.sideCount();
        Observation* fore = hasFore ? &m_traverse.segs()[i] : nullptr;
        const TraversePoint* forePt = hasFore ? &m_traverse.points()[m_traverse.sideEndIndex(i)] : nullptr;
        bool hasBack = (i >= 1) || m_traverse.isClosed();
        const TraversePoint* backPt = hasBack
            ? &m_traverse.points()[m_traverse.isClosed() && i == 0 ? m_traverse.n() - 1 : i - 1] : nullptr;
        std::wstring backTarget = hasBack ? backPt->name : L"";
        std::wstring foreTarget = hasFore ? forePt->name : L"";
        StationDialog dlg;
        if (dlg.showModal(m_hwnd, pt, fore, forePt, backPt, i, m_traverse.n(), backTarget, foreTarget, false,
                          m_traverse.isClosed()))
        {
            m_log->info(L"测站[" + m_traverse.pointLabel(i) + L"] 观测(ABBA)已设置");
            m_computed = false;    // 数据变化, 旧成果失效
            InvalidateRect(m_canvas, nullptr, TRUE);
            setStatus(L"测站 " + pt.name + L" 观测(ABBA)已设置, 请继续输入其它数据");
        }
    }
    else if (msg == SDM_SEG_CLICK)
    {
        // 左键点击测段: 同样打开该测站观测(ABBA)对话框, 焦点置于"②前视盘左"
        TraversePoint& pt = m_traverse.points()[i];
        Observation& fore = m_traverse.segs()[i];
        const TraversePoint* forePt = &m_traverse.points()[m_traverse.sideEndIndex(i)];
        bool hasBack = (i >= 1) || m_traverse.isClosed();
        const TraversePoint* backPt = hasBack
            ? &m_traverse.points()[m_traverse.isClosed() && i == 0 ? m_traverse.n() - 1 : i - 1] : nullptr;
        std::wstring backTarget = hasBack ? backPt->name : L"";
        std::wstring foreTarget = forePt->name;
        StationDialog dlg;
        if (dlg.showModal(m_hwnd, pt, &fore, forePt, backPt, i, m_traverse.n(), backTarget, foreTarget, true,
                          m_traverse.isClosed()))
        {
            m_log->info(L"测站[" + m_traverse.pointLabel(i) + L"] 前视观测(②③)已录入");
            m_computed = false;
            InvalidateRect(m_canvas, nullptr, TRUE);
            setStatus(L"测站 " + pt.name + L" 前视观测已录入");
        }
    }
    else if (msg == SDM_POINT_RCLICK)
    {
        // 右键点击导线点: 重置
        if (MessageBoxW(m_hwnd, (L"确定要重置导线点 [" + m_traverse.points()[i].name + L"] 的全部设置吗?").c_str(),
                        L"重置确认", MB_YESNO | MB_ICONQUESTION) == IDYES)
        {
            TraversePoint p;
            p.name = L"P" + fmtInt(i + 1);
            m_traverse.points()[i] = p;
            m_log->info(L"导线点[" + p.name + L"] 已重置");
            m_computed = false;
            InvalidateRect(m_canvas, nullptr, TRUE);
            setStatus(L"导线点 " + p.name + L" 已重置");
        }
    }
    else if (msg == SDM_SEG_RCLICK)
    {
        // 右键点击测段: 重置
        if (MessageBoxW(m_hwnd, (L"确定要重置测段 [" + m_traverse.sideLabel(i) + L"] 的观测数据吗?").c_str(),
                        L"重置确认", MB_YESNO | MB_ICONQUESTION) == IDYES)
        {
            m_traverse.segs()[i] = Observation();
            m_log->info(L"测段[" + m_traverse.sideLabel(i) + L"] 已重置");
            m_computed = false;
            InvalidateRect(m_canvas, nullptr, TRUE);
            setStatus(L"测段 " + m_traverse.sideLabel(i) + L" 已重置");
        }
    }
    rebuildTree();   // 数据可能已变化, 刷新文件树显示
    m_dialogOpen = false;
}

// ---------------------------------------------------------------------
// 新建导线
// ---------------------------------------------------------------------
void TraverseApp::newTraverse()
{
    NewTraverseDialog dlg;
    int n = 0, type = 0;
    if (!dlg.showModal(m_hwnd, n, type)) return;
    applyNewTraverse(n, type);
}

// 直接按点数新建(终端指令 new 使用, 绕过对话框); type: 0 附合 / 1 闭合 / 2 导线网
void TraverseApp::applyNewTraverse(int n, int type)
{
    m_traverse.setup(n, type);
    m_plane.reset();
    m_elev.reset();
    m_ls.reset();
    m_report.clear();
    m_computed = false;
    m_chart.attach(&m_traverse, m_plane.get(), m_log, m_elev.get());
    syncErrorPctCombo();

    std::wstring typeHint;
    if (m_traverse.isClosed())
        typeHint = L"闭合导线: 首点设为已知点并输入起始边方位角; 每个测站(含首、末测站)录入完整测回, 末测段闭合回起点(P1)。\r\n";
    else if (m_traverse.travType() == Traverse::kNetwork)
        typeHint = L"导线网: 首、末点设为已知点并输入坐标, 起/终边方位角可不输; 中间可设更多已知点, 以最小二乘整体平差。\r\n";
    else
        typeHint = L"附合导线: 首、末点应设为已知点并分别输入起始边、终边方位角。\r\n";
    setColoredReport(L"已新建导线, 共 " + fmtInt(n) + L" 个导线点。\r\n"
                     + typeHint +
                     L"左键点击导线点或测段打开测站观测(ABBA)对话框:\r\n"
                     L"①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右(角度按度/分/秒三栏输入)。\r\n");
    m_log->info(L"新建导线: 点数=" + fmtInt(n) + L", 类型="
                + fmtInt(m_traverse.travType()));
    setStatus(L"已新建 " + fmtInt(n) + L" 个点的导线, 请设置点属性并输入观测数据");
    appendBuffer(L"新建导线: " + fmtInt(n) + L" 个点("
                 + std::wstring(m_traverse.isClosed() ? L"闭合" :
                                m_traverse.travType() == Traverse::kNetwork ? L"导线网" : L"附合") + L")");
    rebuildTree();
    refreshStatusPanels();
    InvalidateRect(m_canvas, nullptr, TRUE);
}

// 随机误差百分比下拉框与导线数据同步
void TraverseApp::syncErrorPctCombo()
{
    if (!m_errorCombo) return;
    const int pcts[] = { 0, 5, 10, 20, 30, 40, 50, 60, 80, 100 };
    int sel = 0;
    for (int i = 0; i < (int)(sizeof(pcts) / sizeof(pcts[0])); i++)
    {
        if (pcts[i] == m_traverse.errorPct)
        {
            sel = i;
            break;
        }
    }
    SendMessageW(m_errorCombo, CB_SETCURSEL, (WPARAM)sel, 0);
}

// ---------------------------------------------------------------------
// 打开工程(.ecppfm): 恢复整条导线, 无需重设
// ---------------------------------------------------------------------
void TraverseApp::openProject()
{
    OPENFILENAMEW ofn = {};
    wchar_t path[1024] = L"";
    std::wstring filter = L"工程文件 (*.ecppfm)";
    filter.push_back(L'\0');
    filter += L"*.ecppfm";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = 1024;
    ofn.lpstrDefExt = L"ecppfm";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring err;
    if (!applyProjectFile(std::wstring(path), err))
    {
        m_log->error(L"工程打开失败: " + std::wstring(path) + L" " + err);
        MessageBoxW(m_hwnd, (L"工程文件打开失败:\r\n" + err).c_str(),
                    L"打开工程", MB_OK | MB_ICONERROR);
    }
}

// 直接按路径打开工程(终端指令 open 使用, 绕过文件对话框); 成功返回 true
bool TraverseApp::applyProjectFile(const std::wstring& path, std::wstring& err)
{
    Traverse tr;
    if (!ProjectFile::load(tr, path, err)) return false;

    m_traverse = std::move(tr);
    m_plane.reset();
    m_elev.reset();
    m_report.clear();
    m_computed = false;
    m_chart.attach(&m_traverse, m_plane.get(), m_log, m_elev.get());
    // 同步误差评定标准选择
    m_standardIdx = m_traverse.standardIdx;
    if (m_standardIdx < 0 || m_standardIdx >= (int)limitSpecs().size()) m_standardIdx = 1;
    if (m_standardCombo) SendMessageW(m_standardCombo, CB_SETCURSEL, (WPARAM)m_standardIdx, 0);
    // 同步随机误差百分比(0~100)
    if (m_traverse.errorPct < 0) m_traverse.errorPct = 0;
    if (m_traverse.errorPct > 100) m_traverse.errorPct = 100;
    syncErrorPctCombo();

    setColoredReport(L"已打开工程, 共 " + fmtInt(m_traverse.n()) + L" 个导线点, 数据已完整恢复。\r\n"
                     L"可继续录入观测数据, 或点击【平差计算】直接计算。\r\n");
    m_log->info(L"工程已打开: " + path + L" (点数=" + fmtInt(m_traverse.n()) + L")");
    setStatus(L"已打开工程(点数 " + fmtInt(m_traverse.n()) + L"), 无需重设导线");
    appendBuffer(L"已打开工程: " + path + L" (" + fmtInt(m_traverse.n()) + L" 点)");
    rebuildTree();
    refreshStatusPanels();
    InvalidateRect(m_canvas, nullptr, TRUE);
    return true;
}

// ---------------------------------------------------------------------
// 保存工程(.ecppfm): 保存整条导线数据, 下次可直接打开
// ---------------------------------------------------------------------
void TraverseApp::saveProject()
{
    if (m_traverse.n() < 1)
    {
        MessageBoxW(m_hwnd, L"当前没有导线数据, 请先【新建导线】或【打开工程】。",
                    L"保存工程", MB_OK | MB_ICONINFORMATION);
        return;
    }

    OPENFILENAMEW ofn = {};
    wchar_t path[1024] = L"导线工程.ecppfm";
    std::wstring filter = L"工程文件 (*.ecppfm)";
    filter.push_back(L'\0');
    filter += L"*.ecppfm";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = 1024;
    ofn.lpstrDefExt = L"ecppfm";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring err;
    if (!ProjectFile::save(m_traverse, path, err))
    {
        m_log->error(L"工程保存失败: " + std::wstring(path) + L" " + err);
        MessageBoxW(m_hwnd, (L"工程文件保存失败:\r\n" + err).c_str(),
                    L"保存工程", MB_OK | MB_ICONERROR);
        return;
    }
    m_log->info(L"工程已保存: " + std::wstring(path) + L" (点数=" + fmtInt(m_traverse.n()) + L")");
    MessageBoxW(m_hwnd, (L"工程已保存到:\r\n" + std::wstring(path)).c_str(),
                L"保存工程", MB_OK | MB_ICONINFORMATION);
    setStatus(L"工程已保存: " + std::wstring(path));
    appendBuffer(L"工程已保存: " + std::wstring(path));
}

// ---------------------------------------------------------------------
// 执行平差计算(平面与高程分别进行, 各自独立检查)
// failDetails 非空时, 失败(返回 false)会写入具体的缺失/错误数据说明
// ---------------------------------------------------------------------
bool TraverseApp::doCompute(bool silentErrors, std::wstring* failDetails)
{
    if (failDetails) failDetails->clear();
    // 读取所选误差评定标准并应用到平差器限差
    // (选"不评定"时内部仍按图根限差给出常规结论, 但不输出评定小节)
    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = m_standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;   // 默认图根
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = spec ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;
    std::wstring planeErr = m_traverse.validatePlane();
    std::wstring elevErr = m_traverse.validateElev();
    m_plane.reset();
    m_elev.reset();
    m_ls.reset();

    std::wstring missing;
    if (m_traverse.isClosed())
    {
        // ---- 闭合导线: 最小二乘严密平差(平面+高程一体) ----
        if (!planeErr.empty())
        {
            missing += L"【平面数据】\r\n" + planeErr;
        }
        else
        {
            auto ls = std::make_unique<LeastSquaresAdjust>();
            std::wstring e;
            if (!buildLeastSquaresFromTraverse(*ls, m_traverse, e) || !ls->compute(e))
                missing += L"【最小二乘平差】\r\n" + e + L"\r\n";
            else
                m_ls = std::move(ls);
        }
        if (!elevErr.empty())
            missing += L"【高程数据】\r\n" + elevErr;
    }
    else
    {
        // ---- 附合导线/导线网: 近似平差 + 最小二乘精密平差 ----
        // 平面平差(导线网缺少起终方位角时跳过近似平差, 仅最小二乘)
        bool runPlaneApprox = (m_traverse.travType() == Traverse::kAttaching) ||
                              (m_traverse.points()[0].hasStartAz && m_traverse.points().back().hasEndAz);
        if (!planeErr.empty())
            missing += L"【平面平差】\r\n" + planeErr;
        else if (runPlaneApprox)
        {
            auto p = std::make_unique<PlaneAdjustment>();
            p->setLimits(fBetaCoef, kDen);
            std::wstring e;
            if (!p->compute(m_traverse, m_log, e))
                missing += L"【平面平差】\r\n" + e + L"\r\n";
            else
                m_plane = std::move(p);
        }
        // 高程平差
        if (!elevErr.empty())
            missing += L"【高程平差】\r\n" + elevErr;
        else
        {
            auto el = std::make_unique<ElevationAdjustment>();
            el->setFhCoef(fhCoef);
            std::wstring e;
            if (!el->compute(m_traverse, m_log, e))
                missing += L"【高程平差】\r\n" + e + L"\r\n";
            else
                m_elev = std::move(el);
        }
        // 最小二乘严密平差
        if (planeErr.empty())
        {
            auto ls = std::make_unique<LeastSquaresAdjust>();
            std::wstring e;
            if (!buildLeastSquaresFromTraverse(*ls, m_traverse, e) || !ls->compute(e))
                missing += L"【最小二乘平差】\r\n" + e + L"\r\n";
            else
                m_ls = std::move(ls);
        }
    }

    if (!m_plane && !m_elev && !m_ls)
    {
        m_computed = false;
        m_log->warn(L"平差计算失败: " + missing);
        if (failDetails) *failDetails = missing;
        appendBuffer(L"平差计算失败: 数据不完整, 详见日志视图");
        if (!silentErrors)
            MessageBoxW(m_hwnd, (L"无法进行平差计算, 请检查输入数据:\r\n\r\n" + missing).c_str(),
                        L"数据不完整", MB_OK | MB_ICONWARNING);
        return false;
    }

    // 组装成果报告并显示(超限标红、合格标绿)
    m_report = buildReport(m_traverse, m_plane.get(), m_elev.get(), spec, m_ls.get());
    setColoredReport(m_report);
    m_computed = true;
    m_chart.attach(&m_traverse, m_plane.get(), m_log, m_elev.get());   // 用平差后方位角重绘真实形状
    InvalidateRect(m_canvas, nullptr, TRUE);

    // 状态栏摘要
    std::wstring st = L"平差完成";
    if (m_plane)
        st += L" | 平面: fβ=" + fmtSignedInt(m_plane->fBetaSec()) + L"″, K="
              + (m_plane->relDenominator() > 0 ? (L"1/" + fmtInt(m_plane->relDenominator())) : std::wstring(L"1/∞"));
    else
    {
        RawClosures rc = computeRawClosures(m_traverse);
        if (rc.hasFBeta)
            st += L" | fβ=" + fmtSignedInt(rc.fBetaSec) + L"″";
        if (rc.hasK)
        {
            long long den = (rc.fs > 1e-12) ? (long long)std::llround(rc.sumD / rc.fs) : 0;
            st += L", K=" + (den > 0 ? (L"1/" + fmtInt(den)) : std::wstring(L"1/∞"));
        }
    }
    if (m_elev)
        st += L" | 高程: fh=" + fmtSigned(m_elev->fh() * 1000.0, 1) + L"mm, μ=±"
              + fmtDouble(m_elev->unitWeightErrorMm(), 1) + L"mm";
    else
    {
        RawClosures rc = computeRawClosures(m_traverse);
        if (rc.hasFh)
            st += L" | 高程: fh=" + fmtSigned(rc.fh * 1000.0, 1) + L"mm";
    }
    if (m_ls && m_ls->valid())
        st += L" | 最小二乘 σ0=" + fmtDouble(m_ls->sigma0Plane(), 2)
              + (m_ls->vdObsCount() > 0 ? (L"/" + fmtDouble(m_ls->sigma0Elev(), 2)) : std::wstring(L""));
    if (spec && spec->kDenom > 0)
    {
        bool allOk = true;
        if (m_plane)
        {
            if (!m_plane->angleOk()) allOk = false;
            if (!m_plane->relOk()) allOk = false;
        }
        else
        {
            RawClosures rc = computeRawClosures(m_traverse);
            int k = m_traverse.isClosed() ? m_traverse.n() : m_traverse.n() - 2;
            if (rc.hasFBeta && std::llabs(rc.fBetaSec) > fBetaCoef * std::sqrt((double)std::max(k, 1)) + 1e-9)
                allOk = false;
            if (rc.hasK && rc.fs > 1e-12 && rc.fs / std::max(rc.sumD, 1e-12) > 1.0 / kDen)
                allOk = false;
        }
        if (m_elev && spec->fhCoef > 0 && !m_elev->fhOk()) allOk = false;
        if (!m_elev && spec->fhCoef > 0)
        {
            RawClosures rc = computeRawClosures(m_traverse);
            if (rc.hasFh && std::fabs(rc.fh) * 1000.0 > fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0) + 1e-9)
                allOk = false;
        }
        st += L" | 评定[" + spec->name + L"]: " + std::wstring(allOk ? L"全部合格" : L"有超限项!");
    }
    setStatus(st);
    m_log->info(L"平差计算完成, 成果已显示");
    appendBuffer(L"平差计算完成 — " + st);
    if (!silentErrors) selectView(1);   // 用户主动计算: 展示成果视图

    if (!missing.empty())
    {
        m_log->warn(L"部分数据缺失, 仅完成可计算部分: " + missing);
        if (!silentErrors)
            MessageBoxW(m_hwnd, (L"以下数据缺失, 仅完成了可计算部分的平差:\r\n\r\n" + missing).c_str(),
                        L"提示", MB_OK | MB_ICONINFORMATION);
    }
    return true;
}

// ---------------------------------------------------------------------
// 保存结果到 txt 文件
// ---------------------------------------------------------------------
void TraverseApp::saveResults()
{
    if (!m_computed && !doCompute(false)) return;

    OPENFILENAMEW ofn = {};
    wchar_t path[1024] = L"附和导线平差成果.txt";
    std::wstring filter = L"文本文件 (*.txt)";
    filter.push_back(L'\0');
    filter += L"*.txt";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = 1024;
    ofn.lpstrDefExt = L"txt";
    std::wstring initDir = resultsDir();
    ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) return;

    if (!writeUtf8File(path, m_report))
    {
        m_log->error(L"结果文件写入失败: " + std::wstring(path));
        MessageBoxW(m_hwnd, L"结果文件写入失败, 请检查路径是否有效。", L"保存失败",
                    MB_OK | MB_ICONERROR);
        return;
    }
    m_log->info(L"成果报告已保存: " + std::wstring(path));
    MessageBoxW(m_hwnd, (L"结果已保存到:\r\n" + std::wstring(path)).c_str(),
                L"保存成功", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------
// 保存平差后完美数据(CSV)
// ---------------------------------------------------------------------
void TraverseApp::saveAdjustedCsv()
{
    if (!m_computed && !doCompute(false)) return;

    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = m_standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;

    OPENFILENAMEW ofn = {};
    wchar_t path[1024] = L"平差结果_完美数据.csv";
    std::wstring filter = L"CSV 文件 (*.csv)";
    filter.push_back(L'\0');
    filter += L"*.csv";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = 1024;
    ofn.lpstrDefExt = L"csv";
    std::wstring initDir = resultsDir();
    ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring csv = buildAdjustedCsv(m_traverse, m_plane.get(), m_elev.get(), spec);
    if (!writeUtf8File(path, csv))
    {
        m_log->error(L"CSV 结果文件写入失败: " + std::wstring(path));
        MessageBoxW(m_hwnd, L"CSV 结果文件写入失败, 请检查路径是否有效。", L"保存失败",
                    MB_OK | MB_ICONERROR);
        return;
    }
    m_log->info(L"平差后完美数据 CSV 已保存: " + std::wstring(path));
    setStatus(L"平差后完美数据已保存: " + std::wstring(path));
    MessageBoxW(m_hwnd, (L"平差后完美数据(CSV)已保存到:\r\n" + std::wstring(path)).c_str(),
                L"保存成功", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------
// 导出野外观测记录表(XLSX, 与《副本提取表格_野外观测记录测站名_》同版式)
// ---------------------------------------------------------------------
void TraverseApp::saveObservationXlsx()
{
    if (m_traverse.n() < 1)
    {
        MessageBoxW(m_hwnd, L"当前没有导线数据, 请先【新建导线】或【打开工程】。",
                    L"导出记录表", MB_OK | MB_ICONINFORMATION);
        return;
    }

    OPENFILENAMEW ofn = {};
    wchar_t path[1024] = L"野外观测记录表.xlsx";
    std::wstring filter = L"Excel 工作簿 (*.xlsx)";
    filter.push_back(L'\0');
    filter += L"*.xlsx";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = 1024;
    ofn.lpstrDefExt = L"xlsx";
    std::wstring initDir = resultsDir();
    ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring err;
    if (!writeObservationXlsx(path, m_traverse, err))
    {
        m_log->error(L"野外观测记录表写出失败: " + std::wstring(path) + L" " + err);
        MessageBoxW(m_hwnd, (L"野外观测记录表写出失败:\r\n" + err).c_str(),
                    L"导出失败", MB_OK | MB_ICONERROR);
        return;
    }
    m_log->info(L"野外观测记录表(XLSX)已导出: " + std::wstring(path));
    setStatus(L"野外观测记录表已导出: " + std::wstring(path));
    MessageBoxW(m_hwnd, (L"野外观测记录表(XLSX)已导出到:\r\n" + std::wstring(path)).c_str(),
                L"导出成功", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------
// 各测站观测数据合限检查(2C 限差 ±60″, 竖盘指标差限差 ±15″)
// ---------------------------------------------------------------------
bool TraverseApp::perStationWithinLimits(std::wstring& details)
{
    return ::perStationWithinLimits(m_traverse, details);
}

// ---------------------------------------------------------------------
// 迭代精算: 修正 → 重算 → 判定, 不合格则继续修正, 直至合格
// failNote: 失败时给出具体原因(缺什么数据、哪些项仍然超限及数值)
// ---------------------------------------------------------------------
std::wstring TraverseApp::csvPathOf(const std::wstring& projPath)
{
    const std::wstring ext = L".ecppfm";
    if (projPath.size() > ext.size() &&
        projPath.compare(projPath.size() - ext.size(), ext.size(), ext) == 0)
        return projPath.substr(0, projPath.size() - ext.size()) + L".csv";
    return projPath + L".csv";
}

// 工程路径 → 同名 XLSX(野外观测记录表)路径
std::wstring TraverseApp::xlsxPathOf(const std::wstring& projPath)
{
    const std::wstring ext = L".ecppfm";
    if (projPath.size() > ext.size() &&
        projPath.compare(projPath.size() - ext.size(), ext.size(), ext) == 0)
        return projPath.substr(0, projPath.size() - ext.size()) + L"_野外观测记录表.xlsx";
    return projPath + L"_野外观测记录表.xlsx";
}

bool TraverseApp::iteratePerfect(int maxIter, int& usedIters, std::wstring& failNote)
{
    usedIters = 0;
    failNote.clear();
    for (int it = 1; it <= maxIter; it++)
    {
        usedIters = it;
        std::wstring computeFail;
        if (!doCompute(true, &computeFail))
        {
            failNote = L"无法进行平差计算, 请补充以下缺失/错误的数据:\r\n\r\n" + computeFail;
            return false;   // 数据不完整: 缺什么说什么
        }
        // 按所选标准判定: 整体闭合差 + 各测站观测数据(2C/指标差)均须合限
        const std::vector<LimitSpec>& specs = limitSpecs();
        int si = m_standardIdx;
        if (si < 0 || si >= (int)specs.size()) si = 1;
        const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
        double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
        double kDen = (spec && spec->kDenom > 0) ? spec->kDenom : 4000.0;
        double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;
        bool allOk = true;
        if (m_plane)
        {
            if (!m_plane->angleOk()) allOk = false;
            if (!m_plane->relOk()) allOk = false;
        }
        else
        {
            // 闭合导线/导线网(无近似平差): 按原始闭合差评定
            RawClosures rc = computeRawClosures(m_traverse);
            int k = m_traverse.isClosed() ? m_traverse.n() : m_traverse.n() - 2;
            if (rc.hasFBeta && std::llabs(rc.fBetaSec) > fBetaCoef * std::sqrt((double)std::max(k, 1)) + 1e-9)
                allOk = false;
            if (rc.hasK && rc.fs > 1e-12 && rc.fs / std::max(rc.sumD, 1e-12) > 1.0 / kDen)
                allOk = false;
        }
        if (m_elev)
        {
            if (spec && spec->fhCoef > 0 && !m_elev->fhOk()) allOk = false;
        }
        else if (spec && spec->fhCoef > 0)
        {
            RawClosures rc = computeRawClosures(m_traverse);
            if (rc.hasFh && std::fabs(rc.fh) * 1000.0 > fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0) + 1e-9)
                allOk = false;
        }
        if (!m_ls || !m_ls->valid()) allOk = false;
        std::wstring perNote;
        if (!perStationWithinLimits(perNote))
        {
            allOk = false;
            m_log->warn(L"迭代精算: 测站观测数据超限 — " + perNote);
        }
        // 随机误差百分比 > 0 时, 即使第 1 轮已合格也强制执行一次修正,
        // 以按所选幅度生成随机微小误差(使结果与真实外业观测相符)
        if (allOk && !(it == 1 && m_traverse.errorPct > 0)) return true;
        // 不合格: 用平差结果反解出修正导线, 并叠加符合限差的随机观测误差
        // (与真实外业数据相符, 不为 0 误差), 继续下一轮
        Traverse perfect;
        int attempts = 0;
        bool built;
        if (m_ls && m_ls->valid())
            built = buildRealisticTraverseLs(perfect, m_traverse, m_ls.get(), spec,
                                             m_traverse.errorPct, attempts);
        else
            built = buildRealisticTraverse(perfect, m_traverse, m_plane.get(), m_elev.get(), spec,
                                           m_traverse.errorPct, attempts);
        if (!built)
        {
            failNote = L"修正数据反解失败: 导线待定点坐标缺失或平差结果不完整, 请检查输入数据。";
            return false;
        }
        m_traverse = std::move(perfect);
        m_plane.reset();
        m_elev.reset();
        m_ls.reset();
        m_chart.attach(&m_traverse, nullptr, m_log, m_elev.get());
        InvalidateRect(m_canvas, nullptr, TRUE);
        rebuildTree();
        setStatus(L"迭代精算: 第 " + fmtInt(it) + L" 轮修正完成, 重新计算中…");
        m_log->info(L"迭代精算: 第 " + fmtInt(it) + L" 轮修正完成(随机误差幅度="
                    + fmtInt(m_traverse.errorPct) + L"%限差, 注入尝试 " + fmtInt(attempts) + L" 次)");
    }
    // 达到最大迭代次数仍未合格: 逐项列出剩余超限
    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = m_standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = (spec && spec->kDenom > 0) ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;
    failNote = L"已修正 " + fmtInt(maxIter) + L" 轮, 以下各项仍未合限:\r\n";
    if (m_plane)
    {
        failNote += L"① 角度闭合差 fβ = " + fmtSignedInt(m_plane->fBetaSec()) + L"″(限差 ±"
                    + fmtDouble(m_plane->angleLimitSec(), 0) + L"″)";
        failNote += m_plane->angleOk() ? L"  合格\r\n" : L"  超限!\r\n";
        failNote += L"② 导线全长相对闭合差 K = 1/" + fmtInt(m_plane->relDenominator())
                    + L"(限差 1/" + fmtInt((long long)m_plane->relLimitDen()) + L")";
        failNote += m_plane->relOk() ? L"  合格\r\n" : L"  超限!\r\n";
    }
    else
    {
        RawClosures rc = computeRawClosures(m_traverse);
        int k = m_traverse.isClosed() ? m_traverse.n() : m_traverse.n() - 2;
        if (rc.hasFBeta)
        {
            failNote += L"① 角度闭合差 fβ = " + fmtSignedInt(rc.fBetaSec) + L"″(限差 ±"
                        + fmtDouble(fBetaCoef * std::sqrt((double)std::max(k, 1)), 0) + L"″)";
            failNote += std::llabs(rc.fBetaSec) <= fBetaCoef * std::sqrt((double)std::max(k, 1)) + 1e-9
                        ? L"  合格\r\n" : L"  超限!\r\n";
        }
        if (rc.hasK)
        {
            long long den = (rc.fs > 1e-12) ? (long long)std::llround(rc.sumD / rc.fs) : 0;
            failNote += L"② 导线全长相对闭合差 K = 1/" + fmtInt(den) + L"(限差 1/" + fmtInt((long long)kDen) + L")";
            failNote += (rc.fs <= 1e-12 || rc.fs / std::max(rc.sumD, 1e-12) <= 1.0 / kDen) ? L"  合格\r\n" : L"  超限!\r\n";
        }
    }
    if (m_elev && spec && spec->fhCoef > 0)
    {
        failNote += L"③ 高差闭合差 fh = " + fmtDouble(std::fabs(m_elev->fh()) * 1000.0, 1)
                    + L"mm(限差 ±" + fmtDouble(m_elev->fhLimitMm(), 1) + L"mm)";
        failNote += m_elev->fhOk() ? L"  合格\r\n" : L"  超限!\r\n";
    }
    else if (spec && spec->fhCoef > 0)
    {
        RawClosures rc = computeRawClosures(m_traverse);
        if (rc.hasFh)
        {
            double lim = fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0);
            failNote += L"③ 高差闭合差 fh = " + fmtDouble(std::fabs(rc.fh) * 1000.0, 1)
                        + L"mm(限差 ±" + fmtDouble(lim, 1) + L"mm)";
            failNote += std::fabs(rc.fh) * 1000.0 <= lim + 1e-9 ? L"  合格\r\n" : L"  超限!\r\n";
        }
    }
    std::wstring perNote;
    if (!perStationWithinLimits(perNote))
        failNote += L"④ 测站观测超限: " + perNote + L"\r\n";
    failNote += L"请检查输入数据的合理性后重试。";
    return false;
}

void TraverseApp::runPerfectIteration()
{
    if (m_traverse.n() < 1)
    {
        MessageBoxW(m_hwnd, L"当前没有导线数据, 请先【新建导线】或【打开工程】。",
                    L"迭代精算", MB_OK | MB_ICONINFORMATION);
        return;
    }

    // 选择结果保存文件夹: 计算结果单独保存到用户选定的文件夹, 不写入工程目录
    std::wstring dir = browseForFolder(m_hwnd,
        L"选择计算结果保存文件夹:\r\n完美工程、CSV 与野外观测记录表将一并保存到该文件夹。");
    if (dir.empty()) return;
    setResultsDir(dir);
    if (dir.back() != L'\\') dir += L'\\';
    m_log->info(L"迭代精算结果目录: " + dir);

    // 结果文件名(存在同名结果时追加时间戳, 避免覆盖以前的结果)
    std::wstring base = L"完美导线";
    auto exists = [](const std::wstring& p)
    {
        return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
    };
    if (exists(dir + base + L".ecppfm") ||
        exists(dir + base + L".csv") ||
        exists(dir + base + L"_野外观测记录表.xlsx"))
    {
        base += L"_" + fileStamp();
    }
    std::wstring path = dir + base + L".ecppfm";

    int iters = 0;
    std::wstring failNote;
    if (!iteratePerfect(30, iters, failNote))
    {
        m_log->error(L"迭代精算未完成: " + failNote);
        MessageBoxW(m_hwnd, (L"迭代精算未能完成:\r\n\r\n" + failNote).c_str(),
                    L"迭代精算", MB_OK | MB_ICONERROR);
        return;
    }

    // 导出: 完美工程文件 + 同名 CSV + 野外观测记录表(XLSX)
    std::wstring err;
    if (!ProjectFile::save(m_traverse, path, err))
    {
        m_log->error(L"完美工程保存失败: " + err);
        MessageBoxW(m_hwnd, (L"完美工程保存失败:\r\n" + err).c_str(),
                    L"迭代精算", MB_OK | MB_ICONERROR);
        return;
    }
    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = m_standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
    std::wstring csvPath = csvPathOf(path);
    std::wstring csv = buildAdjustedCsv(m_traverse, m_plane.get(), m_elev.get(), spec);
    if (!writeUtf8File(csvPath, csv))
    {
        m_log->error(L"完美数据 CSV 写出失败: " + csvPath);
    }
    std::wstring xlsxPath = xlsxPathOf(path);
    std::wstring xlsxErr;
    if (!writeObservationXlsx(xlsxPath, m_traverse, xlsxErr))
    {
        m_log->error(L"野外观测记录表 XLSX 写出失败: " + xlsxPath + L" " + xlsxErr);
        xlsxPath = L"(XLSX 写出失败: " + xlsxErr + L")";
    }

    std::wstring noiseNote = (m_traverse.errorPct <= 0)
        ? L"修正数据为严格闭合的无误差数据。"
        : (L"修正数据已按所选幅度(" + fmtInt(m_traverse.errorPct)
           + L"%限差)叠加随机微小观测误差, 各测站与导线整体均合限, 与真实外业观测相符。");
    std::wstring msg = L"迭代精算完成! 共 " + fmtInt(iters) + L" 轮修正, 各项闭合差已全部合格。\r\n"
                       + noiseNote + L"\r\n\r\n"
                       L"完美工程文件: " + std::wstring(path) + L"\r\n"
                       L"完美数据 CSV: " + csvPath + L"\r\n"
                       L"野外观测记录表(XLSX): " + xlsxPath;
    m_log->info(L"迭代精算完成: " + fmtInt(iters) + L" 轮, 工程=" + std::wstring(path));
    setStatus(L"迭代精算完成(第 " + fmtInt(iters) + L" 轮合格), 完美数据已导出");
    appendBuffer(L"迭代精算完成(第 " + fmtInt(iters) + L" 轮合格), 完美数据已导出: " + std::wstring(path));
    MessageBoxW(m_hwnd, msg.c_str(), L"迭代精算", MB_OK | MB_ICONINFORMATION);

    // 自动比对已知点库: 导线上的已知点不在库中时询问是否新增
    syncKnownPointsToLibrary();
}

// ---------------------------------------------------------------------
// 已知点库自动比对: 导线已知点不在库中 → 询问用户是否新增(在库则不动)
// ---------------------------------------------------------------------
void TraverseApp::syncKnownPointsToLibrary()
{
    std::vector<KnownPoint> missing;
    for (int i = 0; i < m_traverse.n(); i++)
    {
        const TraversePoint& p = m_traverse.points()[i];
        if (!p.known) continue;
        KnownPoint kp;
        if (KnownPointLib::find(p.name, kp)) continue;   // 已在库中: 不处理
        KnownPoint np;
        np.name = p.name;
        np.x = p.x;
        np.y = p.y;
        np.h = p.h;
        missing.push_back(np);
    }
    if (missing.empty())
    {
        m_log->info(L"已知点库比对: 导线上的已知点均已存在于库中, 无需处理");
        return;
    }
    std::wstring names;
    for (const KnownPoint& m : missing)
        names += (names.empty() ? L"" : L"、") + m.name;
    if (MessageBoxW(m_hwnd,
                    (L"导线上的以下已知点不在已知点库中:\r\n\r\n" + names +
                     L"\r\n\r\n是否添加到已知点库?").c_str(),
                    L"已知点库", MB_YESNO | MB_ICONQUESTION) == IDYES)
    {
        int added = 0;
        std::wstring err;
        for (const KnownPoint& m : missing)
        {
            if (KnownPointLib::upsert(m, err)) added++;
            else
            {
                MessageBoxW(m_hwnd, err.c_str(), L"已知点库", MB_OK | MB_ICONERROR);
                break;
            }
        }
        m_log->info(L"已知点库已新增 " + fmtInt(added) + L" 个点: " + names);
        setStatus(L"已知点库已新增 " + fmtInt(added) + L" 个点");
    }
    else
    {
        m_log->info(L"已知点库比对: 用户选择不新增 (" + names + L")");
    }
}

// ---------------------------------------------------------------------
// 成果区显示(富文本): 超限标红加粗、合格标绿加粗
// ---------------------------------------------------------------------
void TraverseApp::setColoredReport(const std::wstring& text)
{
    if (!m_results) return;
    SendMessageW(m_results, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(m_results, text.c_str());
    // 用 EM_FINDTEXT 在控件自身文本空间中定位标记, 避免换行符归一化导致的偏移
    auto colorAll = [&](const std::wstring& marker, COLORREF cr)
    {
        FINDTEXTEXW ft = {};
        ft.chrg.cpMin = 0;
        ft.chrg.cpMax = -1;
        ft.lpstrText = marker.c_str();
        for (;;)
        {
            LRESULT at = SendMessageW(m_results, EM_FINDTEXT, FR_DOWN, (LPARAM)&ft);
            if (at < 0) break;
            SendMessageW(m_results, EM_SETSEL, (WPARAM)at, (LPARAM)(at + (LPARAM)marker.size()));
            CHARFORMAT2W cf = {};
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_COLOR | CFM_BOLD;
            cf.dwEffects = CFE_BOLD;
            cf.crTextColor = cr;
            SendMessageW(m_results, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
            ft.chrg.cpMin = (LONG)at + (LONG)marker.size();
        }
    };
    colorAll(L"存在超限项!", RGB(200, 30, 30));
    colorAll(L"超限!", RGB(200, 30, 30));
    colorAll(L"合格", RGB(0, 140, 60));
    if (GetEnvironmentVariableW(L"EP4MP_COLOR_DEBUG", nullptr, 0) > 0)
    {
        // 测试自检: 读回标记颜色写入文件(跨进程无法读取富文本格式)
        auto readColor = [&](const wchar_t* marker) -> COLORREF
        {
            FINDTEXTEXW ft = {};
            ft.chrg.cpMin = 0;
            ft.chrg.cpMax = -1;
            ft.lpstrText = marker;
            LRESULT at = SendMessageW(m_results, EM_FINDTEXT, FR_DOWN, (LPARAM)&ft);
            if (at < 0) return 0xFFFFFFFF;
            SendMessageW(m_results, EM_SETSEL, (WPARAM)at, (LPARAM)(at + (LPARAM)wcslen(marker)));
            CHARFORMAT2W cf = {};
            cf.cbSize = sizeof(cf);
            SendMessageW(m_results, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
            return cf.crTextColor;
        };
        COLORREF rc = readColor(L"超限!");
        COLORREF gc = readColor(L"合格");
        std::ofstream f(debugDir() + L"color_debug.txt", std::ios::app);
        std::wstring s = L"COLOR red=" + fmtInt((int)rc) + L" green=" + fmtInt((int)gc) + L"\n";
        std::string u8 = wstringToUtf8(s);
        f.write(u8.data(), (std::streamsize)u8.size());
    }
    SendMessageW(m_results, EM_SETSEL, 0, 0);
    SendMessageW(m_results, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(m_results, nullptr, TRUE);
}

// ---------------------------------------------------------------------
// 查看日志(切换到日志视图标签页)
// ---------------------------------------------------------------------
void TraverseApp::showLog()
{
    if (m_log) m_log->info(L"已切换到日志视图");
    refreshLogView();
    selectView(2);
}

// ---------------------------------------------------------------------
// 已知点库管理
// ---------------------------------------------------------------------
void TraverseApp::showKnownPoints()
{
    KnownPointDialog dlg;
    dlg.showModal(m_hwnd);
    m_log->info(L"已知点库管理对话框已打开");
}

// ---------------------------------------------------------------------
// 内置终端
// ---------------------------------------------------------------------
void TraverseApp::showTerminal()
{
    TerminalDialog dlg;
    dlg.showModal(m_hwnd, L"内置终端 (自定义指令 / Python 自动化)",
                  [this](const std::wstring& line) { return execTerminalCommand(line); });
}

// 执行一行终端指令, 返回输出文本
std::wstring TraverseApp::execTerminalCommand(const std::wstring& line)
{
    std::wstring t = trim(line);
    if (t.empty()) return L"";
    auto parseIntLocal = [](const std::wstring& s, long long& out) -> bool
    {
        const wchar_t* cs = s.c_str();
        wchar_t* end = nullptr;
        long long v = wcstoll(cs, &end, 10);
        if (end == cs || *end != 0) return false;
        out = v;
        return true;
    };
    size_t sp = t.find_first_of(L" \t");
    std::wstring cmd = (sp == std::wstring::npos) ? t : t.substr(0, sp);
    std::wstring rest = (sp == std::wstring::npos) ? L"" : trim(t.substr(sp + 1));
    // 去掉路径两端的引号(终端中常用 "路径" 形式)
    auto unquote = [](const std::wstring& s) -> std::wstring
    {
        std::wstring u = s;
        if (u.size() >= 2 && u.front() == L'"' && u.back() == L'"')
            u = u.substr(1, u.size() - 2);
        return u;
    };

    if (cmd == L"help" || cmd == L"?")
    {
        return L"可用指令:\r\n"
               L"  help / ?                 显示本帮助\r\n"
               L"  status                   显示当前状态栏\r\n"
               L"  view <图形|成果|日志>    切换中部视图标签页\r\n"
               L"  clear                    清空底部输出缓冲区\r\n"
               L"  detail [点文件]          展野外碎部点(不接参数打开选择文件对话框)\r\n"
               L"  new <点数> [附合|闭合|网]  新建导线(3~200, 默认附合)\r\n"
               L"  open <工程.ecppfm>       打开工程文件\r\n"
               L"  save <工程.ecppfm>       保存工程到指定文件\r\n"
               L"  compute                  执行平差计算\r\n"
               L"  saveresult <文件.txt>    保存成果报告\r\n"
               L"  savecsv <文件.csv>       保存平差后完美数据(CSV)\r\n"
               L"  exportxlsx <文件.xlsx>   导出野外观测记录表(XLSX)\r\n"
               L"  perfect <输出.ecppfm>    迭代修正直至全部合格, 导出工程+CSV+记录表\r\n"
               L"  standard <编号|名称>     选择误差评定标准(help standard 查看编号)\r\n"
               L"  errorpct [0~100]        迭代精算随机误差幅度: 限差的百分比(0=无误差)\r\n"
               L"  resultdir [文件夹]      查看/设置计算结果保存文件夹\r\n"
               L"  known list               列出已知点库\r\n"
               L"  known add <点名> <X> <Y> <H>   添加/更新已知点\r\n"
               L"  known del <点名>         删除已知点\r\n"
               L"  known sync              比对导线已知点与库(报告缺失)\r\n"
               L"  py <脚本.py> [参数]     运行 Python 脚本(可调用 EP4MP.exe --compute 自动化)\r\n"
               L"  echo <文本>              回显文本";
    }
    if (cmd == L"view")
    {
        if (rest == L"图形" || rest == L"0") selectView(0);
        else if (rest == L"成果" || rest == L"1") selectView(1);
        else if (rest == L"日志" || rest == L"2") selectView(2);
        else return L"用法: view <图形|成果|日志>";
        return L"已切换到" + rest + L"视图";
    }
    if (cmd == L"clear" || cmd == L"cls")
    {
        SetWindowTextW(m_buffer, L"");
        return L"输出缓冲区已清空";
    }
    if (cmd == L"detail")
    {
        rest = unquote(rest);
        m_dialogOpen = false;   // 释放重入保护以进入模态对话框
        DetailPlotDialog dlg;
        dlg.showModal(m_hwnd, rest);
        m_dialogOpen = true;
        m_log->info(L"展野外碎部点对话框已关闭");
        return rest.empty() ? L"展碎部点对话框已关闭"
                            : L"已打开展点视图: " + rest;
    }
    if (cmd == L"status")
    {
        std::wstring s;
        if (m_status)
        {
            wchar_t buf[1024] = L"";
            GetWindowTextW(m_status, buf, 1024);
            s = buf;
        }
        return s.empty() ? L"(空)" : s;
    }
    if (cmd == L"new")
    {
        long long n = 0;
        int type = 0;
        {
            std::wstringstream ss(rest);
            ss >> n;
            if (!ss.fail())
            {
                std::wstring tw;
                if (ss >> tw)
                {
                    if (tw == L"闭合" || tw == L"1") type = 1;
                    else if (tw == L"网" || tw == L"2") type = 2;
                    else if (tw == L"附合" || tw == L"0") type = 0;
                    else type = -1;
                }
            }
        }
        if (n < 3 || n > 200 || type < 0)
            return L"用法: new <点数>(3~200) [附合|闭合|网]";
        applyNewTraverse((int)n, type);
        return L"已新建 " + fmtInt((int)n) + L" 个点的导线(类型="
               + std::wstring(type == 1 ? L"闭合" : type == 2 ? L"导线网" : L"附合") + L")";
    }
    if (cmd == L"open")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: open <工程.ecppfm>";
        std::wstring err;
        if (!applyProjectFile(rest, err))
            return L"打开失败: " + err;
        return L"已打开工程: " + rest + L" (点数=" + fmtInt(m_traverse.n()) + L")";
    }
    if (cmd == L"save")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: save <工程.ecppfm>";
        if (m_traverse.n() < 1) return L"当前没有导线数据, 请先 new 或 open";
        std::wstring err;
        if (!ProjectFile::save(m_traverse, rest, err))
            return L"保存失败: " + err;
        return L"工程已保存: " + rest;
    }
    if (cmd == L"compute")
    {
        std::wstring fail;
        if (!doCompute(true, &fail))
            return L"计算失败(数据不完整):\r\n" + fail;
        return L"平差计算完成, 结果已显示在成果区";
    }
    if (cmd == L"saveresult")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: saveresult <文件.txt>";
        if (m_report.empty()) return L"尚无成果报告, 请先 compute";
        if (!writeUtf8File(rest, m_report))
            return L"写出失败: " + rest;
        return L"成果报告已保存: " + rest;
    }
    if (cmd == L"savecsv")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: savecsv <文件.csv>";
        if (!m_computed || (!m_plane && !m_elev)) return L"尚无平差结果, 请先 compute";
        const std::vector<LimitSpec>& sps = limitSpecs();
        int si2 = m_standardIdx;
        if (si2 < 0 || si2 >= (int)sps.size()) si2 = 1;
        const LimitSpec* sp2 = (si2 > 0 && sps[si2].kDenom > 0) ? &sps[si2] : nullptr;
        std::wstring csv = buildAdjustedCsv(m_traverse, m_plane.get(), m_elev.get(), sp2);
        if (!writeUtf8File(rest, csv))
            return L"写出失败: " + rest;
        return L"平差后完美数据已保存: " + rest;
    }
    if (cmd == L"exportxlsx" || cmd == L"xlsx")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: exportxlsx <文件.xlsx>(导出野外观测记录表)";
        if (m_traverse.n() < 1) return L"当前没有导线数据, 请先 new 或 open";
        std::wstring err;
        if (!writeObservationXlsx(rest, m_traverse, err))
            return L"导出失败: " + err;
        return L"野外观测记录表(XLSX)已导出: " + rest;
    }
    if (cmd == L"perfect")
    {
        rest = unquote(rest);
        if (rest.empty()) return L"用法: perfect <输出工程.ecppfm>(迭代修正直至合格并导出工程+CSV+记录表)";
        int iters = 0;
        std::wstring failNote;
        if (!iteratePerfect(30, iters, failNote))
            return L"迭代精算未完成:\r\n" + failNote;
        std::wstring err;
        if (!ProjectFile::save(m_traverse, rest, err))
            return L"完美工程保存失败: " + err;
        const std::vector<LimitSpec>& sps = limitSpecs();
        int si3 = m_standardIdx;
        if (si3 < 0 || si3 >= (int)sps.size()) si3 = 1;
        const LimitSpec* sp3 = (si3 > 0 && sps[si3].kDenom > 0) ? &sps[si3] : nullptr;
        std::wstring csvPath = csvPathOf(rest);
        std::wstring csv = buildAdjustedCsv(m_traverse, m_plane.get(), m_elev.get(), sp3);
        std::wstring csvNote = writeUtf8File(csvPath, csv) ? csvPath : L"(CSV写出失败)";
        std::wstring xlsxPath = xlsxPathOf(rest);
        std::wstring xlsxNote;
        if (writeObservationXlsx(xlsxPath, m_traverse, xlsxNote))
            xlsxNote = xlsxPath;
        else
            xlsxNote = L"(XLSX写出失败: " + xlsxNote + L")";
        std::wstring pctNote = (m_traverse.errorPct <= 0)
            ? L"(无误差)"
            : (L"(随机误差幅度=" + fmtInt(m_traverse.errorPct) + L"%限差)");
        return L"迭代精算完成(第 " + fmtInt(iters) + L" 轮合格" + pctNote + L")\r\n工程: " + rest + L"\r\nCSV: " + csvNote
               + L"\r\n记录表: " + xlsxNote;
    }
    if (cmd == L"standard")
    {
        if (rest == L"help" || rest.empty())
        {
            std::wstring s = L"误差评定标准编号:\r\n";
            const std::vector<LimitSpec>& specs = limitSpecs();
            for (size_t i = 0; i < specs.size(); i++)
                s += L"  " + fmtInt((int)i) + L" = " + specs[i].name + L"\r\n";
            return s;
        }
        const std::vector<LimitSpec>& specs = limitSpecs();
        long long idx = -1;
        if (parseIntLocal(rest, idx) && idx >= 0 && idx < (long long)specs.size())
        {
            // 按编号
        }
        else
        {
            for (size_t i = 0; i < specs.size(); i++)
            {
                if (specs[i].name.find(rest) != std::wstring::npos)
                {
                    idx = (long long)i;
                    break;
                }
            }
        }
        if (idx < 0) return L"未找到该标准(输入 standard help 查看编号)";
        m_standardIdx = (int)idx;
        m_traverse.standardIdx = (int)idx;
        if (m_standardCombo) SendMessageW(m_standardCombo, CB_SETCURSEL, (WPARAM)idx, 0);
        return L"误差评定标准已设为: " + specs[(size_t)idx].name;
    }
    if (cmd == L"errorpct")
    {
        if (rest.empty())
            return L"当前随机误差幅度: " + fmtInt(m_traverse.errorPct) + L"%限差(0=无误差, 生成严格闭合数据)";
        long long v = -1;
        if (!parseIntLocal(rest, v) || v < 0 || v > 100)
            return L"用法: errorpct <0~100>(0=无误差, 其余为对应限差的该百分比)";
        m_traverse.errorPct = (int)v;
        syncErrorPctCombo();
        return L"随机误差幅度已设为: " + fmtInt((int)v) + L"%限差";
    }
    if (cmd == L"resultdir")
    {
        rest = unquote(rest);
        if (rest.empty())
            return L"当前结果保存目录: " + resultsDir();
        setResultsDir(rest);
        return L"结果保存目录已设为: " + rest;
    }
    if (cmd == L"known")
    {
        size_t sp2 = rest.find_first_of(L" \t");
        std::wstring sub = (sp2 == std::wstring::npos) ? rest : rest.substr(0, sp2);
        std::wstring rest2 = (sp2 == std::wstring::npos) ? L"" : trim(rest.substr(sp2 + 1));
        if (sub == L"list")
        {
            const std::vector<KnownPoint>& pts = KnownPointLib::all();
            if (pts.empty()) return L"已知点库为空";
            std::wstring s = L"已知点库(" + fmtInt((int)pts.size()) + L" 点):\r\n";
            for (const KnownPoint& p : pts)
                s += L"  " + p.name + L"  X=" + fmtDouble(p.x, 3) + L" Y=" + fmtDouble(p.y, 3) +
                     L" H=" + fmtDouble(p.h, 3) + L"\r\n";
            return s;
        }
        if (sub == L"add")
        {
            // known add 点名 X Y H
            std::vector<std::wstring> tok;
            {
                std::wstringstream ss(rest2);
                std::wstring w;
                while (ss >> w) tok.push_back(w);
            }
            if (tok.size() < 4) return L"用法: known add <点名> <X> <Y> <H>";
            KnownPoint p;
            p.name = tok[0];
            double v[3];
            for (int i = 0; i < 3; i++)
            {
                const wchar_t* cs = tok[1 + i].c_str();
                wchar_t* end = nullptr;
                v[i] = wcstod(cs, &end);
                if (end == cs || *end != 0) return L"坐标必须为数值";
            }
            p.x = v[0];
            p.y = v[1];
            p.h = v[2];
            std::wstring err;
            if (!KnownPointLib::upsert(p, err)) return L"添加失败: " + err;
            return L"已知点库已更新: " + p.name;
        }
        if (sub == L"del")
        {
            if (rest2.empty()) return L"用法: known del <点名>";
            if (!KnownPointLib::remove(rest2)) return L"库中不存在该点: " + rest2;
            return L"已删除: " + rest2;
        }
        if (sub == L"sync" || sub == L"check")
        {
            // 比对导线已知点与库, 只报告缺失(自动化不弹窗)
            std::wstring miss;
            for (int i = 0; i < m_traverse.n(); i++)
            {
                const TraversePoint& p = m_traverse.points()[i];
                if (!p.known) continue;
                KnownPoint kp;
                if (KnownPointLib::find(p.name, kp)) continue;
                miss += (miss.empty() ? L"" : L"、") + p.name;
            }
            if (miss.empty()) return L"导线上的已知点均已存在于库中";
            return L"库中缺失的已知点: " + miss;
        }
        return L"用法: known list | known add <点名> <X> <Y> <H> | known del <点名> | known sync";
    }
    if (cmd == L"py" || cmd == L"python")
    {
        if (rest.empty()) return L"用法: py <脚本.py> [参数...](需要已安装 Python 并加入 PATH)";
        // 通过管道捕获 python 脚本输出
        SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
        HANDLE rd = nullptr, wr = nullptr;
        if (!CreatePipe(&rd, &wr, &sa, 0)) return L"错误: 无法创建管道";
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        std::wstring cmdline = L"python.exe " + rest;
        std::vector<wchar_t> buf(cmdline.begin(), cmdline.end());
        buf.push_back(0);
        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = wr;
        si.hStdError = wr;
        PROCESS_INFORMATION pi = {};
        BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE,
                                 0, nullptr, nullptr, &si, &pi);
        CloseHandle(wr);
        if (!ok)
        {
            CloseHandle(rd);
            return L"错误: 无法启动 python.exe(请确认已安装 Python 并加入 PATH)";
        }
        // 读取全部输出(按系统 ANSI 代码页解码, 控制台程序默认编码)
        std::string bytes;
        char tmp[4096];
        DWORD n = 0;
        while (ReadFile(rd, tmp, sizeof(tmp), &n, nullptr) && n > 0)
            bytes.append(tmp, n);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(rd);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        int len = MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
        std::wstring out((size_t)len, L'\0');
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)bytes.size(), &out[0], len);
        return out + L"\r\n[python 退出码 " + fmtInt((int)code) + L"]";
    }
    if (cmd == L"echo")
        return rest;
    return L"未知指令: " + t + L"(输入 help 查看可用指令)";
}

// ---------------------------------------------------------------------
// 使用说明
// ---------------------------------------------------------------------
void TraverseApp::showHelp()
{
    MessageBoxW(m_hwnd,
                L"【EP4MP 使用说明】\r\n"
                L"EP4MP —— 附和导线近似平差计算程序(平面 + 高程)\r\n\r\n"
                L"1. 点击【新建导线】, 输入导线点个数(≥3)并选择导线类型:\r\n"
                L"   附合导线(起终已知+起终方位角)、闭合导线(首点已知+起始方位角, 末测段闭合至起点)、\r\n"
                L"   导线网(起终已知点, 方位角可选, 最小二乘整体平差)。\r\n\r\n"
                L"2. 左键点击导线点或测段, 打开\"测站观测(ABBA)\"对话框, 录入该测站的完整测回:\r\n"
                L"   观测顺序(ABBA): ①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右;\r\n"
                L"   每项含水平度盘读数 HR 与竖直角 V, 距离 SD/HD/VD 属前视观测;\r\n"
                L"   首点、末点应设为已知点并输入坐标 X、Y、H;\r\n"
                L"   首点还需起始边方位角 α起(可直接输入, 或选\"坐标反算\"输入起始边终点坐标,\r\n"
                L"   程序自动按 α起=atan2(X2-X1, Y2-Y1) 反算并实时显示), 末点输入终边方位角 α终。\r\n\r\n"
                L"3. 所有角度均按\"度/分/秒\"三栏分格输入(如 237 / 59 / 30);\r\n"
                L"   负角在度栏加负号(如 -0 度 48 分 56 秒); SD、HD 至少输入一项。\r\n"
                L"   盘右 HR 与盘左约差 180°; 竖直角 V 支持两种读法: 高度角(盘左+盘右≈0°)与\r\n"
                L"   天顶距(盘左+盘右≈360°), 程序自动识别并按 α=(盘左−盘右)/2 或 α=90°−Z 取平均;\r\n"
                L"   程序自动计算: 半测回角值 β左=②−①、β右=③−④, 一测回角值 β=(β左+β右)/2,\r\n"
                L"   2C=盘左−(盘右−180°) 检核(限差 ±60″), 指标差 i 检核(限差 ±15″)。\r\n\r\n"
                L"4. 测站图中, 点与边的数据以\"悬浮气泡\"形式显示: 正常形态下不显示标注,\r\n"
                L"   鼠标悬停在导线点或测段上时弹出气泡展示其具体数据(悬停元素同时高亮)。\r\n"
                L"5. 右键点击导线点或测段可重置其数据。\r\n\r\n"
                L"6. 点击【平差计算】: 完成近似平差(附合导线)与**最小二乘严密平差**(角度/距离/方位角/高差\r\n"
                L"   整体平差, 输出残差、单位权中误差 σ0 与点位中误差 σx/σy/σh), 结果自动显示在【成果】标签页;\r\n"
                L"   闭合导线/导线网以最小二乘为主要算法, 并按所选标准评定闭合差;\r\n"
                L"   导线含中间已知点时, 改正数按\"相邻已知点分段\"分配, 中间已知点坐标/高程保持不变。\r\n\r\n"
                L"7. 点击【迭代精算】: 自动执行\"修正→重新计算→判定\"循环, 直至角度/导线/高差闭合差\r\n"
                L"   与各测站 2C、指标差全部合格; 工具栏右侧\"标准:\"下拉框选择误差评定标准,\r\n"
                L"   \"误差:\"下拉框选择随机误差幅度(限差的百分比, 0=无误差), 精算会按该幅度\r\n"
                L"   叠加随机微小观测误差, 使结果与真实外业数据相符; 随后选择**结果保存文件夹**,\r\n"
                L"   导出完美工程(.ecppfm)、完美数据(CSV)与野外观测记录表(XLSX)到该文件夹;\r\n"
                L"   不合格时提示具体缺失的数据与超限项。\r\n\r\n"
                L"8. 点击【导出记录表】: 将导线观测数据导出为 XLSX 野外观测记录表\r\n"
                L"   (与《副本提取表格_野外观测记录测站名_》同版式)。\r\n\r\n"
                L"9. 点击【保存结果】: 将成果报告保存为 txt 文件(UTF-8 编码); 【保存CSV】另存平差后完美数据。\r\n\r\n"
                L"10. 点击【查看日志】或菜单【视图 → 日志】: 在【日志】标签页查看程序运行日志。\r\n\r\n"
                L"11. 计算方法: 角度闭合差按角度数平均分配(取整秒, 余数分配);\r\n"
                L"    坐标闭合差与高差闭合差按边长成比例分配(相邻已知点分段);\r\n"
                L"    高程单位权中误差按权 p=1/D(km) 计算: μ=±√([pvv]/(n-1))。\r\n\r\n"
                L"12. 命令行运行: EP4MP.exe --demo 演示算例; EP4MP.exe --compute 输入.ecppfm 输出.txt\r\n"
                L"    无界面计算; EP4MP.exe --perfect 输入.ecppfm 输出.ecppfm 无界面迭代精算(供脚本自动化)。\r\n\r\n"
                L"13. 【展野外碎部点】(菜单 工具 → 展野外碎部点, 或命令栏 detail): 单独功能——\r\n"
                L"    读入 CASS 格式(.dat: 点名,编码,Y,X,H)或通用点文件(.txt/.csv: 点名,X,Y,H[,编码]),\r\n"
                L"    绘图展示碎部点(滚轮缩放/拖动平移/双击复位/显示点名), 并可导出 CSV。\r\n\r\n"
                L"14. 底部状态栏为 CAD 式分段面板: 【导线】显示点数与类型, 【标准】/【误差】点击选择,\r\n"
                L"    【视图】点击切换视图; 命令栏支持 ↑/↓ 历史、Esc 清空, 与内置终端同一套指令。",
                L"使用说明", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------
// 状态栏
// ---------------------------------------------------------------------
void TraverseApp::setStatus(const std::wstring& s)
{
    SetWindowTextW(m_status, s.c_str());
}

// ---------------------------------------------------------------------
// 消息循环
// ---------------------------------------------------------------------
int TraverseApp::run()
{
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
