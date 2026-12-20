// =====================================================================
// theme.cpp —— UI 主题模块实现(Win11 风格)
// =====================================================================
#include "theme.h"
#include <windowsx.h>
#include <string>
#include <wincodec.h>
#include <shlwapi.h>

namespace
{
    // 按钮悬停子类化: 热区标记 + 鼠标离开跟踪
    const wchar_t kPropOldProc[] = L"ep4mpOldProc";
    const wchar_t kPropHot[] = L"ep4mpHot";

    LRESULT CALLBACK hotBtnProc(HWND h, UINT m, WPARAM w, LPARAM l)
    {
        WNDPROC old = (WNDPROC)GetPropW(h, kPropOldProc);
        switch (m)
        {
        case WM_MOUSEMOVE:
            if (IsWindowEnabled(h) && !GetPropW(h, kPropHot))
            {
                SetPropW(h, kPropHot, (HANDLE)1);
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 };
                TrackMouseEvent(&tme);
                InvalidateRect(h, nullptr, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            RemovePropW(h, kPropHot);
            InvalidateRect(h, nullptr, FALSE);
            break;
        case WM_ENABLE:
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(h, nullptr, FALSE);
            break;
        case WM_NCDESTROY:
            RemovePropW(h, kPropOldProc);
            RemovePropW(h, kPropHot);
            break;
        }
        return old ? CallWindowProcW(old, h, m, w, l) : DefWindowProcW(h, m, w, l);
    }

    // 圆角矩形填充 + 描边(纯 GDI, 无额外依赖)
    void fillRoundRect(HDC dc, RECT rc, int radius, COLORREF fill)
    {
        HRGN rgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1,
                                      radius, radius);
        HBRUSH br = CreateSolidBrush(fill);
        FillRgn(dc, rgn, br);
        DeleteObject(br);
        DeleteObject(rgn);
    }

    void frameRoundRect(HDC dc, RECT rc, int radius, COLORREF border)
    {
        HRGN rgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1,
                                      radius, radius);
        HBRUSH br = CreateSolidBrush(border);
        FrameRgn(dc, rgn, br, 1, 1);
        DeleteObject(br);
        DeleteObject(rgn);
    }

    // 按钮文字
    std::wstring buttonText(HWND btn)
    {
        wchar_t buf[128] = { 0 };
        GetWindowTextW(btn, buf, 128);
        return buf;
    }
}

// ---------------------------------------------------------------------
// 应用图标
// ---------------------------------------------------------------------
HICON appIcon()
{
    static HICON icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP));
    return icon;
}

// ---------------------------------------------------------------------
// 安装按钮悬停跟踪
// ---------------------------------------------------------------------
void installButtonHover(HWND btn)
{
    SetPropW(btn, kPropOldProc,
             (HANDLE)SetWindowLongPtrW(btn, GWLP_WNDPROC, (LONG_PTR)hotBtnProc));
}

