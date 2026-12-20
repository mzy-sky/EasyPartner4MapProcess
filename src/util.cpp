// =====================================================================
// util.cpp —— 通用工具函数实现
// =====================================================================
#include "util.h"
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <fstream>

// ---------------------------------------------------------------------
// 获取当前可执行文件所在目录(末尾带反斜杠)
// ---------------------------------------------------------------------
std::wstring exeDir()
{
    wchar_t buf[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf;
    size_t pos = p.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"" : p.substr(0, pos + 1);
}

// ---------------------------------------------------------------------
// 调试输出目录: 环境变量 EP4MP_DEBUG_DIR 优先, 否则回退可执行文件目录
// ---------------------------------------------------------------------
std::wstring debugDir()
{
    wchar_t buf[MAX_PATH] = { 0 };
    DWORD n = GetEnvironmentVariableW(L"EP4MP_DEBUG_DIR", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
    {
        std::wstring d = buf;
        if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
        return d;
    }
    return exeDir();
}

// ---------------------------------------------------------------------
// 获取用户数据目录(%LOCALAPPDATA%\EP4MP\), 自动创建
// ---------------------------------------------------------------------
std::wstring appDataDir()
{
    wchar_t buf[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH) == 0)
    {
        // 无 LOCALAPPDATA 时退回 APPDATA
        if (GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH) == 0)
            return L"";
    }
    std::wstring dir = buf;
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    dir += L"EP4MP\\";
    // 自动创建目录(两级, 逐级创建保证成功)
    std::wstring acc;
    for (wchar_t c : dir)
    {
        acc += c;
        if (c == L'\\' && acc.size() > 3)
            CreateDirectoryW(acc.c_str(), nullptr);
    }
    // 若创建失败, 返回空串由调用方回退
    DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY))
        return L"";
    return dir;
}

// ---------------------------------------------------------------------
// 结果保存目录(设置持久化在 EP4MP.ini; 未设置时用默认结果目录并自动创建)
// ---------------------------------------------------------------------
std::wstring resultsDir()
{
    std::wstring ad = appDataDir();
    if (ad.empty()) return L"";
    std::wstring iniPath = ad + L"EP4MP.ini";
    wchar_t buf[MAX_PATH * 2] = { 0 };
    GetPrivateProfileStringW(L"结果", L"目录", L"", buf, MAX_PATH * 2, iniPath.c_str());
    std::wstring dir = buf;
    if (dir.empty())
        dir = ad + L"结果\\";
    else if (dir.back() != L'\\')
        dir += L'\\';
    // 逐级创建目录
    std::wstring acc;
    for (wchar_t c : dir)
    {
        acc += c;
        if (c == L'\\' && acc.size() > 3)
            CreateDirectoryW(acc.c_str(), nullptr);
    }
    DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY))
        return L"";
    return dir;
}

void setResultsDir(const std::wstring& dir)
{
    std::wstring ad = appDataDir();
    if (ad.empty()) return;
    WritePrivateProfileStringW(L"结果", L"目录", dir.c_str(), (ad + L"EP4MP.ini").c_str());
}

// ---------------------------------------------------------------------
// 宽字符串 -> UTF-8 字节串
// ---------------------------------------------------------------------
std::string wstringToUtf8(const std::wstring& s)
{
    if (s.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], len, nullptr, nullptr);
    return out;
}

// ---------------------------------------------------------------------
// 以 UTF-8(带 BOM) 写出文本文件, 失败返回 false
// ---------------------------------------------------------------------
bool writeUtf8File(const std::wstring& path, const std::wstring& content)
{
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const char bom[3] = { (char)0xEF, (char)0xBB, (char)0xBF };   // UTF-8 BOM
    f.write(bom, 3);
    std::string u8 = wstringToUtf8(content);
    f.write(u8.data(), (std::streamsize)u8.size());
    f.close();
    return f.good();
}

// ---------------------------------------------------------------------
// 当前时间字符串
// ---------------------------------------------------------------------
std::wstring nowString(bool withMs)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[64];
    if (withMs)
        swprintf(buf, 64, L"%04d-%02d-%02d %02d:%02d:%02d.%03d",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    else
        swprintf(buf, 64, L"%04d-%02d-%02d %02d:%02d:%02d",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

// ---------------------------------------------------------------------
// 去除首尾空白
// ---------------------------------------------------------------------
std::wstring trim(const std::wstring& s)
{
    size_t b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    size_t e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

// ---------------------------------------------------------------------
// 固定小数位数格式化
// ---------------------------------------------------------------------
std::wstring fmtDouble(double v, int decimals)
{
    wchar_t buf[64];
    swprintf(buf, 64, L"%.*f", decimals, v);
    return buf;
}

// ---------------------------------------------------------------------
// 带符号固定小数(正数加 '+')
// ---------------------------------------------------------------------
std::wstring fmtSigned(double v, int decimals)
{
    wchar_t buf[64];
    swprintf(buf, 64, L"%+.*f", decimals, v);
    return buf;
}

// ---------------------------------------------------------------------
// 带符号整数(正数加 '+')
// ---------------------------------------------------------------------
std::wstring fmtSignedInt(long long v)
{
    return (v > 0 ? L"+" : L"") + std::to_wstring(v);
}

// ---------------------------------------------------------------------
// 整数转字符串
// ---------------------------------------------------------------------
std::wstring fmtInt(long long v)
{
    return std::to_wstring(v);
}

// ---------------------------------------------------------------------
// 右侧补空格对齐
// ---------------------------------------------------------------------
std::wstring padLeft(const std::wstring& s, size_t width)
{
    if (s.size() >= width) return s;
    return std::wstring(width - s.size(), L' ') + s;
}

// ---------------------------------------------------------------------
// 角度格式化: "ddd°mm′ss″", 取整秒
// ---------------------------------------------------------------------
std::wstring fmtDms(const Angle& a, int degWidth, bool withSign)
{
    int d = 0, m = 0, s = 0;
    a.dms(d, m, s);                       // 取整秒后的度/分/秒(绝对值)
    bool neg = a.deg() < 0;
    wchar_t buf[64];
    if (degWidth > 0)
        swprintf(buf, 64, L"%0*d°%02d′%02d″", degWidth, d, m, s);
    else
        swprintf(buf, 64, L"%d°%02d′%02d″", d, m, s);
    std::wstring r = buf;
    if (withSign && neg) r = L"-" + r;
    return r;
}
