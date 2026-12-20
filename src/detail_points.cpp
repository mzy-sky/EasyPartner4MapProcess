// =====================================================================
// detail_points.cpp —— 野外碎部点数据读取/写出
// =====================================================================
#include "detail_points.h"
#include "util.h"
#include <windows.h>
#include <cmath>
#include <cwchar>
#include <sstream>

namespace
{
    // 切分行(逗号/空格/制表符; 逗号分隔保留空列, 如 CASS 的 ",," 空编码)
    std::vector<std::wstring> splitLine(const std::wstring& line)
    {
        std::vector<std::wstring> tok;
        std::wstring cur;
        for (wchar_t c : line)
        {
            if (c == L' ' || c == L'\t')
            {
                if (!cur.empty()) { tok.push_back(cur); cur.clear(); }
            }
            else if (c == L',')
            {
                tok.push_back(cur);
                cur.clear();
            }
            else
            {
                cur += c;
            }
        }
        tok.push_back(cur);
        return tok;
    }

    bool parseNum(const std::wstring& s, double& out)
    {
        if (s.empty()) return false;
        const wchar_t* cs = s.c_str();
        wchar_t* end = nullptr;
        double v = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        out = v;
        return true;
    }

    // 读取 UTF-8(带或不带 BOM)/ANSI 文本为宽字符串(按行)
    bool readLines(const std::wstring& path, std::vector<std::wstring>& lines)
    {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD size = GetFileSize(h, nullptr);
        if (size == INVALID_FILE_SIZE || size > 64u * 1024u * 1024u)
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

        std::wstring text;
        bool utf8 = (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF &&
                     (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF);
        if (utf8)
        {
            bytes.erase(0, 3);
            int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
            text.resize((size_t)len);
            MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), &text[0], len);
        }
        else
        {
            // 先按 UTF-8 尝试(中文点名常见), 失败按 ANSI
            int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                          bytes.data(), (int)bytes.size(), nullptr, 0);
            if (len > 0)
            {
                text.resize((size_t)len);
                MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), &text[0], len);
            }
            else
            {
                len = MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
                text.resize((size_t)len);
                MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)bytes.size(), &text[0], len);
            }
        }

        // 统一换行后按行切分
        std::wstringstream ss(text);
        std::wstring line;
        while (std::getline(ss, line))
        {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            lines.push_back(line);
        }
        return true;
    }
}

// ---------------------------------------------------------------------
// 读取碎部点文件
// ---------------------------------------------------------------------
int loadDetailPoints(const std::wstring& path, std::vector<DetailPoint>& out,
                     std::wstring& err)
{
    out.clear();
    std::vector<std::wstring> lines;
    if (!readLines(path, lines))
    {
        err = L"无法读取文件(请检查路径与文件编码)";
        return 0;
    }
    bool cass = path.size() >= 4 &&
                (_wcsicmp(path.c_str() + path.size() - 4, L".dat") == 0);

    int bad = 0;
    for (const std::wstring& raw : lines)
    {
        std::wstring line = trim(raw);
        if (line.empty() || line[0] == L'#' || line[0] == L';') continue;
        std::vector<std::wstring> tok = splitLine(line);
        if (tok.size() < 3) { bad++; continue; }

        DetailPoint p;
        bool ok = false;

        // 尝试把下标 i..i+2 解析为三个数值
        auto three = [&](size_t i, double& a, double& b, double& c) -> bool
        {
            return i + 2 < tok.size() &&
                   parseNum(tok[i], a) && parseNum(tok[i + 1], b) && parseNum(tok[i + 2], c);
        };

        double a = 0, b = 0, c = 0;
        bool firstNum = parseNum(tok[0], a);
        if (cass && tok.size() >= 5 && three(2, a, b, c))
        {
            // CASS: 点名,编码,Y,X,H(编码可为空或字母)
            p.name = tok[0];
            p.code = tok[1];
            p.y = a; p.x = b; p.h = c;
            ok = true;
        }
        else if (!firstNum && three(1, a, b, c))
        {
            // 点名开头的行: 点名,X,Y,H[,编码](或 cass 的 点名,Y,X,H)
            p.name = tok[0];
            p.x = a; p.y = b; p.h = c;
            if (tok.size() >= 5) p.code = tok[4];
            ok = true;
        }
        else if (firstNum && three(0, a, b, c))
        {
            if (cass)
            {
                // CASS 无点名: Y,X,H[,编码]
                p.y = a; p.x = b; p.h = c;
                if (tok.size() >= 4) p.code = tok[3];
            }
            else
            {
                // X,Y,H[,编码]
                p.x = a; p.y = b; p.h = c;
                if (tok.size() >= 4) p.code = tok[3];
            }
            ok = true;
        }

        if (!ok) { bad++; continue; }
        out.push_back(p);
    }
    if (out.empty())
    {
        err = L"文件中未解析到有效点数据(共跳过 " + fmtInt(bad) + L" 行)";
        return 0;
    }
    return (int)out.size();
}

// ---------------------------------------------------------------------
// 碎部点写出为 CSV
// ---------------------------------------------------------------------
bool saveDetailPointsCsv(const std::wstring& path,
                         const std::vector<DetailPoint>& pts, std::wstring& err)
{
    std::wstring s = L"点名,X,Y,H,编码\r\n";
    for (const DetailPoint& p : pts)
    {
        s += (p.name.empty() ? std::wstring(L"") : p.name) + L",";
        s += fmtDouble(p.x, 3) + L",";
        s += fmtDouble(p.y, 3) + L",";
        s += fmtDouble(p.h, 3) + L",";
        s += p.code + L"\r\n";
    }
    if (!writeUtf8File(path, s))
    {
        err = L"写出失败, 请检查路径是否可写";
        return false;
    }
    return true;
}