// ---------------------------------------------------------------------
// Win11 风格圆角按钮绘制
// ---------------------------------------------------------------------
void drawThemedButton(HWND, const DRAWITEMSTRUCT* dis, bool primary)
{
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    HWND btn = dis->hwndItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool focus = (dis->itemState & ODS_FOCUS) != 0;
    bool hot = (GetPropW(btn, kPropHot) != nullptr) && !disabled;

    int radius = (rc.bottom - rc.top >= 32) ? 6 : 6;
    std::wstring txt = buttonText(btn);

    // 保存背景模式与旧字体
    int oldBk = SetBkMode(dc, TRANSPARENT);
    HFONT fnt = (HFONT)SendMessageW(btn, WM_GETFONT, 0, 0);
    HFONT oldFont = fnt ? (HFONT)SelectObject(dc, fnt) : nullptr;

    if (primary)
    {
        COLORREF bg = cAccent();
        if (pressed) bg = cAccentDown();
        else if (hot) bg = cAccentHot();
        if (disabled) bg = RGB(185, 196, 211);
        fillRoundRect(dc, rc, radius, bg);
        SetTextColor(dc, RGB(255, 255, 255));
    }
    else
    {
        COLORREF bg = cWhite();
        COLORREF line = cBtnLine();
        COLORREF text = cText();
        if (pressed)      { bg = cDownBg(); line = cBtnLine(); }
        else if (hot)     { bg = cHoverBg(); line = cBtnLine(); }
        if (disabled)     { bg = RGB(247, 248, 250); line = RGB(229, 230, 235); text = cTextDis(); }
        fillRoundRect(dc, rc, radius, bg);
        frameRoundRect(dc, rc, radius, line);
        SetTextColor(dc, text);
    }

    // 焦点虚线框(仅键盘导航时)
    if (focus && !disabled)
    {
        RECT fr = rc;
        InflateRect(&fr, -4, -4);
        DrawFocusRect(dc, &fr);
    }

    DrawTextW(dc, txt.c_str(), (int)txt.size(), &rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (oldFont) SelectObject(dc, oldFont);
    SetBkMode(dc, oldBk);
}

// ---------------------------------------------------------------------
// 功能区(Ribbon)图标按钮 + CAD 状态栏面板
// ---------------------------------------------------------------------
namespace
{
    // 绘制线稿图标(16~20px, 画在以 (cx,cy) 为中心的小区域内)
    void drawIcon(HDC dc, IconKind kind, int cx, int cy, COLORREF cr)
    {
        HPEN pen = CreatePen(PS_SOLID, 1, cr);
        HGDIOBJ oldP = SelectObject(dc, pen);
        HBRUSH br = CreateSolidBrush(cr);
        HGDIOBJ oldB = SelectObject(dc, br);
        auto line = [&](int x1, int y1, int x2, int y2)
        {
            MoveToEx(dc, cx + x1, cy + y1, nullptr);
            LineTo(dc, cx + x2, cy + y2);
        };
        auto rect = [&](int l, int t, int r, int b)
        {
            Rectangle(dc, cx + l, cy + t, cx + r, cy + b);
        };
        switch (kind)
        {
        case IconKind::New:      // 页面 + 加号
            rect(-8, -7, 4, 8);
            line(4, -7, 8, -7);
            line(8, -7, 8, -3);
            line(8, -3, 4, -3);
            line(-2, -5, -2, 5);       // 加号
            line(-5, -2, 1, -2);
            break;
        case IconKind::Open:     // 文件夹
            line(-8, -5, -3, -5);
            line(-3, -5, -1, -3);
            line(-1, -3, 8, -3);
            line(-8, -3, -8, 7);
            line(8, -3, 8, 7);
            line(-8, 7, 8, 7);
            break;
        case IconKind::Save:     // 软盘
            rect(-7, -8, 7, 8);
            rect(-3, -4, 3, -1);      // 标签
            rect(-5, 4, 5, 6);        // 底部槽
            break;
        case IconKind::Compute:  // 计算器(方框 + 等号)
            rect(-8, -8, 8, 8);
            rect(-5, -5, 5, -2);
            line(-4, 1, 4, 1);
            line(-4, 4, 4, 4);
            break;
        case IconKind::Result:   // 文档 + 文本行
            rect(-6, -8, 6, 8);
            line(-3, -4, 3, -4);
            line(-3, -1, 3, -1);
            line(-3, 2, 1, 2);
            break;
        case IconKind::Csv:      // 表格网格
            rect(-8, -7, 8, 7);
            line(-8, -2, 8, -2);
            line(-8, 2, 8, 2);
            line(-3, -7, -3, 7);
            line(3, -7, 3, 7);
            break;
        case IconKind::Xlsx:     // 工作表 + 单元格
            rect(-8, -7, 8, 7);
            rect(-5, -4, 0, 0);
            rect(1, -4, 5, 0);
            rect(-5, 1, 0, 4);
            rect(1, 1, 5, 4);
            break;
        case IconKind::Iter:     // 循环箭头(两段弧 + 箭头)
            Arc(dc, cx - 7, cy - 7, cx + 7, cy + 7, cx + 4, cy - 7, cx - 7, cy + 4);
            Arc(dc, cx - 7, cy - 7, cx + 7, cy + 7, cx - 4, cy + 7, cx + 7, cy - 4);
            line(3, -7, 7, -3);
            line(3, -7, 7, -7);
            line(-3, 7, -7, 3);
            line(-3, 7, -7, 7);
            break;
        case IconKind::Points:   // 散点
            Ellipse(dc, cx - 7, cy - 6, cx - 1, cy + 0);
            Ellipse(dc, cx + 0, cy - 3, cx + 6, cy + 3);
            Ellipse(dc, cx - 5, cy + 2, cx + 1, cy + 8);
            line(-2, -8, -2, -6);
            line(-6, -7, 2, -7);
            break;
        case IconKind::None:
        default:
            break;
        }
        SelectObject(dc, oldP);
        SelectObject(dc, oldB);
        DeleteObject(pen);
        DeleteObject(br);
    }
}

// ---------------------------------------------------------------------
// PNG 图标资源解码(WIC): 从 RCDATA 资源解码为 32 位预乘 Alpha 位图
// 失败返回 nullptr(调用方回退到 GDI 线稿图标)
// ---------------------------------------------------------------------
namespace
{
    // PNG 位图缓存(进程生命周期, 首次解码后复用)
    struct PngCacheEntry { int id = 0; HBITMAP bmp = nullptr; int w = 0, h = 0; };
    PngCacheEntry s_pngCache[8];

    HBITMAP loadPngRes(int resId, int& outW, int& outH)
    {
        outW = 0;
        outH = 0;
        for (PngCacheEntry& e : s_pngCache)
        {
            if (e.id == resId)
            {
                outW = e.w;
                outH = e.h;
                return e.bmp;
            }
        }
        HRSRC hr = FindResourceW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resId),
                                 RT_RCDATA);
        if (!hr) return nullptr;
        HGLOBAL hg = LoadResource(GetModuleHandleW(nullptr), hr);
        if (!hg) return nullptr;
        void* pb = LockResource(hg);
        DWORD cb = SizeofResource(GetModuleHandleW(nullptr), hr);
        if (!pb || cb == 0) return nullptr;

        static IWICImagingFactory* factory = nullptr;
        if (!factory)
        {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory));
        }
        if (!factory) return nullptr;

        IStream* stream = SHCreateMemStream((const BYTE*)pb, cb);
        if (!stream) return nullptr;

        IWICBitmapDecoder* decoder = nullptr;
        HRESULT hr2 = factory->CreateDecoderFromStream(stream, nullptr,
                                                       WICDecodeMetadataCacheOnLoad, &decoder);
        stream->Release();
        if (FAILED(hr2) || !decoder) return nullptr;

        IWICBitmapFrameDecode* frame = nullptr;
        hr2 = decoder->GetFrame(0, &frame);
        decoder->Release();
        if (FAILED(hr2) || !frame) return nullptr;

        IWICFormatConverter* conv = nullptr;
        hr2 = factory->CreateFormatConverter(&conv);
        if (SUCCEEDED(hr2) && conv)
        {
            hr2 = conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                   WICBitmapDitherTypeNone, nullptr, 0,
                                   WICBitmapPaletteTypeCustom);
        }
        frame->Release();
        if (FAILED(hr2) || !conv) return nullptr;

        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = (LONG)w;
        bi.bmiHeader.biHeight = -(LONG)h;   // 自顶向下
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp)
        {
            conv->Release();
            return nullptr;
        }
        hr2 = conv->CopyPixels(nullptr, w * 4, w * 4 * h, (BYTE*)bits);
        conv->Release();
        if (FAILED(hr2))
        {
            DeleteObject(bmp);
            return nullptr;
        }
        outW = (int)w;
        outH = (int)h;
        for (PngCacheEntry& e : s_pngCache)
        {
            if (e.id == 0)
            {
                e.id = resId;
                e.bmp = bmp;
                e.w = outW;
                e.h = outH;
                break;
            }
        }
        return bmp;
    }

    // 图标种类 → PNG 资源 ID(无资源的返回 0)
    int pngResFor(IconKind kind)
    {
        switch (kind)
        {
        case IconKind::New:     return IDP_NEW;
        case IconKind::Open:    return IDP_OPEN;
        case IconKind::Save:    return IDP_SAVEPROJ;
        case IconKind::Compute: return IDP_COMPUTE;
        case IconKind::Result:  return IDP_RESULT;
        case IconKind::Csv:     return IDP_CSV;
        case IconKind::Xlsx:    return IDP_XLSX;
        default: return 0;
        }
    }
}

