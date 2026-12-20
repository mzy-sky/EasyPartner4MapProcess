// =====================================================================
// project_file.cpp —— 工程文件(.ecppfm)读写实现
// 格式说明(UTF-8 带 BOM, 纯文本, 逐行解析):
//   ECPPFM1                    文件标识与格式版本
//   POINTCOUNT n               导线点数
//   POINT i / END_POINT        导线点块
//     NAME 点名   TYPE 1|0(已知/待定)   X/Y/H 坐标高程
//     START_AZ d,m,s   END_AZ d,m,s    起/终边方位角(空=无)
//     AZ_REF x,y                       反算起始边终点坐标(空=无)
//     END_AZ_REF x,y                   反算终边起点坐标(空=无)
//     BACK_HR_L d,m,s  BACK_V_L ...    ①后视盘左 HR、V(空=无)
//     BACK_HR_R d,m,s  BACK_V_R ...    ④后视盘右 HR、V
//     BETA d,m,s                       直接水平角 β(空=无)
//     LEFT_ANGLE 1|0                   左角/右角
//   SEG i / END_SEG             测段块
//     HR_L d,m,s  V_L d,m,s            ②前视盘左 HR、V
//     HR_R d,m,s  V_R d,m,s            ③前视盘右 HR、V
//     SD s  HD s  VD s                 距离(空=无)
//   END
// 未知键忽略(前向兼容); 角度以"度,分,秒"保存(秒可为小数, 负号在度)。
// =====================================================================
#include "project_file.h"
#include "util.h"
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <sstream>

namespace
{
    // ---------- 角度序列化 ----------
    // 角度 -> "d,m,s"(负号在度上; 秒保留 10 位有效数字, 无损往返)
    std::wstring angleToStr(const Angle& a)
    {
        double total = a.deg() * 3600.0;
        bool neg = total < 0;
        double at = std::fabs(total);
        long long d = (long long)(at / 3600.0);
        long long m = (long long)((at - d * 3600.0) / 60.0);
        double s = at - d * 3600.0 - m * 60.0;
        // 秒值接近整数时归一化, 避免浮点残渣(如 30.000000000000114)
        double sr = std::floor(s + 0.5);
        if (std::fabs(s - sr) < 1e-9) s = sr;
        wchar_t buf[128];
        swprintf(buf, 128, L"%s%lld,%lld,%.17g", neg ? L"-" : L"", d, m, s);
        return buf;
    }

    // 数值 -> 字符串(%.17g 保证双精度无损往返)
    std::wstring numToStr(double v)
    {
        wchar_t buf[64];
        swprintf(buf, 64, L"%.17g", v);
        return buf;
    }

    // "d,m,s" -> 角度; 失败返回 false
    bool strToAngle(const std::wstring& s, Angle& out)
    {
        size_t c1 = s.find(L',');
        size_t c2 = (c1 == std::wstring::npos) ? std::wstring::npos : s.find(L',', c1 + 1);
        if (c1 == std::wstring::npos || c2 == std::wstring::npos) return false;
        std::wstring ds = trim(s.substr(0, c1));
        std::wstring ms = trim(s.substr(c1 + 1, c2 - c1 - 1));
        std::wstring ss = trim(s.substr(c2 + 1));
        const wchar_t* cs = ds.c_str();
        wchar_t* end = nullptr;
        double d = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        cs = ms.c_str();
        double m = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        cs = ss.c_str();
        double sec = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        bool neg = ds.find(L'-') != std::wstring::npos;
        double v = std::fabs(d) + std::fabs(m) / 60.0 + std::fabs(sec) / 3600.0;
        if (neg) v = -v;
        out = Angle(v);
        return true;
    }

    // ---------- 数值解析 ----------
    bool parseDouble(const std::wstring& s, double& out)
    {
        const wchar_t* cs = s.c_str();
        wchar_t* end = nullptr;
        double v = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        out = v;
        return true;
    }

