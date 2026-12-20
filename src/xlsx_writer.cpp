// =====================================================================
// xlsx_writer.cpp —— 野外观测记录表(XLSX)导出实现
// =====================================================================
#include "xlsx_writer.h"
#include "util.h"
#include "observation.h"
#include <cstdint>
#include <cwchar>
#include <cmath>
#include <fstream>
#include <vector>

namespace
{
    // -------------------------------------------------------------
    // ZIP(STORE, 无压缩) 打包
    // -------------------------------------------------------------
    uint32_t g_crcTable[256];
    bool g_crcInited = false;

    void initCrc()
    {
        for (uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            g_crcTable[i] = c;
        }
        g_crcInited = true;
    }

    uint32_t crc32(const std::string& data)
    {
        if (!g_crcInited) initCrc();
        uint32_t c = 0xFFFFFFFFu;
        for (unsigned char b : data)
            c = g_crcTable[(c ^ b) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    struct ZipEntry
    {
        std::string name;   // 正斜杠路径, 不含前导 /
        std::string data;   // 内容(UTF-8)
    };

    bool writeZipStore(const std::wstring& path, const std::vector<ZipEntry>& entries,
                       std::wstring& err)
    {
        std::ofstream f(path, std::ios::binary);
        if (!f)
        {
            err = L"无法创建文件: " + path;
            return false;
        }
        auto put16 = [&](uint16_t v)
        {
            f.put((char)(v & 0xFF));
            f.put((char)((v >> 8) & 0xFF));
        };
        auto put32 = [&](uint32_t v)
        {
            f.put((char)(v & 0xFF));
            f.put((char)((v >> 8) & 0xFF));
            f.put((char)((v >> 16) & 0xFF));
            f.put((char)((v >> 24) & 0xFF));
        };
        std::vector<uint32_t> offsets;
        for (const ZipEntry& e : entries)
        {
            offsets.push_back((uint32_t)f.tellp());
            put32(0x04034B50);                 // local header signature
            put16(20);                         // version needed
            put16(0);                          // flags
            put16(0);                          // method: store
            put16(0);                          // mod time
            put16(0x21);                       // mod date (1980-01-01)
            put32(crc32(e.data));
            put32((uint32_t)e.data.size());
            put32((uint32_t)e.data.size());
            put16((uint16_t)e.name.size());
            put16(0);                          // extra len
            f.write(e.name.data(), (std::streamsize)e.name.size());
            f.write(e.data.data(), (std::streamsize)e.data.size());
        }
        uint32_t cdStart = (uint32_t)f.tellp();
        for (size_t i = 0; i < entries.size(); i++)
        {
            const ZipEntry& e = entries[i];
            put32(0x02014B50);                 // central directory signature
            put16(20);                         // version made by
            put16(20);                         // version needed
            put16(0);                          // flags
            put16(0);                          // method: store
            put16(0);                          // mod time
            put16(0x21);                       // mod date
            put32(crc32(e.data));
            put32((uint32_t)e.data.size());
            put32((uint32_t)e.data.size());
            put16((uint16_t)e.name.size());
            put16(0); put16(0); put16(0); put16(0);   // extra/comment/disk/attrs
            put32(0);                          // external attrs
            put32(offsets[i]);
            f.write(e.name.data(), (std::streamsize)e.name.size());
        }
        uint32_t cdEnd = (uint32_t)f.tellp();
        put32(0x06054B50);                     // EOCD
        put16(0); put16(0);
        put16((uint16_t)entries.size());
        put16((uint16_t)entries.size());
        put32(cdEnd - cdStart);
        put32(cdStart);
        put16(0);
        f.close();
        if (!f.good())
        {
            err = L"写入文件失败: " + path;
            return false;
        }
        return true;
    }

    // -------------------------------------------------------------
    // XML 辅助
    // -------------------------------------------------------------
    std::string xmlEscape(const std::wstring& s)
    {
        std::string u = wstringToUtf8(s);
        std::string out;
        out.reserve(u.size());
        for (char c : u)
        {
            switch (c)
            {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c; break;
            }
        }
        return out;
    }

    // 1 基列号 → 列字母(1=A)
    std::string colLetter(int col)
    {
        std::string s;
        while (col > 0)
        {
            int r = (col - 1) % 26;
            s.insert(s.begin(), (char)('A' + r));
            col = (col - 1) / 26;
        }
        return s;
    }

    std::string cellRef(int col, int row)
    {
        return colLetter(col) + std::to_string(row);
    }

    // 文本单元格(inline string); 空文本 → 仅样式空单元格
    std::string cell(int col, int row, const std::wstring& value, int style)
    {
        std::string r = cellRef(col, row);
        if (value.empty())
            return "<c r=\"" + r + "\" s=\"" + std::to_string(style) + "\"/>";
        return "<c r=\"" + r + "\" s=\"" + std::to_string(style) + "\" t=\"inlineStr\"><is><t xml:space=\"preserve\">"
               + xmlEscape(value) + "</t></is></c>";
    }

    // 角度 → "D.MM.SS"(负角加 "-"), 与模板读书记法一致(四舍五入到 0 时不计负号)
    std::wstring angleDotDms(const Angle& a)
    {
        int d = 0, m = 0, sec = 0;
        a.dms(d, m, sec);
        bool neg = a.deg() < 0 && a.totalSecondsRounded() != 0;
        wchar_t buf[64];
        swprintf(buf, 64, L"%s%d.%02d.%02d", neg ? L"-" : L"", d, m, sec);
        return buf;
    }

    // 两盘位竖盘读数 → 一测回角值(自动识别天顶距/高度角), 与 Observation 一致
    bool meanVerticalOfFaces(const FaceObs& l, const FaceObs& r, Angle& out)
    {
        if (l.hasV && r.hasV)
        {
            double s = l.V.deg() + r.V.deg();
            if (s > 170.0)
                out = (r.V - l.V) * 0.5 - 90.0;    // 天顶距
            else
                out = (l.V - r.V) * 0.5;           // 高度角
            return true;
        }
        if (l.hasV)
        {
            out = (l.V.deg() > 90.0) ? (Angle(90.0) - l.V) : l.V;
            return true;
        }
        if (r.hasV)
        {
            out = (r.V.deg() > 90.0) ? (r.V - Angle(270.0)) : -r.V;
            return true;
        }
        return false;
    }

    // 单盘竖盘读数 → 半测回角值文本
    // 天顶距(两盘之和 ≈ 360°, 或单盘 |V|>90°): 左 90°−V, 右 V−270°;
    // 高度角: 左 V, 右 −V。另一盘读数参与约定判断
    std::wstring singleFaceV(const FaceObs& f, bool isLeft, const FaceObs& other)
    {
        if (!f.hasV) return L"";
        bool zenith;
        if (other.hasV)
            zenith = (f.V.deg() + other.V.deg() > 170.0);
        else
            zenith = (f.V.deg() > 90.0);
        if (zenith)
            return angleDotDms(isLeft ? (Angle(90.0) - f.V) : (f.V - Angle(270.0)));
        return angleDotDms(isLeft ? f.V : -f.V);
    }

    // 测段有效斜距: 优先 SD, 其次 √(HD²+VD²)
    std::wstring segSD(const Observation& o)
    {
        double sd = 0.0;
        if (o.hasSD)
            sd = o.SD;
        else if (o.hasHD)
        {
            double vd = 0.0;
            o.effectiveVD(vd);
            sd = std::hypot(o.HD, vd);
        }
        else
            return L"";
        return fmtDouble(sd, 3);
    }

    std::wstring segHD(const Observation& o)
    {
        double hd = 0.0;
        if (!o.effectiveHD(hd)) return L"";
        return fmtDouble(hd, 3);
    }

    // -------------------------------------------------------------
    // 表格样式(与模板 styles.xml 相同序号)
    // -------------------------------------------------------------
    std::string buildStylesXml()
    {
        std::string s;
        s += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
        s += "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">";
        s += "<fonts count=\"2\">"
             "<font><sz val=\"11\"/><color indexed=\"8\"/><name val=\"\xE7\xAD\x89\xE7\xBA\xBF\"/><family val=\"2\"/><scheme val=\"minor\"/></font>"
             "<font><sz val=\"11\"/><color indexed=\"8\"/><name val=\"\xE5\xAE\x8B\xE4\xBD\x93\"/><family val=\"2\"/></font>"
             "</fonts>";
        s += "<fills count=\"3\">"
             "<fill><patternFill patternType=\"none\"/></fill>"
             "<fill><patternFill patternType=\"gray125\"/></fill>"
             "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFFFFFFF\"/><bgColor indexed=\"64\"/></patternFill></fill>"
             "</fills>";
        s += "<borders count=\"2\">"
             "<border><left/><right/><top/><bottom/><diagonal/></border>"
             "<border><left style=\"thin\"><color rgb=\"FF000000\"/></left>"
             "<right style=\"thin\"><color rgb=\"FF000000\"/></right>"
             "<top style=\"thin\"><color rgb=\"FF000000\"/></top>"
             "<bottom style=\"thin\"><color rgb=\"FF000000\"/></bottom><diagonal/></border>"
             "</borders>";
        s += "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>";
        s += "<cellXfs count=\"12\">";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"><alignment vertical=\"center\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\" applyFont=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\" applyFont=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\" applyFont=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>";
        s += "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"1\" applyAlignment=\"1\" applyBorder=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>";
        s += "</cellXfs>";
        s += "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>";
        s += "</styleSheet>";
        return s;
    }

    // -------------------------------------------------------------
    // 表格内容
    // -------------------------------------------------------------
    struct GroupOut
    {
        std::vector<std::string> rows19;   // 行 1..19 的本组单元格(不含 <row> 包裹)
        std::vector<std::string> merges;
    };

    // 一组测站(11 列): base 为 1 基起始列号(闭合导线含首站与末站)
    GroupOut buildGroup(const Traverse& tr, int i, int base)
    {
        const TraversePoint& stn = tr.points()[i];
        const BackObs& back = stn.back;
        const Observation& fore = tr.segs()[i];
        int backIdx = (tr.isClosed() && i == 0) ? tr.n() - 1 : i - 1;
        const Observation& backSeg = tr.segs()[backIdx];
        std::wstring backName = tr.points()[backIdx].name;
        std::wstring foreName = tr.points()[tr.sideEndIndex(i)].name;

        // ---- 半测回/一测回角值与 2C ----
        Angle bL, bR, bMean;
        bool hasL = false, hasR = false;
        tr.observedBetaFaces(i, bL, bR, hasL, hasR);
        bool hasBeta = tr.observedBeta(i, bMean);
        Angle c2f, c2b;
        bool hasF2C = twoC(fore.faceL, fore.faceR, c2f);
        bool hasB2C = twoC(back.faceL, back.faceR, c2b);

        // ---- 竖角: 指标差与一测回角值 ----
        Angle idxB, idxF, meanB, meanF;
        bool hasIdxB = verticalIndexError(back.faceL, back.faceR, idxB);
        bool hasIdxF = verticalIndexError(fore.faceL, fore.faceR, idxF);
        bool hasMeanB = meanVerticalOfFaces(back.faceL, back.faceR, meanB);
        bool hasMeanF = meanVerticalOfFaces(fore.faceL, fore.faceR, meanF);

        auto hr = [](const FaceObs& f) -> std::wstring
        {
            return f.hasHR ? angleDotDms(f.HR.normalized()) : L"";
        };
        auto vr = [](const FaceObs& f) -> std::wstring
        {
            return f.hasV ? angleDotDms(f.V) : L"";
        };

        std::wstring head = L"野外观测记录：测站名  " + stn.name
                          + L"                      \n年      月       日        天气                成像                 仪器高                 ";
        std::wstring footer = L"观测者                            记录者                              计算者                            ";

        // 每行只输出本组 11 个单元格(不输出 <row> 包裹);
        // 各组同号行由 buildSheetXml 交错合并到同一 <row> 元素中,
        // 保证整表每个行号只出现一次(重复行号会被 Excel 当作损坏删除)
        std::vector<std::string> rows19(19);
        auto emitRow = [&](int r, int, const std::vector<std::pair<std::wstring, int>>& cellsV)
        {
            std::string& row = rows19[(size_t)(r - 1)];
            for (int k = 0; k < (int)cellsV.size(); k++)
                row += cell(base + k, r, cellsV[(size_t)k].first, cellsV[(size_t)k].second);
        };
        auto styled = [](int s) -> std::pair<std::wstring, int>
        {
            return { L"", s };
        };
        auto txt = [](const std::wstring& v, int s) -> std::pair<std::wstring, int>
        {
            return { v, s };
        };

        // 行 1: 组头
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(head, 8);
            emitRow(1, 47, v);
        }
        // 行 2: 水平角观测
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"水平角观测", 8);
            emitRow(2, 31, v);
        }
        // 行 3: 表头
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"目标名", 8);
            v[2] = txt(L"读      数", 8);
            v[6] = txt(L"2C\n°′″", 8);
            v[8] = txt(L"半测回方向值      °′″", 8);
            v[9] = txt(L"一测回方向值      °′″", 8);
            v[10] = txt(L"备注", 8);
            emitRow(3, 31, v);
        }
        // 行 4: 盘左/盘右小表头
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[2] = txt(L"盘 左°′″", 8);
            v[4] = txt(L"盘 右°′″", 8);
            emitRow(4, 31, v);
        }
        // 行 5: 后视目标
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(9));
            v[0] = txt(backName, 9);
            v[2] = txt(hr(back.faceL), 9);
            v[4] = txt(hr(back.faceR), 9);
            v[6] = txt(hasB2C ? angleDotDms(c2b) : L"", 11);
            v[8] = txt(hasL ? angleDotDms(bL) : L"", 6);
            v[9] = txt(hasBeta ? angleDotDms(bMean) : L"", 9);
            v[10] = styled(1);
            emitRow(5, 31, v);
        }
        // 行 6: 前视目标
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(9));
            v[0] = txt(foreName, 9);
            v[2] = txt(hr(fore.faceL), 9);
            v[4] = txt(hr(fore.faceR), 9);
            v[6] = txt(hasF2C ? angleDotDms(c2f) : L"", 11);
            v[8] = txt(hasR ? angleDotDms(bR) : L"", 6);
            v[10] = styled(1);
            emitRow(6, 31, v);
        }
        // 行 7: 竖角观测
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"竖角观测", 8);
            emitRow(7, 31, v);
        }
        // 行 8: 竖角表头
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"目标名", 2);
            v[1] = txt(L"目标高m", 5);
            v[2] = txt(L"竖盘位置", 8);
            v[4] = txt(L"竖盘读数°′″", 8);
            v[6] = txt(L"竖盘指标差°′″", 8);
            v[8] = txt(L"半测回角值°′″", 2);
            v[9] = txt(L"一测回角值°′″", 2);
            v[10] = txt(L"备注", 2);
            emitRow(8, 31, v);
        }
        // 行 9/10: 后视目标(左/右)
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(backName, 9);
            v[1] = txt(L"", 7);
            v[2] = txt(L"左", 8);
            v[4] = txt(vr(back.faceL), 9);
            v[6] = txt(hasIdxB ? angleDotDms(idxB) : L"", 9);
            v[8] = txt(singleFaceV(back.faceL, true, back.faceR), 4);
            v[9] = txt(hasMeanB ? angleDotDms(meanB) : L"", 10);
            v[10] = styled(1);
            emitRow(9, 31, v);
        }
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = styled(9);
            v[1] = txt(L"", 7);
            v[2] = txt(L"右", 8);
            v[4] = txt(vr(back.faceR), 9);
            v[8] = txt(singleFaceV(back.faceR, false, back.faceL), 4);
            v[9] = txt(L"", 9);
            v[10] = styled(1);
            emitRow(10, 31, v);
        }
        // 行 11/12: 前视目标(左/右)
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(foreName, 9);
            v[1] = txt(L"", 7);
            v[2] = txt(L"左", 8);
            v[4] = txt(vr(fore.faceL), 9);
            v[6] = txt(hasIdxF ? angleDotDms(idxF) : L"", 9);
            v[8] = txt(singleFaceV(fore.faceL, true, fore.faceR), 1);
            v[9] = txt(hasMeanF ? angleDotDms(meanF) : L"", 9);
            v[10] = styled(1);
            emitRow(11, 31, v);
        }
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = styled(9);
            v[1] = txt(L"", 7);
            v[2] = txt(L"右", 8);
            v[4] = txt(vr(fore.faceR), 9);
            v[8] = txt(singleFaceV(fore.faceR, false, fore.faceL), 1);
            v[9] = txt(L"", 9);
            v[10] = styled(1);
            emitRow(12, 31, v);
        }
        // 行 13: 距离观测与高差计算
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"距离观测与高差计算", 8);
            emitRow(13, 31, v);
        }
        // 行 14: 距离表头
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"观测方向", 8);
            v[2] = txt(L"竖盘位置", 8);
            v[4] = txt(L"倾斜距离m", 8);
            v[6] = txt(L"平均斜距m", 8);
            v[8] = txt(L"水平距离m", 2);
            v[9] = txt(L"高差m", 2);
            v[10] = txt(L"备注", 2);
            emitRow(14, 31, v);
        }
        // 高差: 后视方向取 −VD(方向由测站指向后视目标)
        double backVD = 0.0;
        bool hasBackVD = backSeg.effectiveVD(backVD);
        double foreVD = 0.0;
        bool hasForeVD = fore.effectiveVD(foreVD);
        // 行 15/16: 后视方向(左/右)
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"由" + stn.name + L"至" + backName, 8);
            v[2] = txt(L"左", 8);
            v[4] = txt(segSD(backSeg), 9);
            v[5] = styled(9);
            v[6] = txt(segSD(backSeg), 9);
            v[7] = styled(9);
            v[8] = txt(segHD(backSeg), 9);
            v[9] = txt(hasBackVD ? fmtDouble(-backVD, 3) : L"", 10);
            v[10] = styled(1);
            emitRow(15, 31, v);
        }
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[2] = txt(L"右", 8);
            v[4] = txt(segSD(backSeg), 10);
            v[5] = styled(9);
            v[8] = styled(9);
            v[9] = styled(9);
            v[10] = styled(1);
            emitRow(16, 31, v);
        }
        // 行 17/18: 前视方向(左/右)
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(L"由" + stn.name + L"至" + foreName, 8);
            v[2] = txt(L"左", 8);
            v[4] = txt(segSD(fore), 10);
            v[5] = styled(9);
            v[6] = txt(segSD(fore), 10);
            v[7] = styled(9);
            v[8] = txt(segHD(fore), 9);
            v[9] = txt(hasForeVD ? fmtDouble(foreVD, 3) : L"", 9);
            v[10] = styled(1);
            emitRow(17, 31, v);
        }
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[2] = txt(L"右", 8);
            v[4] = txt(segSD(fore), 10);
            v[5] = styled(9);
            v[8] = styled(9);
            v[9] = styled(9);
            v[10] = styled(1);
            emitRow(18, 31, v);
        }
        // 行 19: 落款
        {
            std::vector<std::pair<std::wstring, int>> v(11, styled(8));
            v[0] = txt(footer, 8);
            emitRow(19, 66, v);
        }

        // ---- 合并单元格 ----
        auto merge = [&](int c1, int r1, int c2, int r2) -> std::string
        {
            return cellRef(base + c1 - 1, r1) + ":" + cellRef(base + c2 - 1, r2);
        };
        GroupOut out;
        out.merges = {            merge(1, 1, 11, 1),
            merge(1, 2, 11, 2),
            merge(1, 3, 2, 4),
            merge(3, 3, 6, 3),
            merge(7, 3, 8, 4),
            merge(9, 3, 9, 4),
            merge(10, 3, 10, 4),
            merge(11, 3, 11, 4),
            merge(3, 4, 4, 4),
            merge(5, 4, 6, 4),
            merge(1, 5, 2, 5),
            merge(3, 5, 4, 5),
            merge(5, 5, 6, 5),
            merge(7, 5, 8, 5),
            merge(10, 5, 10, 6),
            merge(1, 6, 2, 6),
            merge(3, 6, 4, 6),
            merge(5, 6, 6, 6),
            merge(7, 6, 8, 6),
            merge(1, 7, 11, 7),
            merge(1, 8, 2, 8),
            merge(3, 8, 4, 8),
            merge(5, 8, 6, 8),
            merge(7, 8, 8, 8),
            merge(1, 9, 1, 10),
            merge(3, 9, 4, 9),
            merge(3, 10, 4, 10),
            merge(5, 9, 6, 9),
            merge(5, 10, 6, 10),
            merge(7, 9, 8, 10),
            merge(10, 9, 10, 10),
            merge(1, 11, 1, 12),
            merge(3, 11, 4, 11),
            merge(3, 12, 4, 12),
            merge(5, 11, 6, 11),
            merge(5, 12, 6, 12),
            merge(7, 11, 8, 12),
            merge(10, 11, 10, 12),
            merge(1, 13, 11, 13),
            merge(1, 14, 2, 14),
            merge(3, 14, 4, 14),
            merge(5, 14, 6, 14),
            merge(7, 14, 8, 14),
            merge(1, 15, 2, 16),
            merge(3, 15, 4, 15),
            merge(3, 16, 4, 16),
            merge(5, 15, 6, 15),
            merge(5, 16, 6, 16),
            merge(7, 15, 8, 16),
            merge(9, 15, 9, 16),
            merge(10, 15, 10, 16),
            merge(1, 17, 2, 18),
            merge(3, 17, 4, 17),
            merge(3, 18, 4, 18),
            merge(5, 17, 6, 17),
            merge(5, 18, 6, 18),
            merge(7, 17, 8, 18),
            merge(9, 17, 9, 18),
            merge(10, 17, 10, 18),
            merge(1, 19, 11, 19),
        };
        out.rows19 = std::move(rows19);
        return out;
    }

    // 表格 XML
    std::string buildSheetXml(const Traverse& tr)
    {
        int n = tr.n();
        // 测站组数: 附合/网 n-2(中间测站), 闭合 n(全部测站)
        int groups = 0;
        if (n >= 3)
            groups = tr.isClosed() ? n : n - 2;
        int bands = (groups + 2) / 3;
        int lastCol = (groups > 0) ? (bands - 1) * 36 + 35 : 11;

        std::string s;
        s += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
        s += "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">";
        s += "<dimension ref=\"A1:" + colLetter(lastCol) + "19\"/>";
        s += "<sheetViews><sheetView tabSelected=\"1\" workbookViewId=\"0\"/></sheetViews>";
        s += "<sheetFormatPr defaultColWidth=\"9\" defaultRowHeight=\"14\"/>";
        s += "<cols>";
        for (int c = 1; c <= lastCol; c++)
        {
            if (c % 12 == 0)
                s += "<col min=\"" + std::to_string(c) + "\" max=\"" + std::to_string(c)
                     + "\" width=\"3.1640625\" customWidth=\"1\"/>";
            else
                s += "<col min=\"" + std::to_string(c) + "\" max=\"" + std::to_string(c)
                     + "\" width=\"9\" customWidth=\"1\"/>";
        }
        s += "</cols>";
        s += "<sheetData>";
        std::vector<std::string> allMerges;
        if (groups <= 0)
        {
            s += "<row r=\"1\" ht=\"31\" customHeight=\"1\">"
                 + cell(1, 1, L"导线点数不足 3, 无中间测站观测记录", 8)
                 + "</row>";
        }
        else
        {
            // 所有组按行交错合并: 整表每个行号只出现一个 <row> 元素
            std::vector<GroupOut> gos;
            for (int g = 0; g < groups; g++)
            {
                int i = tr.isClosed() ? g : g + 1;   // 测站序号
                int base = (g / 3) * 36 + (g % 3) * 12 + 1;
                gos.push_back(buildGroup(tr, i, base));
            }
            for (int r = 0; r < 19; r++)
            {
                int ht = (r == 0) ? 47 : (r == 18) ? 66 : 31;
                s += "<row r=\"" + std::to_string(r + 1) + "\" ht=\"" + std::to_string(ht)
                     + "\" customHeight=\"1\">";
                for (const GroupOut& go : gos)
                    s += go.rows19[(size_t)r];
                s += "</row>";
            }
            for (const GroupOut& go : gos)
                allMerges.insert(allMerges.end(), go.merges.begin(), go.merges.end());
        }
        s += "</sheetData>";
        if (!allMerges.empty())
        {
            s += "<mergeCells count=\"" + std::to_string(allMerges.size()) + "\">";
            for (const std::string& m : allMerges)
                s += "<mergeCell ref=\"" + m + "\"/>";
            s += "</mergeCells>";
        }
        s += "</worksheet>";
        return s;
    }
}   // namespace