// 功能区大按钮: 上部图标区(优先 PNG 图标资源, 缺省回退 GDI 线稿) + 下部文字
void drawRibbonButton(HWND, const DRAWITEMSTRUCT* dis, IconKind icon, bool primary)
{
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    HWND btn = dis->hwndItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool hot = (GetPropW(btn, L"ep4mpHot") != nullptr) && !disabled;

    int oldBk = SetBkMode(dc, TRANSPARENT);
    HFONT fnt = (HFONT)SendMessageW(btn, WM_GETFONT, 0, 0);
    HFONT oldFont = fnt ? (HFONT)SelectObject(dc, fnt) : nullptr;

    COLORREF bg, fg;
    if (primary)
    {
        bg = pressed ? cAccentDown() : (hot ? cAccentHot() : cAccent());
        if (disabled) bg = RGB(190, 202, 224);
        fg = RGB(255, 255, 255);
    }
    else
    {
        bg = cWhite();
        if (pressed) bg = cDownBg();
        else if (hot) bg = cHoverBg();
        if (disabled) { bg = RGB(247, 248, 250); fg = cTextDis(); }
        else fg = cText();
    }
    fillRoundRect(dc, rc, 7, bg);

    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int iconCy = rc.top + (h - 22) / 2 - 2;
    int textTop = rc.top + h - 24;
    RECT tr = { rc.left + 2, textTop, rc.right - 2, rc.bottom - 2 };
    SetTextColor(dc, fg);

    // 优先绘制 PNG 图标资源(AlphaBlend), 缺省回退 GDI 线稿图标
    // 主按钮(强调色实底)先画白色小圆片衬底, 保证深色 PNG 图标可读
    int pngRes = pngResFor(icon);
    int iw = 0, ih = 0;
    HBITMAP png = pngRes ? loadPngRes(pngRes, iw, ih) : nullptr;
    int size = (h - 26 >= 30) ? 26 : 22;   // 图标显示尺寸
    int dx = (rc.left + rc.right) / 2 - size / 2;
    int dy = iconCy - size / 2;
    if (primary)
    {
        RECT chip = { dx - 2, dy - 2, dx + size + 2, dy + size + 2 };
        fillRoundRect(dc, chip, 5, RGB(255, 255, 255));
    }
    if (png && iw > 0 && ih > 0)
    {
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, png);
        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(dc, dx, dy, size, size, mem, 0, 0, iw, ih, bf);
        SelectObject(mem, old);
        DeleteDC(mem);
        // 位图由 s_pngCache 持有(进程生命周期), 不在此删除
    }
    else
    {
        drawIcon(dc, icon, (rc.left + rc.right) / 2, iconCy, fg);
    }

    wchar_t txt[128] = { 0 };
    GetWindowTextW(btn, txt, 128);
    DrawTextW(dc, txt, (int)wcslen(txt), &tr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    if (oldFont) SelectObject(dc, oldFont);
    SetBkMode(dc, oldBk);
}

