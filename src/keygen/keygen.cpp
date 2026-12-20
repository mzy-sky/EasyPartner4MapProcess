// =====================================================================
// keygen.cpp —— EP4MP 密钥生成器(一次性使用)
//  - 输入目标机器码 → 生成授权密钥 → 复制到剪贴板;
//  - 复制后立即: 记录机器码(用户数据目录 密钥记录.txt)并自行销毁本程序,
//    除非重新下载, 否则无法二次使用;
//  - 已生成过的机器码再次生成时给出确认提醒。
// =====================================================================
#include <windows.h>
#include <cwchar>
#include <string>
#include <vector>
#include "license.h"
#include "util.h"
#include "theme.h"

namespace
{
    constexpr int IDK_MC = 8301;      // 机器码输入
    constexpr int IDK_KEY = 8302;     // 密钥输出(只读)
    constexpr int IDK_GEN = 8303;     // 生成密钥
    constexpr int IDK_COPY = 8304;    // 复制密钥并退出(自毁)
    constexpr int IDK_EXIT = 8305;    // 退出

    HWND g_hwnd = nullptr;
    HWND g_mcEdit = nullptr;
    HWND g_keyEdit = nullptr;
    HWND g_genBtn = nullptr;
    HWND g_copyBtn = nullptr;
    HFONT g_font = nullptr;
    std::wstring g_key;

    HFONT keygenFont()
    {
        return CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    }

    // 机器码记录文件
    std::wstring recordPath()
    {
        std::wstring ad = appDataDir();
        if (!ad.empty()) return ad + L"密钥记录.txt";
        return exeDir() + L"密钥记录.txt";
    }

    // 记录文件是否已包含该机器码
    bool recordContains(const std::wstring& mc)
    {
        std::wstring p = recordPath();
        HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD size = GetFileSize(h, nullptr);
        if (size == INVALID_FILE_SIZE || size > 8u * 1024u * 1024u)
        {
            CloseHandle(h);
            return false;
        }
        std::string bytes(size, '\0');
        DWORD got = 0;
        BOOL ok = ReadFile(h, &bytes[0], size, &got, nullptr);
        CloseHandle(h);
        if (!ok) return false;
        bytes.resize(got);
        int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
        std::wstring text((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), &text[0], len);
        return text.find(mc) != std::wstring::npos;
    }