// ---------------------------------------------------------------------
// 导出入口
// ---------------------------------------------------------------------
bool writeObservationXlsx(const std::wstring& path, const Traverse& tr, std::wstring& err)
{
    std::vector<ZipEntry> entries;

    entries.push_back({ "[Content_Types].xml",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
        "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
        "</Types>" });

    entries.push_back({ "_rels/.rels",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
        "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" Target=\"docProps/app.xml\"/>"
        "</Relationships>" });

    entries.push_back({ "docProps/core.xml",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
        "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" "
        "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
        "<dc:creator>EP4MP</dc:creator><cp:lastModifiedBy>EP4MP</cp:lastModifiedBy>"
        "<dcterms:created xsi:type=\"dcterms:W3CDTF\">2026-01-01T00:00:00Z</dcterms:created>"
        "<dcterms:modified xsi:type=\"dcterms:W3CDTF\">2026-01-01T00:00:00Z</dcterms:modified>"
        "</cp:coreProperties>" });

    entries.push_back({ "docProps/app.xml",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\" "
        "xmlns:vt=\"http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes\">"
        "<Application>EP4MP</Application></Properties>" });

    entries.push_back({ "xl/workbook.xml",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"\xE9\x87\x8E\xE5\xA4\x96\xE8\xA7\x82\xE6\xB5\x8B\xE8\xAE\xB0\xE5\xBD\x95\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
        "</workbook>" });

    entries.push_back({ "xl/_rels/workbook.xml.rels",
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>" });

    entries.push_back({ "xl/styles.xml", buildStylesXml() });
    entries.push_back({ "xl/worksheets/sheet1.xml", buildSheetXml(tr) });

    return writeZipStore(path, entries, err);
}
