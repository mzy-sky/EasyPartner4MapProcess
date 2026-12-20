// =====================================================================
// detail_plot.cpp —— 展野外碎部点对话框实现
// =====================================================================
#include "detail_plot.h"
#include "util.h"
#include "theme.h"
#include <windowsx.h>
#include <shellapi.h>
#include <cmath>
#include <cwchar>

namespace
{
    constexpr int kTopH = 44;      // 顶部按钮行高度
    constexpr int kBottomH = 30;   // 底部信息行高度
    constexpr UINT WM_FORM_DONE = WM_APP + 50;

    constexpr int IDC_DP_OPEN = 6101;     // 打开数据文件
    constexpr int IDC_DP_EXPORT = 6102;   // 导出CSV
    constexpr int IDC_DP_RESET = 6103;    // 重新绘图
    constexpr int IDC_DP_NAMES = 6104;    // [x]显示点名
    constexpr int IDC_DP_INFO = 6105;     // 统计信息
    constexpr int IDC_DP_CURSOR = 6106;   // 光标坐标
    constexpr int IDC_DP_CLOSE = IDCANCEL;

    HFONT dpFont()
    {
        static HFONT f = CreateFontW(-19, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                     L"Microsoft YaHei UI");
        return f;
    }

    HFONT dpFontSmall()
    {
        static HFONT f = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                     L"Microsoft YaHei UI");
        return f;
    }

    // 世界坐标 → 屏幕坐标(带平移缩放, 轴向上)
    void toScreen(double wx, double wy, int W, int H, double zoom, double panX,
                  double panY, double cx, double cy, int& sx, int& sy)
    {
        double px = (wx - cx) * zoom + W / 2.0 + panX;
        double py = (cy - wy) * zoom + H / 2.0 + panY;
        sx = (int)std::lround(px);
        sy = (int)std::lround(py);
    }
}

bool DetailPlotDialog::s_registered = false;

