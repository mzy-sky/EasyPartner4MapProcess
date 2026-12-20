// =====================================================================
// report.cpp —— 成果报告组装模块实现
// =====================================================================
#include "report.h"
#include "util.h"
#include <cmath>
#include <cstdint>
#include <random>

namespace
{
    constexpr double kPi = 3.14159265358979323846;

    // 分隔线(用于节标题框)
    std::wstring sepLine()
    {
        return L"━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━";
    }

    // 带框节的标题
    std::wstring sectionTitle(const std::wstring& t)
    {
        return L"\r\n" + sepLine() + L"\r\n   " + t + L"\r\n" + sepLine() + L"\r\n";
    }

    // 表格数值列(固定宽度右对齐)
    std::wstring col(double v, int dec, size_t w = 12)
    {
        return padLeft(fmtDouble(v, dec), w);
    }
    std::wstring colInt(long long v, size_t w = 8)
    {
        return padLeft(fmtInt(v), w);
    }

    // 已知点/待定点名单
    std::wstring pointList(const Traverse& tr, bool known)
    {
        std::wstring s;
        for (int i = 0; i < tr.n(); i++)
        {
            if (tr.points()[i].known == known)
            {
                if (!s.empty()) s += L"、";
                s += tr.points()[i].name;
            }
        }
        return s.empty() ? L"—" : s;
    }
}