// CAD 状态栏面板: 扁平小块 + 右侧细分隔线 + 悬停/按下高亮
void drawStatusPanel(HWND, const DRAWITEMSTRUCT* dis)
{
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    HWND btn = dis->hwndItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hot = (GetPropW(btn, L"ep4mpHot") != nullptr);

    COLORREF bg = cWhite();
    if (pressed) bg = cDownBg();
    else if (hot) bg = RGB(238, 241, 246);

    HBRUSH bgb = CreateSolidBrush(bg);
    FillRect(dc, &rc, bgb);
    DeleteObject(bgb);

    // 右侧细分隔线
    HPEN sp = CreatePen(PS_SOLID, 1, cLine());
    HGDIOBJ oldP = SelectObject(dc, sp);
    MoveToEx(dc, rc.right - 1, rc.top + 5, nullptr);
    LineTo(dc, rc.right - 1, rc.bottom - 5);
    SelectObject(dc, oldP);
    DeleteObject(sp);

    int oldBk = SetBkMode(dc, TRANSPARENT);
    HFONT fnt = (HFONT)SendMessageW(btn, WM_GETFONT, 0, 0);
    HFONT oldFont = fnt ? (HFONT)SelectObject(dc, fnt) : nullptr;
    SetTextColor(dc, cText());
    RECT tr = { rc.left + 10, rc.top, rc.right - 6, rc.bottom };
    wchar_t txt[128] = { 0 };
    GetWindowTextW(btn, txt, 128);
    DrawTextW(dc, txt, (int)wcslen(txt), &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (oldFont) SelectObject(dc, oldFont);
    SetBkMode(dc, oldBk);
}

// ---------------------------------------------------------------------
// 表单共用底色处理
// ---------------------------------------------------------------------
LRESULT onFormCtlColor(UINT msg, WPARAM wp, LPARAM lp)
{
    static HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
    HDC dc = (HDC)wp;
    HWND ctl = (HWND)lp;
    bool en = !ctl || IsWindowEnabled(ctl);
    switch (msg)
    {
    case WM_CTLCOLORDLG:
        SetBkColor(dc, cWhite());
        return (LRESULT)white;
    case WM_CTLCOLORSTATIC:
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, en ? cText() : cTextDis());
        SetBkColor(dc, cWhite());
        return (LRESULT)white;
    case WM_CTLCOLORBTN:
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, en ? cText() : cTextDis());
        SetBkColor(dc, cWhite());
        return (LRESULT)white;
    case WM_CTLCOLOREDIT:
        SetBkColor(dc, cWhite());
        SetTextColor(dc, en ? cText() : cTextDis());
        return (LRESULT)white;
    case WM_CTLCOLORLISTBOX:
        SetBkColor(dc, cWhite());
        SetTextColor(dc, cText());
        return (LRESULT)white;
    }
    return 0;
}

