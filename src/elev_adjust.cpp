// =====================================================================
// elev_adjust.cpp —— 高程导线近似平差类实现(分段附合 + 粗差拦截)
// =====================================================================
#include "elev_adjust.h"
#include "util.h"
#include <cmath>

// ---------------------------------------------------------------------
// 执行高程近似平差
// ---------------------------------------------------------------------
bool ElevationAdjustment::compute(const Traverse& tr, Logger* log, std::wstring& err)
{
    m_valid = false;
    m_rows.clear();
    m_chainRows.clear();
    m_coords.clear();
    m_anyOver = false;
    m_muValid = false;
    m_muMm = 0.0;
    m_pvv = 0.0;

    int n = tr.n();
    if (n < 2)
    {
        err = L"导线点数少于 2 个";
        return false;
    }
    int m = n - 1;      // 测段数
    double Hs = tr.points()[0].h;      // 起始点已知高程
    double He = tr.points()[n - 1].h;  // 终点已知高程

    // ---- 1. 采集观测高差与边长 ----
    // 对向(往返)观测: 返测高差存于下一站后视观测(BackObs.VD), 取往返均值参与平差,
    // 并做往返较差检核(限差 ±100√L mm), 超限标记粗差嫌疑
    double sumH = 0.0;
    double sumD = 0.0;
    for (int i = 0; i < m; i++)
    {
        double h = 0.0, d = 0.0;
        if (!tr.segs()[i].effectiveVD(h))
        {
            err = L"测段" + tr.sideLabel(i) + L"缺少高差 VD(或垂直角 V 与斜距 SD/平距 HD)";
            return false;
        }
        // 边长仅用于定权与限差计算(个别测段缺边长时该段权按 1 处理)
        if (tr.segs()[i].effectiveHD(d)) sumD += d;
        bool fbBad = false;
        const BackObs& bwdObs = tr.points()[i + 1].back;
        if (bwdObs.hasVD)
        {
            double fwd = h;
            double bwd = bwdObs.VD;
            double diff = fwd + bwd;                 // 往返较差(应为 0)
            double lim = kForthBackCoef * std::sqrt(std::max(d, 0.0) / 1000.0);
            h = (fwd - bwd) * 0.5;                   // 往返均值
            if (std::fabs(diff) * 1000.0 > lim + 1e-9)
            {
                fbBad = true;
                if (log)
                    log->warn(L"【高程平差】测段" + tr.sideLabel(i) + L" 往返较差 "
                              + fmtSigned(diff * 1000.0, 1) + L"mm 超出限差 ±" + fmtDouble(lim, 1)
                              + L"mm, 粗差嫌疑(建议重测该测段)");
            }
        }
        sumH += h;
        m_rows.push_back({ tr.sideLabel(i), d, h, 0.0, h, false, fbBad });
    }
    m_sumD = sumD;

    // ---- 2. 全线高差闭合差(信息)与限差 ----
    m_fh = sumH - (He - Hs);
    double Lkm = sumD / 1000.0;
    m_limitMm = m_fhCoef * std::sqrt(Lkm);

    // ---- 3. 按"相邻已知点分段"计算闭合差与限差, 分段判定并分配改正数 ----
    // 合格段: 按边长成比例分配改正数(毫米~厘米级), 平差后高差取 3 位小数(段内末段凑整);
    // 超限段: 异常值屏蔽——不做改正分配, 保留原观测值并给出粗差预警(不强行闭合)
    {
        int a = 0;
        while (a < n - 1)
        {
            int b = a + 1;
            while (b < n - 1 && !tr.points()[b].known) b++;
            double sumC = 0.0;
            for (int i = a; i < b; i++) sumC += m_rows[i].D;
            double fhC = 0.0;
            for (int i = a; i < b; i++) fhC += m_rows[i].hObs;
            fhC -= (tr.points()[b].h - tr.points()[a].h);
            double limitC = m_fhCoef * std::sqrt(sumC / 1000.0);
            bool ok = std::fabs(fhC) * 1000.0 <= limitC + 1e-9;

            ElevChainRow cr;
            cr.label = tr.points()[a].name + L"→" + tr.points()[b].name;
            cr.sumD = sumC;
            cr.fh = fhC;
            cr.limitMm = limitC;
            bool chainFB = false;
            for (int i = a; i < b; i++)
                if (m_rows[i].forthBackBad) chainFB = true;
            bool closureOk = std::fabs(fhC) * 1000.0 <= limitC + 1e-9;
            cr.ok = closureOk && !chainFB;
            if (!closureOk) cr.reason = L"闭合差超限";
            if (chainFB) cr.reason = cr.reason.empty() ? L"含往返较差超限测段" : cr.reason + L"; 含往返较差超限测段";
            m_chainRows.push_back(cr);
            if (!cr.ok) m_anyOver = true;

            if (cr.ok)
            {
                // 合格段: 改正数按边长成比例分配(毫米~厘米级)
                for (int i = a; i < b; i++)
                {
                    double v = (sumC > 0.0) ? -fhC * m_rows[i].D / sumC : -fhC / (double)(b - a);
                    m_rows[i].v = v;
                    m_rows[i].hAdj = m_rows[i].hObs + v;
                }
                // 段内四舍五入到 0.001 m, 余数加到段末段, 使 Σh平差 = H段终 − H段起 严格成立
                double sumAh = 0.0;
                for (int i = a; i < b; i++)
                {
                    m_rows[i].hAdj = std::floor(m_rows[i].hAdj * 1000.0 + 0.5) / 1000.0;
                    sumAh += m_rows[i].hAdj;
                }
                m_rows[b - 1].hAdj += (tr.points()[b].h - tr.points()[a].h) - sumAh;
            }
            else
            {
                // 超限段: 不分配改正数(保留原观测值), 提示粗差嫌疑
                for (int i = a; i < b; i++)
                {
                    m_rows[i].v = 0.0;
                    m_rows[i].hAdj = m_rows[i].hObs;
                    m_rows[i].overLimit = true;
                }
                if (log)
                    log->warn(L"【高程平差】分段[" + cr.label + L"] 超限(" + cr.reason
                              + L"), 本段不分配改正数(建议重测)");
            }
            // 段内依次推算待定点高程(中间已知点不回填, 保持原值; 超限段标参考值)
            double H = tr.points()[a].h;
            for (int i = a; i < b; i++)
            {
                H += m_rows[i].hAdj;
                if (i + 1 < b && !tr.points()[i + 1].known)
                    m_coords.push_back({ tr.points()[i + 1].name, H, !cr.ok });
            }
            if (b == n - 1) m_endH = H;   // 末段终点(全合格时为已知高程)
            a = b;
        }
    }

    // ---- 4. 全部分段合格才算合格 ----
    m_fhOk = !m_chainRows.empty();
    for (const auto& c : m_chainRows)
        if (!c.ok) m_fhOk = false;

    // ---- 5. 高程单位权中误差 μ = ±√([pvv]/(n-1)), 权 p = 1/D(km) ----
    // 仅由合格段统计; 存在超限段时 μ 不评定(异常值不参与精度统计)
    m_pvv = 0.0;
    int nOkSegs = 0;
    for (const auto& r : m_rows)
    {
        if (r.overLimit || r.forthBackBad) continue;
        nOkSegs++;
        double vmm = r.v * 1000.0;                 // 改正数(mm, 用未凑整值)
        double p = (r.D > 0.0) ? 1.0 / (r.D / 1000.0) : 1.0;   // p = 1/D(km)
        m_pvv += p * vmm * vmm;
    }
    m_muValid = (nOkSegs >= 2);
    m_muMm = m_muValid ? std::sqrt(m_pvv / (double)(nOkSegs - 1)) : 0.0;

    m_valid = true;

    // ---- 日志 ----
    if (log)
    {
        for (const auto& c : m_chainRows)
        {
            log->info(L"【高程平差】分段[" + c.label + L"] fh=" + fmtSigned(c.fh * 1000.0, 1)
                      + L"mm, 限差=±" + fmtDouble(c.limitMm, 1) + L"mm"
                      + (c.ok ? L" [合格]" : L" [超限]"));
        }
        if (m_muValid)
            log->info(L"【高程平差】[pvv]=" + fmtDouble(m_pvv, 1)
                      + L", 单位权中误差 μ=±" + fmtDouble(m_muMm, 1) + L"mm");
        else
            log->warn(L"【高程平差】存在超限段, 单位权中误差 μ 不评定");
    }
    return true;
}
