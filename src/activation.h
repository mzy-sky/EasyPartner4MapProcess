#pragma once
// =====================================================================
// activation.h / activation.cpp —— 正版激活对话框
// 显示本机机器码, 输入授权密钥并验证; 验证通过后保存 license.key。
// =====================================================================
#include <windows.h>

class ActivationDialog
{
public:
    // 返回 true = 激活成功(许可证已保存)
    bool showModal(HWND owner);

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;

    void onCreate(HWND hwnd);
    void onCommand(WPARAM wp);
    void closeWith(bool ok);
    void copyMachineCode();
    bool tryActivate();

    HWND m_hwnd = nullptr;
    HWND m_mcEdit = nullptr;    // 机器码(只读)
    HWND m_keyEdit = nullptr;   // 密钥输入
    HFONT m_font = nullptr;
    bool m_ok = false;
};
