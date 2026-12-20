// =====================================================================
// station_diagram.cpp —— "测站图"控件实现
// =====================================================================
#include "station_diagram.h"
#include "util.h"
#include <cmath>
#include <windowsx.h>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg2Rad = kPi / 180.0;
    constexpr int kPointRadius = 7;      // 导线点绘制半径
    constexpr int kHitRadius = 11;       // 点命中半径
    constexpr int kSegHitDist = 8;       // 测段命中距离
    constexpr int kMargin = 70;          // 绘图边距
    constexpr int kTop = 40;             // 顶部标题带
    constexpr int kBottom = 30;          // 底部说明带

    // 输出文本(自动带长度参数)
    void txtOut(HDC hdc, int x, int y, const std::wstring& s)
    {
        TextOutW(hdc, x, y, s.c_str(), (int)s.size());
    }
}

// ---------------------------------------------------------------------
// 注册窗口类
// ---------------------------------------------------------------------
bool StationDiagram::registerClass(HINSTANCE hInst)
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = StationDiagram::wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = className();
    return RegisterClassW(&wc) != 0;
}

// ---------------------------------------------------------------------
// 窗口过程
// ---------------------------------------------------------------------
LRESULT CALLBACK StationDiagram::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    StationDiagram* sd = (StationDiagram*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        // 必须调用 DefWindowProc 完成创建(标题/默认处理), 否则后续行为异常
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        sd = (StationDiagram*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (sd) sd->onCreate(hwnd);
        return 0;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (sd) sd->paint(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        // 支持 PrintWindow 离屏渲染(供测试与截图使用), 直接调用绘制
        if (sd) sd->paint((HDC)wp);
        return 0;
    case WM_ERASEBKGND:
        return 1;   // 由 WM_PAINT 全量绘制, 避免闪烁
    case WM_LBUTTONDOWN:
        if (sd) sd->onLButtonDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_LBUTTONUP:
        if (sd) sd->onLButtonUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_LBUTTONDBLCLK:
        if (sd) sd->onLButtonDblClk(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_RBUTTONDOWN:
        if (sd) sd->onRButtonDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MOUSEMOVE:
        if (sd) sd->onMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MOUSELEAVE:
        if (sd) sd->onMouseLeave();
        return 0;
    case WM_MOUSEWHEEL:
        // 滚轮缩放(以光标位置为中心)
        if (sd) sd->onMouseWheel(GET_WHEEL_DELTA_WPARAM(wp), GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MBUTTONDOWN:
        // 中键拖动平移
        if (sd) sd->onPanStart(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MBUTTONUP:
        if (sd) sd->onPanEnd();
        return 0;
    case WM_DESTROY:
        if (sd)
        {
            if (sd->m_font) DeleteObject(sd->m_font);
            if (sd->m_fontSmall) DeleteObject(sd->m_fontSmall);
            sd->m_font = nullptr;
            sd->m_fontSmall = nullptr;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------
// 控件创建
// ---------------------------------------------------------------------
void StationDiagram::onCreate(HWND hwnd)
{
    m_hwnd = hwnd;
    // 创建字体(微软雅黑, 较大字号)
    m_font = CreateFontW(-21, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    m_fontSmall = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

// ---------------------------------------------------------------------
// 悬浮气泡内容: 导线点数据信息
// ---------------------------------------------------------------------
std::vector<std::wstring> StationDiagram::pointInfoLines(int i) const
{
    std::vector<std::wstring> lines;
    if (!m_tr || i < 0 || i >= m_tr->n()) return lines;
    const TraversePoint& p = m_tr->points()[i];
    lines.push_back(m_tr->pointLabel(i));
    if (p.known)
        lines.push_back(L"X=" + fmtDouble(p.x, 3) + L"m   Y=" + fmtDouble(p.y, 3) + L"m   H=" + fmtDouble(p.h, 3) + L"m");
    if (p.hasStartAz)
        lines.push_back(L"起始边方位角 α起 = " + p.startAz.toDms());
    if (p.hasEndAz)
        lines.push_back(L"终边方位角 α终 = " + p.endAz.toDms());
    if (p.hasAzRef)
        lines.push_back(L"α起按两点坐标反算(终点 X=" + fmtDouble(p.azRefX, 3)
                        + L", Y=" + fmtDouble(p.azRefY, 3) + L")");
    if (p.hasEndAzRef && i == m_tr->n() - 1)
        lines.push_back(L"α终按两点坐标反算(起点 X=" + fmtDouble(p.endAzRefX, 3)
                        + L", Y=" + fmtDouble(p.endAzRefY, 3) + L")");
    const BackObs& b = p.back;
    if (b.faceL.hasHR || b.faceL.hasV)
        lines.push_back(L"①后视盘左 HR=" + (b.faceL.hasHR ? b.faceL.HR.normalized().toDms() : std::wstring(L"—"))
                        + L"  V=" + (b.faceL.hasV ? b.faceL.V.toDmsAbs() : std::wstring(L"—")));
    if (b.faceR.hasHR || b.faceR.hasV)
        lines.push_back(L"④后视盘右 HR=" + (b.faceR.hasHR ? b.faceR.HR.normalized().toDms() : std::wstring(L"—"))
                        + L"  V=" + (b.faceR.hasV ? b.faceR.V.toDmsAbs() : std::wstring(L"—")));
    if (b.hasBeta)
        lines.push_back(L"直接水平角 β = " + b.beta.normalized().toDms());
    return lines;
}

// ---------------------------------------------------------------------
// 悬浮气泡内容: 测段(前视观测)数据信息
// ---------------------------------------------------------------------
std::vector<std::wstring> StationDiagram::segInfoLines(int i) const
{
    std::vector<std::wstring> lines;
    if (!m_tr || i < 0 || i >= m_tr->sideCount()) return lines;
    const Observation& o = m_tr->segs()[i];
    lines.push_back(L"测段 " + m_tr->sideLabel(i) + L" (前视观测)");
    if (o.faceL.hasHR || o.faceL.hasV)
        lines.push_back(L"②前视盘左 HR=" + (o.faceL.hasHR ? o.faceL.HR.normalized().toDms() : std::wstring(L"—"))
                        + L"  V=" + (o.faceL.hasV ? o.faceL.V.toDmsAbs() : std::wstring(L"—")));
    if (o.faceR.hasHR || o.faceR.hasV)
        lines.push_back(L"③前视盘右 HR=" + (o.faceR.hasHR ? o.faceR.HR.normalized().toDms() : std::wstring(L"—"))
                        + L"  V=" + (o.faceR.hasV ? o.faceR.V.toDmsAbs() : std::wstring(L"—")));
    if (o.hasSD)
        lines.push_back(L"斜距 SD = " + fmtDouble(o.SD, 3) + L"m");
    if (o.hasHD)
        lines.push_back(L"平距 HD = " + fmtDouble(o.HD, 3) + L"m");
    if (o.hasVD)
        lines.push_back(L"高差 VD = " + fmtSigned(o.VD, 3) + L"m");
    Angle v;
    if (o.meanVerticalAngle(v))
        lines.push_back(L"竖直角 α = " + v.toDmsAbs());
    if (i < (int)m_az.size())
        lines.push_back(L"坐标方位角(平差后) = " + m_az[i].toDms());
    return lines;
}

// ---------------------------------------------------------------------
// 布局计算: 世界坐标(按方位角与边长) -> 屏幕坐标
// ---------------------------------------------------------------------
void StationDiagram::recalcLayout(int cx, int cy)
{
    m_clientW = cx;
    m_clientH = cy;
    m_pts.clear();
    m_az.clear();
    m_dd.clear();
    m_shaped = false;

    if (!m_tr || m_tr->n() < 2) return;
    int n = m_tr->n();

    // 优先使用平差后方位角, 否则用观测数据推算的临时方位角
    if (m_plane && m_plane->valid() && (int)m_plane->azimuthRows().size() == n - 1)
    {
        for (const auto& r : m_plane->azimuthRows()) m_az.push_back(r.azimuth);
        for (int i = 0; i < n - 1; i++)
        {
            double d = 0.0;
            if (!m_tr->segs()[i].effectiveHD(d)) break;
            m_dd.push_back(d);
        }
        m_shaped = ((int)m_dd.size() == n - 1);
    }
    else
    {
        m_shaped = m_tr->provisionalAzimuths(m_az, m_dd);
    }

    // 计算世界坐标(x 向东, y 向北)
    std::vector<double> wx(n, 0.0), wy(n, 0.0);
    if (m_shaped)
    {
        for (int i = 1; i < n; i++)
        {
            double rad = m_az[i - 1].deg() * kDeg2Rad;
            wx[i] = wx[i - 1] + m_dd[i - 1] * std::sin(rad);
            wy[i] = wy[i - 1] + m_dd[i - 1] * std::cos(rad);
        }
    }
    else
    {
        // 初始状态: 直线、等间距
        for (int i = 0; i < n; i++) wx[i] = (double)i;
    }

    // 边界
    double minx = wx[0], maxx = wx[0], miny = wy[0], maxy = wy[0];
    for (int i = 0; i < n; i++)
    {
        if (wx[i] < minx) minx = wx[i];
        if (wx[i] > maxx) maxx = wx[i];
        if (wy[i] < miny) miny = wy[i];
        if (wy[i] > maxy) maxy = wy[i];
    }
    double width = maxx - minx, height = maxy - miny;
    double availW = std::max(20.0, (double)(cx - 2 * kMargin));
    double availH = std::max(20.0, (double)(cy - kTop - kBottom));

    m_pts.resize(n);
    if (m_shaped)
    {
        // 真实形状: 等比缩放并居中
        double scale = 1.0;
        if (width > 1e-9 || height > 1e-9)
            scale = std::min(availW / std::max(width, 1e-9), availH / std::max(height, 1e-9));
        for (int i = 0; i < n; i++)
        {
            m_pts[i].sx = kMargin + (int)((wx[i] - minx) * scale + (availW - width * scale) / 2.0);
            m_pts[i].sy = kTop + (int)((maxy - wy[i]) * scale + (availH - height * scale) / 2.0);
            m_pts[i].wx = wx[i];
            m_pts[i].wy = wy[i];
        }
    }
    else
    {
        // 直线等距排列
        double step = (n > 1) ? availW / (n - 1) : 0.0;
        for (int i = 0; i < n; i++)
        {
            m_pts[i].sx = kMargin + (int)(i * step);
            m_pts[i].sy = kTop + (int)(availH / 2.0);
            m_pts[i].wx = wx[i];
            m_pts[i].wy = wy[i];
        }
    }

    // 高程与三维投影布局
    m_hs = pointHeights();
    if (m_view3d) recalcLayout3d();
}

// ---------------------------------------------------------------------
// 各导线点高程: 优先高程平差值; 未平差时按测段高差(对向取往返均值)递推
// ---------------------------------------------------------------------
std::vector<double> StationDiagram::pointHeights() const
{
    int n = m_tr ? m_tr->n() : 0;
    std::vector<double> hs(n, 0.0);
    if (n < 1 || !m_tr) return hs;
    double H = m_tr->points()[0].known ? m_tr->points()[0].h : 0.0;
    hs[0] = H;
    bool useAdj = m_elev && m_elev->valid() && (int)m_elev->rows().size() == m_tr->sideCount();
    for (int i = 1; i < n; i++)
    {
        double dh = 0.0;
        if (useAdj)
        {
            dh = m_elev->rows()[i - 1].hAdj;
        }
        else
        {
            const Observation& o = m_tr->segs()[i - 1];
            bool has = o.effectiveVD(dh);
            if (has && m_tr->points()[i].back.hasVD)
                dh = (dh - m_tr->points()[i].back.VD) / 2.0;   // 对向观测取往返均值
            if (!has) dh = 0.0;
        }
        H += dh;
        if (m_tr->points()[i].known) H = m_tr->points()[i].h;  // 中间已知点回填
        hs[i] = H;
    }
    return hs;
}

// ---------------------------------------------------------------------
// 三维投影布局: 世界坐标(X东/Y北/H) -> 屏幕布局坐标(轴测投影)
//   水平旋转 yaw + 俯仰 pitch; 高程按 m_hExagg 垂直夸大, 整体等比适配画布
// ---------------------------------------------------------------------
void StationDiagram::recalcLayout3d()
{
    int n = (int)m_pts.size();
    m_pts3d.resize(n);
    m_pts3g.resize(n);
    if (n < 1) return;

    double cy = std::cos(m_yaw), sy = std::sin(m_yaw);
    double cp = std::cos(m_pitch), sp = std::sin(m_pitch);

    // 垂直夸大: 使高程范围约占平面展布的四分之一(限 1~20 倍), 保证起伏可见
    double minh = m_hs[0], maxh = m_hs[0];
    for (int i = 1; i < n; i++)
    {
        if (m_hs[i] < minh) minh = m_hs[i];
        if (m_hs[i] > maxh) maxh = m_hs[i];
    }
    double hRange = maxh - minh;
    double planExtent = 0.0;
    for (int i = 0; i < n; i++)
        planExtent += std::hypot(m_pts[i].wx, m_pts[i].wy);
    if (n > 1) planExtent /= (double)n;      // 距原点平均距离的近似展布
    m_hExagg = 1.0;
    if (hRange > 1e-6 && planExtent > 1e-6)
    {
        m_hExagg = 0.25 * planExtent * 2.0 / hRange;   // 平面直径的 1/4 给高程
        if (m_hExagg < 1.0) m_hExagg = 1.0;
        if (m_hExagg > 20.0) m_hExagg = 20.0;
    }

    // 旋转 + 投影: Xr = X·cos(yaw) − Y·sin(yaw), Yr = X·sin(yaw) + Y·cos(yaw)
    // 屏幕(布局): sx = Xr; sy = −(Yr·cos(pitch) + H·sin(pitch))  (H 向上为正)
    double minx = 1e300, maxx = -1e300, miny = 1e300, maxy = -1e300;
    for (int i = 0; i < n; i++)
    {
        double X = m_pts[i].wx * cy - m_pts[i].wy * sy;
        double Y = m_pts[i].wx * sy + m_pts[i].wy * cy;
        double hh = m_hs[i] * m_hExagg;
        double sx = X;
        double sy3 = -(Y * cp + hh * sp);
        double syg = -(Y * cp);
        if (sx < minx) minx = sx;
        if (sx > maxx) maxx = sx;
        if (sy3 < miny) miny = sy3;
        if (sy3 > maxy) maxy = sy3;
        if (syg < miny) miny = syg;
        if (syg > maxy) maxy = syg;
    }
    double width = maxx - minx, height = maxy - miny;
    double availW = std::max(20.0, (double)(m_clientW - 2 * kMargin));
    double availH = std::max(20.0, (double)(m_clientH - kTop - kBottom));
    double scale = 1.0;
    if (width > 1e-9 && height > 1e-9)
        scale = std::min(availW / width, availH / height);
    for (int i = 0; i < n; i++)
    {
        double X = m_pts[i].wx * cy - m_pts[i].wy * sy;
        double Y = m_pts[i].wx * sy + m_pts[i].wy * cy;
        double hh = m_hs[i] * m_hExagg;
        m_pts3d[i].sx = kMargin + (int)((X - minx) * scale + (availW - width * scale) / 2.0);
        m_pts3d[i].sy = kTop + (int)((-(Y * cp + hh * sp) - miny) * scale + (availH - height * scale) / 2.0);
        m_pts3g[i].sx = kMargin + (int)((X - minx) * scale + (availW - width * scale) / 2.0);
        m_pts3g[i].sy = kTop + (int)((-(Y * cp) - miny) * scale + (availH - height * scale) / 2.0);
        m_pts3d[i].wx = m_pts[i].wx;
        m_pts3d[i].wy = m_pts[i].wy;
    }
}

// ---------------------------------------------------------------------
// 绘制(双缓冲)
// ---------------------------------------------------------------------
void StationDiagram::paint(HDC hdc)
{
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;

    // 双缓冲
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    // 背景
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    // 浅色网格(体现"图"的风格; 随视图变换)
    HPEN gridPen = CreatePen(PS_SOLID, 1, RGB(233, 234, 239));
    HGDIOBJ oldPen = SelectObject(mem, gridPen);
    for (int x = 0; x < W; x += 50)
    {
        int sx = 0, sy1 = 0, sy2 = 0;
        toScreen(x, 0, sx, sy1);
        toScreen(x, H, sx, sy2);
        MoveToEx(mem, sx, sy1, nullptr);
        LineTo(mem, sx, sy2);
    }
    for (int y = 0; y < H; y += 50)
    {
        int sy = 0, sx1 = 0, sx2 = 0;
        toScreen(0, y, sx1, sy);
        toScreen(W, y, sx2, sy);
        MoveToEx(mem, sx1, sy, nullptr);
        LineTo(mem, sx2, sy);
    }
    SelectObject(mem, oldPen);
    DeleteObject(gridPen);

    SetBkMode(mem, TRANSPARENT);

    // 标题与指北针
    SetTextColor(mem, RGB(40, 40, 40));
    SelectObject(mem, m_font);
    txtOut(mem, 12, 10, m_view3d ? L"测站图 (三维预览)" : L"测站图 (上为北)");
    // 指北针
    {
        int nx = W - 50, ny = 22;
        HPEN np = CreatePen(PS_SOLID, 2, RGB(120, 120, 120));
        SelectObject(mem, np);
        MoveToEx(mem, nx, ny + 14, nullptr);
        LineTo(mem, nx, ny - 10);
        LineTo(mem, nx - 5, ny - 2);
        MoveToEx(mem, nx, ny - 10, nullptr);
        LineTo(mem, nx + 5, ny - 2);
        SelectObject(mem, oldPen);
        DeleteObject(np);
        SetTextColor(mem, RGB(120, 120, 120));
        SelectObject(mem, m_fontSmall);
        txtOut(mem, nx + 8, ny - 14, L"北");
    }
    // 图例(位于顶部标题带右侧, 与底部提示文字分离, 避免重合)
    {
        int lx = W - 210, ly = 46;
        HBRUSH rf = CreateSolidBrush(RGB(215, 60, 60));
        HPEN rp = CreatePen(PS_SOLID, 2, RGB(40, 40, 40));
        HGDIOBJ ob = SelectObject(mem, rf);
        HGDIOBJ op = SelectObject(mem, rp);
        Ellipse(mem, lx, ly + 2, lx + 14, ly + 16);
        SelectObject(mem, GetStockObject(WHITE_BRUSH));
        Ellipse(mem, lx + 80, ly + 2, lx + 94, ly + 16);
        SelectObject(mem, ob);
        SelectObject(mem, op);
        DeleteObject(rf);
        DeleteObject(rp);
        SetTextColor(mem, RGB(120, 120, 120));
        txtOut(mem, lx + 20, ly + 2, L"已知点");
        txtOut(mem, lx + 100, ly + 2, L"待定点");
    }

    // 空数据提示
    if (!m_tr || m_tr->n() < 2)
    {
        SetTextColor(mem, RGB(150, 150, 150));
        SelectObject(mem, m_font);
        RECT r = rc;
        r.top = H / 2 - 20;
        DrawTextW(mem, L"请点击【新建导线】输入导线点数", -1, &r,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        // 双缓冲内容拷贝到屏幕
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }

    recalcLayout(W, H);
    int n = m_tr->n();

    if (m_view3d)
    {
        // ============ 三维预览 ============
        // 底面投影(浅灰细线多边形 + 虚线折线), 体现平面形状
        if (n >= 2)
        {
            HPEN gpen = CreatePen(PS_DOT, 1, RGB(170, 175, 185));
            HGDIOBJ ogp = SelectObject(mem, gpen);
            std::vector<POINT> gpts;
            for (int i = 0; i < n; i++)
            {
                int sx = 0, sy = 0;
                toScreen(m_pts3g[i].sx, m_pts3g[i].sy, sx, sy);
                gpts.push_back({ sx, sy });
            }
            if (m_tr->isClosed())
            {
                int sx = 0, sy = 0;
                toScreen(m_pts3g[0].sx, m_pts3g[0].sy, sx, sy);
                gpts.push_back({ sx, sy });
            }
            Polyline(mem, gpts.data(), (int)gpts.size());
            SelectObject(mem, ogp);
            DeleteObject(gpen);
        }
        // 各点竖直投影线(灰色细线)
        {
            HPEN vpen = CreatePen(PS_SOLID, 1, RGB(200, 203, 210));
            HGDIOBJ ovp = SelectObject(mem, vpen);
            for (int i = 0; i < n; i++)
            {
                int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
                toScreen(m_pts3g[i].sx, m_pts3g[i].sy, x1, y1);
                toScreen(m_pts3d[i].sx, m_pts3d[i].sy, x2, y2);
                MoveToEx(mem, x1, y1, nullptr);
                LineTo(mem, x2, y2);
            }
            SelectObject(mem, ovp);
            DeleteObject(vpen);
        }
        // 三维折线(强调蓝, 粗线)
        if (n >= 2)
        {
            HPEN l3 = CreatePen(PS_SOLID, 2, RGB(0, 103, 192));
            HGDIOBJ ol3 = SelectObject(mem, l3);
            std::vector<POINT> pts3;
            for (int i = 0; i < n; i++)
            {
                int sx = 0, sy = 0;
                toScreen(m_pts3d[i].sx, m_pts3d[i].sy, sx, sy);
                pts3.push_back({ sx, sy });
            }
            if (m_tr->isClosed())
            {
                int sx = 0, sy = 0;
                toScreen(m_pts3d[0].sx, m_pts3d[0].sy, sx, sy);
                pts3.push_back({ sx, sy });
            }
            Polyline(mem, pts3.data(), (int)pts3.size());
            SelectObject(mem, ol3);
            DeleteObject(l3);
        }
        // 悬停的测段高亮(3D 折线上)
        if (m_hoverType == 2 && m_hoverIndex >= 0 && m_hoverIndex < m_tr->sideCount())
        {
            int endIdx = (m_tr->isClosed() && m_hoverIndex == m_tr->sideCount() - 1)
                         ? 0 : m_hoverIndex + 1;
            HPEN hl = CreatePen(PS_SOLID, 3, RGB(0, 150, 200));
            HGDIOBJ ohl = SelectObject(mem, hl);
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            toScreen(m_pts3d[m_hoverIndex].sx, m_pts3d[m_hoverIndex].sy, x1, y1);
            toScreen(m_pts3d[endIdx].sx, m_pts3d[endIdx].sy, x2, y2);
            MoveToEx(mem, x1, y1, nullptr);
            LineTo(mem, x2, y2);
            SelectObject(mem, ohl);
            DeleteObject(hl);
        }
        // 三维导线点 + 高程标注(点名与高程, 便于直观查看起伏)
        for (int i = 0; i < n; i++)
        {
            const TraversePoint& p = m_tr->points()[i];
            int cx = 0, cy = 0;
            toScreen(m_pts3d[i].sx, m_pts3d[i].sy, cx, cy);
            HBRUSH fill = CreateSolidBrush(p.known ? RGB(215, 60, 60) : RGB(255, 255, 255));
            HPEN ring = CreatePen(PS_SOLID, (m_hoverType == 1 && m_hoverIndex == i) ? 3 : 2,
                                  (m_hoverType == 1 && m_hoverIndex == i) ? RGB(0, 150, 200) : RGB(40, 40, 40));
            HGDIOBJ oldB = SelectObject(mem, fill);
            HGDIOBJ oldP = SelectObject(mem, ring);
            Ellipse(mem, cx - kPointRadius, cy - kPointRadius, cx + kPointRadius + 1, cy + kPointRadius + 1);
            SelectObject(mem, oldB);
            SelectObject(mem, oldP);
            DeleteObject(fill);
            DeleteObject(ring);
            // 高程标签(小字, 在点右上方)
            std::wstring hlbl = m_tr->pointLabel(i) + L" H=" + fmtDouble(m_hs[i], 3) + L"m";
            SetTextColor(mem, RGB(90, 95, 105));
            SelectObject(mem, m_fontSmall);
            txtOut(mem, cx + kPointRadius + 6, cy - kPointRadius - 22, hlbl);
        }
    }
    else
    {
        // ============ 二维平面图 ============
        // 导线折线(视图变换后绘制)
        HPEN linePen = CreatePen(PS_SOLID, 2, RGB(80, 90, 105));
        oldPen = (HGDIOBJ)SelectObject(mem, linePen);
        if (n >= 2)
        {
            std::vector<POINT> pts;
            for (int i = 0; i < n; i++)
            {
                int sx = 0, sy = 0;
                toScreen(m_pts[i].sx, m_pts[i].sy, sx, sy);
                pts.push_back({ sx, sy });
            }
            if (m_tr->isClosed())
            {
                // 闭合导线: 末点连回起点(闭合边)
                int sx = 0, sy = 0;
                toScreen(m_pts[0].sx, m_pts[0].sy, sx, sy);
                pts.push_back({ sx, sy });
            }
            Polyline(mem, pts.data(), (int)pts.size());
        }
        SelectObject(mem, oldPen);
        DeleteObject(linePen);

        // 悬停的测段高亮(青色加粗线; 闭合导线末测段高亮闭合边)
        if (m_hoverType == 2 && m_hoverIndex >= 0 && m_hoverIndex < m_tr->sideCount())
        {
            int endIdx = (m_tr->isClosed() && m_hoverIndex == m_tr->sideCount() - 1)
                         ? 0 : m_hoverIndex + 1;
            HPEN hl = CreatePen(PS_SOLID, 3, RGB(0, 150, 200));
            HGDIOBJ ohl = SelectObject(mem, hl);
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            toScreen(m_pts[m_hoverIndex].sx, m_pts[m_hoverIndex].sy, x1, y1);
            toScreen(m_pts[endIdx].sx, m_pts[endIdx].sy, x2, y2);
            MoveToEx(mem, x1, y1, nullptr);
            LineTo(mem, x2, y2);
            SelectObject(mem, ohl);
            DeleteObject(hl);
        }

        // 导线点(正常形态下仅显示点符号, 数据以悬停气泡形式显示)
        for (int i = 0; i < n; i++)
        {
            const TraversePoint& p = m_tr->points()[i];
            int cx = 0, cy = 0;
            toScreen(m_pts[i].sx, m_pts[i].sy, cx, cy);
            HBRUSH fill = CreateSolidBrush(p.known ? RGB(215, 60, 60) : RGB(255, 255, 255));
            HPEN ring = CreatePen(PS_SOLID, (m_hoverType == 1 && m_hoverIndex == i) ? 3 : 2,
                                  (m_hoverType == 1 && m_hoverIndex == i) ? RGB(0, 150, 200) : RGB(40, 40, 40));
            HGDIOBJ oldB = SelectObject(mem, fill);
            HGDIOBJ oldP = SelectObject(mem, ring);
            Ellipse(mem, cx - kPointRadius, cy - kPointRadius, cx + kPointRadius + 1, cy + kPointRadius + 1);
            SelectObject(mem, oldB);
            SelectObject(mem, oldP);
            DeleteObject(fill);
            DeleteObject(ring);
        }

        // 角上圆弧标记 + 角度标注
        drawAngleArcs(mem);
    }

    // 视图控制条(2D/3D 切换、角度标注开关; 位于顶部标题行右侧空白带)
    drawViewChips(mem);

    // 底部操作提示(单行, 图例已移至顶部, 避免与提示文字重合)
    SetTextColor(mem, RGB(120, 120, 120));
    SelectObject(mem, m_fontSmall);
    if (m_view3d)
    {
        std::wstring hint = L"左键拖动: 旋转视角; 左键点击点/测段: 录入; 滚轮: 缩放; 中键或Ctrl+左键拖动: 平移; 双击/右键空白: 复位。高度放大 ×"
                          + fmtDouble(m_hExagg, 1) + L" 倍";
        txtOut(mem, 12, H - 24, hint);
    }
    else
    {
        txtOut(mem, 12, H - 24,
               L"左键: 点/测段录入观测; 右键: 重置(空白处复位视图); 悬停: 数据气泡; 滚轮: 缩放; 中键或Ctrl+左键拖动: 平移; 双击空白: 复位。");
    }

    // 悬浮气泡(位于所有元素最上层)
    if (m_hoverType != 0)
        drawHoverBubble(mem);

    // 将双缓冲内容一次性拷贝到屏幕(切勿遗漏, 否则画布为空白!)
    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// ---------------------------------------------------------------------
// 角上圆弧标记: 在各测站顶点绘制角度弧 + 角度标注 β=...(仅二维平面图)
//   左角: 屏幕顺时针(atan2 增向)从后视方向扫到前视方向; 右角反向
// ---------------------------------------------------------------------
void StationDiagram::drawAngleArcs(HDC hdc)
{
    if (!m_showAngles || m_view3d || !m_shaped || !m_tr) return;
    int n = m_tr->n();
    if (n < 3 || (int)m_az.size() < 2) return;
    int last = m_tr->isClosed() ? n - 1 : n - 2;
    SetBkMode(hdc, TRANSPARENT);
    for (int i = 1; i <= last; i++)
    {
        int p = i - 1;
        int q = (m_tr->isClosed() && i == n - 1) ? 0 : i + 1;
        double dx1 = m_pts[p].sx - m_pts[i].sx;
        double dy1 = m_pts[p].sy - m_pts[i].sy;
        double dx2 = m_pts[q].sx - m_pts[i].sx;
        double dy2 = m_pts[q].sy - m_pts[i].sy;
        if ((dx1 == 0 && dy1 == 0) || (dx2 == 0 && dy2 == 0)) continue;
        double a1 = std::atan2(dy1, dx1);   // 指向后视点的屏幕方向角
        double a2 = std::atan2(dy2, dx2);   // 指向前视点的屏幕方向角
        bool left = m_tr->points()[i].leftAngle;
        double sweep = left ? a2 - a1 : a1 - a2;
        while (sweep < 0.0) sweep += 2.0 * kPi;
        while (sweep >= 2.0 * kPi) sweep -= 2.0 * kPi;
        if (sweep < 1e-4) continue;
        const double r = 26.0;
        const int NS = 40;
        double dir = left ? 1.0 : -1.0;
        HPEN ap = CreatePen(PS_SOLID, 2, RGB(0, 103, 192));
        HGDIOBJ oap = SelectObject(hdc, ap);
        std::vector<POINT> arc(NS + 1);
        for (int k = 0; k <= NS; k++)
        {
            double t = a1 + dir * sweep * (double)k / (double)NS;
            int sx = 0, sy = 0;
            toScreen((int)(m_pts[i].sx + r * std::cos(t)),
                     (int)(m_pts[i].sy + r * std::sin(t)), sx, sy);
            arc[k].x = sx;
            arc[k].y = sy;
        }
        Polyline(hdc, arc.data(), NS + 1);
        SelectObject(hdc, oap);
        DeleteObject(ap);
        // 角度标注: β 值取自测站观测(直接 β 或盘位计算的一测回角值)
        Angle b;
        if (!m_tr->observedBeta(i, b)) continue;
        std::wstring lbl = L"β=" + b.toDms();
        double mid = a1 + dir * sweep * 0.5;
        int tx = 0, ty = 0;
        toScreen((int)(m_pts[i].sx + (r + 22.0) * std::cos(mid)),
                 (int)(m_pts[i].sy + (r + 22.0) * std::sin(mid)), tx, ty);
        SetTextColor(hdc, RGB(0, 90, 160));
        SelectObject(hdc, m_fontSmall);
        txtOut(hdc, tx, ty - 9, lbl);
    }
}

// ---------------------------------------------------------------------
// 视图控制条: 2D/3D 切换 + 角度标注开关(顶部标题行右侧空白带, 不占导线区域)
// ---------------------------------------------------------------------
void StationDiagram::chipRects(int W, int H, RECT& c3, RECT& ca) const
{
    int x = 240, y = 12, h = 26;
    SetRect(&c3, x, y, x + 88, y + h);
    SetRect(&ca, x + 94, y, x + 94 + 92, y + h);
}

void StationDiagram::drawChip(HDC hdc, const RECT& rc, bool active, const std::wstring& text)
{
    HBRUSH fill = CreateSolidBrush(active ? RGB(0, 103, 192) : RGB(255, 255, 255));
    HPEN border = CreatePen(PS_SOLID, 1, active ? RGB(0, 103, 192) : RGB(190, 193, 200));
    HGDIOBJ of = SelectObject(hdc, fill);
    HGDIOBJ op = SelectObject(hdc, border);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
    SelectObject(hdc, of);
    SelectObject(hdc, op);
    DeleteObject(fill);
    DeleteObject(border);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, active ? RGB(255, 255, 255) : RGB(60, 60, 60));
    SelectObject(hdc, m_fontSmall);
    RECT tr = rc;
    DrawTextW(hdc, text.c_str(), (int)text.size(), &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void StationDiagram::drawViewChips(HDC hdc)
{
    RECT c3, ca;
    chipRects(m_clientW, m_clientH, c3, ca);
    drawChip(hdc, c3, m_view3d, m_view3d ? L"返回2D" : L"3D预览");
    drawChip(hdc, ca, m_showAngles, L"角度标注");
}

// ---------------------------------------------------------------------
// 命中检测
// ---------------------------------------------------------------------
// 命中检测(输入为屏幕坐标, 先反变换到布局坐标)
// ---------------------------------------------------------------------
int StationDiagram::hitPoint(int x, int y) const
{
    int wx = 0, wy = 0;
    toWorld(x, y, wx, wy);
    const std::vector<LayoutPt>& pts = m_view3d ? m_pts3d : m_pts;
    for (int i = 0; i < (int)pts.size(); i++)
    {
        int dx = wx - pts[i].sx;
        int dy = wy - pts[i].sy;
        if (dx * dx + dy * dy <= kHitRadius * kHitRadius) return i;
    }
    return -1;
}

int StationDiagram::hitSegment(int x, int y) const
{
    int wx = 0, wy = 0;
    toWorld(x, y, wx, wy);
    const std::vector<LayoutPt>& pts = m_view3d ? m_pts3d : m_pts;
    int n = (int)pts.size();
    int edges = m_tr ? m_tr->sideCount() : n - 1;
    if (edges < 1) return -1;
    if (edges > n - 1) edges = n;   // 闭合导线含闭合边
    for (int i = 0; i < edges; i++)
    {
        int e = (m_tr && m_tr->isClosed() && i == n - 1) ? 0 : i + 1;
        double x1 = pts[i].sx;
        double y1 = pts[i].sy;
        double x2 = pts[e].sx;
        double y2 = pts[e].sy;
        double dx = x2 - x1, dy = y2 - y1;
        double len2 = dx * dx + dy * dy;
        double t = (len2 > 1e-9) ? ((wx - x1) * dx + (wy - y1) * dy) / len2 : 0.0;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        double px = x1 + t * dx, py = y1 + t * dy;
        double dist = std::hypot(wx - px, wy - py);
        if (dist <= kSegHitDist) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------
// 视图操作: 滚轮缩放(以光标为中心)、中键/按住Ctrl拖动平移、双击复位
// ---------------------------------------------------------------------
void StationDiagram::onMouseWheel(int delta, int x, int y)
{
    double factor = std::pow(1.1, (double)delta / 120.0);
    double nz = m_zoom * factor;
    if (nz < 0.2) nz = 0.2;
    if (nz > 8.0) nz = 8.0;
    double k = nz / m_zoom;
    // 保持光标下的布局点不动
    m_panX = x - (x - m_panX) * k;
    m_panY = y - (y - m_panY) * k;
    m_zoom = nz;
    refreshHover();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void StationDiagram::onPanStart(int x, int y)
{
    m_panning = true;
    m_panStartX = x;
    m_panStartY = y;
    m_panOrgX = m_panX;
    m_panOrgY = m_panY;
    SetCapture(m_hwnd);
}

void StationDiagram::onPanMove(int x, int y)
{
    if (!m_panning) return;
    m_panX = m_panOrgX + (x - m_panStartX);
    m_panY = m_panOrgY + (y - m_panStartY);
    refreshHover();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void StationDiagram::onPanEnd()
{
    if (!m_panning) return;
    m_panning = false;
    ReleaseCapture();
}

void StationDiagram::resetView()
{
    m_zoom = 1.0;
    m_panX = 0.0;
    m_panY = 0.0;
    m_yaw = 0.7;        // 三维视角一并复位
    m_pitch = 0.52;
    recalcLayout(m_clientW, m_clientH);
    refreshHover();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void StationDiagram::refreshHover()
{
    // 视图变化后按当前光标位置重新命中, 保持气泡与高亮跟手(拖动平移中跳过)
    if (m_panning) return;
    onMouseMove(m_lastMouseX, m_lastMouseY);
}

void StationDiagram::onLButtonDblClk(int x, int y)
{
    recalcLayout(m_clientW, m_clientH);
    // 双击空白处复位视图; 双击导线点/测段时保持原有点击行为(对话框)
    if (hitPoint(x, y) >= 0 || hitSegment(x, y) >= 0) return;
    resetView();
}

// ---------------------------------------------------------------------
// 鼠标按下处理(先点后线)
// ---------------------------------------------------------------------
void StationDiagram::onLButtonDown(int x, int y)
{
    // 视图控制条点击: 2D/3D 切换、角度标注开关(顶部标题行区域)
    RECT rcC;
    GetClientRect(m_hwnd, &rcC);
    RECT c3, ca;
    chipRects(rcC.right - rcC.left, rcC.bottom - rcC.top, c3, ca);
    POINT pt = { x, y };
    if (PtInRect(&c3, pt))
    {
        m_view3d = !m_view3d;
        recalcLayout(m_clientW, m_clientH);
        refreshHover();
        InvalidateRect(m_hwnd, nullptr, FALSE);
        if (m_log)
            m_log->info(std::wstring(L"[测站图] 切换到") + (m_view3d ? L"三维预览视图" : L"二维平面视图"));
        return;
    }
    if (PtInRect(&ca, pt))
    {
        m_showAngles = !m_showAngles;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        if (m_log)
            m_log->info(m_showAngles ? L"[测站图] 开启角度标注(角上圆弧)" : L"[测站图] 关闭角度标注");
        return;
    }
    // 按住 Ctrl + 左键拖动 = 平移
    if (GetKeyState(VK_CONTROL) < 0)
    {
        onPanStart(x, y);
        return;
    }
    // 三维模式: 左键拖动旋转视角(未拖动视为点击, 抬起时判定)
    if (m_view3d)
    {
        m_rotating = true;
        m_rotMoved = false;
        m_rotStartX = x;
        m_rotStartY = y;
        m_rotOrgYaw = m_yaw;
        m_rotOrgPitch = m_pitch;
        SetCapture(m_hwnd);
        return;
    }
    recalcLayout(m_clientW, m_clientH);
    int p = hitPoint(x, y);
    if (p >= 0)
    {
        if (m_log && m_tr && p < m_tr->n())
            m_log->info(L"[测站图] 左键点击导线点[" + m_tr->pointLabel(p) + L"]");
        PostMessageW(GetParent(m_hwnd), SDM_POINT_CLICK, (WPARAM)p, 0);
        return;
    }
    int s = hitSegment(x, y);
    if (s >= 0)
    {
        if (m_log && m_tr && s + 1 < m_tr->n())
            m_log->info(L"[测站图] 左键点击测段[" + m_tr->sideLabel(s) + L"]");
        PostMessageW(GetParent(m_hwnd), SDM_SEG_CLICK, (WPARAM)s, 0);
        return;
    }
}

void StationDiagram::onLButtonUp(int x, int y)
{
    if (!m_rotating) return;   // 仅三维模式的左键拖动/点击
    m_rotating = false;
    ReleaseCapture();
    refreshHover();
    if (m_rotMoved) return;    // 拖动旋转视角, 非点击
    // 三维模式点击: 点/测段打开录入对话框(与二维一致)
    int p = hitPoint(x, y);
    if (p >= 0)
    {
        if (m_log && m_tr && p < m_tr->n())
            m_log->info(L"[测站图] 左键点击导线点[" + m_tr->pointLabel(p) + L"]");
        PostMessageW(GetParent(m_hwnd), SDM_POINT_CLICK, (WPARAM)p, 0);
        return;
    }
    int s = hitSegment(x, y);
    if (s >= 0)
    {
        if (m_log && m_tr && s + 1 < m_tr->n())
            m_log->info(L"[测站图] 左键点击测段[" + m_tr->sideLabel(s) + L"]");
        PostMessageW(GetParent(m_hwnd), SDM_SEG_CLICK, (WPARAM)s, 0);
        return;
    }
}

void StationDiagram::onRButtonDown(int x, int y)
{
    recalcLayout(m_clientW, m_clientH);
    int p = hitPoint(x, y);
    if (p >= 0)
    {
        if (m_log && m_tr && p < m_tr->n())
            m_log->info(L"[测站图] 右键点击导线点[" + m_tr->pointLabel(p) + L"](重置)");
        PostMessageW(GetParent(m_hwnd), SDM_POINT_RCLICK, (WPARAM)p, 0);
        return;
    }
    int s = hitSegment(x, y);
    if (s >= 0)
    {
        if (m_log && m_tr && s + 1 < m_tr->n())
            m_log->info(L"[测站图] 右键点击测段[" + m_tr->sideLabel(s) + L"](重置)");
        PostMessageW(GetParent(m_hwnd), SDM_SEG_RCLICK, (WPARAM)s, 0);
        return;
    }
    // 右键空白处: 复位视图(缩放/平移归位)
    resetView();
}

// ---------------------------------------------------------------------
// 鼠标移动: 悬停命中检测(优先导线点, 其次测段), 变化时重绘气泡
// ---------------------------------------------------------------------
void StationDiagram::onMouseMove(int x, int y)
{
    m_lastMouseX = x;
    m_lastMouseY = y;
    // 三维模式: 左键拖动旋转视角
    if (m_rotating)
    {
        int dx = x - m_rotStartX;
        int dy = y - m_rotStartY;
        if (std::abs(dx) + std::abs(dy) > 3) m_rotMoved = true;
        if (m_rotMoved)
        {
            m_yaw = m_rotOrgYaw + dx * 0.012;
            m_pitch = m_rotOrgPitch + dy * 0.008;
            if (m_pitch < 0.08) m_pitch = 0.08;    // ≈5°, 避免俯视图退化
            if (m_pitch > 1.45) m_pitch = 1.45;    // ≈83°, 避免侧视图退化
            recalcLayout(m_clientW, m_clientH);
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
        return;
    }
    // 平移拖动
    if (m_panning)
    {
        onPanMove(x, y);
        return;
    }
    // 获取焦点以便接收滚轮缩放
    if (GetFocus() != m_hwnd)
        SetFocus(m_hwnd);
    // 跟踪鼠标离开事件(自动化测试可设 EP4MP_HOVER_TEST=1 关闭真实光标跟踪,
    // 悬停只由 WM_MOUSEMOVE/WM_MOUSELEAVE 消息驱动, 避免依赖物理光标位置)
    if (!m_leaveTracked && !(GetEnvironmentVariableW(L"EP4MP_HOVER_TEST", nullptr, 0) > 0))
    {
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hwnd, 0 };
        TrackMouseEvent(&tme);
        m_leaveTracked = true;
    }
    recalcLayout(m_clientW, m_clientH);
    int t = 0, idx = -1;
    int p = hitPoint(x, y);
    if (p >= 0)
    {
        t = 1;
        idx = p;
    }
    else
    {
        int s = hitSegment(x, y);
        if (s >= 0)
        {
            t = 2;
            idx = s;
        }
    }
    if (t != m_hoverType || idx != m_hoverIndex)
    {
        m_hoverType = t;
        m_hoverIndex = idx;
        m_hoverX = x;
        m_hoverY = y;
        if (m_log) m_log->debug(L"[测站图] 悬停: 类型=" + fmtInt(t) + L" 索引=" + fmtInt(idx)
                                + L" 位置=(" + fmtInt(x) + L"," + fmtInt(y) + L") 客户区="
                                + fmtInt(m_clientW) + L"x" + fmtInt(m_clientH));
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

// ---------------------------------------------------------------------
// 鼠标离开: 清除气泡
// ---------------------------------------------------------------------
void StationDiagram::onMouseLeave()
{
    if (m_hoverType == 0) return;
    m_hoverType = 0;
    m_hoverIndex = -1;
    m_leaveTracked = false;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------
// 绘制悬浮气泡(白底圆角矩形, 标题+数据行, 自动贴边翻转)
// ---------------------------------------------------------------------
void StationDiagram::drawHoverBubble(HDC hdc)
{
    std::vector<std::wstring> lines;
    if (m_hoverType == 1)
        lines = pointInfoLines(m_hoverIndex);
    else if (m_hoverType == 2)
        lines = segInfoLines(m_hoverIndex);
    if (lines.empty()) return;
    if (m_log) m_log->debug(L"[测站图] 绘制气泡: 行数=" + fmtInt((long long)lines.size()));

    // 标题字体行高与数据字体行高
    HGDIOBJ oldFont = SelectObject(hdc, m_font);
    TEXTMETRICW tmT = {};
    GetTextMetricsW(hdc, &tmT);
    int titleH = tmT.tmHeight + 4;
    SelectObject(hdc, m_fontSmall);
    TEXTMETRICW tmS = {};
    GetTextMetricsW(hdc, &tmS);
    int lineH = tmS.tmHeight + 3;

    // 计算气泡宽高
    int w = 0;
    for (size_t k = 0; k < lines.size(); k++)
    {
        SelectObject(hdc, (k == 0) ? m_font : m_fontSmall);
        SIZE sz;
        GetTextExtentPoint32W(hdc, lines[k].c_str(), (int)lines[k].size(), &sz);
        if (sz.cx > w) w = sz.cx;
    }
    int h = titleH + (int)(lines.size() - 1) * lineH + 12;

    // 气泡位置(默认在鼠标右下方, 出界时翻转到左/上方)
    int bx = m_hoverX + 16, by = m_hoverY + 16;
    if (bx + w + 10 > m_clientW - 4) bx = m_hoverX - 16 - w - 10;
    if (by + h > m_clientH - 4) by = m_hoverY - 16 - h;
    if (bx < 2) bx = 2;
    if (by < 2) by = 2;

    // 绘制气泡: 阴影 + 白底圆角矩形 + 边框
    HBRUSH shadow = CreateSolidBrush(RGB(225, 225, 225));
    HGDIOBJ oldB = SelectObject(hdc, shadow);
    HGDIOBJ oldP = SelectObject(hdc, GetStockObject(NULL_PEN));
    RoundRect(hdc, bx + 3, by + 3, bx + w + 13, by + h + 3, 8, 8);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(shadow);

    HBRUSH fill = CreateSolidBrush(RGB(255, 255, 245));
    HPEN border = CreatePen(PS_SOLID, 1, RGB(130, 130, 130));
    oldB = SelectObject(hdc, fill);
    oldP = SelectObject(hdc, border);
    RoundRect(hdc, bx, by, bx + w + 10, by + h, 8, 8);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(fill);
    DeleteObject(border);

    // 标题行
    SetTextColor(hdc, RGB(20, 20, 20));
    SelectObject(hdc, m_font);
    txtOut(hdc, bx + 6, by + 3, lines[0]);
    // 数据行
    SetTextColor(hdc, RGB(50, 50, 50));
    SelectObject(hdc, m_fontSmall);
    for (size_t k = 1; k < lines.size(); k++)
        txtOut(hdc, bx + 6, by + 3 + titleH - 2 + (int)(k - 1) * lineH, lines[k]);

    SelectObject(hdc, oldFont);
}
