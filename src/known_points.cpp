// =====================================================================
// known_points.cpp —— 已知点库实现
// 文件格式(UTF-8 带 BOM, 每行一项):
//   点名,X,Y,H,备注
// 备注可省略; X/Y/H 必须为数值; 空行与 # 开头行忽略。
// =====================================================================
#include "known_points.h"
#include "util.h"
#include <windows.h>
#include <fstream>
#include <sstream>

namespace
{
    std::vector<KnownPoint> s_points;
    bool s_loaded = false;

    bool parseDoubleLocal(const std::wstring& s, double& out)
    {
        const wchar_t* cs = s.c_str();
        wchar_t* end = nullptr;
        double v = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        out = v;
        return true;
    }

    // 取一行中的第 idx 个逗号分隔字段
    bool fieldAt(const std::wstring& line, int idx, std::wstring& out)
    {
        size_t pos = 0;
        for (int i = 0; i <= idx; i++)
        {
            size_t c = line.find(L',', pos);
            if (i == idx)
            {
                out = trim(line.substr(pos, (c == std::wstring::npos) ? std::wstring::npos : c - pos));
                return !out.empty();
            }
            if (c == std::wstring::npos) return false;
            pos = c + 1;
        }
        return false;
    }
}

std::wstring KnownPointLib::filePath()
{
    std::wstring dir = appDataDir();
    if (dir.empty()) dir = exeDir();
    return dir + L"已知点库.txt";
}

bool KnownPointLib::ensureLoaded()
{
    if (s_loaded) return true;
    s_loaded = true;
    s_points.clear();
    std::wstring path = filePath();
    std::ifstream f(path, std::ios::binary);
    if (!f) return true;   // 文件不存在视为空库
    // 读取并跳过 BOM
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t off = 0;
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF &&
        (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF)
        off = 3;
    int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data() + off, (int)(bytes.size() - off), nullptr, 0);
    std::wstring text((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, bytes.data() + off, (int)(bytes.size() - off), &text[0], len);
    std::wstringstream ss(text);
    std::wstring line;
    while (std::getline(ss, line))
    {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        std::wstring t = trim(line);
        if (t.empty() || t[0] == L'#') continue;
        KnownPoint p;
        std::wstring xs, ys, hs, ns;
        if (!fieldAt(t, 0, p.name) || !fieldAt(t, 1, xs) ||
            !fieldAt(t, 2, ys) || !fieldAt(t, 3, hs))
            continue;   // 格式不符的行跳过
        if (!parseDoubleLocal(xs, p.x) || !parseDoubleLocal(ys, p.y) || !parseDoubleLocal(hs, p.h))
            continue;
        fieldAt(t, 4, ns);   // 备注可缺省
        p.note = ns;
        s_points.push_back(p);
    }
    return true;
}

const std::vector<KnownPoint>& KnownPointLib::all()
{
    ensureLoaded();
    return s_points;
}

bool KnownPointLib::find(const std::wstring& name, KnownPoint& out)
{
    ensureLoaded();
    for (const KnownPoint& p : s_points)
    {
        if (p.name == name)
        {
            out = p;
            return true;
        }
    }
    return false;
}

bool KnownPointLib::save()
{
    std::wstring path = filePath();
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const char bom[3] = { (char)0xEF, (char)0xBB, (char)0xBF };
    f.write(bom, 3);
    for (const KnownPoint& p : s_points)
    {
        std::wstring line = p.name + L"," + fmtDouble(p.x, 3) + L"," + fmtDouble(p.y, 3) +
                            L"," + fmtDouble(p.h, 3) + L"," + p.note + L"\r\n";
        std::string u8 = wstringToUtf8(line);
        f.write(u8.data(), (std::streamsize)u8.size());
    }
    f.close();
    return f.good();
}

bool KnownPointLib::upsert(const KnownPoint& p, std::wstring& err)
{
    ensureLoaded();
    if (p.name.empty())
    {
        err = L"点名不能为空";
        return false;
    }
    if (p.name.find(L',') != std::wstring::npos)
    {
        err = L"点名不能包含逗号";
        return false;
    }
    for (KnownPoint& q : s_points)
    {
        if (q.name == p.name)
        {
            q = p;
            if (!save())
            {
                err = L"写入库文件失败";
                return false;
            }
            return true;
        }
    }
    s_points.push_back(p);
    if (!save())
    {
        err = L"写入库文件失败";
        return false;
    }
    return true;
}

bool KnownPointLib::remove(const std::wstring& name)
{
    ensureLoaded();
    for (size_t i = 0; i < s_points.size(); i++)
    {
        if (s_points[i].name == name)
        {
            s_points.erase(s_points.begin() + i);
            return save();
        }
    }
    return false;
}
