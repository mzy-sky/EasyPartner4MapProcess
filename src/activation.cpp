// =====================================================================
// activation.cpp —— 正版激活对话框实现
// =====================================================================
#include "activation.h"
#include "license.h"
#include "theme.h"
#include "util.h"
#include <cwchar>

namespace
{
    constexpr UINT WM_FORM_DONE = WM_APP + 50;
    constexpr int IDA_MC = 8201;      // 机器码显示
    constexpr int IDA_KEY = 8202;     // 密钥输入
    constexpr int IDA_COPY = 8203;    // 复制机器码
    constexpr int IDA_OK = 8204;      // 验证
    constexpr int IDA_EXIT = 8205;    // 退出
}

bool ActivationDialog::s_registered = false;

LRESULT CALLBACK ActivationDialog::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ActivationDialog* d = (ActivationDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        d = (ActivationDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (d) d->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (d) d->onCommand(wp);
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, LOWORD(wp) == IDA_OK);
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        if (d) d->closeWith(false);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ActivationDialog::onCreate(HWND hwnd)
{
    m_font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    auto label = [&](const wchar_t* text, int x, int y, int w)
    {
        HWND lb = CreateWindowExW(0, L"STATIC", text,
                                  WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                  x, y, w, 22, hwnd, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(lb, WM_SETFONT, (WPARAM)m_font, TRUE);
    };
    auto mkBtn = [&](const wchar_t* text, int x, int y, int id, bool primary)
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
                                 x, y, sz.cx + 36, 34, hwnd, (HMENU)(INT_PTR)id,
                                 GetModuleHandleW(nullptr), nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)m_font, TRUE);
        installButtonHover(b);
        (void)primary;
        return b;
    };

    int y = 20;
    label(L"机器码(发送给授权方生成密钥):", 16, y + 6, 330);
    m_mcEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", machineCode().c_str(),
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_READONLY,
                               16, y + 32, 430, 30, hwnd, (HMENU)(INT_PTR)IDA_MC,
                               GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_mcEdit, WM_SETFONT, (WPARAM)m_font, TRUE);
    mkBtn(L"复制", 460, y + 30, IDA_COPY, false);
    y += 78;

    label(L"授权密钥:", 16, y + 6, 330);
    m_keyEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                16, y + 32, 504, 30, hwnd, (HMENU)(INT_PTR)IDA_KEY,
                                GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_keyEdit, WM_SETFONT, (WPARAM)m_font, TRUE);
    y += 78;

    label(L"使用 EP4MP 密钥生成器按本机机器码生成密钥, 粘贴后点击【验证】激活。", 16, y + 6, 520);

    mkBtn(L"退出", 300, y + 48, IDA_EXIT, false);
    mkBtn(L"验证", 420, y + 48, IDA_OK, true);

    SetFocus(m_keyEdit);
}

void ActivationDialog::onCommand(WPARAM wp)
{
    switch (LOWORD(wp))
    {
    case IDA_COPY:
        copyMachineCode();
        break;
    case IDA_OK:
        tryActivate();
        break;
    case IDA_EXIT:
        closeWith(false);
        break;
    }
}

void ActivationDialog::copyMachineCode()
{
    if (!OpenClipboard(m_hwnd)) return;
    EmptyClipboard();
    std::wstring mc = machineCode();
    size_t bytes = (mc.size() + 1) * sizeof(wchar_t);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hg)
    {
        void* p = GlobalLock(hg);
        memcpy(p, mc.c_str(), bytes);
        GlobalUnlock(hg);
        SetClipboardData(CF_UNICODETEXT, hg);
    }
    CloseClipboard();
    SetWindowTextW(m_mcEdit, mc.c_str());
}

bool ActivationDialog::tryActivate()
{
    wchar_t buf[512] = { 0 };
    GetWindowTextW(m_keyEdit, buf, 512);
    std::wstring key = trim(buf);
    if (key.empty())
    {
        MessageBoxW(m_hwnd, L"请先输入授权密钥。", L"EP4MP 正版验证",
                    MB_OK | MB_ICONWARNING);
        return false;
    }
    if (!verifyKey(machineCode(), key))
    {
        MessageBoxW(m_hwnd, L"密钥无效, 请核对机器码与密钥是否一致。", L"EP4MP 正版验证",
                    MB_OK | MB_ICONERROR);
        return false;
    }
    saveLicense(key);
    MessageBoxW(m_hwnd, L"激活成功! 感谢使用 EP4MP。", L"EP4MP 正版验证",
                MB_OK | MB_ICONINFORMATION);
    closeWith(true);
    return true;
}

void ActivationDialog::closeWith(bool ok)
{
    m_ok = ok;
    PostMessageW(m_hwnd, WM_FORM_DONE, 0, 0);
}

bool ActivationDialog::showModal(HWND owner)
{
    if (!s_registered)
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = ActivationDialog::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = appIcon();
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"ActivationDlg";
        if (!RegisterClassW(&wc)) return false;
        s_registered = true;
    }
    const int W = 560, H = 320;
    m_hwnd = CreateWindowExW(0, L"ActivationDlg", L"EP4MP 正版验证",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    {
        RECT orc = { 0, 0, 0, 0 };
        if (owner) GetWindowRect(owner, &orc);
        int x = orc.left + ((orc.right - orc.left) - W) / 2;
        int y = orc.top + ((orc.bottom - orc.top) - H) / 2;
        if (x < 0 || y < 0)
        {
            x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
            y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;
        }
        SetWindowPos(m_hwnd, nullptr, x, y, W, H, SWP_NOZORDER);
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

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
    if (owner) EnableWindow(owner, TRUE);
    return m_ok;
}
