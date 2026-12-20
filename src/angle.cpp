// =====================================================================
// angle.cpp —— 角度类实现
// =====================================================================
#include "angle.h"
#include "util.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

// ---------------------------------------------------------------------
// 由度/分/秒构造: 任一为负则整体为负
// ---------------------------------------------------------------------
Angle::Angle(int d, int m, double s)
{
    double sign = (d < 0 || m < 0 || s < 0) ? -1.0 : 1.0;
    m_deg = sign * (std::fabs((double)d) + std::fabs((double)m) / 60.0 + std::fabs(s) / 3600.0);
}

// ---------------------------------------------------------------------
// 拆分为度/分/秒(秒四舍五入取整); d、m、s 均为绝对值(符号由调用方处理)
// ---------------------------------------------------------------------
void Angle::dms(int& d, int& m, int& s) const
{
    long long t = totalSecondsRounded();
    long long at = t < 0 ? -t : t;
    d = (int)(at / 3600);
    m = (int)((at % 3600) / 60);
    s = (int)(at % 60);
}

// ---------------------------------------------------------------------
// 总秒数(四舍五入到整秒)
// ---------------------------------------------------------------------
long long Angle::totalSecondsRounded() const
{
    return (long long)std::llround(m_deg * 3600.0);
}

// ---------------------------------------------------------------------
// 归一化
// ---------------------------------------------------------------------
Angle Angle::normalized() const
{
    double d = std::fmod(m_deg, 360.0);
    if (d < 0) d += 360.0;
    return Angle(d);
}

Angle Angle::signedNormalized() const
{
    double d = std::fmod(m_deg + 180.0, 360.0);
    if (d < 0) d += 360.0;
    return Angle(d - 180.0);
}

// ---------------------------------------------------------------------
// 输出
// ---------------------------------------------------------------------
std::wstring Angle::toDms() const
{
    int d = 0, m = 0, s = 0;
    dms(d, m, s);
    wchar_t buf[64];
    swprintf(buf, 64, L"%d°%02d′%02d″", d, m, s);
    return buf;
}

std::wstring Angle::toDmsAbs() const
{
    std::wstring r = toDms();
    return (m_deg < 0) ? (L"-" + r) : r;
}

std::wstring Angle::toDeg(int decimals) const
{
    return fmtDouble(m_deg, decimals);
}

// ---------------------------------------------------------------------
// 两角度取平均(处理跨 0°/360°)
// ---------------------------------------------------------------------
Angle meanOfTwoAngles(const Angle& a, const Angle& b)
{
    double d = b.deg() - a.deg();
    if (d > 180.0) d -= 360.0;
    if (d <= -180.0) d += 360.0;
    return Angle(a.deg() + d / 2.0).normalized();
}

// ---------------------------------------------------------------------
// 解析角度字符串
// ---------------------------------------------------------------------
bool Angle::parse(const std::wstring& in, Angle& out, std::wstring& err)
{
    std::wstring s = trim(in);
    if (s.empty())
    {
        err = L"角度为空";
        return false;
    }

    // ---- 格式一: 含度分秒符号, 如 "237°59′30″"、"-1°30′00″" ----
    if (s.find_first_of(L"°′″") != std::wstring::npos)
    {
        double sign = 1.0;
        size_t p = 0;
        if (s[p] == L'-') { sign = -1.0; p++; }
        else if (s[p] == L'+') { p++; }

        wchar_t* end = nullptr;
        double d = wcstod(s.c_str() + p, &end);
        double m = 0.0, sec = 0.0;
        if (end && *end == L'°')
        {
            wchar_t* e2 = nullptr;
            m = wcstod(end + 1, &e2);
            if (e2 && *e2 == L'′')
            {
                sec = wcstod(e2 + 1, &end);
                if (end && *end == L'″') end++;
                else if (end && *end != 0) { err = L"角度格式错误: " + s; return false; }
            }
            else if (e2 && *e2 != 0)
            {
                err = L"角度格式错误: " + s;
                return false;
            }
        }
        else if (end && *end != 0)
        {
            err = L"角度格式错误: " + s;
            return false;
        }
        if (m >= 60.0 || sec >= 60.0)
        {
            err = L"角度分/秒必须在 0~59 之间: " + s;
            return false;
        }
        out = Angle(sign * (d + m / 60.0 + sec / 3600.0));
        return true;
    }

    // ---- 格式二: 度.分秒 记法, 如 237.5930 = 237°59′30″ ----
    wchar_t* end = nullptr;
    double x = wcstod(s.c_str(), &end);
    if (end == nullptr || *end != 0)
    {
        err = L"角度格式错误: " + s;
        return false;
    }
    double sign = (x < 0) ? -1.0 : 1.0;
    double ax = std::fabs(x);
    double d = std::floor(ax);
    double frac = ax - d;
    double m = std::floor(frac * 100.0 + 1e-9);
    double sec = (frac * 100.0 - m) * 100.0;
    if (m >= 60.0 || sec >= 60.0)
    {
        err = L"角度格式错误(分/秒超出范围): " + s;
        return false;
    }
    out = Angle(sign * (d + m / 60.0 + sec / 3600.0));
    return true;
}
