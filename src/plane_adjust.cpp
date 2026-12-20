// =====================================================================
// plane_adjust.cpp —— 平面坐标近似平差类实现
// =====================================================================
#include "plane_adjust.h"
#include "util.h"
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg2Rad = kPi / 180.0;
}

// ---------------------------------------------------------------------
// 执行平面近似平差
// ---------------------------------------------------------------------
bool PlaneAdjustment::compute(const Traverse& tr, Logger* log, std::wstring& err)
{
    m_valid = false;
    m_angleRows.clear();
    m_azRows.clear();
    m_incRows.clear();
    m_coordRows.clear();
    m_faceRows.clear();

    int n = tr.n();
    if (n < 3)
    {
        err = L"导线点数不足 3 个";
        return false;
    }
    int k = n - 2;      // 观测角个数
    int m = n - 1;      // 测段数

    // ---- 1. 采集观测水平角 β(一测回角值) 与盘位检核数据 ----
    // 左角取正、右角取负参与求和: Σ(±β)理 = α终 − α起 + n·180°
    std::vector<Angle> betaObs;
    std::vector<int> angleSign;   // 左角 +1, 右角 -1
    double sumObs = 0.0;
    for (int i = 1; i <= n - 2; i++)
    {
        Angle b;
        if (!tr.observedBeta(i, b))
        {
            err = L"测站[" + tr.points()[i].name + L"]缺少水平角 β";
            return false;
        }
        betaObs.push_back(b);
        int s = tr.points()[i].leftAngle ? 1 : -1;
        angleSign.push_back(s);
        sumObs += s * b.deg();

        // 半测回角值与 2C(盘位差检核)
        PlaneFaceRow fr;
        fr.stn = tr.points()[i].name;
        Angle bL, bR;
        bool hasL = false, hasR = false;
        if (tr.observedBetaFaces(i, bL, bR, hasL, hasR))
        {
            fr.hasL = hasL;
            fr.hasR = hasR;
            if (hasL) fr.betaL = bL;
            if (hasR) fr.betaR = bR;
            fr.betaMean = b;
            Angle c;
            if (twoC(tr.segs()[i].faceL, tr.segs()[i].faceR, c))
            {
                fr.hasForeTwoC = true;
                fr.foreTwoCSec = c.totalSecondsRounded();
            }
            if (twoC(tr.points()[i].back.faceL, tr.points()[i].back.faceR, c))
            {
                fr.hasBackTwoC = true;
                fr.backTwoCSec = c.totalSecondsRounded();
            }
        }
        m_faceRows.push_back(fr);
    }

    // ---- 2. 角度闭合差 fβ = Σβ测 - (α终 - α起 + n·180°) ----
    Angle aStart = tr.points()[0].startAz.normalized();
    Angle aEnd = tr.points()[n - 1].endAz.normalized();
    double theoDeg = aEnd.deg() - aStart.deg() + 180.0 * k;
    m_k = k;
    m_sumBetaObs = Angle(sumObs);
    m_sumBetaTheo = Angle(theoDeg);
    Angle fb(sumObs - theoDeg);
    fb = fb.signedNormalized();
    double fsecRaw = fb.deg() * 3600.0;
    m_fBetaSec = (long long)std::llround(fsecRaw);
    m_angleLimitSec = m_fBetaCoef * std::sqrt((double)k);   // 限差 = 系数×√n (″)
    m_angleOk = std::fabs(fsecRaw) <= m_angleLimitSec + 1e-9;

    // ---- 3. 改正数分配(取整秒, 余数分配给前 |r| 个角) ----
    // Σ(si·vi) = -fβ 严格成立: 左角 vi = -fβ/k, 右角 vi = +fβ/k(符号随角度类型)
    long long fsec = m_fBetaSec;
    long long q = fsec / k;                    // C++ 向零取整
    long long r = fsec % k;                    // 余数(符号随 fsec)
    std::vector<long long> vSec(k);
    for (int j = 0; j < k; j++) vSec[j] = -angleSign[j] * q;
    long long ar = r < 0 ? -r : r;
    int rsign = (fsec > 0) ? -1 : 1;           // 余数分配方向
    for (long long j = 0; j < ar; j++) vSec[j] += angleSign[j] * rsign;

    // ---- 4. 平差后角值与各边坐标方位角(取整秒) ----
    Angle az = aStart;
    m_azRows.push_back({ tr.sideLabel(0), az });
    for (int j = 0; j < k; j++)
    {
        Angle adj = betaObs[j] + (double)vSec[j] / 3600.0;
        m_angleRows.push_back({ tr.points()[j + 1].name, betaObs[j], vSec[j], adj,
                                tr.points()[j + 1].leftAngle });
        // 左角: α后 = α前 + β − 180°; 右角: α后 = α前 − β + 180°
        if (tr.points()[j + 1].leftAngle)
            az = (az + adj - Angle(180.0)).normalized();
        else
            az = (az - adj + Angle(180.0)).normalized();
        m_azRows.push_back({ tr.sideLabel(j + 1), az });
    }

    // ---- 5. 边长、坐标增量与坐标闭合差 ----
    // 方位角约定: α = atan2(ΔX, ΔY)(X 为东坐标、Y 为北坐标, 与"坐标反算"一致),
    // 故 ΔX = D·sinα, ΔY = D·cosα
    m_sumD = 0.0;
    for (int i = 0; i < m; i++)
    {
        double d = 0.0;
        if (!tr.segs()[i].effectiveHD(d))
        {
            err = L"测段" + tr.sideLabel(i) + L"缺少平距 HD 或斜距 SD";
            return false;
        }
        m_sumD += d;
        double rad = m_azRows[i].azimuth.deg() * kDeg2Rad;
        double dx = d * std::sin(rad);
        double dy = d * std::cos(rad);
        m_incRows.push_back({ tr.sideLabel(i), d, dx, dy, 0.0, 0.0, dx, dy });
    }
    double Xs = tr.points()[0].x, Ys = tr.points()[0].y;
    double Xe = tr.points()[n - 1].x, Ye = tr.points()[n - 1].y;
    double sumDx = 0.0, sumDy = 0.0;
    for (const auto& r : m_incRows)
    {
        sumDx += r.dxObs;
        sumDy += r.dyObs;
    }
    m_fx = sumDx - (Xe - Xs);
    m_fy = sumDy - (Ye - Ys);

    // ---- 6. 坐标闭合差按"相邻已知点分段"分配 ----
    // 每段链 [a..b](a、b 均为已知点): 链内改正数按边长成比例分配,
    // 平差后增量取 3 位小数(链内末段凑整), 使链终点严格等于已知坐标,
    // 中间已知点坐标保持不变(作为控制条件)
    {
        int a = 0;
        while (a < n - 1)
        {
            int b = a + 1;
            while (b < n - 1 && !tr.points()[b].known) b++;
            double sumC = 0.0;
            for (int i = a; i < b; i++) sumC += m_incRows[i].D;
            double fxC = 0.0, fyC = 0.0;
            for (int i = a; i < b; i++)
            {
                fxC += m_incRows[i].dxObs;
                fyC += m_incRows[i].dyObs;
            }
            fxC -= (tr.points()[b].x - tr.points()[a].x);
            fyC -= (tr.points()[b].y - tr.points()[a].y);
            for (int i = a; i < b; i++)
            {
                if (sumC > 0.0)
                {
                    m_incRows[i].vx = -fxC * m_incRows[i].D / sumC;
                    m_incRows[i].vy = -fyC * m_incRows[i].D / sumC;
                }
                else
                {
                    m_incRows[i].vx = -fxC / (double)(b - a);
                    m_incRows[i].vy = -fyC / (double)(b - a);
                }
                m_incRows[i].dxAdj = m_incRows[i].dxObs + m_incRows[i].vx;
                m_incRows[i].dyAdj = m_incRows[i].dyObs + m_incRows[i].vy;
            }
            // 链内四舍五入到 0.001 m, 余数加到链末段, 使 ΣΔx平差 = X链终 − X链起 严格成立
            double sumAx = 0.0, sumAy = 0.0;
            for (int i = a; i < b; i++)
            {
                m_incRows[i].dxAdj = std::floor(m_incRows[i].dxAdj * 1000.0 + 0.5) / 1000.0;
                m_incRows[i].dyAdj = std::floor(m_incRows[i].dyAdj * 1000.0 + 0.5) / 1000.0;
                sumAx += m_incRows[i].dxAdj;
                sumAy += m_incRows[i].dyAdj;
            }
            double residX = (tr.points()[b].x - tr.points()[a].x) - sumAx;
            double residY = (tr.points()[b].y - tr.points()[a].y) - sumAy;
            m_incRows[b - 1].dxAdj += residX;
            m_incRows[b - 1].dyAdj += residY;
            // 链内依次推算待定点坐标(中间已知点不回填, 保持原值)
            double X = tr.points()[a].x, Y = tr.points()[a].y;
            for (int i = a; i < b; i++)
            {
                X += m_incRows[i].dxAdj;
                Y += m_incRows[i].dyAdj;
                if (i + 1 < b && !tr.points()[i + 1].known)
                    m_coordRows.push_back({ tr.points()[i + 1].name, X, Y });
            }
            a = b;
        }
        m_endX = Xe;   // 末链终点严格为已知坐标(检核用)
        m_endY = Ye;
    }

    // ---- 8. 导线全长相对闭合差 K = 1/N ----
    m_fs = std::hypot(m_fx, m_fy);
    if (m_fs > 1e-12)
        m_relDen = (long long)std::llround(m_sumD / m_fs);
    else
        m_relDen = 0;    // 0 表示 ∞(闭合差为零)
    m_relOk = (m_fs <= 1e-12) || (m_relLimitDen > 0 && m_fs / m_sumD <= 1.0 / m_relLimitDen);

    m_valid = true;

    // ---- 日志 ----
    if (log)
    {
        log->info(L"【平面平差】观测角数 n=" + fmtInt(k)
                  + L", Σβ测(左正右负)=" + m_sumBetaObs.toDms()
                  + L", Σβ理=" + m_sumBetaTheo.toDms()
                  + L", fβ=" + fmtSignedInt(m_fBetaSec) + L"″"
                  + L", 限差=±" + fmtDouble(m_angleLimitSec, 0) + L"″"
                  + (m_angleOk ? L" [合格]" : L" [超限]"));
        // 盘位检核: 2C 限差 ±60″
        for (const auto& fr : m_faceRows)
        {
            if (fr.hasForeTwoC && std::llabs(fr.foreTwoCSec) > 60)
                log->warn(L"【盘位检核】测站[" + fr.stn + L"] 前视 2C=" + fmtSignedInt(fr.foreTwoCSec)
                          + L"″ 超限(限差 ±60″)");
            if (fr.hasBackTwoC && std::llabs(fr.backTwoCSec) > 60)
                log->warn(L"【盘位检核】测站[" + fr.stn + L"] 后视 2C=" + fmtSignedInt(fr.backTwoCSec)
                          + L"″ 超限(限差 ±60″)");
        }
        log->info(L"【平面平差】fx=" + fmtSigned(m_fx, 3) + L"m, fy=" + fmtSigned(m_fy, 3)
                  + L"m, fs=" + fmtDouble(m_fs, 3) + L"m, ΣD=" + fmtDouble(m_sumD, 3) + L"m");
        log->info(L"【平面平差】导线全长相对闭合差 K="
                  + (m_relDen > 0 ? (L"1/" + fmtInt(m_relDen)) : std::wstring(L"1/∞"))
                  + (m_relOk ? L" [合格]" : L" [超限]"));
    }
    return true;
}