// ---------------------------------------------------------------------
// 表单背景(Win11 对话框: 纯白底)
// ---------------------------------------------------------------------
void paintFormBackdrop(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
    FillRect(dc, &rc, white);
    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------------------
// 主窗口背景(中性浅灰底 + 白色菜单/工具栏带 + 缓冲区带 + 命令栏带 + 状态栏带)
// ---------------------------------------------------------------------
void paintMainBackdrop(HWND hwnd, int menuH, int toolbarH,
                       int bufferTop, int bufferH, int cmdTop, int cmdH,
                       int statusH, const int* seps, int sepCount)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;

    // 整体中性浅灰底
    HBRUSH bg = CreateSolidBrush(cBg());
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
    HBRUSH line = CreateSolidBrush(cLine());
    auto band = [&](int top, int h)
    {
        RECT r = { 0, top, W, top + h };
        FillRect(dc, &r, white);
    };
    auto hair = [&](int y)
    {
        RECT r = { 0, y, W, y + 1 };
        FillRect(dc, &r, line);
    };

    // 顶部(菜单 + 功能区工具栏)白色带, 底部细线
    band(0, menuH + toolbarH);
    hair(menuH + toolbarH - 1);

    // 底部缓冲区带: 白色 + 顶部细线
    band(bufferTop, bufferH);
    hair(bufferTop);

    // 命令栏带: 白色 + 上下细线
    band(cmdTop, cmdH);
    hair(cmdTop);
    hair(cmdTop + cmdH - 1);

    // 状态栏带: 白色 + 顶部细线
    band(H - statusH, statusH);
    hair(H - statusH);
    DeleteObject(line);

    // 功能区按钮组之间的细分隔线
    if (seps && sepCount > 0)
    {
        HPEN sp = CreatePen(PS_SOLID, 1, cLine());
        HGDIOBJ old = SelectObject(dc, sp);
        for (int i = 0; i < sepCount; i++)
        {
            MoveToEx(dc, seps[i], menuH + 8, nullptr);
            LineTo(dc, seps[i], menuH + toolbarH - 8);
        }
        SelectObject(dc, old);
        DeleteObject(sp);
    }

    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------------------
// Win11 圆角窗口(动态加载 dwmapi, 老系统安全忽略)
// ---------------------------------------------------------------------
void applyWin11Corners(HWND hwnd)
{
    if (!hwnd) return;
    typedef LONG(WINAPI * FnGetWindowAttribute)(HWND, DWORD, PVOID, DWORD);
    typedef LONG(WINAPI * FnSetWindowAttribute)(HWND, DWORD, PVOID, DWORD);
    static FnSetWindowAttribute pSet = nullptr;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        HMODULE dm = LoadLibraryW(L"dwmapi.dll");
        if (dm)
        {
            pSet = (FnSetWindowAttribute)GetProcAddress(dm, "DwmSetWindowAttribute");
        }
    }
    if (!pSet) return;
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    int pref = 2;
    pSet(hwnd, 33, &pref, sizeof(pref));
}