    // UTF-8 字节 -> 宽字符串
    std::wstring utf8ToWide(const std::string& u8)
    {
        if (u8.empty()) return L"";
        // 跳过 BOM
        size_t off = 0;
        if (u8.size() >= 3 && (unsigned char)u8[0] == 0xEF &&
            (unsigned char)u8[1] == 0xBB && (unsigned char)u8[2] == 0xBF)
            off = 3;
        int len = MultiByteToWideChar(CP_UTF8, 0, u8.data() + off, (int)(u8.size() - off),
                                      nullptr, 0);
        std::wstring out((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, u8.data() + off, (int)(u8.size() - off),
                            &out[0], len);
        return out;
    }

    // 读取文本文件全部内容(二进制)
    bool readFileBytes(const std::wstring& path, std::string& out)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return true;
    }
}

// ---------------------------------------------------------------------
// 保存工程
// ---------------------------------------------------------------------
bool ProjectFile::save(const Traverse& tr, const std::wstring& path, std::wstring& err)
{
    int n = tr.n();
    if (n < 1)
    {
        err = L"导线为空, 请先新建导线";
        return false;
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f)
    {
        err = L"无法创建文件: " + path;
        return false;
    }
    // BOM
    const char bom[3] = { (char)0xEF, (char)0xBB, (char)0xBF };
    f.write(bom, 3);
    auto W = [&](const std::wstring& s)
    {
        std::string u8 = wstringToUtf8(s + L"\r\n");
        f.write(u8.data(), (std::streamsize)u8.size());
    };

    W(L"ECPPFM1");
    W(L"# EP4MP 附和导线近似平差 工程文件");
    W(L"TRAV_TYPE " + fmtInt(tr.travType()));
    W(L"POINTCOUNT " + fmtInt(n));
    W(L"STANDARD " + fmtInt(tr.standardIdx));
    W(L"ERROR_PCT " + fmtInt(tr.errorPct));
    for (int i = 0; i < n; i++)
    {
        const TraversePoint& p = tr.points()[i];
        W(L"POINT " + fmtInt(i));
        W(L"NAME " + p.name);
        W(L"TYPE " + std::wstring(p.known ? L"1" : L"0"));
        W(L"X " + numToStr(p.x));
        W(L"Y " + numToStr(p.y));
        W(L"H " + numToStr(p.h));
        W(p.hasStartAz ? L"START_AZ " + angleToStr(p.startAz) : L"START_AZ");
        W(p.hasEndAz ? L"END_AZ " + angleToStr(p.endAz) : L"END_AZ");
        W(p.hasAzRef ? L"AZ_REF " + numToStr(p.azRefX) + L"," + numToStr(p.azRefY) : L"AZ_REF");
        W(p.hasEndAzRef ? L"END_AZ_REF " + numToStr(p.endAzRefX) + L"," + numToStr(p.endAzRefY) : L"END_AZ_REF");
        W(p.back.faceL.hasHR ? L"BACK_HR_L " + angleToStr(p.back.faceL.HR) : L"BACK_HR_L");
        W(p.back.faceL.hasV ? L"BACK_V_L " + angleToStr(p.back.faceL.V) : L"BACK_V_L");
        W(p.back.faceR.hasHR ? L"BACK_HR_R " + angleToStr(p.back.faceR.HR) : L"BACK_HR_R");
        W(p.back.faceR.hasV ? L"BACK_V_R " + angleToStr(p.back.faceR.V) : L"BACK_V_R");
        W(p.back.hasVD ? L"BACK_VD " + numToStr(p.back.VD) : L"BACK_VD");
        W(p.back.hasBeta ? L"BETA " + angleToStr(p.back.beta) : L"BETA");
        W(L"LEFT_ANGLE " + std::wstring(p.leftAngle ? L"1" : L"0"));
        W(L"END_POINT");
    }
    for (int i = 0; i < tr.segs().size(); i++)
    {
        const Observation& o = tr.segs()[i];
        W(L"SEG " + fmtInt(i));
        W(o.faceL.hasHR ? L"HR_L " + angleToStr(o.faceL.HR) : L"HR_L");
        W(o.faceL.hasV ? L"V_L " + angleToStr(o.faceL.V) : L"V_L");
        W(o.faceR.hasHR ? L"HR_R " + angleToStr(o.faceR.HR) : L"HR_R");
        W(o.faceR.hasV ? L"V_R " + angleToStr(o.faceR.V) : L"V_R");
        W(o.hasSD ? L"SD " + numToStr(o.SD) : L"SD");
        W(o.hasHD ? L"HD " + numToStr(o.HD) : L"HD");
        W(o.hasVD ? L"VD " + numToStr(o.VD) : L"VD");
        W(L"END_SEG");
    }
    W(L"END");
    f.close();
    if (!f.good())
    {
        err = L"写入文件失败: " + path;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------
// 载入工程
// ---------------------------------------------------------------------
bool ProjectFile::load(Traverse& tr, const std::wstring& path, std::wstring& err)
{
    std::string bytes;
    if (!readFileBytes(path, bytes))
    {
        err = L"无法打开文件: " + path;
        return false;
    }
    std::wstring text = utf8ToWide(bytes);
    // 按行拆分
    std::vector<std::wstring> lines;
    {
        std::wstringstream ss(text);
        std::wstring line;
        while (std::getline(ss, line))
        {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            lines.push_back(line);
        }
    }

    auto errAt = [&](int ln, const std::wstring& msg) -> bool
    {
        err = L"第 " + fmtInt(ln) + L" 行: " + msg;
        return false;
    };

    int n = -1;
    int pendingType = 0;
    int curPoint = -1, curSeg = -1;
    bool seenMagic = false;
    Traverse tmp;

    for (size_t li = 0; li < lines.size(); li++)
    {
        std::wstring line = trim(lines[li]);
        if (line.empty() || line[0] == L'#') continue;
        // 拆分键值(空格或制表符)
        size_t sp = line.find_first_of(L" \t");
        std::wstring key = (sp == std::wstring::npos) ? line : line.substr(0, sp);
        std::wstring val = (sp == std::wstring::npos) ? L"" : trim(line.substr(sp + 1));
        int ln = (int)li + 1;

        if (key == L"ECPPFM1")
        {
            seenMagic = true;
            continue;
        }
        if (!seenMagic) return errAt(ln, L"不是有效的工程文件(缺少文件标识 ECPPFM1)");

        if (key == L"TRAV_TYPE")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 0 || d > 2) return errAt(ln, L"TRAV_TYPE 无效: " + val);
            pendingType = (int)d;
            continue;
        }
        if (key == L"POINTCOUNT")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 1 || d > 10000) return errAt(ln, L"导线点数无效: " + val);
            n = (int)d;
            tmp.setup(n, pendingType);
            continue;
        }
        if (key == L"STANDARD")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 0) return errAt(ln, L"STANDARD 无效: " + val);
            tmp.standardIdx = (int)d;
            continue;
        }
        if (key == L"ERROR_PCT")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 0 || d > 100) return errAt(ln, L"ERROR_PCT 无效: " + val);
            tmp.errorPct = (int)d;
            continue;
        }
        if (n < 0) return errAt(ln, L"缺少 POINTCOUNT");

        if (key == L"POINT")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 0 || d >= n) return errAt(ln, L"导线点序号无效: " + val);
            curPoint = (int)d;
            curSeg = -1;
            continue;
        }
        if (key == L"SEG")
        {
            double d = 0;
            if (!parseDouble(val, d) || d < 0 || d >= tmp.segs().size()) return errAt(ln, L"测段序号无效: " + val);
            curSeg = (int)d;
            curPoint = -1;
            continue;
        }
        if (key == L"END_POINT") { curPoint = -1; continue; }
        if (key == L"END_SEG") { curSeg = -1; continue; }
        if (key == L"END") break;

        if (curPoint >= 0)
        {
            TraversePoint& p = tmp.points()[curPoint];
            if (key == L"NAME") p.name = val;
            else if (key == L"TYPE") { double d = 0; if (!parseDouble(val, d)) return errAt(ln, L"TYPE 无效"); p.known = (d != 0); }
            else if (key == L"X") { if (!parseDouble(val, p.x)) return errAt(ln, L"X 无效"); }
            else if (key == L"Y") { if (!parseDouble(val, p.y)) return errAt(ln, L"Y 无效"); }
            else if (key == L"H") { if (!parseDouble(val, p.h)) return errAt(ln, L"H 无效"); }
            else if (key == L"START_AZ") { if (!val.empty()) { if (!strToAngle(val, p.startAz)) return errAt(ln, L"START_AZ 无效"); p.hasStartAz = true; } }
            else if (key == L"END_AZ") { if (!val.empty()) { if (!strToAngle(val, p.endAz)) return errAt(ln, L"END_AZ 无效"); p.hasEndAz = true; } }
            else if (key == L"AZ_REF")
            {
                if (!val.empty())
                {
                    size_t c = val.find(L',');
                    if (c == std::wstring::npos) return errAt(ln, L"AZ_REF 无效");
                    if (!parseDouble(trim(val.substr(0, c)), p.azRefX) ||
                        !parseDouble(trim(val.substr(c + 1)), p.azRefY))
                        return errAt(ln, L"AZ_REF 无效");
                    p.hasAzRef = true;
                }
            }
            else if (key == L"END_AZ_REF")
            {
                if (!val.empty())
                {
                    size_t c = val.find(L',');
                    if (c == std::wstring::npos) return errAt(ln, L"END_AZ_REF 无效");
                    if (!parseDouble(trim(val.substr(0, c)), p.endAzRefX) ||
                        !parseDouble(trim(val.substr(c + 1)), p.endAzRefY))
                        return errAt(ln, L"END_AZ_REF 无效");
                    p.hasEndAzRef = true;
                }
            }
            else if (key == L"BACK_HR_L") { if (!val.empty()) { if (!strToAngle(val, p.back.faceL.HR)) return errAt(ln, L"BACK_HR_L 无效"); p.back.faceL.hasHR = true; } }
            else if (key == L"BACK_V_L") { if (!val.empty()) { if (!strToAngle(val, p.back.faceL.V)) return errAt(ln, L"BACK_V_L 无效"); p.back.faceL.hasV = true; } }
            else if (key == L"BACK_HR_R") { if (!val.empty()) { if (!strToAngle(val, p.back.faceR.HR)) return errAt(ln, L"BACK_HR_R 无效"); p.back.faceR.hasHR = true; } }
            else if (key == L"BACK_V_R") { if (!val.empty()) { if (!strToAngle(val, p.back.faceR.V)) return errAt(ln, L"BACK_V_R 无效"); p.back.faceR.hasV = true; } }
            else if (key == L"BACK_VD") { if (!val.empty()) { if (!parseDouble(val, p.back.VD)) return errAt(ln, L"BACK_VD 无效"); p.back.hasVD = true; } }
            else if (key == L"BETA") { if (!val.empty()) { if (!strToAngle(val, p.back.beta)) return errAt(ln, L"BETA 无效"); p.back.hasBeta = true; } }
            else if (key == L"LEFT_ANGLE") { double d = 0; if (!parseDouble(val, d)) return errAt(ln, L"LEFT_ANGLE 无效"); p.leftAngle = (d != 0); }
            // 未知键: 忽略(前向兼容)
            continue;
        }
        if (curSeg >= 0)
        {
            Observation& o = tmp.segs()[curSeg];
            if (key == L"HR_L") { if (!val.empty()) { if (!strToAngle(val, o.faceL.HR)) return errAt(ln, L"HR_L 无效"); o.faceL.hasHR = true; } }
            else if (key == L"V_L") { if (!val.empty()) { if (!strToAngle(val, o.faceL.V)) return errAt(ln, L"V_L 无效"); o.faceL.hasV = true; } }
            else if (key == L"HR_R") { if (!val.empty()) { if (!strToAngle(val, o.faceR.HR)) return errAt(ln, L"HR_R 无效"); o.faceR.hasHR = true; } }
            else if (key == L"V_R") { if (!val.empty()) { if (!strToAngle(val, o.faceR.V)) return errAt(ln, L"V_R 无效"); o.faceR.hasV = true; } }
            else if (key == L"SD") { if (!val.empty()) { if (!parseDouble(val, o.SD)) return errAt(ln, L"SD 无效"); o.hasSD = true; } }
            else if (key == L"HD") { if (!val.empty()) { if (!parseDouble(val, o.HD)) return errAt(ln, L"HD 无效"); o.hasHD = true; } }
            else if (key == L"VD") { if (!val.empty()) { if (!parseDouble(val, o.VD)) return errAt(ln, L"VD 无效"); o.hasVD = true; } }
            continue;
        }
        // 块外未知键: 忽略
    }

    tr = std::move(tmp);
    return true;
}