    void appendRecord(const std::wstring& mc, const std::wstring& key)
    {
        std::wstring text;
        {
            std::wstring p = recordPath();
            HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE)
            {
                DWORD size = GetFileSize(h, nullptr);
                if (size != INVALID_FILE_SIZE && size <= 8u * 1024u * 1024u)
                {
                    std::string bytes(size, '\0');
                    DWORD got = 0;
                    if (ReadFile(h, &bytes[0], size, &got, nullptr))
                    {
                        bytes.resize(got);
                        int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(),
                                                      (int)bytes.size(), nullptr, 0);
                        text.resize((size_t)len);
                        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(),
                                            &text[0], len);
                        if (!text.empty() && text[0] == 0xFEFF) text.erase(0, 1);
                    }
                }
                CloseHandle(h);
            }
        }
        text += nowString() + L"  机器码=" + mc + L"  密钥=" + key + L"\r\n";
        writeUtf8File(recordPath(), text);
    }

    // 自行销毁: 写临时批处理循环删除自身(运行中的 exe 无法直接删除),
    // 待本进程退出后由批处理完成删除并自清理
    void selfDestruct()
    {
        wchar_t exe[MAX_PATH] = { 0 };
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        wchar_t tmp[MAX_PATH] = { 0 };
        GetTempPathW(MAX_PATH, tmp);
        std::wstring bat = std::wstring(tmp) + L"ep4mp_kg_del.bat";
        std::string content = "@echo off\r\n"
                              ":retry\r\n"
                              "del /f /q \"" + wstringToUtf8(exe) + "\" >nul 2>&1\r\n"
                              "if exist \"" + wstringToUtf8(exe) + "\" goto retry\r\n"
                              "(goto) 2>nul & del \"%~f0\"\r\n";
        HANDLE h = CreateFileW(bat.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            WriteFile(h, content.data(), (DWORD)content.size(), &written, nullptr);
            CloseHandle(h);
            std::wstring cmd = L"/c \"" + bat + L"\"";
            STARTUPINFOW si = { sizeof(si) };
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi = {};
            CreateProcessW(L"cmd.exe", &cmd[0], nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW, nullptr, tmp, &si, &pi);
            if (pi.hThread) CloseHandle(pi.hThread);
            if (pi.hProcess) CloseHandle(pi.hProcess);
        }
        ExitProcess(0);
    }

    std::wstring editText(HWND h)
    {
        wchar_t buf[512] = { 0 };
        GetWindowTextW(h, buf, 512);
        return trim(buf);
    }

    // 机器码归一化并校验(16 位十六进制)
    std::wstring normalizeMc(const std::wstring& s)
    {
        std::wstring o;
        for (wchar_t ch : s)
        {
            if (ch == L'-' || ch == L' ' || ch == L'\t') continue;
            o += (wchar_t)towupper(ch);
        }
        return o;
    }

    bool validMc(const std::wstring& mc)
    {
        if (mc.size() != 16) return false;
        for (wchar_t ch : mc)
        {
            if (!((ch >= L'0' && ch <= L'9') || (ch >= L'A' && ch <= L'F')))
                return false;
        }
        return true;
    }

    void onGenerate()
    {
        std::wstring mc = normalizeMc(editText(g_mcEdit));
        if (!validMc(mc))
        {
            MessageBoxW(g_hwnd, L"机器码无效: 应为 16 位十六进制字符(形如 XXXX-XXXX-XXXX-XXXX)。",
                        L"密钥生成器", MB_OK | MB_ICONWARNING);
            return;
        }
        if (recordContains(mc))
        {
            if (MessageBoxW(g_hwnd, L"该机器码此前已生成过密钥, 确定要再次生成吗?",
                            L"密钥生成器", MB_YESNO | MB_ICONQUESTION) != IDYES)
                return;
        }
        g_key = makeKey(mc);
        SetWindowTextW(g_keyEdit, g_key.c_str());
        EnableWindow(g_copyBtn, TRUE);
        SetFocus(g_copyBtn);
    }

    void onCopyAndExit()
    {
        if (g_key.empty()) return;
        // 复制到剪贴板
        if (OpenClipboard(g_hwnd))
        {
            EmptyClipboard();
            size_t bytes = (g_key.size() + 1) * sizeof(wchar_t);
            HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (hg)
            {
                void* p = GlobalLock(hg);
                memcpy(p, g_key.c_str(), bytes);
                GlobalUnlock(hg);
                SetClipboardData(CF_UNICODETEXT, hg);
            }
            CloseClipboard();
        }
        // 记录机器码
        std::wstring mc = normalizeMc(editText(g_mcEdit));
        appendRecord(mc, g_key);
        MessageBoxW(g_hwnd,
                    L"密钥已复制到剪贴板。\r\n\r\n"
                    L"本密钥生成器为一次性使用, 现已记录机器码并即将自行销毁;"
                    L"如为其它机器生成密钥, 请重新下载。",
                    L"密钥生成器", MB_OK | MB_ICONINFORMATION);
        selfDestruct();
    }

    LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_CREATE:
        {
            g_font = keygenFont();
            auto label = [&](const wchar_t* text, int x, int y, int w)
            {
                HWND lb = CreateWindowExW(0, L"STATIC", text,
                                          WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                          x, y, w, 22, hwnd, nullptr,
                                          GetModuleHandleW(nullptr), nullptr);
                SendMessageW(lb, WM_SETFONT, (WPARAM)g_font, TRUE);
            };
            auto mkBtn = [&](const wchar_t* text, int x, int y, int w, int id)
            {
                HWND b = CreateWindowExW(0, L"BUTTON", text,
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                         x, y, w, 34, hwnd, (HMENU)(INT_PTR)id,
                                         GetModuleHandleW(nullptr), nullptr);
                SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
                return b;
            };
            int y = 18;
            label(L"目标机器码(从 EP4MP 激活窗口复制):", 16, y + 6, 400);
            g_mcEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                       16, y + 32, 470, 30, hwnd, (HMENU)(INT_PTR)IDK_MC,
                                       GetModuleHandleW(nullptr), nullptr);
            SendMessageW(g_mcEdit, WM_SETFONT, (WPARAM)g_font, TRUE);
            g_genBtn = mkBtn(L"生成密钥", 500, y + 30, 110, IDK_GEN);
            y += 80;
            label(L"授权密钥(生成后点击【复制密钥并退出】):", 16, y + 6, 460);
            g_keyEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                        ES_AUTOHSCROLL | ES_READONLY,
                                        16, y + 32, 594, 30, hwnd, (HMENU)(INT_PTR)IDK_KEY,
                                        GetModuleHandleW(nullptr), nullptr);
            SendMessageW(g_keyEdit, WM_SETFONT, (WPARAM)g_font, TRUE);
            y += 80;
            label(L"说明: 本软件为一次性使用 — 复制密钥后立即自行销毁并记录机器码,", 16, y + 4, 580);
            label(L"除非重新下载否则无法再次使用; 重复机器码生成时会给出提醒。", 16, y + 28, 580);
            y += 52;
            g_copyBtn = mkBtn(L"复制密钥并退出", 330, y + 16, 160, IDK_COPY);
            mkBtn(L"退出", 510, y + 16, 100, IDK_EXIT);
            EnableWindow(g_copyBtn, FALSE);
            SetFocus(g_mcEdit);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp))
            {
            case IDK_GEN:    onGenerate(); break;
            case IDK_COPY:   onCopyAndExit(); break;
            case IDK_EXIT:   PostQuitMessage(0); return 0;
            }
            return 0;
        case WM_ERASEBKGND:
        {
            HDC dc = (HDC)wp;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH);
            FillRect(dc, &rc, white);
            return 1;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            return (LRESULT)GetStockObject(WHITE_BRUSH);
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow)
{
    SetProcessDPIAware();
    // 防逆向(与主程序同等级别)
    if (debuggerDetected())
    {
        MessageBoxW(nullptr, L"检测到调试环境, 程序已退出。", L"密钥生成器",
                    MB_OK | MB_ICONERROR);
        return 9;
    }
    if (!integrityOk())
    {
        MessageBoxW(nullptr, L"程序文件完整性校验失败(可能被篡改)。", L"密钥生成器",
                    MB_OK | MB_ICONERROR);
        return 8;
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = appIcon();
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"EP4MPKeyGen";
    if (!RegisterClassW(&wc)) return 1;

    const int W = 640, H = 360;
    g_hwnd = CreateWindowExW(0, L"EP4MPKeyGen", L"EP4MP 密钥生成器(一次性使用)",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, W, H,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return 1;
    {
        int x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
        int y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;
        SetWindowPos(g_hwnd, nullptr, x, y, W, H, SWP_NOZORDER);
    }
    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