// ---------------------------------------------------------------------
// 组装完整成果报告
// ---------------------------------------------------------------------
std::wstring buildReport(const Traverse& tr,
                         const PlaneAdjustment* plane,
                         const ElevationAdjustment* elev,
                         const LimitSpec* spec,
                         const LeastSquaresAdjust* ls)
{
    int n = tr.n();
    std::wstring s;

    // ================= 报告头 =================
    s += L"════════════════════════════════════════════════════════════════════\r\n";
    s += L"             EP4MP · 导线平差成果报告(近似平差 + 最小二乘)\r\n";
    s += L"════════════════════════════════════════════════════════════════════\r\n";
    s += L"生成时间: " + nowString() + L"\r\n";
    s += L"导线类型: ";
    if (tr.isClosed()) s += L"闭合导线(末测段闭合至起点)\r\n";
    else if (tr.travType() == Traverse::kNetwork) s += L"导线网(最小二乘整体平差)\r\n";
    else s += L"附合导线\r\n";
    s += L"导线点数: " + fmtInt(n) + L"\r\n";
    s += L"已知点: " + pointList(tr, true) + L"\r\n";
    s += L"待定点: " + pointList(tr, false) + L"\r\n";

    // ================= 导线示意图 =================
    s += L"\r\n【导线示意图】\r\n";
    for (int i = 0; i < n; i++)
    {
        s += tr.points()[i].name;
        if (i < n - 1) s += L" ─────── ";
        else if (tr.isClosed()) s += L" ─────── " + tr.points()[0].name + L"(闭合)";
    }
    s += L"\r\n";

    // ================= 输入数据摘要 =================
    s += L"\r\n【输入数据摘要】\r\n";
    // 已知点
    s += L"已知点:\r\n";
    s += L"  点名     X(m)          Y(m)          H(m)\r\n";
    for (int i = 0; i < n; i++)
    {
        const auto& p = tr.points()[i];
        if (p.known)
            s += L"  " + padLeft(p.name, 8) + col(p.x, 3) + col(p.y, 3) + col(p.h, 3) + L"\r\n";
    }
    // 起终点方位角
    if (tr.points()[0].hasStartAz)
        s += L"起始边方位角 α起 = " + tr.points()[0].startAz.toDms() + L"\r\n";
    if (tr.points()[0].hasAzRef)
        s += L"(α起按起点与起始边终点坐标反算: 终点 X=" + fmtDouble(tr.points()[0].azRefX, 3)
             + L", Y=" + fmtDouble(tr.points()[0].azRefY, 3) + L")\r\n";
    if (tr.points()[n - 1].hasEndAz)
        s += L"终边方位角   α终 = " + tr.points()[n - 1].endAz.toDms() + L"\r\n";
    if (tr.points()[n - 1].hasEndAzRef)
        s += L"(α终按末点与终边起点坐标反算: 起点 X=" + fmtDouble(tr.points()[n - 1].endAzRefX, 3)
             + L", Y=" + fmtDouble(tr.points()[n - 1].endAzRefY, 3) + L")\r\n";
    s += L"观测方法: 测回法(ABBA顺序): ①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右\r\n";
    // 测站后视观测(盘左/盘右; 闭合导线首测站后视为闭合边方向)
    s += L"测站后视观测:\r\n";
    s += L"  测站   目标   盘左HR         盘左V         盘右HR         盘右V         直接β\r\n";
    for (int i = 0; i < n; i++)
    {
        if (!tr.isClosed() && i == 0) continue;      // 附合/网首点无后视
        const auto& b = tr.points()[i].back;
        int backIdx = tr.isClosed() && i == 0 ? n - 1 : i - 1;
        s += L"  " + padLeft(tr.points()[i].name, 8)
             + L"  " + padLeft(tr.points()[backIdx].name, 6)
             + L"  " + padLeft(b.faceL.hasHR ? b.faceL.HR.normalized().toDms() : L"—", 14)
             + L"  " + padLeft(b.faceL.hasV ? b.faceL.V.toDmsAbs() : L"—", 14)
             + L"  " + padLeft(b.faceR.hasHR ? b.faceR.HR.normalized().toDms() : L"—", 14)
             + L"  " + padLeft(b.faceR.hasV ? b.faceR.V.toDmsAbs() : L"—", 14)
             + L"  " + padLeft(b.hasBeta ? b.beta.normalized().toDms() : L"—", 14) + L"\r\n";
    }
    // 测段前视观测(盘左/盘右; 闭合导线含闭合边)
    s += L"测段前视观测:\r\n";
    s += L"  测段     盘左HR         盘左V         盘右HR         盘右V         斜距SD(m)   平距HD(m)   高差VD(m)\r\n";
    for (int i = 0; i < tr.sideCount(); i++)
    {
        const auto& o = tr.segs()[i];
        s += L"  " + padLeft(tr.sideLabel(i), 10)
             + L"  " + padLeft(o.faceL.hasHR ? o.faceL.HR.normalized().toDms() : L"—", 14)
             + L"  " + padLeft(o.faceL.hasV ? o.faceL.V.toDmsAbs() : L"—", 14)
             + L"  " + padLeft(o.faceR.hasHR ? o.faceR.HR.normalized().toDms() : L"—", 14)
             + L"  " + padLeft(o.faceR.hasV ? o.faceR.V.toDmsAbs() : L"—", 14)
             + L"  " + padLeft(o.hasSD ? fmtDouble(o.SD, 3) : L"—", 11)
             + L"  " + padLeft(o.hasHD ? fmtDouble(o.HD, 3) : L"—", 11)
             + L"  " + padLeft(o.hasVD ? fmtSigned(o.VD, 3) : L"—", 11) + L"\r\n";
    }

    // ================= 第一部分: 平面坐标近似平差 =================
    if (plane && plane->valid())
    {
        s += sectionTitle(L"第一部分  平面坐标近似平差结果");

        // ---- 【1】坐标方位角闭合差分配结果 ----
        s += L"\r\n【1】坐标方位角闭合差分配结果 (取至整秒)\r\n";
        // 半测回角值与盘位检核(2C)
        s += L"水平角观测检核(半测回/一测回角值, 2C限差 ±60″):\r\n";
        s += L"测站      半测回角值β左    半测回角值β右    一测回角值        前视2C(″)  后视2C(″)\r\n";
        for (const auto& r : plane->faceRows())
        {
            s += L"  " + padLeft(r.stn, 8)
                 + L"    " + padLeft(r.hasL ? fmtDms(r.betaL, 3) : L"—", 14)
                 + L"    " + padLeft(r.hasR ? fmtDms(r.betaR, 3) : L"—", 14)
                 + L"    " + fmtDms(r.betaMean, 3)
                 + L"      " + padLeft(r.hasForeTwoC ? fmtSignedInt(r.foreTwoCSec) : L"—", 7)
                 + L"     " + padLeft(r.hasBackTwoC ? fmtSignedInt(r.backTwoCSec) : L"—", 7) + L"\r\n";
        }
        s += L"观测角个数 n = " + fmtInt(plane->angleCount()) + L"\r\n";
        s += L"Σβ测(左角为正、右角为负) = " + plane->sumBetaObs().toDms()
             + L"    Σβ理 = " + plane->sumBetaTheo().toDms() + L"\r\n";
        s += L"角度闭合差 fβ = " + fmtSignedInt(plane->fBetaSec()) + L"″"
             + L"    限差 fβ容 = ±" + fmtDouble(plane->angleLimitSec(), 0) + L"″"
             + L"    结论: " + (plane->angleOk() ? L"合格" : L"超限!") + L"\r\n";
        s += L"测站      观测角值β         改正数v(″)    平差后角值\r\n";
        long long sumV = 0;
        for (const auto& r : plane->angleRows())
        {
            s += L"  " + padLeft(r.stn, 8) + L"    " + fmtDms(r.obs, 3)
                 + (r.leftAngle ? L"(左)" : L"(右)")
                 + L"    " + padLeft(fmtSignedInt(r.vSec), 7)
                 + L"      " + fmtDms(r.adj, 3)
                 + (r.leftAngle ? L"(左)" : L"(右)") + L"\r\n";
            sumV += r.vSec;
        }
        s += L"检核: Σv = " + fmtSignedInt(sumV) + L"″ = -fβ\r\n";

        // ---- 【2】各边坐标方位角计算结果(平差后) ----
        s += L"\r\n【2】各边坐标方位角计算结果(平差后) (度分秒, 取至整秒)\r\n";
        s += L"测段         坐标方位角 α\r\n";
        for (const auto& r : plane->azimuthRows())
            s += L"  " + padLeft(r.side, 10) + L"    " + fmtDms(r.azimuth, 3) + L"\r\n";

        // ---- 【3】坐标闭合差分配结果 ----
        s += L"\r\n【3】坐标闭合差分配结果\r\n";
        s += L"fx = ΣΔx - (X终-X起) = " + fmtSigned(plane->fx(), 3) + L" m\r\n";
        s += L"fy = ΣΔy - (Y终-Y起) = " + fmtSigned(plane->fy(), 3) + L" m\r\n";
        {
            bool hasMidKnown = false;
            for (int i = 1; i <= n - 2; i++)
                if (tr.points()[i].known) { hasMidKnown = true; break; }
            if (hasMidKnown)
                s += L"(导线含中间已知点: 改正数按相邻已知点分段分配, 中间已知点坐标保持不变)\r\n";
        }
        s += L"测段      观测Δx(m)   改正数vx(m)  平差后Δx(m)   观测Δy(m)   改正数vy(m)  平差后Δy(m)\r\n";
        for (const auto& r : plane->incRows())
        {
            s += L"  " + padLeft(r.side, 10)
                 + col(r.dxObs, 3) + col(r.vx, 3) + col(r.dxAdj, 3)
                 + col(r.dyObs, 3) + col(r.vy, 3) + col(r.dyAdj, 3) + L"\r\n";
        }

        // ---- 【4】各边坐标增量平差结果 ----
        s += L"\r\n【4】各边坐标增量平差结果 (米, 取小数点后3位)\r\n";
        s += L"测段         Δx(m)        Δy(m)\r\n";
        for (const auto& r : plane->incRows())
            s += L"  " + padLeft(r.side, 10) + col(r.dxAdj, 3) + col(r.dyAdj, 3) + L"\r\n";

        // ---- 【5】导线全长相对闭合差 ----
        s += L"\r\n【5】导线全长相对闭合差 (分子为1, 分母为整数)\r\n";
        s += L"导线全长闭合差 f = √(fx²+fy²) = " + fmtDouble(plane->fs(), 3) + L" m\r\n";
        s += L"导线总长 ΣD = " + fmtDouble(plane->sumD(), 3) + L" m\r\n";
        if (plane->relDenominator() > 0)
            s += L"相对闭合差 K = f/ΣD = 1/" + fmtInt(plane->relDenominator()) + L"\r\n";
        else
            s += L"相对闭合差 K = f/ΣD = 1/∞ (闭合差为 0)\r\n";
        if (plane->relLimitDen() > 0)
            s += L"限差 1/" + fmtInt((long long)plane->relLimitDen()) + L", 结论: " +
                 std::wstring(plane->relOk() ? L"合格" : L"超限!") + L"\r\n";

        // ---- 【6】各待定点坐标平差结果 ----
        s += L"\r\n【6】各待定点坐标平差结果 (米, 取小数点后3位)\r\n";
        s += L"点名         X(m)          Y(m)\r\n";
        for (const auto& r : plane->coordRows())
            s += L"  " + padLeft(r.pt, 8) + col(r.x, 3) + col(r.y, 3) + L"\r\n";
        s += L"检核: 由平差结果推算终点坐标与已知坐标之差 = ("
             + fmtDouble(plane->endComputedX() - tr.points()[n - 1].x, 3) + L", "
             + fmtDouble(plane->endComputedY() - tr.points()[n - 1].y, 3) + L") m\r\n";
    }

    // ================= 第二部分: 高程导线近似平差 =================
    if (elev && elev->valid())
    {
        s += sectionTitle(L"第二部分  高程导线近似平差结果");

        // ---- 竖直角取平均与指标差检核 ----
        s += L"\r\n竖直角取平均与指标差检核(高度角: α=(盘左V−盘右V)/2, i=(盘左V+盘右V)/2; "
             L"天顶距: α=90°−Z, i=(盘左V+盘右V)/2−180°; 指标差限差 ±15″):\r\n";
        bool anyV = false;
        for (int i = 0; i < n - 1; i++)
        {
            const auto& o = tr.segs()[i];
            if (o.faceL.hasV && o.faceR.hasV)
            {
                Angle mean, idx;
                o.meanVerticalAngle(mean, &idx);
                s += L"  " + padLeft(tr.sideLabel(i), 10)
                     + L"   α=" + padLeft(mean.toDmsAbs(), 14)
                     + L"   i=" + fmtSignedInt(idx.totalSecondsRounded()) + L"″"
                     + (std::llabs(idx.totalSecondsRounded()) > 15 ? L"  [超限]" : L"") + L"\r\n";
                anyV = true;
            }
        }
        if (!anyV)
            s += L"  (未输入盘左/盘右竖直角, 无需检核)\r\n";

        // ---- 往返对向观测检核(粗差筛查) ----
        {
            bool anyFB = false;
            for (int i = 0; i < n - 1; i++)
                if (tr.points()[i + 1].back.hasVD) anyFB = true;
            if (anyFB)
            {
                s += L"\r\n往返对向观测检核(往返较差限差 ±" + fmtDouble(kForthBackCoef, 0) + L"√L mm):\r\n";
                s += L"测段        往测高差(m)  返测高差(m)  往返较差(mm)  限差(mm)   结论\r\n";
                for (int i = 0; i < n - 1; i++)
                {
                    const BackObs& b = tr.points()[i + 1].back;
                    if (!b.hasVD) continue;
                    double fwd = 0.0, d = 0.0;
                    tr.segs()[i].effectiveVD(fwd);
                    tr.segs()[i].effectiveHD(d);
                    double diff = fwd + b.VD;
                    double lim = kForthBackCoef * std::sqrt(std::max(d, 0.0) / 1000.0);
                    bool ok = std::fabs(diff) * 1000.0 <= lim + 1e-9;
                    s += L"  " + padLeft(tr.sideLabel(i), 10)
                         + col(fwd, 3) + col(b.VD, 3) + col(diff * 1000.0, 1) + col(lim, 1)
                         + (ok ? L"   合格" : L"   超限!(粗差嫌疑)") + L"\r\n";
                }
                s += L"  (单向观测测段无往返较差检核, 高程平差直接采用往测高差)\r\n";
            }
        }

        // ---- 【1】高差改正数 ----
        s += L"\r\n【1】高差改正数 (米, 取小数点后3位)\r\n";
        s += L"全线高差闭合差 fh = Σh - (H终-H起) = " + fmtSigned(elev->fh(), 3) + L" m(信息)\r\n";
        // 分段高差闭合差检核(相邻已知点分段; 超限段不分配改正数, 提示粗差嫌疑)
        s += L"分段高差闭合差检核(相邻已知点分段, 限差 ±" + fmtDouble(elev->fhCoef(), 1)
             + L"√L mm):\r\n";
        s += L"分段         链长(m)      fh(mm)        限差(mm)      结论\r\n";
        for (const auto& c : elev->chainRows())
        {
            s += L"  " + padLeft(c.label, 10) + col(c.sumD, 3)
                 + col(c.fh * 1000.0, 1) + col(c.limitMm, 1)
                 + (c.ok ? L"   合格"
                         : L"   超限!(" + c.reason + L", 未分配改正)") + L"\r\n";
        }
        s += L"测段      距离D(m)     观测高差h(m)  改正数v(m)   平差后高差(m)\r\n";
        for (const auto& r : elev->rows())
            s += L"  " + padLeft(r.side, 10)
                 + col(r.D, 3) + col(r.hObs, 3) + col(r.v, 3) + col(r.hAdj, 3)
                 + (r.overLimit ? L"  [超限未分配]" : L"")
                 + (r.forthBackBad ? L"  [往返较差超限]" : L"") + L"\r\n";
        if (elev->anyChainOver())
            s += L"(合格段已独立完成平差与高程推算; 超限段保留原观测高差, 高程成果不可用, 请重测后重新计算)\r\n";

        // ---- 【2】高差平差值 ----
        s += L"\r\n【2】高差平差值 (米, 取小数点后3位)\r\n";
        s += L"测段        平差后高差(m)\r\n";
        for (const auto& r : elev->rows())
            s += L"  " + padLeft(r.side, 10) + col(r.hAdj, 3)
                 + (r.overLimit ? L"  (参考值)" : L"") + L"\r\n";

        // ---- 【3】高程平差值 ----
        s += L"\r\n【3】高程平差值 (米, 取小数点后3位)\r\n";
        s += L"点名         H(m)\r\n";
        for (const auto& r : elev->coords())
            s += L"  " + padLeft(r.pt, 8) + col(r.h, 3)
                 + (r.provisional ? L"  (超限段参考值, 成果不可用)" : L"") + L"\r\n";
        s += L"检核: 推算终点高程与已知高程之差 = "
             + fmtDouble(elev->endComputedH() - tr.points()[n - 1].h, 3) + L" m\r\n";

        // ---- 【4】高程单位权中误差 ----
        s += L"\r\n【4】高程单位权中误差 (毫米, 取小数点后1位)\r\n";
        s += L"权 p = 1/D(km)\r\n";
        s += L"[pvv] = " + fmtDouble(elev->pvv(), 1) + L" mm²" + (elev->muValid() ? L"" : L"(仅合格段)") + L"\r\n";
        if (elev->muValid())
            s += L"单位权中误差 μ = ±√([pvv]/(n-1)) = ±" + fmtDouble(elev->unitWeightErrorMm(), 1) + L" mm\r\n";
        else
            s += L"单位权中误差 μ = 不评定(存在超限段: 异常值不参与精度统计, 建议重测后重新计算)\r\n";
    }

    // ================= 第三部分: 最小二乘精密平差 =================
    if (ls && ls->valid())
    {
        s += sectionTitle(L"第三部分  最小二乘精密平差(严密平差)");
        s += L"先验中误差: 水平角 ±5″, 方位角 ±5″, 距离 ±(2mm+3ppm·D), 高差 ±5mm\r\n";
        s += L"平面观测数=" + fmtInt(ls->angleObsCount() + ls->distObsCount() + ls->azObsCount())
             + L", 平面多余观测数=" + fmtInt(ls->redundancyPlane())
             + L"; 高程观测数=" + fmtInt(ls->vdObsCount())
             + L", 高程多余观测数=" + fmtInt(ls->redundancyElev())
             + L"; 迭代次数=" + fmtInt(ls->iterations()) + L"\r\n";
        // 平差后坐标与点位中误差
        s += L"\r\n平差后坐标与点位中误差(已知点固定):\r\n";
        s += L"点名         X(m)          Y(m)          H(m)        σx(mm)   σy(mm)   σh(mm)\r\n";
        for (const auto& p : ls->points())
        {
            s += L"  " + padLeft(p.name, 10) + col(p.x, 3) + col(p.y, 3) + col(p.h, 3)
                 + col(p.sx, 1) + col(p.sy, 1) + col(p.sh, 1) + L"\r\n";
        }
        // 角度/方位角观测残差
        if (!ls->angles().empty() || !ls->azimuths().empty())
        {
            s += L"\r\n角度/方位角观测残差(″):\r\n";
            s += L"类型   测站      后视      前视      观测值         平差值         残差\r\n";
            for (const auto& a : ls->angles())
            {
                const LsPoint& sp = ls->points()[a.stn];
                const LsPoint& bp = ls->points()[a.back];
                const LsPoint& fp = ls->points()[a.fore];
                double af = std::atan2(fp.x - sp.x, fp.y - sp.y) / kPi * 180.0;
                double ab = std::atan2(bp.x - sp.x, bp.y - sp.y) / kPi * 180.0;
                double comp = af - ab;
                while (comp > 180.0) comp -= 360.0;
                while (comp <= -180.0) comp += 360.0;
                s += L"角度   " + padLeft(sp.name, 8) + L"  " + padLeft(bp.name, 8) + L"  " + padLeft(fp.name, 8)
                     + L"  " + padLeft(a.value.toDms(), 14) + L"  " + padLeft(Angle(comp).normalized().toDms(), 14)
                     + L"  " + padLeft(fmtSigned(a.residualSec, 1), 9) + L"\r\n";
            }
            for (const auto& z : ls->azimuths())
            {
                const LsPoint& ap = ls->points()[z.from];
                const LsPoint& bp = ls->points()[z.to];
                double comp = std::atan2(bp.x - ap.x, bp.y - ap.y) / kPi * 180.0;
                s += L"方位角 " + padLeft(ap.name, 8) + L"  —" + L"          " + padLeft(bp.name, 8)
                     + L"  " + padLeft(z.value.toDms(), 14) + L"  " + padLeft(Angle(comp).normalized().toDms(), 14)
                     + L"  " + padLeft(fmtSigned(z.residualSec, 1), 9) + L"\r\n";
            }
        }
        // 距离残差
        if (!ls->dists().empty())
        {
            s += L"\r\n距离观测残差(mm):\r\n";
            s += L"测段        观测值(m)     平差值(m)    残差(mm)   先验中误差(mm)\r\n";
            for (const auto& d : ls->dists())
            {
                const LsPoint& ap = ls->points()[d.from];
                const LsPoint& bp = ls->points()[d.to];
                double comp = std::hypot(bp.x - ap.x, bp.y - ap.y);
                s += L"  " + padLeft(ap.name + L"→" + bp.name, 10)
                     + col(d.value, 3) + col(comp, 3) + col(d.residualMm, 1) + col(d.sigmaMm, 1) + L"\r\n";
            }
        }
        // 高差残差
        if (!ls->vds().empty())
        {
            s += L"\r\n高差观测残差(mm):\r\n";
            s += L"测段        观测值(m)     平差值(m)    残差(mm)   先验中误差(mm)\r\n";
            for (const auto& v : ls->vds())
            {
                const LsPoint& ap = ls->points()[v.from];
                const LsPoint& bp = ls->points()[v.to];
                double comp = bp.h - ap.h;
                s += L"  " + padLeft(ap.name + L"→" + bp.name, 10)
                     + col(v.value, 3) + col(comp, 3) + col(v.residualMm, 1) + col(v.sigmaMm, 1) + L"\r\n";
            }
        }
        s += L"\r\n单位权中误差(后验): 平面 σ0 = " + fmtDouble(ls->sigma0Plane(), 2)
             + L", 高程 σ0 = " + fmtDouble(ls->sigma0Elev(), 2) + L"\r\n";
    }

    // ================= 误差评定(按所选标准) =================
    if (spec && spec->kDenom > 0)
    {
        s += sectionTitle(L"误差评定 (标准: " + spec->name + L")");
        bool allOk = true;
        bool hasPlane = plane && plane->valid();
        RawClosures rc;
        if (!hasPlane) rc = computeRawClosures(tr);   // 闭合导线/导线网
        // ① 角度闭合差
        if (hasPlane)
        {
            double lim = plane->angleLimitSec();
            s += L"① 角度闭合差: |fβ| = " + fmtSignedInt(plane->fBetaSec()) + L"″   限差 ±"
                 + fmtDouble(lim, 0) + L"″    " + (plane->angleOk() ? L"合格" : L"超限!") + L"\r\n";
            if (!plane->angleOk()) allOk = false;
        }
        else if (rc.hasFBeta)
        {
            int k = tr.isClosed() ? n : n - 2;
            double lim = spec->fBetaCoef * std::sqrt((double)std::max(k, 1));
            bool ok = std::llabs(rc.fBetaSec) <= lim + 1e-9;
            s += L"① 角度闭合差: |fβ| = " + fmtSignedInt(rc.fBetaSec) + L"″   限差 ±"
                 + fmtDouble(lim, 0) + L"″    " + (ok ? L"合格" : L"超限!") + L"\r\n";
            if (!ok) allOk = false;
        }
        else if (tr.travType() == Traverse::kNetwork)
        {
            s += L"① 角度闭合差: 导线网无起终方位角, 不评定(由最小二乘整体平差检核)\r\n";
        }
        // ② 全长相对闭合差
        if (hasPlane)
        {
            s += L"② 导线全长相对闭合差: K = 1/" + fmtInt(plane->relDenominator())
                 + L"   限差 1/" + fmtInt((long long)spec->kDenom) + L"    "
                 + (plane->relOk() ? L"合格" : L"超限!") + L"\r\n";
            if (!plane->relOk()) allOk = false;
        }
        else if (rc.hasK)
        {
            long long den = (rc.fs > 1e-12) ? (long long)std::llround(rc.sumD / rc.fs) : 0;
            bool ok = rc.fs <= 1e-12 || (rc.fs / std::max(rc.sumD, 1e-12) <= 1.0 / spec->kDenom);
            s += L"② 导线全长相对闭合差: K = 1/" + fmtInt(den)
                 + L"   限差 1/" + fmtInt((long long)spec->kDenom) + L"    "
                 + (ok ? L"合格" : L"超限!") + L"\r\n";
            if (!ok) allOk = false;
        }
        // ③ 高差闭合差(标准评定高程时): 相邻已知点分段检核, 超限段粗差预警
        if (elev && elev->valid() && spec->fhCoef > 0)
        {
            int overCount = 0;
            for (const auto& c : elev->chainRows())
                if (!c.ok) overCount++;
            s += L"③ 高差闭合差(分段检核): 分段 " + fmtInt((int)elev->chainRows().size())
                 + L" 段, 超限 " + fmtInt(overCount) + L" 段    ";
            if (overCount == 0)
            {
                s += L"合格\r\n";
            }
            else
            {
                s += L"超限!\r\n";
                for (const auto& c : elev->chainRows())
                {
                    if (!c.ok)
                        s += L"   超限段: " + c.label + L"(fh=" + fmtSigned(c.fh * 1000.0, 1)
                             + L"mm, 限差±" + fmtDouble(c.limitMm, 1) + L"mm)  粗差嫌疑, 建议重测!\r\n";
                }
                allOk = false;
            }
        }
        else if (rc.hasFh && spec->fhCoef > 0)
        {
            double lim = spec->fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0);
            bool ok = std::fabs(rc.fh) * 1000.0 <= lim + 1e-9;
            s += L"③ 高差闭合差: |fh| = " + fmtDouble(std::fabs(rc.fh) * 1000.0, 1) + L" mm   限差 ±"
                 + fmtDouble(lim, 1) + L" mm    " + (ok ? L"合格" : L"超限!") + L"\r\n";
            if (!ok) allOk = false;
        }
        // ④ 盘位差(2C, 限差 ±60″)与竖盘指标差(限差 ±15″)超限项数(全部测站盘位)
        int twoCBad = 0, indexBad = 0;
        for (int i = 0; i < tr.sideCount(); i++)
        {
            const Observation& o = tr.segs()[i];
            if (o.faceL.hasHR && o.faceR.hasHR)
            {
                long long c2 = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                if (std::llabs(c2) > 60) twoCBad++;
            }
            if (o.faceL.hasV && o.faceR.hasV)
            {
                Angle idx;
                if (verticalIndexError(o.faceL, o.faceR, idx) &&
                    std::llabs(idx.totalSecondsRounded()) > 15) indexBad++;
            }
        }
        for (int i = 0; i < n; i++)
        {
            const BackObs& b = tr.points()[i].back;
            if (b.faceL.hasHR && b.faceR.hasHR)
            {
                long long c2 = (b.faceL.HR - (b.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                if (std::llabs(c2) > 60) twoCBad++;
            }
            if (b.faceL.hasV && b.faceR.hasV)
            {
                Angle idx;
                if (verticalIndexError(b.faceL, b.faceR, idx) &&
                    std::llabs(idx.totalSecondsRounded()) > 15) indexBad++;
            }
        }
        s += L"④ 盘位差 2C(限差±60″)超限项: " + fmtInt(twoCBad)
             + L"    竖盘指标差(限差±15″)超限项: " + fmtInt(indexBad) + L"\r\n";
        if (twoCBad > 0 || indexBad > 0)
            s += L"   注意: 超限的测回应按规范重测后重新计算。\r\n";
        s += L"综合结论: " + std::wstring(allOk ? L"全部合格" : L"存在超限项!") + L"\r\n";
    }

    s += L"\r\n" + sepLine() + L"\r\n";
    s += L"报告结束\r\n";
    return s;
}

// ---------------------------------------------------------------------
// 组装"平差后完美数据"CSV(单独的结果文件)
// ---------------------------------------------------------------------
namespace
{
    // CSV 字段转义(含逗号/引号时加引号)
    std::wstring csvField(const std::wstring& v)
    {
        if (v.find(L',') == std::wstring::npos && v.find(L'"') == std::wstring::npos)
            return v;
        std::wstring out = L"\"";
        for (wchar_t c : v)
        {
            if (c == L'"') out += L"\"\"";
            else out += c;
        }
        out += L"\"";
        return out;
    }
}

std::wstring buildAdjustedCsv(const Traverse& tr,
                              const PlaneAdjustment* plane,
                              const ElevationAdjustment* elev,
                              const LimitSpec* spec,
                              const LeastSquaresAdjust* ls)
{
    int n = tr.n();
    int sides = tr.sideCount();
    std::wstring s;
    s += L"EP4MP 导线平差后成果数据(CSV)\r\n";
    s += L"生成时间," + csvField(nowString()) + L"\r\n";
    s += L"导线类型," + csvField(tr.isClosed() ? L"闭合导线"
                               : (tr.travType() == Traverse::kNetwork ? L"导线网" : L"附合导线")) + L"\r\n";
    if (spec && spec->kDenom > 0)
        s += L"误差评定标准," + csvField(spec->name) + L"\r\n";
    else
        s += L"误差评定标准,不评定\r\n";

    // ---- 闭合差与评定 ----
    if (plane && plane->valid())
    {
        s += L"角度闭合差 fβ(″)," + fmtSignedInt(plane->fBetaSec())
             + L",限差(″)," + fmtDouble(plane->angleLimitSec(), 0)
             + L"," + std::wstring(plane->angleOk() ? L"合格" : L"超限") + L"\r\n";
        s += L"导线全长相对闭合差,1/" + fmtInt(plane->relDenominator())
             + L",限差,1/" + fmtInt((long long)(plane->relLimitDen() > 0 ? plane->relLimitDen() : 4000.0))
             + L"," + std::wstring(plane->relOk() ? L"合格" : L"超限") + L"\r\n";
    }
    else
    {
        RawClosures rc = computeRawClosures(tr);
        if (rc.hasFBeta)
        {
            int k = tr.isClosed() ? n : n - 2;
            double lim = spec ? spec->fBetaCoef * std::sqrt((double)std::max(k, 1)) : 0.0;
            s += L"角度闭合差 fβ(″)," + fmtSignedInt(rc.fBetaSec) + L",限差(″)," + fmtDouble(lim, 0)
                 + L"," + std::wstring(std::llabs(rc.fBetaSec) <= lim + 1e-9 ? L"合格" : L"超限") + L"\r\n";
        }
        if (rc.hasK)
        {
            long long den = (rc.fs > 1e-12) ? (long long)std::llround(rc.sumD / rc.fs) : 0;
            double kd = (spec && spec->kDenom > 0) ? spec->kDenom : 4000.0;
            s += L"导线全长相对闭合差,1/" + fmtInt(den) + L",限差,1/" + fmtInt((long long)kd)
                 + L"," + std::wstring(rc.fs <= 1e-12 || rc.fs / std::max(rc.sumD, 1e-12) <= 1.0 / kd ? L"合格" : L"超限") + L"\r\n";
        }
    }
    if (elev && elev->valid())
    {
        s += L"高差闭合差 fh(mm)," + fmtDouble(elev->fh() * 1000.0, 1)
             + L",限差(mm)," + fmtDouble(elev->fhLimitMm(), 1)
             + L"," + std::wstring(elev->fhOk() ? L"合格" : L"超限") + L"\r\n";
        for (const auto& c : elev->chainRows())
            s += L"分段高差闭合差," + csvField(c.label) + L"," + fmtDouble(c.fh * 1000.0, 1)
                 + L",限差(mm)," + fmtDouble(c.limitMm, 1)
                 + L"," + std::wstring(c.ok ? L"合格" : L"超限") + L"\r\n";
        if (elev->muValid())
            s += L"高程单位权中误差 μ(mm)," + fmtDouble(elev->unitWeightErrorMm(), 1) + L"\r\n";
        else
            s += L"高程单位权中误差 μ,不评定(存在超限段)\r\n";
    }
    else if (ls && ls->valid() && spec && spec->fhCoef > 0)
    {
        RawClosures rc = computeRawClosures(tr);
        if (rc.hasFh)
        {
            double lim = spec->fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0);
            s += L"高差闭合差 fh(mm)," + fmtDouble(rc.fh * 1000.0, 1)
                 + L",限差(mm)," + fmtDouble(lim, 1)
                 + L"," + std::wstring(std::fabs(rc.fh) * 1000.0 <= lim + 1e-9 ? L"合格" : L"超限") + L"\r\n";
        }
    }
    if (ls && ls->valid())
    {
        s += L"单位权中误差(后验) 平面," + fmtDouble(ls->sigma0Plane(), 2)
             + L",高程," + fmtDouble(ls->sigma0Elev(), 2) + L"\r\n";
    }
    s += L"\r\n";

    // ---- 导线点成果(平差后坐标/高程) ----
    s += L"【导线点成果】\r\n";
    s += L"序号,点名,类型,平差后X(m),平差后Y(m),平差后H(m)";
    if (ls && ls->valid()) s += L",σx(mm),σy(mm),σh(mm)";
    s += L"\r\n";
    size_t ci = 0;
    const auto& rows = plane ? plane->coordRows() : std::vector<PlaneCoordRow>();
    for (int i = 0; i < n; i++)
    {
        const TraversePoint& p = tr.points()[i];
        double x = p.x, y = p.y;
        if (ls && ls->valid())
        {
            x = ls->points()[i].x;
            y = ls->points()[i].y;
        }
        else if (!p.known && ci < rows.size())
        {
            x = rows[ci].x;
            y = rows[ci].y;
            ci++;
        }
        double h = p.h;
        if (ls && ls->valid())
        {
            h = ls->points()[i].h;
        }
        else if (!p.known && elev)
        {
            // 高程平差结果按待定点顺序取
            const auto& erows = elev->coords();
            // 重新按顺序定位(与平面相同的待定点序号)
            int ui = 0;
            for (int k = 0; k < i; k++)
                if (!tr.points()[k].known) ui++;
            if (ui < (int)erows.size()) h = erows[ui].h;
        }
        s += fmtInt(i + 1) + L"," + csvField(p.name) + L","
             + std::wstring(p.known ? L"已知点" : L"待定点") + L","
             + fmtDouble(x, 3) + L"," + fmtDouble(y, 3) + L"," + fmtDouble(h, 3);
        if (ls && ls->valid())
            s += L"," + fmtDouble(ls->points()[i].sx, 1) + L"," + fmtDouble(ls->points()[i].sy, 1)
                 + L"," + fmtDouble(ls->points()[i].sh, 1);
        s += L"\r\n";
    }
    s += L"\r\n";

    // ---- 测段成果(平差后方位角/边长/增量/高差) ----
    if ((plane && plane->valid()) || (ls && ls->valid()))
    {
        s += L"【测段成果】\r\n";
        s += L"测段,平差后方位角,平差后边长(m),平差后Δx(m),平差后Δy(m)";
        if (elev && elev->valid()) s += L",平差后高差(m)";
        if (ls && ls->valid()) s += L",平差后高差(m)";
        s += L"\r\n";
        const auto& az = plane ? plane->azimuthRows() : std::vector<PlaneAzimuthRow>();
        const auto& inc = plane ? plane->incRows() : std::vector<PlaneIncRow>();
        const auto& erows = elev ? elev->rows() : std::vector<ElevRow>();
        for (int i = 0; i < sides; i++)
        {
            s += csvField(tr.sideLabel(i)) + L",";
            if (ls && ls->valid())
            {
                const LsPoint& a = ls->points()[i];
                const LsPoint& b = ls->points()[tr.sideEndIndex(i)];
                double dx = b.x - a.x, dy = b.y - a.y;
                Angle azv(std::atan2(dx, dy) * 180.0 / kPi);
                s += fmtDms(azv.normalized(), 3) + L"," + fmtDouble(std::hypot(dx, dy), 3)
                     + L"," + fmtDouble(dx, 3) + L"," + fmtDouble(dy, 3);
            }
            else
            {
                s += (i < (int)az.size() ? fmtDms(az[i].azimuth, 3) : std::wstring(L"—")) + L",";
                if (i < (int)inc.size())
                {
                    double d = std::hypot(inc[i].dxAdj, inc[i].dyAdj);
                    s += fmtDouble(d, 3) + L"," + fmtDouble(inc[i].dxAdj, 3) + L"," + fmtDouble(inc[i].dyAdj, 3);
                }
                else
                {
                    s += L"—,—,—";
                }
            }
            if (elev && elev->valid())
                s += L"," + (i < (int)erows.size() ? fmtDouble(erows[i].hAdj, 3) : std::wstring(L"—"));
            if (ls && ls->valid())
                s += L"," + fmtDouble(ls->points()[tr.sideEndIndex(i)].h - ls->points()[i].h, 3);
            s += L"\r\n";
        }
        s += L"\r\n";

        // ---- 测站角成果(平差后角值) ----
        if (plane && plane->valid())
        {
            s += L"【测站角成果】\r\n";
            s += L"测站,角类型,观测角值,改正数(″),平差后角值\r\n";
            for (const auto& r : plane->angleRows())
            {
                s += csvField(r.stn) + L"," + std::wstring(r.leftAngle ? L"左角" : L"右角") + L","
                     + fmtDms(r.obs, 3) + L"," + fmtSignedInt(r.vSec) + L","
                     + fmtDms(r.adj, 3) + L"\r\n";
            }
        }
    }
    s += L"\r\n(本文件为平差计算后自动修正的导线成果数据, 可直接用于后续成图或复算)\r\n";
    return s;
}