LRESULT CALLBACK DetailPlotDialog::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DetailPlotDialog* d = (DetailPlotDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        d = (DetailPlotDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (d) d->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (d) d->onCommand(wp);
        return 0;
    case WM_DROPFILES:
    {
        // 拖入点文件直接载入
        HDROP drop = (HDROP)wp;
        wchar_t path[MAX_PATH] = { 0 };
        if (DragQueryFileW(drop, 0, path, MAX_PATH) > 0 && d)
            d->loadFile(std::wstring(path));
        DragFinish(drop);
        return 0;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        // 整体白底(顶部按钮带 + 底部信息行)
        HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
        FillRect(dc, &rc, white);
        HBRUSH line = CreateSolidBrush(cLine());
        RECT lr = { rc.left, rc.top + kTopH - 1, rc.right, rc.top + kTopH };
        FillRect(dc, &lr, line);
        lr = { rc.left, rc.bottom - kBottomH, rc.right, rc.bottom - kBottomH + 1 };
        FillRect(dc, &lr, line);
        DeleteObject(line);
        RECT plot = { rc.left, rc.top + kTopH, rc.right, rc.bottom - kBottomH };
        if (d) d->paintPlot(dc, plot);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_MOUSEWHEEL:
        if (d) d->onMouse(msg, wp, lp);
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_SIZE:
        if (d) d->updateInfo();
        return 0;
    case WM_CLOSE:
        PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DetailPlotDialog::onCreate(HWND hwnd)
{
    m_font = dpFont();
    m_fontSmall = dpFontSmall();
    int y = 8;

    auto mkBtn = [&](const wchar_t* text, int x, int id)
    {
        HDC dc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(dc, m_font);
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
        SelectObject(dc, old);
        ReleaseDC(nullptr, dc);
        HWND b = CreateWindowExW(0, L"BUTTON", text,
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                 BS_OWNERDRAW | BS_PUSHBUTTON,
                                 x, y, sz.cx + 32, 30, hwnd, (HMENU)(INT_PTR)id,
                                 GetModuleHandleW(nullptr), nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)m_font, TRUE);
        installButtonHover(b);
        return b;
    };
    m_btnOpen = mkBtn(L"打开数据文件...", 10, IDC_DP_OPEN);
    m_btnExport = mkBtn(L"导出CSV", 0, IDC_DP_EXPORT);
    m_btnReset = mkBtn(L"重新绘图", 0, IDC_DP_RESET);
    {
        RECT r1, r2, r3;
        GetWindowRect(m_btnOpen, &r1);
        GetWindowRect(m_btnExport, &r2);
        GetWindowRect(m_btnReset, &r3);
        int x2 = 10 + (r1.right - r1.left) + 10;
        int x3 = x2 + (r2.right - r2.left) + 8;
        SetWindowPos(m_btnExport, nullptr, x2, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SetWindowPos(m_btnReset, nullptr, x3, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

        m_chkNames = CreateWindowExW(0, L"BUTTON", L"显示点名",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                     x3 + (r3.right - r3.left) + 16, y + 4, 96, 24, hwnd,
                                     (HMENU)(INT_PTR)IDC_DP_NAMES,
                                     GetModuleHandleW(nullptr), nullptr);
        SendMessageW(m_chkNames, WM_SETFONT, (WPARAM)m_font, TRUE);
        SendMessageW(m_chkNames, BM_SETCHECK, BST_CHECKED, 0);
    }

    // 底部信息行
    m_staticInfo = CreateWindowExW(0, L"STATIC", L"未载入数据",
                                   WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
                                   10, 0, 0, 22, hwnd, (HMENU)(INT_PTR)IDC_DP_INFO,
                                   GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_staticInfo, WM_SETFONT, (WPARAM)m_font, TRUE);
    m_staticCursor = CreateWindowExW(0, L"STATIC", L"",
                                     WS_CHILD | WS_VISIBLE | SS_RIGHT,
                                     0, 0, 0, 22, hwnd, (HMENU)(INT_PTR)IDC_DP_CURSOR,
                                     GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_staticCursor, WM_SETFONT, (WPARAM)m_font, TRUE);
}

// 布局(仅信息行随窗口缩放)
void DetailPlotDialog::updateInfo()
{
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;
    MoveWindow(m_staticInfo, 10, H - kBottomH + 4, W * 3 / 5, 22, TRUE);
    MoveWindow(m_staticCursor, W / 2, H - kBottomH + 4, W / 2 - 10, 22, TRUE);
}

void DetailPlotDialog::onCommand(WPARAM wp)
{
    switch (LOWORD(wp))
    {
    case IDC_DP_OPEN:
    {
        OPENFILENAMEW ofn = {};
        wchar_t path[1024] = L"";
        std::wstring filter = L"碎部点数据 (*.dat;*.txt;*.csv)";
        filter.push_back(L'\0');
        filter += L"*.dat;*.txt;*.csv";
        filter.push_back(L'\0');
        filter += L"所有文件 (*.*)";
        filter.push_back(L'\0');
        filter += L"*.*";
        filter.push_back(L'\0');
        filter.push_back(L'\0');
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = filter.c_str();
        ofn.lpstrFile = path;
        ofn.nMaxFile = 1024;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) loadFile(std::wstring(path));
        break;
    }
    case IDC_DP_EXPORT:
    {
        if (m_pts.empty())
        {
            MessageBoxW(m_hwnd, L"当前没有点数据, 请先打开数据文件。", L"展碎部点",
                        MB_OK | MB_ICONINFORMATION);
            return;
        }
        OPENFILENAMEW ofn = {};
        wchar_t path[1024] = L"碎部点.csv";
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
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) return;
        std::wstring err;
        if (!saveDetailPointsCsv(std::wstring(path), m_pts, err))
        {
            MessageBoxW(m_hwnd, err.c_str(), L"导出失败", MB_OK | MB_ICONERROR);
            return;
        }
        MessageBoxW(m_hwnd, (L"碎部点已导出到:\r\n" + std::wstring(path)).c_str(),
                    L"导出成功", MB_OK | MB_ICONINFORMATION);
        break;
    }
    case IDC_DP_RESET:
        fitView();
        InvalidateRect(m_hwnd, nullptr, TRUE);
        break;
    case IDC_DP_NAMES:
        m_showNames = SendMessageW(m_chkNames, BM_GETCHECK, 0, 0) == BST_CHECKED;
        InvalidateRect(m_hwnd, nullptr, TRUE);
        break;
    case IDC_DP_CLOSE:
        PostMessageW(m_hwnd, WM_FORM_DONE, 0, 0);
        break;
    }
}

// ---------------------------------------------------------------------
// 载入数据文件并适配视图
// ---------------------------------------------------------------------
void DetailPlotDialog::loadFile(const std::wstring& path)
{
    std::wstring err;
    std::vector<DetailPoint> pts;
    int n = loadDetailPoints(path, pts, err);
    if (n <= 0)
    {
        MessageBoxW(m_hwnd, (L"读取失败:\r\n" + err).c_str(), L"展碎部点",
                    MB_OK | MB_ICONERROR);
        return;
    }
    m_pts = std::move(pts);
    m_path = path;
    m_minX = m_maxX = m_pts[0].x;
    m_minY = m_maxY = m_pts[0].y;
    m_minH = m_maxH = m_pts[0].h;
    for (const DetailPoint& p : m_pts)
    {
        if (p.x < m_minX) m_minX = p.x;
        if (p.x > m_maxX) m_maxX = p.x;
        if (p.y < m_minY) m_minY = p.y;
        if (p.y > m_maxY) m_maxY = p.y;
        if (p.h < m_minH) m_minH = p.h;
        if (p.h > m_maxH) m_maxH = p.h;
    }
    fitView();
    SetWindowTextW(m_staticInfo,
                   (L"已载入 " + fmtInt((int)m_pts.size()) + L" 点   "
                    + path).c_str());
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void DetailPlotDialog::fitView()
{
    if (m_pts.empty())
    {
        m_zoom = 1.0;
        m_panX = m_panY = 0.0;
        return;
    }
    double dx = m_maxX - m_minX;
    double dy = m_maxY - m_minY;
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    double W = (double)(rc.right - rc.left - 80);
    double H = (double)(rc.bottom - rc.top - kTopH - kBottomH - 80);
    if (dx < 1e-9) dx = 1.0;
    if (dy < 1e-9) dy = 1.0;
    m_zoom = std::min(W / dx, H / dy);
    m_panX = m_panY = 0.0;
}

// ---------------------------------------------------------------------
// 鼠标: 左键拖动平移, 滚轮缩放, 双击复位
// ---------------------------------------------------------------------
void DetailPlotDialog::onMouse(UINT msg, WPARAM wp, LPARAM lp)
{
    int x = (int)(short)LOWORD(lp);
    int y = (int)(short)HIWORD(lp);
    switch (msg)
    {
    case WM_LBUTTONDOWN:
        if (y > kTopH)
        {
            m_dragging = true;
            m_last = { x, y };
            SetCapture(m_hwnd);
        }
        break;
    case WM_MOUSEMOVE:
    {
        // 底部信息行显示光标处坐标(世界坐标, 与 paintPlot 公式一致)
        RECT rc;
        GetClientRect(m_hwnd, &rc);
        int W = rc.right - rc.left;
        int H = rc.bottom - rc.top - kTopH - kBottomH;
        if (!m_pts.empty() && y > kTopH && y < rc.bottom - kBottomH)
        {
            double cx = (m_minX + m_maxX) / 2.0;
            double cy = (m_minY + m_maxY) / 2.0;
            double wx = (x - W / 2.0 - m_panX) / m_zoom + cx;
            double wy = cy - (y - kTopH - H / 2.0 - m_panY) / m_zoom;
            SetWindowTextW(m_staticCursor,
                           (L"X=" + fmtDouble(wx, 3) + L"  Y=" + fmtDouble(wy, 3)).c_str());
        }
        if (m_dragging)
        {
            m_panX += (double)(x - m_last.x);
            m_panY += (double)(y - m_last.y);
            m_last = { x, y };
            InvalidateRect(m_hwnd, nullptr, TRUE);
        }
        break;
    }
    case WM_LBUTTONUP:
        if (m_dragging)
        {
            m_dragging = false;
            ReleaseCapture();
        }
        break;
    case WM_LBUTTONDBLCLK:
        fitView();
        InvalidateRect(m_hwnd, nullptr, TRUE);
        break;
    case WM_MOUSEWHEEL:
    {
        if (m_pts.empty()) break;
        double delta = (double)GET_WHEEL_DELTA_WPARAM(wp) / 120.0;
        double nz = m_zoom * std::pow(1.15, delta);
        if (nz < 1e-6) nz = 1e-6;
        if (nz > 1e6) nz = 1e6;
        m_zoom = nz;
        InvalidateRect(m_hwnd, nullptr, TRUE);
        break;
    }
    }
}

// ---------------------------------------------------------------------
// 绘图: 白底 + 网格 + 坐标轴标注 + 散点(可显示点名)
// ---------------------------------------------------------------------
void DetailPlotDialog::paintPlot(HDC hdc, RECT rc)
{
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
    FillRect(hdc, &rc, white);
    HPEN frame = CreatePen(PS_SOLID, 1, RGB(200, 205, 214));
    HGDIOBJ oldP = SelectObject(hdc, frame);
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldP);
    DeleteObject(frame);

    if (m_pts.empty())
    {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(150, 155, 165));
        SelectObject(hdc, m_font);
        RECT tr = rc;
        DrawTextW(hdc, L"未载入数据 — 点击【打开数据文件...】选择 .dat/.txt/.csv 碎部点文件",
                  -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    double cx = (m_minX + m_maxX) / 2.0;
    double cy = (m_minY + m_maxY) / 2.0;

    // 网格(10x10)
    HPEN grid = CreatePen(PS_SOLID, 1, RGB(236, 239, 244));
    oldP = (HGDIOBJ)SelectObject(hdc, grid);
    for (int i = 0; i <= 10; i++)
    {
        int gx = rc.left + i * W / 10;
        int gy = rc.top + i * H / 10;
        MoveToEx(hdc, gx, rc.top, nullptr);
        LineTo(hdc, gx, rc.bottom);
        MoveToEx(hdc, rc.left, gy, nullptr);
        LineTo(hdc, rc.right, gy);
    }
    SelectObject(hdc, oldP);
    DeleteObject(grid);

    // 轴刻度与坐标值
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(120, 126, 138));
    SelectObject(hdc, m_fontSmall);
    wchar_t buf[64];
    for (int i = 0; i <= 10; i += 2)
    {
        int gx = rc.left + i * W / 10;
        int gy = rc.top + i * H / 10;
        double wx = (gx - rc.left - W / 2.0 - m_panX) / m_zoom + cx;
        double wy = cy - (gy - rc.top - H / 2.0 - m_panY) / m_zoom;
        swprintf(buf, 64, L"%.0f", wx);
        RECT xr = { gx - 40, rc.bottom - 18, gx + 40, rc.bottom - 2 };
        DrawTextW(hdc, buf, -1, &xr, DT_CENTER | DT_SINGLELINE);
        swprintf(buf, 64, L"%.0f", wy);
        RECT yr = { rc.left + 2, gy - 9, rc.left + 62, gy + 9 };
        DrawTextW(hdc, buf, -1, &yr, DT_LEFT | DT_SINGLELINE);
    }

    // 散点
    HBRUSH dot = CreateSolidBrush(cAccent());
    HGDIOBJ oldB = SelectObject(hdc, dot);
    HPEN ring = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
    oldP = (HGDIOBJ)SelectObject(hdc, ring);
    for (const DetailPoint& p : m_pts)
    {
        int sx = 0, sy = 0;
        toScreen(p.x, p.y, W, H, m_zoom, m_panX, m_panY, cx, cy, sx, sy);
        sx += rc.left;
        sy += rc.top;
        if (sx < rc.left - 20 || sx > rc.right + 20 || sy < rc.top - 20 || sy > rc.bottom + 20)
            continue;
        Ellipse(hdc, sx - 3, sy - 3, sx + 4, sy + 4);
    }
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(dot);
    DeleteObject(ring);

    // 点名
    if (m_showNames)
    {
        SetTextColor(hdc, RGB(80, 88, 100));
        SelectObject(hdc, m_fontSmall);
        for (const DetailPoint& p : m_pts)
        {
            if (p.name.empty()) continue;
            int sx = 0, sy = 0;
            toScreen(p.x, p.y, W, H, m_zoom, m_panX, m_panY, cx, cy, sx, sy);
            sx += rc.left;
            sy += rc.top;
            if (sx < rc.left || sx > rc.right || sy < rc.top || sy > rc.bottom) continue;
            RECT nr = { sx + 5, sy - 8, sx + 90, sy + 10 };
            DrawTextW(hdc, p.name.c_str(), -1, &nr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
}

// ---------------------------------------------------------------------
// 模态显示
// ---------------------------------------------------------------------
bool DetailPlotDialog::showModal(HWND owner, const std::wstring& initialPath)
{
    if (!s_registered)
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = DetailPlotDialog::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = appIcon();
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"DetailPlotDlg";
        if (!RegisterClassW(&wc)) return false;
        s_registered = true;
    }
    const int W = 960, H = 680;
    m_hwnd = CreateWindowExW(0, L"DetailPlotDlg", L"展野外碎部点",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE |
                             WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, W, H,
                             owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    RECT orc = { 0, 0, 0, 0 };
    if (owner) GetWindowRect(owner, &orc);
    int x = orc.left + ((orc.right - orc.left) - W) / 2;
    int y = orc.top + ((orc.bottom - orc.top) - H) / 2;
    SetWindowPos(m_hwnd, nullptr, x, y, W, H, SWP_NOZORDER);
    if (!initialPath.empty()) loadFile(initialPath);
    DragAcceptFiles(m_hwnd, TRUE);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);
    updateInfo();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsWindow(m_hwnd)) break;
        if (!IsDialogMessageW(m_hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (msg.message == WM_FORM_DONE) break;
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return true;
}