// ---------------------------------------------------------------------
// 各测站观测数据合限检查(2C 限差 ±60″, 竖盘指标差限差 ±15″);
// 全部合限返回 true, 否则 details 逐项列出超限位置与数值
// ---------------------------------------------------------------------
bool perStationWithinLimits(const Traverse& tr, std::wstring& details)
{
    details.clear();
    int bad2C = 0, badIdx = 0;
    int n = tr.n();
    for (int i = 0; i < tr.sideCount(); i++)
    {
        const Observation& o = tr.segs()[i];
        if (o.faceL.hasHR && o.faceR.hasHR)
        {
            long long c2 = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
            if (std::llabs(c2) > 60)
            {
                bad2C++;
                details += L"测段 " + tr.sideLabel(i) + L" 前视2C=" + fmtSignedInt(c2) + L"″; ";
            }
        }
        if (o.faceL.hasV && o.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(o.faceL, o.faceR, idx))
            {
                long long isec = idx.totalSecondsRounded();
                if (std::llabs(isec) > 15)
                {
                    badIdx++;
                    details += L"测段 " + tr.sideLabel(i) + L" 指标差=" + fmtSignedInt(isec) + L"″; ";
                }
            }
        }
    }
    for (int i = 0; i < n; i++)
    {
        if (!tr.isClosed() && i == 0) continue;   // 附合/网首点无后视观测
        const BackObs& b = tr.points()[i].back;
        if (b.faceL.hasHR && b.faceR.hasHR)
        {
            long long c2 = (b.faceL.HR - (b.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
            if (std::llabs(c2) > 60)
            {
                bad2C++;
                details += L"测站 " + tr.points()[i].name + L" 后视2C=" + fmtSignedInt(c2) + L"″; ";
            }
        }
        if (b.faceL.hasV && b.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(b.faceL, b.faceR, idx))
            {
                long long isec = idx.totalSecondsRounded();
                if (std::llabs(isec) > 15)
                {
                    badIdx++;
                    details += L"测站 " + tr.points()[i].name + L" 指标差=" + fmtSignedInt(isec) + L"″; ";
                }
            }
        }
    }
    return bad2C == 0 && badIdx == 0;
}

// ---------------------------------------------------------------------
// 反解平差结果为自洽的"完美"导线(供迭代精算重新计算)
// ---------------------------------------------------------------------
bool buildAdjustedTraverse(Traverse& dst, const Traverse& src,
                           const PlaneAdjustment* plane,
                           const ElevationAdjustment* elev)
{
    if (!plane || !plane->valid() || src.n() < 2) return false;
    int n = src.n();
    dst.setup(n);
    dst.standardIdx = src.standardIdx;
    dst.errorPct = src.errorPct;

    // ---- 1. 各点平差后平面坐标/高程(已知点保留原值, 待定点取平差结果) ----
    std::vector<double> px(n, 0.0), py(n, 0.0), ph(n, 0.0);
    {
        size_t ci = 0;
        const auto& rows = plane->coordRows();
        for (int i = 0; i < n; i++)
        {
            if (src.points()[i].known)
            {
                px[i] = src.points()[i].x;
                py[i] = src.points()[i].y;
            }
            else if (ci < rows.size())
            {
                px[i] = rows[ci].x;
                py[i] = rows[ci].y;
                ci++;
            }
            else
            {
                return false;
            }
        }
    }
    // 各点平差后高程: 已知点保留原值; 待定点按"相邻已知点分段"强制闭合分配
    // (迭代精算的修复语义: 即使某段原始闭合差超限, 也按已知点反解出自洽高差,
    //  与平差计算中的"超限段不分配改正数"互不干扰)
    for (int i = 0; i < n; i++) ph[i] = src.points()[i].h;
    {
        int a = 0;
        while (a < n - 1)
        {
            int b = a + 1;
            while (b < n - 1 && !src.points()[b].known) b++;
            double sumC = 0.0, fhC = 0.0;
            std::vector<double> hv(b - a, 0.0), dv(b - a, 0.0);
            for (int i = a; i < b; i++)
            {
                double h = 0.0, d = 0.0;
                src.segs()[i].effectiveVD(h);
                src.segs()[i].effectiveHD(d);
                hv[i - a] = h;
                dv[i - a] = d;
                fhC += h;
                sumC += d;
            }
            fhC -= (src.points()[b].h - src.points()[a].h);
            double sumAh = 0.0;
            for (int i = a; i < b; i++)
            {
                double v = (sumC > 0.0) ? -fhC * dv[i - a] / sumC : -fhC / (double)(b - a);
                hv[i - a] = std::floor((hv[i - a] + v) * 1000.0 + 0.5) / 1000.0;
                sumAh += hv[i - a];
            }
            hv[b - 1 - a] += (src.points()[b].h - src.points()[a].h) - sumAh;
            double H = src.points()[a].h;
            for (int i = a; i < b; i++)
            {
                H += hv[i - a];
                if (i + 1 < b && !src.points()[i + 1].known)
                    ph[i + 1] = H;
            }
            a = b;
        }
    }

    // ---- 2. 由平差后坐标反解方位角/边长/高差(保证重算闭合差严格为零) ----
    // 方位角约定与"坐标反算"一致: α = atan2(ΔX, ΔY)
    std::vector<Angle> az(n - 1);
    for (int i = 0; i < n - 1; i++)
        az[i] = Angle(std::atan2(px[i + 1] - px[i], py[i + 1] - py[i]) * 180.0 / kPi).normalized();
    // 中间测站平差后角值: 左角 β = α后 − α前 + 180°; 右角 β = α前 − α后 + 180°
    std::vector<Angle> beta(n - 1);
    for (int i = 1; i <= n - 2; i++)
    {
        beta[i] = src.points()[i].leftAngle
            ? (az[i] - az[i - 1] + Angle(180.0)).normalized()
            : (az[i - 1] - az[i] + Angle(180.0)).normalized();
    }

    // ---- 3. 导线点(全部作为修正后的已知坐标) ----
    for (int i = 0; i < n; i++)
    {
        TraversePoint& p = dst.points()[i];
        p.name = src.points()[i].name;
        p.known = true;
        p.x = px[i];
        p.y = py[i];
        p.h = ph[i];
        p.leftAngle = src.points()[i].leftAngle;
        p.back = src.points()[i].back;
        if (i == 0)
        {
            p.hasStartAz = true;
            p.startAz = az[0];
        }
        else if (i == n - 1)
        {
            p.hasEndAz = true;
            p.endAz = az[n - 2];
        }
    }

    // ---- 4. 后视盘位: 指标差归零; 末点后视 2C 超限时压回 ±60″ ----
    for (int i = 1; i < n; i++)
    {
        TraversePoint& p = dst.points()[i];
        if (p.back.faceL.hasV && p.back.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(p.back.faceL, p.back.faceR, idx))
            {
                double isec = idx.totalSecondsRounded() / 3600.0;
                p.back.faceL.V = p.back.faceL.V - isec;
                p.back.faceR.V = p.back.faceR.V - isec;
            }
        }
        if (i == n - 1 && p.back.faceL.hasHR && p.back.faceR.hasHR)
        {
            long long c2b = (p.back.faceL.HR - (p.back.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
            if (std::llabs(c2b) > 60)
            {
                long long shift = c2b - ((c2b > 0) ? 60 : -60);
                p.back.faceR.HR = p.back.faceR.HR + (shift / 3600.0);
            }
        }
    }

    // ---- 5. 前视盘位修正 ----
    // a) 指标差归零;
    // b) 中间测站: 半测回角值分别平移到平差后角值(β左=β右=β), 前后视盘右同量
    //    平移使前视 2C 与后视 2C 同时归零(一测回角值与半测回方向值不变);
    // c) 首/末测段: 前视 2C 超限时压回 ±60″
    for (int i = 0; i < n - 1; i++)
    {
        Observation& o = dst.segs()[i];
        o = src.segs()[i];
        const Observation& so = src.segs()[i];
        const BackObs& sb = src.points()[i].back;
        TraversePoint& bp = dst.points()[i];

        // 指标差修正(前视 V 对, 自动识别天顶距/高度角)
        if (so.faceL.hasV && so.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(so.faceL, so.faceR, idx))
            {
                double isec = idx.totalSecondsRounded() / 3600.0;
                o.faceL.V = so.faceL.V - isec;
                o.faceR.V = so.faceR.V - isec;
            }
        }
        if (i >= 1 && i <= n - 2)
        {
            bool hasL = so.faceL.hasHR && sb.faceL.hasHR;
            bool hasR = so.faceR.hasHR && sb.faceR.hasHR;
            if (hasL || hasR)
            {
                Angle bL, bR;
                if (hasL) bL = (so.faceL.HR - sb.faceL.HR).normalized();
                if (hasR) bR = (so.faceR.HR - sb.faceR.HR).normalized();
                // 半测回角值分别平移到平差后角值(盘左/盘右前视读数各自平移)
                if (hasL) o.faceL.HR = so.faceL.HR + (beta[i].deg() - bL.deg());
                if (hasR) o.faceR.HR = so.faceR.HR + (beta[i].deg() - bR.deg());
                // 2C 归零: 平移后前视 2C 与后视 2C 已相等, 前后视盘右同量平移
                long long c2f = 0, c2b = 0;
                bool hF = o.faceL.hasHR && o.faceR.hasHR;
                bool hB = bp.back.faceL.hasHR && bp.back.faceR.hasHR;
                if (hF) c2f = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                if (hB) c2b = (bp.back.faceL.HR - (bp.back.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                long long c = 0;
                if (hF && hB) c = (c2f + c2b) / 2;
                else if (hF) c = c2f;
                else if (hB) c = c2b;
                if (c != 0)
                {
                    double sdeg = c / 3600.0;
                    if (o.faceR.hasHR) o.faceR.HR = o.faceR.HR + sdeg;
                    if (bp.back.faceR.hasHR) bp.back.faceR.HR = bp.back.faceR.HR + sdeg;
                }
            }
            else if (!sb.hasBeta)
            {
                // 无盘位数据: 退回直接水平角
                bp.back.hasBeta = true;
                bp.back.beta = beta[i];
            }
        }
        else
        {
            // 首/末测段: 前视 2C 超限时压回 ±60″
            if (o.faceL.hasHR && o.faceR.hasHR)
            {
                long long c2f = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                if (std::llabs(c2f) > 60)
                {
                    long long shift = c2f - ((c2f > 0) ? 60 : -60);
                    o.faceR.HR = o.faceR.HR + (shift / 3600.0);
                }
            }
        }
    }

    // ---- 6. 距离与高差: 由平差后坐标/高程反解(与方位角严格自洽) ----
    for (int i = 0; i < n - 1; i++)
    {
        Observation& o = dst.segs()[i];
        o.hasSD = false;
        o.hasHD = true;
        o.HD = std::hypot(px[i + 1] - px[i], py[i + 1] - py[i]);
        o.hasVD = true;
        o.VD = ph[i + 1] - ph[i];
    }
    return true;
}

// ---------------------------------------------------------------------
// 随机现实化: 在零误差修正数据上叠加符合现场限差的微小随机误差
// ---------------------------------------------------------------------
namespace
{
    // 进程级随机数发生器(每次运行结果略有不同, 模拟真实观测)
    std::mt19937& noiseRng()
    {
        static std::mt19937 rng([]() -> uint32_t
        {
            std::random_device rd;
            for (int i = 0; i < 8; i++)
            {
                uint32_t v = rd();
                if (v != 0) return v;
            }
            return 0x9E3779B9u;
        }());
        return rng;
    }

    // 在零误差修正数据 t 上叠加随机扰动(取对应限差的 pct% 作为幅度上限,
    // 幅度再随 scale 缩放):
    //   一测回角值 ±[0.15,0.4]·pct·fβ容、2C ±[0.15,0.7]·pct·60″、
    //   竖盘指标差 ±[0.15,0.7]·pct·15″、
    //   平距 ±[0.15,0.6]·pct·(ΣD/N)/√m、高差 ±[0.15,0.6]·pct·(fh容)/√m
    void injectNoise(Traverse& t, double scale, int pct,
                     double fBetaLimitSec, double kDen, double sumD,
                     double fhLimitMm)
    {
        double s = pct / 100.0;
        if (s <= 0.0) return;
        std::mt19937& rng = noiseRng();
        auto uni = [&](double lo, double hi) -> double
        {
            std::uniform_real_distribution<double> d(lo, hi);
            return d(rng);
        };
        auto rsign = [&]() -> double { return (rng() & 1) ? 1.0 : -1.0; };
        int n = t.n();
        int m = std::max(t.sideCount(), 1);
        double perSegK = (kDen > 0.0 && sumD > 0.0) ? (sumD / kDen) / std::sqrt((double)m) : 0.0;  // 平面闭合差预算/段
        double perSegH = (fhLimitMm / 1000.0) / std::sqrt((double)m);                             // 高程闭合差预算/段

        // ---- 中间测站: 一测回角值加 δ, 2C 取随机小值 ----
        // 构造方式(保持后视盘左不变): 后视盘右 = 盘左+180°−2C后,
        // 前视盘左 = 后视盘左 + (β′+e), 前视盘右 = 后视盘右′ + (β′−e),
        // 其中 e = (2C前−2C后)/2, 于是半测回角值 β左=β′+e、β右=β′−e,
        // 一测回角值=β′, 前视/后视 2C 恰为随机目标值
        int stn0 = t.isClosed() ? 0 : 1;
        int stn1 = t.isClosed() ? n - 1 : n - 2;
        for (int i = stn0; i <= stn1; i++)
        {
            TraversePoint& p = t.points()[i];
            Observation& f = t.segs()[i];
            const FaceObs bL = p.back.faceL;    // 复制注入前的值
            const FaceObs bR = p.back.faceR;
            const FaceObs fL = f.faceL;
            const FaceObs fR = f.faceR;
            bool hasL = bL.hasHR && fL.hasHR;
            bool hasR = bR.hasHR && fR.hasHR;
            bool hF = fL.hasHR && fR.hasHR;
            bool hB = bL.hasHR && bR.hasHR;
            long long c2f = 0, c2b = 0;
            if (hF) c2f = (long long)std::llround(rsign() * uni(0.15, 0.7) * s * 60.0 * scale);
            if (hB) c2b = (long long)std::llround(rsign() * uni(0.15, 0.7) * s * 60.0 * scale);
            double e = (c2f - c2b) / 7200.0;    // 半测回差的一半(十进制度)
            double delta = rsign() * uni(0.15, 0.4) * s * fBetaLimitSec * scale;   // 角值扰动(″)
            if (hasL || hasR)
            {
                Angle bm;
                if (t.observedBeta(i, bm))
                {
                    Angle bt = bm + (delta / 3600.0);   // 目标一测回角值
                    if (hasL)
                        f.faceL.HR = (bL.HR + Angle(bt.deg() + e)).normalized();
                    if (hasR)
                    {
                        if (hB)
                        {
                            p.back.faceR.HR = Angle(bL.HR.deg() + 180.0 - c2b / 3600.0).normalized();
                            f.faceR.HR = (p.back.faceR.HR + Angle(bt.deg() - e)).normalized();
                        }
                        else
                        {
                            f.faceR.HR = (bR.HR + Angle(bt.deg() - e)).normalized();
                        }
                    }
                }
            }
            else if (p.back.hasBeta)
            {
                p.back.beta = p.back.beta + (delta / 3600.0);
            }
        }

        // ---- 竖盘指标差 ±[0.15,0.7]·pct·15″(两盘同加, 竖直角不变) ----
        for (int i = 0; i < t.sideCount(); i++)
        {
            Observation& o = t.segs()[i];
            if (o.faceL.hasV && o.faceR.hasV)
            {
                double it = rsign() * uni(0.15, 0.7) * s * 15.0 * scale / 3600.0;
                o.faceL.V = o.faceL.V + it;
                o.faceR.V = o.faceR.V + it;
            }
        }
        for (int i = 0; i < n; i++)
        {
            if (!t.isClosed() && i == 0) continue;
            BackObs& b = t.points()[i].back;
            if (b.faceL.hasV && b.faceR.hasV)
            {
                double it = rsign() * uni(0.15, 0.7) * s * 15.0 * scale / 3600.0;
                b.faceL.V = b.faceL.V + it;
                b.faceR.V = b.faceR.V + it;
            }
        }

        // ---- 平距 ±[0.15,0.6]·pct·闭合差预算/段、高差 ±[0.15,0.6]·pct·高程预算/段 ----
        for (int i = 0; i < t.sideCount(); i++)
        {
            Observation& o = t.segs()[i];
            if (o.hasHD) o.HD += rsign() * uni(0.15, 0.6) * s * perSegK * scale;
            if (o.hasVD) o.VD += rsign() * uni(0.15, 0.6) * s * perSegH * scale;
        }
    }
}   // namespace

// ---------------------------------------------------------------------
// 现实化修正导线: 零误差修正 + 随机小误差(按限差的 pct%), 注入后按标准重算验证
// ---------------------------------------------------------------------
bool buildRealisticTraverse(Traverse& dst, const Traverse& src,
                            const PlaneAdjustment* plane,
                            const ElevationAdjustment* elev,
                            const LimitSpec* spec, int errorPct, int& attemptsUsed)
{
    attemptsUsed = 0;
    if (!buildAdjustedTraverse(dst, src, plane, elev)) return false;

    if (errorPct <= 0) return true;   // 无误差: 保留严格闭合的零误差修正数据

    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = (spec && spec->kDenom > 0) ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;
    int kAngles = plane ? plane->angleCount() : std::max(dst.n() - 2, 1);
    double sumD = plane ? plane->sumD() : 0.0;
    double fBetaLimitSec = fBetaCoef * std::sqrt((double)std::max(kAngles, 1));
    double fhLimitMm = fhCoef * std::sqrt(std::max(sumD, 0.0) / 1000.0);

    // 注入 → 按标准重算验证, 超限则幅度减半重试; 全部失败退回零误差修正
    for (int attempt = 1; attempt <= 5; attempt++)
    {
        attemptsUsed = attempt;
        double scale = std::pow(0.5, attempt - 1);
        Traverse cand = dst;
        injectNoise(cand, scale, errorPct, fBetaLimitSec, kDen, sumD, fhLimitMm);

        PlaneAdjustment vp;
        vp.setLimits(fBetaCoef, kDen);
        ElevationAdjustment ve;
        ve.setFhCoef(fhCoef);
        std::wstring err;
        if (vp.compute(cand, nullptr, err) && ve.compute(cand, nullptr, err))
        {
            bool ok = vp.angleOk() && vp.relOk();
            if (spec && spec->fhCoef > 0) ok = ok && ve.fhOk();
            std::wstring perNote;
            if (ok && perStationWithinLimits(cand, perNote))
            {
                dst = std::move(cand);
                return true;
            }
        }
    }
    // 回退: dst 保持零误差修正数据(必然合限)
    return true;
}

// ---------------------------------------------------------------------
// 原始闭合差(闭合导线/导线网评定用)
// ---------------------------------------------------------------------
RawClosures computeRawClosures(const Traverse& tr)
{
    RawClosures r;
    int n = tr.n();
    int sides = tr.sideCount();
    if (n < 2) return r;

    // 角度闭合差
    if (tr.isClosed())
    {
        Angle sum(0.0);
        int nRight = 0;
        bool allHave = true;
        for (int i = 0; i < n; i++)
        {
            Angle b;
            if (!tr.observedBeta(i, b)) { allHave = false; break; }
            sum = sum + (tr.points()[i].leftAngle ? b.deg() : -b.deg());
            if (!tr.points()[i].leftAngle) nRight++;
        }
        if (allHave)
        {
            double theo = (n - 2) * 180.0 - 360.0 * nRight;
            double fb = sum.deg() - theo;
            while (fb > 180.0) fb -= 360.0;
            while (fb <= -180.0) fb += 360.0;
            r.fBetaSec = (long long)std::llround(fb * 3600.0);
            r.hasFBeta = true;
        }
    }
    else if (tr.points()[0].hasStartAz && tr.points()[n - 1].hasEndAz)
    {
        int k = n - 2;
        double sumObs = 0.0;
        bool allHave = true;
        for (int i = 1; i <= n - 2; i++)
        {
            Angle b;
            if (!tr.observedBeta(i, b)) { allHave = false; break; }
            sumObs += tr.points()[i].leftAngle ? b.deg() : -b.deg();
        }
        if (allHave)
        {
            double theo = tr.points()[n - 1].endAz.deg() - tr.points()[0].startAz.deg() + 180.0 * k;
            double fb = sumObs - theo;
            while (fb > 180.0) fb -= 360.0;
            while (fb <= -180.0) fb += 360.0;
            r.fBetaSec = (long long)std::llround(fb * 3600.0);
            r.hasFBeta = true;
        }
    }

    // 边长总和(供 K/fh 限差与坐标闭合差)
    r.sumD = 0.0;
    {
        bool ok = true;
        for (int i = 0; i < sides; i++)
        {
            double d = 0.0;
            if (!tr.segs()[i].effectiveHD(d)) { ok = false; break; }
            r.sumD += d;
        }
        if (!ok) r.sumD = 0.0;
    }

    // 坐标闭合差(有起始方位角时按观测角推算链)
    if (tr.points()[0].hasStartAz)
    {
        std::vector<Angle> az;
        Angle a = tr.points()[0].startAz.normalized();
        az.push_back(a);
        int lastAngle = tr.isClosed() ? n - 1 : n - 2;
        bool chainOk = true;
        for (int i = 0; i < sides && chainOk; i++)
        {
            if (i + 1 <= lastAngle)
            {
                Angle b;
                if (!tr.observedBeta(i + 1, b)) { chainOk = false; break; }
                if (tr.points()[i + 1].leftAngle)
                    a = (a + b - Angle(180.0)).normalized();
                else
                    a = (a - b + Angle(180.0)).normalized();
            }
            az.push_back(a);
        }
        if (chainOk)
        {
            double sx = 0.0, sy = 0.0;
            bool ok = true;
            for (int i = 0; i < sides; i++)
            {
                double d = 0.0;
                if (!tr.segs()[i].effectiveHD(d)) { ok = false; break; }
                double rad = az[i].deg() * kPi / 180.0;
                sx += d * std::sin(rad);
                sy += d * std::cos(rad);
            }
            if (ok)
            {
                if (tr.isClosed())
                {
                    r.fx = sx;
                    r.fy = sy;
                }
                else
                {
                    r.fx = sx - (tr.points()[n - 1].x - tr.points()[0].x);
                    r.fy = sy - (tr.points()[n - 1].y - tr.points()[0].y);
                }
                r.fs = std::hypot(r.fx, r.fy);
                r.hasK = true;
            }
        }
    }

    // 高差闭合差
    {
        double sumH = 0.0;
        bool ok = true;
        for (int i = 0; i < sides; i++)
        {
            double h = 0.0;
            if (!tr.segs()[i].effectiveVD(h)) { ok = false; break; }
            sumH += h;
        }
        if (ok)
        {
            r.fh = tr.isClosed() ? sumH : (sumH - (tr.points()[n - 1].h - tr.points()[0].h));
            r.hasFh = true;
        }
    }
    r.valid = true;
    return r;
}

// ---------------------------------------------------------------------
// 由导线数据组装最小二乘平差观测
// ---------------------------------------------------------------------
bool buildLeastSquaresFromTraverse(LeastSquaresAdjust& ls, const Traverse& tr,
                                   std::wstring& err)
{
    int n = tr.n();
    int sides = tr.sideCount();
    if (n < 2)
    {
        err = L"导线点数不足";
        return false;
    }

    // ---- 平差点(已知点取坐标, 待定点先按观测链推算近似坐标作迭代初值) ----
    ls.points().clear();
    for (int i = 0; i < n; i++)
    {
        LsPoint p;
        p.name = tr.points()[i].name;
        p.known = tr.points()[i].known;
        p.x = tr.points()[i].x;
        p.y = tr.points()[i].y;
        p.h = tr.points()[i].h;
        ls.points().push_back(p);
    }
    // 待定点近似坐标: 附合/闭合按起始方位角+观测角/边推算;
    // 导线网(无方位角)先按任意方位角推算形状, 再按首末已知点做相似变换对齐
    {
        int n2 = n;
        bool oriented = tr.points()[0].hasStartAz;
        std::vector<double> cx(n2), cy(n2);
        double X = tr.points()[0].x, Y = tr.points()[0].y;
        cx[0] = X; cy[0] = Y;
        Angle a = oriented ? tr.points()[0].startAz.normalized() : Angle(0.0);
        for (int i = 0; i < sides; i++)
        {
            double d = 0.0;
            if (!tr.segs()[i].effectiveHD(d)) continue;
            double rad = a.deg() * kPi / 180.0;
            X += d * std::sin(rad);
            Y += d * std::cos(rad);
            int e = tr.sideEndIndex(i);
            if (e >= 0 && e < n2) { cx[e] = X; cy[e] = Y; }
            int lastAngle = tr.isClosed() ? n2 - 1 : n2 - 2;
            if (i + 1 <= lastAngle)
            {
                Angle b;
                if (tr.observedBeta(i + 1, b))
                {
                    if (tr.points()[i + 1].leftAngle)
                        a = (a + b - Angle(180.0)).normalized();
                    else
                        a = (a - b + Angle(180.0)).normalized();
                }
            }
        }
        if (!oriented && !tr.isClosed() && n2 >= 2 &&
            tr.points()[0].known && tr.points()[n2 - 1].known)
        {
            // 相似变换(旋转+缩放)把推算形状对齐到首末已知点
            double ax = tr.points()[0].x, ay = tr.points()[0].y;
            double bx = tr.points()[n2 - 1].x, by = tr.points()[n2 - 1].y;
            double vx = cx[n2 - 1] - ax, vy = cy[n2 - 1] - ay;
            double ux = bx - ax, uy = by - ay;
            double dv = std::hypot(vx, vy), du = std::hypot(ux, uy);
            if (dv > 1e-9 && du > 1e-9)
            {
                double s = du / dv;
                double th = std::atan2(ux, uy) - std::atan2(vx, vy);
                double cth = std::cos(th), sth = std::sin(th);
                for (int i = 0; i < n2; i++)
                {
                    double dx = (cx[i] - ax) * s, dy = (cy[i] - ay) * s;
                    cx[i] = ax + dx * cth - dy * sth;
                    cy[i] = ay + dx * sth + dy * cth;
                }
            }
        }
        for (int i = 0; i < n2; i++)
        {
            if (!tr.points()[i].known)
            {
                ls.points()[i].x = cx[i];
                ls.points()[i].y = cy[i];
            }
        }
    }

    // ---- 平面观测 ----
    ls.angles().clear();
    ls.dists().clear();
    ls.azimuths().clear();
    int stn0 = tr.isClosed() ? 0 : 1;
    int stn1 = tr.isClosed() ? n - 1 : n - 2;
    for (int i = stn0; i <= stn1; i++)
    {
        Angle b;
        if (!tr.observedBeta(i, b)) continue;
        LsAngleObs o;
        o.stn = i;
        o.back = tr.isClosed() && i == 0 ? n - 1 : i - 1;
        o.fore = tr.sideEndIndex(i);
        o.value = b;
        ls.angles().push_back(o);
    }
    for (int i = 0; i < sides; i++)
    {
        double d = 0.0;
        if (!tr.segs()[i].effectiveHD(d)) continue;
        LsDistObs o;
        o.from = i;
        o.to = tr.sideEndIndex(i);
        o.value = d;
        ls.dists().push_back(o);
    }
    if (tr.points()[0].hasStartAz)
    {
        LsAzObs o;
        o.from = 0;
        o.to = tr.sideEndIndex(0);
        o.value = tr.points()[0].startAz;
        ls.azimuths().push_back(o);
    }
    if (!tr.isClosed() && tr.points()[n - 1].hasEndAz)
    {
        LsAzObs o;
        o.from = sides - 1;      // 末测段起点
        o.to = tr.sideEndIndex(sides - 1);
        o.value = tr.points()[n - 1].endAz;
        ls.azimuths().push_back(o);
    }

    // ---- 高程观测 ----
    ls.vds().clear();
    for (int i = 0; i < sides; i++)
    {
        double h = 0.0;
        if (!tr.segs()[i].effectiveVD(h)) continue;
        LsVdObs o;
        o.from = i;
        o.to = tr.sideEndIndex(i);
        o.value = h;
        ls.vds().push_back(o);
    }
    return true;
}

// ---------------------------------------------------------------------
// 最小二乘平差结果 → 自洽"完美"导线(迭代精算用)
// ---------------------------------------------------------------------
bool buildAdjustedTraverseLs(Traverse& dst, const Traverse& src,
                             const LeastSquaresAdjust* ls)
{
    if (!ls || !ls->valid() || src.n() < 2) return false;
    int n = src.n();
    int sides = src.sideCount();
    dst.setup(n, src.travType());
    dst.standardIdx = src.standardIdx;
    dst.errorPct = src.errorPct;

    // 平差后坐标/高程
    std::vector<double> px(n), py(n), ph(n);
    for (int i = 0; i < n; i++)
    {
        px[i] = ls->points()[i].x;
        py[i] = ls->points()[i].y;
        ph[i] = ls->points()[i].h;
    }

    // 由平差后坐标反解方位角/角值/边长/高差(重算闭合差严格为零)
    std::vector<Angle> az(sides);
    for (int i = 0; i < sides; i++)
    {
        int e = src.sideEndIndex(i);
        az[i] = Angle(std::atan2(px[e] - px[i], py[e] - py[i]) * 180.0 / kPi).normalized();
    }
    std::vector<Angle> beta(n);
    if (src.isClosed())
    {
        for (int i = 0; i < n; i++)
        {
            int foreSide = i;
            int backSide = (i == 0) ? sides - 1 : i - 1;
            beta[i] = src.points()[i].leftAngle
                ? (az[foreSide] - az[backSide] + Angle(180.0)).normalized()
                : (az[backSide] - az[foreSide] + Angle(180.0)).normalized();
        }
    }
    else
    {
        for (int i = 1; i <= n - 2; i++)
        {
            beta[i] = src.points()[i].leftAngle
                ? (az[i] - az[i - 1] + Angle(180.0)).normalized()
                : (az[i - 1] - az[i] + Angle(180.0)).normalized();
        }
    }

    // 导线点(全部为修正后的已知坐标)
    for (int i = 0; i < n; i++)
    {
        TraversePoint& p = dst.points()[i];
        p.name = src.points()[i].name;
        p.known = true;
        p.x = px[i];
        p.y = py[i];
        p.h = ph[i];
        p.leftAngle = src.points()[i].leftAngle;
        p.back = src.points()[i].back;
        if (i == 0)
        {
            p.hasStartAz = true;
            p.startAz = az[0];
        }
        else if (!src.isClosed() && i == n - 1)
        {
            p.hasEndAz = true;
            p.endAz = az[sides - 1];
        }
    }

    // 后视盘位: 指标差归零; 闭合导线首站与末站后视 2C 压回 ±60″
    for (int i = 0; i < n; i++)
    {
        if (!src.isClosed() && i == 0) continue;
        TraversePoint& p = dst.points()[i];
        if (p.back.faceL.hasV && p.back.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(p.back.faceL, p.back.faceR, idx))
            {
                double isec = idx.totalSecondsRounded() / 3600.0;
                p.back.faceL.V = p.back.faceL.V - isec;
                p.back.faceR.V = p.back.faceR.V - isec;
            }
        }
        if (p.back.faceL.hasHR && p.back.faceR.hasHR)
        {
            long long c2b = (p.back.faceL.HR - (p.back.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
            if (std::llabs(c2b) > 60)
            {
                long long shift = c2b - ((c2b > 0) ? 60 : -60);
                p.back.faceR.HR = p.back.faceR.HR + (shift / 3600.0);
            }
        }
    }

    // 前视盘位修正(测站角度平移到反解角值, 2C/指标差归零)
    for (int i = 0; i < sides; i++)
    {
        Observation& o = dst.segs()[i];
        o = src.segs()[i];
        const Observation& so = src.segs()[i];
        const BackObs& sb = src.points()[i].back;
        TraversePoint& bp = dst.points()[i];

        if (so.faceL.hasV && so.faceR.hasV)
        {
            Angle idx;
            if (verticalIndexError(so.faceL, so.faceR, idx))
            {
                double isec = idx.totalSecondsRounded() / 3600.0;
                o.faceL.V = so.faceL.V - isec;
                o.faceR.V = so.faceR.V - isec;
            }
        }
        bool isAngleStn = src.isClosed() ? true : (i >= 1 && i <= n - 2);
        if (isAngleStn)
        {
            bool hasL = so.faceL.hasHR && sb.faceL.hasHR;
            bool hasR = so.faceR.hasHR && sb.faceR.hasHR;
            if (hasL || hasR)
            {
                Angle bL, bR;
                if (hasL) bL = (so.faceL.HR - sb.faceL.HR).normalized();
                if (hasR) bR = (so.faceR.HR - sb.faceR.HR).normalized();
                if (hasL) o.faceL.HR = so.faceL.HR + (beta[i].deg() - bL.deg());
                if (hasR) o.faceR.HR = so.faceR.HR + (beta[i].deg() - bR.deg());
                long long c2f = 0, c2b = 0;
                bool hF = o.faceL.hasHR && o.faceR.hasHR;
                bool hB = bp.back.faceL.hasHR && bp.back.faceR.hasHR;
                if (hF) c2f = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                if (hB) c2b = (bp.back.faceL.HR - (bp.back.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
                long long c = 0;
                if (hF && hB) c = (c2f + c2b) / 2;
                else if (hF) c = c2f;
                else if (hB) c = c2b;
                if (c != 0)
                {
                    double sdeg = c / 3600.0;
                    if (o.faceR.hasHR) o.faceR.HR = o.faceR.HR + sdeg;
                    if (bp.back.faceR.hasHR) bp.back.faceR.HR = bp.back.faceR.HR + sdeg;
                }
            }
            else if (!sb.hasBeta)
            {
                bp.back.hasBeta = true;
                bp.back.beta = beta[i];
            }
        }
        else if (o.faceL.hasHR && o.faceR.hasHR)
        {
            long long c2f = (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded();
            if (std::llabs(c2f) > 60)
            {
                long long shift = c2f - ((c2f > 0) ? 60 : -60);
                o.faceR.HR = o.faceR.HR + (shift / 3600.0);
            }
        }
    }

    // 距离与高差: 由平差后坐标/高程反解
    for (int i = 0; i < sides; i++)
    {
        Observation& o = dst.segs()[i];
        int e = src.sideEndIndex(i);
        o.hasSD = false;
        o.hasHD = true;
        o.HD = std::hypot(px[e] - px[i], py[e] - py[i]);
        o.hasVD = true;
        o.VD = ph[e] - ph[i];
    }
    return true;
}

// ---------------------------------------------------------------------
// 现实化修正导线(基于最小二乘平差结果)
// ---------------------------------------------------------------------
bool buildRealisticTraverseLs(Traverse& dst, const Traverse& src,
                              const LeastSquaresAdjust* ls,
                              const LimitSpec* spec, int errorPct, int& attemptsUsed)
{
    attemptsUsed = 0;
    if (!buildAdjustedTraverseLs(dst, src, ls)) return false;

    if (errorPct <= 0) return true;   // 无误差: 保留严格闭合的零误差修正数据

    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = (spec && spec->kDenom > 0) ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;
    int kAngles = (int)ls->angles().size();
    double sumD = ls->sumDist();
    double fBetaLimitSec = fBetaCoef * std::sqrt((double)std::max(kAngles, 1));
    double fhLimitMm = fhCoef * std::sqrt(std::max(sumD, 0.0) / 1000.0);

    for (int attempt = 1; attempt <= 5; attempt++)
    {
        attemptsUsed = attempt;
        double scale = std::pow(0.5, attempt - 1);
        Traverse cand = dst;
        injectNoise(cand, scale, errorPct, fBetaLimitSec, kDen, sumD, fhLimitMm);

        // 按标准重算验证(最小二乘)
        LeastSquaresAdjust vls;
        std::wstring err;
        if (buildLeastSquaresFromTraverse(vls, cand, err) && vls.compute(err))
        {
            RawClosures rc = computeRawClosures(cand);
            bool ok = true;
            if (rc.hasFBeta)
            {
                double lim = fBetaCoef * std::sqrt((double)std::max(kAngles, 1));
                ok = ok && std::llabs(rc.fBetaSec) <= lim + 1e-9;
            }
            if (rc.hasK)
                ok = ok && (rc.fs <= 1e-12 || rc.fs / std::max(rc.sumD, 1e-12) <= 1.0 / kDen);
            if (rc.hasFh && spec && spec->fhCoef > 0)
            {
                double lim = fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0);
                ok = ok && std::fabs(rc.fh) * 1000.0 <= lim + 1e-9;
            }
            std::wstring perNote;
            if (ok && perStationWithinLimits(cand, perNote))
            {
                dst = std::move(cand);
                return true;
            }
        }
    }
    // 回退: dst 保持零误差修正数据(必然合限)
    return true;
}
