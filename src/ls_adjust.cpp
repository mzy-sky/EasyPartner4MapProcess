// =====================================================================
// ls_adjust.cpp —— 最小二乘严密平差(间接平差)实现
// =====================================================================
#include "ls_adjust.h"
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg2Rad = kPi / 180.0;
    constexpr double kSec2Deg = 1.0 / 3600.0;

    // 方位角 α = atan2(ΔX, ΔY) 及其对两端点坐标的偏导
    // 返回 α(十进制度); 输入点坐标
    double azimuth(double x1, double y1, double x2, double y2)
    {
        return std::atan2(x2 - x1, y2 - y1) / kDeg2Rad;
    }
    void azDeriv(double x1, double y1, double x2, double y2,
                 double& da_dx2, double& da_dy2, double& da_dx1, double& da_dy1)
    {
        double dx = x2 - x1, dy = y2 - y1;
        double d2 = dx * dx + dy * dy;
        if (d2 < 1e-18) { da_dx2 = da_dy2 = da_dx1 = da_dy1 = 0.0; return; }
        // α = atan2(y=ΔX, x=ΔY): ∂α/∂y = x/(x²+y²), ∂α/∂x = −y/(x²+y²)
        double c = 1.0 / d2 / kDeg2Rad;   // 换算到 度/米
        da_dx2 = dy * c;                   // ∂α/∂X2 = ΔY/D²
        da_dy2 = -dx * c;                  // ∂α/∂Y2 = −ΔX/D²
        da_dx1 = -da_dx2;
        da_dy1 = -da_dy2;
    }

    // 距离及其偏导
    double distOf(double x1, double y1, double x2, double y2)
    {
        return std::hypot(x2 - x1, y2 - y1);
    }
    void distDeriv(double x1, double y1, double x2, double y2,
                   double& dd_dx2, double& dd_dy2, double& dd_dx1, double& dd_dy1)
    {
        double dx = x2 - x1, dy = y2 - y1;
        double d = std::hypot(dx, dy);
        if (d < 1e-12) { dd_dx2 = dd_dy2 = dd_dx1 = dd_dy1 = 0.0; return; }
        dd_dx2 = dx / d; dd_dy2 = dy / d;
        dd_dx1 = -dd_dx2; dd_dy1 = -dd_dy2;
    }

    // 角度差归算到 (−180°, 180°]
    double angDiffNorm(double a, double b)
    {
        double d = a - b;
        while (d > 180.0) d -= 360.0;
        while (d <= -180.0) d += 360.0;
        return d;
    }

    // 高斯消元(部分选主元)解 A x = b; 奇异返回 false
    bool gaussSolve(std::vector<std::vector<double>>& A, std::vector<double>& b,
                    std::vector<double>& x)
    {
        int n = (int)b.size();
        for (int col = 0; col < n; col++)
        {
            int piv = col;
            double best = std::fabs(A[col][col]);
            for (int r = col + 1; r < n; r++)
            {
                if (std::fabs(A[r][col]) > best)
                {
                    best = std::fabs(A[r][col]);
                    piv = r;
                }
            }
            if (best < 1e-14) return false;      // 秩亏(起算数据不足)
            if (piv != col)
            {
                std::swap(A[piv], A[col]);
                std::swap(b[piv], b[col]);
            }
            double d = A[col][col];
            for (int r = col + 1; r < n; r++)
            {
                double f = A[r][col] / d;
                if (f == 0.0) continue;
                for (int c = col; c < n; c++) A[r][c] -= f * A[col][c];
                b[r] -= f * b[col];
            }
        }
        x.assign(n, 0.0);
        for (int r = n - 1; r >= 0; r--)
        {
            double s = b[r];
            for (int c = r + 1; c < n; c++) s -= A[r][c] * x[c];
            x[r] = s / A[r][r];
        }
        return true;
    }
}

// ---------------------------------------------------------------------
// 执行平差
// ---------------------------------------------------------------------
bool LeastSquaresAdjust::compute(std::wstring& err)
{
    m_valid = false;
    m_iters = 0;
    m_s0Plane = m_s0Elev = 0.0;
    m_redPlane = m_redElev = 0;
    if (m_points.empty())
    {
        err = L"没有导线点数据";
        return false;
    }
    if (!solvePlane(err)) return false;
    if (!solveElev(err)) return false;
    m_valid = true;
    return true;
}

// ---------------------------------------------------------------------
// 平面部分(2D, 迭代求解)
// ---------------------------------------------------------------------
bool LeastSquaresAdjust::solvePlane(std::wstring& err)
{
    int np = (int)m_points.size();
    std::vector<int> ux(np, -1);     // 点下标 → 未知数下标
    int nu = 0;
    for (int i = 0; i < np; i++)
    {
        if (!m_points[i].known)
        {
            ux[i] = nu;
            nu++;
        }
    }
    int ncols = 2 * nu;              // 每个待定点 2 个坐标未知数
    int nobs = (int)m_angles.size() + (int)m_dists.size() + (int)m_azs.size();
    if (nobs == 0)
    {
        err = L"没有平面观测数据(角度/距离/方位角)";
        return false;
    }
    if (nu == 0)
    {
        // 全部为已知点: 直接由已知坐标计算残差
        m_iters = 1;
        m_redPlane = nobs;
        double pvv = 0.0;
        for (auto& a : m_angles)
        {
            const LsPoint& s = m_points[a.stn];
            const LsPoint& b = m_points[a.back];
            const LsPoint& f = m_points[a.fore];
            double c = angDiffNorm(azimuth(s.x, s.y, f.x, f.y),
                                   azimuth(s.x, s.y, b.x, b.y));
            a.residualSec = angDiffNorm(a.value.deg(), c) * 3600.0;
            double v = a.residualSec / kLsAngleSigmaSec;
            pvv += v * v;
        }
        for (auto& d : m_dists)
        {
            const LsPoint& a = m_points[d.from];
            const LsPoint& b = m_points[d.to];
            double c = distOf(a.x, a.y, b.x, b.y);
            d.sigmaMm = kLsDistSigmaFixMm + kLsDistSigmaPpm * c / 1000.0;
            d.residualMm = (d.value - c) * 1000.0;
            double v = d.residualMm / d.sigmaMm;
            pvv += v * v;
        }
        for (auto& z : m_azs)
        {
            const LsPoint& a = m_points[z.from];
            const LsPoint& b = m_points[z.to];
            double c = azimuth(a.x, a.y, b.x, b.y);
            z.residualSec = angDiffNorm(z.value.deg(), c) * 3600.0;
            double v = z.residualSec / kLsAzSigmaSec;
            pvv += v * v;
        }
        m_s0Plane = std::sqrt(pvv / std::max(nobs, 1));
        for (auto& p : m_points)
        {
            if (!p.known) { p.sx = p.sy = 0.0; }
        }
        return true;
    }

    // 迭代
    bool converged = false;
    for (int it = 1; it <= 20; it++)
    {
        m_iters = it;
        // 组装法方程 N x = c
        std::vector<std::vector<double>> N(ncols, std::vector<double>(ncols, 0.0));
        std::vector<double> c(ncols, 0.0);

        auto addRow = [&](const std::vector<double>& row, double resid, double sigma)
        {
            // 按 1/σ² 加权累加(残差与系数均为归算后单位: ″ 或 mm)
            double w = 1.0 / (sigma * sigma);
            for (int i = 0; i < ncols; i++)
            {
                if (row[i] == 0.0) continue;
                double wi = w * row[i];
                c[i] += wi * resid;
                for (int j = 0; j < ncols; j++)
                {
                    if (row[j] != 0.0)
                        N[i][j] += wi * row[j];
                }
            }
        };
        std::vector<double> row(ncols, 0.0);

        for (const auto& a : m_angles)
        {
            const LsPoint& s = m_points[a.stn];
            const LsPoint& b = m_points[a.back];
            const LsPoint& f = m_points[a.fore];
            double af = azimuth(s.x, s.y, f.x, f.y);
            double ab = azimuth(s.x, s.y, b.x, b.y);
            double comp = angDiffNorm(af, ab);
            double resid = angDiffNorm(a.value.deg(), comp) * 3600.0;   // ″
            std::fill(row.begin(), row.end(), 0.0);
            double da_dx2, da_dy2, da_dx1, da_dy1;
            // 前视方向
            azDeriv(s.x, s.y, f.x, f.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int uf = ux[a.fore];
            if (uf >= 0)
            {
                row[2 * uf] = da_dx2 * 3600.0;      // ″/m
                row[2 * uf + 1] = da_dy2 * 3600.0;
            }
            // 后视方向
            azDeriv(s.x, s.y, b.x, b.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int ub = ux[a.back];
            if (ub >= 0)
            {
                row[2 * ub] = -da_dx2 * 3600.0;
                row[2 * ub + 1] = -da_dy2 * 3600.0;
            }
            // 测站本身(若测站也是待定点, 偏导 = 前视方向对测站偏导 − 后视方向对测站偏导)
            int us = ux[a.stn];
            if (us >= 0)
            {
                double t1, t2, fsx_s, fsy_s, fbx_s, fby_s;
                azDeriv(s.x, s.y, f.x, f.y, t1, t2, fsx_s, fsy_s);   // da_dx1/da_dy1 = ∂α/∂测站
                azDeriv(s.x, s.y, b.x, b.y, t1, t2, fbx_s, fby_s);
                row[2 * us] = (fsx_s - fbx_s) * 3600.0;
                row[2 * us + 1] = (fsy_s - fby_s) * 3600.0;
            }
            addRow(row, resid, kLsAngleSigmaSec);
        }

        for (const auto& d : m_dists)
        {
            const LsPoint& a = m_points[d.from];
            const LsPoint& b = m_points[d.to];
            double comp = distOf(a.x, a.y, b.x, b.y);
            double resid = (d.value - comp) * 1000.0;                    // mm
            double sigma = kLsDistSigmaFixMm + kLsDistSigmaPpm * comp / 1000.0;
            std::fill(row.begin(), row.end(), 0.0);
            double dd2x, dd2y, dd1x, dd1y;
            distDeriv(a.x, a.y, b.x, b.y, dd2x, dd2y, dd1x, dd1y);
            int u1 = ux[d.from], u2 = ux[d.to];
            if (u1 >= 0)
            {
                row[2 * u1] = dd1x * 1000.0;     // mm/m(无量纲)
                row[2 * u1 + 1] = dd1y * 1000.0;
            }
            if (u2 >= 0)
            {
                row[2 * u2] = dd2x * 1000.0;
                row[2 * u2 + 1] = dd2y * 1000.0;
            }
            addRow(row, resid, sigma);
        }

        for (const auto& z : m_azs)
        {
            const LsPoint& a = m_points[z.from];
            const LsPoint& b = m_points[z.to];
            double comp = azimuth(a.x, a.y, b.x, b.y);
            double resid = angDiffNorm(z.value.deg(), comp) * 3600.0;    // ″
            std::fill(row.begin(), row.end(), 0.0);
            double da_dx2, da_dy2, da_dx1, da_dy1;
            azDeriv(a.x, a.y, b.x, b.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int u1 = ux[z.from], u2 = ux[z.to];
            if (u1 >= 0)
            {
                row[2 * u1] = da_dx1 * 3600.0;
                row[2 * u1 + 1] = da_dy1 * 3600.0;
            }
            if (u2 >= 0)
            {
                row[2 * u2] = da_dx2 * 3600.0;
                row[2 * u2 + 1] = da_dy2 * 3600.0;
            }
            addRow(row, resid, kLsAzSigmaSec);
        }

        // 解算
        std::vector<double> dx;
        std::vector<std::vector<double>> A = N;
        std::vector<double> bb = c;
        if (!gaussSolve(A, bb, dx))
        {
            err = L"平面平差秩亏: 起算数据不足(至少需要 2 个已知点, 或 1 个已知点 + 1 个方位角观测; 导线网可增加中间已知点)";
            return false;
        }
        double maxd = 0.0;
        for (int i = 0; i < np; i++)
        {
            if (ux[i] < 0) continue;
            m_points[i].x += dx[2 * ux[i]];
            m_points[i].y += dx[2 * ux[i] + 1];
            maxd = std::max(maxd, std::max(std::fabs(dx[2 * ux[i]]), std::fabs(dx[2 * ux[i] + 1])));
        }
        if (maxd < 1e-6)   // 0.001 mm
        {
            converged = true;
            break;
        }
    }
    (void)converged;

    // 残差与单位权中误差
    double pvv = 0.0;
    m_sumD = 0.0;
    for (auto& a : m_angles)
    {
        const LsPoint& s = m_points[a.stn];
        const LsPoint& b = m_points[a.back];
        const LsPoint& f = m_points[a.fore];
        double c = angDiffNorm(azimuth(s.x, s.y, f.x, f.y),
                               azimuth(s.x, s.y, b.x, b.y));
        a.residualSec = angDiffNorm(a.value.deg(), c) * 3600.0;
        double v = a.residualSec / kLsAngleSigmaSec;
        pvv += v * v;
    }
    for (auto& d : m_dists)
    {
        const LsPoint& a = m_points[d.from];
        const LsPoint& b = m_points[d.to];
        double comp = distOf(a.x, a.y, b.x, b.y);
        m_sumD += comp;
        d.sigmaMm = kLsDistSigmaFixMm + kLsDistSigmaPpm * comp / 1000.0;
        d.residualMm = (d.value - comp) * 1000.0;
        double v = d.residualMm / d.sigmaMm;
        pvv += v * v;
    }
    for (auto& z : m_azs)
    {
        const LsPoint& a = m_points[z.from];
        const LsPoint& b = m_points[z.to];
        double c = azimuth(a.x, a.y, b.x, b.y);
        z.residualSec = angDiffNorm(z.value.deg(), c) * 3600.0;
        double v = z.residualSec / kLsAzSigmaSec;
        pvv += v * v;
    }
    m_redPlane = nobs - ncols;
    m_s0Plane = (m_redPlane > 0) ? std::sqrt(pvv / m_redPlane) : 0.0;

    // 点位中误差: 由最后迭代的法方程系数阵求逆
    if (ncols > 0)
    {
        std::vector<std::vector<double>> N(ncols, std::vector<double>(ncols, 0.0));
        std::vector<double> cc(ncols, 0.0);
        auto addRow2 = [&](const std::vector<double>& row, double sigma)
        {
            double w = 1.0 / (sigma * sigma);
            for (int i = 0; i < ncols; i++)
            {
                if (row[i] == 0.0) continue;
                double wi = w * row[i];
                for (int j = 0; j < ncols; j++)
                    if (row[j] != 0.0) N[i][j] += wi * row[j];
            }
        };
        std::vector<double> row(ncols, 0.0);
        for (const auto& a : m_angles)
        {
            const LsPoint& s = m_points[a.stn];
            const LsPoint& b = m_points[a.back];
            const LsPoint& f = m_points[a.fore];
            std::fill(row.begin(), row.end(), 0.0);
            double da_dx2, da_dy2, da_dx1, da_dy1;
            azDeriv(s.x, s.y, f.x, f.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int uf = ux[a.fore];
            if (uf >= 0) { row[2 * uf] = da_dx2 * 3600.0; row[2 * uf + 1] = da_dy2 * 3600.0; }
            azDeriv(s.x, s.y, b.x, b.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int ub = ux[a.back];
            if (ub >= 0) { row[2 * ub] = -da_dx2 * 3600.0; row[2 * ub + 1] = -da_dy2 * 3600.0; }
            int us = ux[a.stn];
            if (us >= 0)
            {
                double t1, t2, fsx_s, fsy_s, fbx_s, fby_s;
                azDeriv(s.x, s.y, f.x, f.y, t1, t2, fsx_s, fsy_s);
                azDeriv(s.x, s.y, b.x, b.y, t1, t2, fbx_s, fby_s);
                row[2 * us] = (fsx_s - fbx_s) * 3600.0;
                row[2 * us + 1] = (fsy_s - fby_s) * 3600.0;
            }
            addRow2(row, kLsAngleSigmaSec);
        }
        for (const auto& d : m_dists)
        {
            const LsPoint& a = m_points[d.from];
            const LsPoint& b = m_points[d.to];
            double comp = distOf(a.x, a.y, b.x, b.y);
            double sigma = kLsDistSigmaFixMm + kLsDistSigmaPpm * comp / 1000.0;
            std::fill(row.begin(), row.end(), 0.0);
            double dd2x, dd2y, dd1x, dd1y;
            distDeriv(a.x, a.y, b.x, b.y, dd2x, dd2y, dd1x, dd1y);
            int u1 = ux[d.from], u2 = ux[d.to];
            if (u1 >= 0) { row[2 * u1] = dd1x * 1000.0; row[2 * u1 + 1] = dd1y * 1000.0; }
            if (u2 >= 0) { row[2 * u2] = dd2x * 1000.0; row[2 * u2 + 1] = dd2y * 1000.0; }
            addRow2(row, sigma);
        }
        for (const auto& z : m_azs)
        {
            const LsPoint& a = m_points[z.from];
            const LsPoint& b = m_points[z.to];
            std::fill(row.begin(), row.end(), 0.0);
            double da_dx2, da_dy2, da_dx1, da_dy1;
            azDeriv(a.x, a.y, b.x, b.y, da_dx2, da_dy2, da_dx1, da_dy1);
            int u1 = ux[z.from], u2 = ux[z.to];
            if (u1 >= 0) { row[2 * u1] = da_dx1 * 3600.0; row[2 * u1 + 1] = da_dy1 * 3600.0; }
            if (u2 >= 0) { row[2 * u2] = da_dx2 * 3600.0; row[2 * u2 + 1] = da_dy2 * 3600.0; }
            addRow2(row, kLsAzSigmaSec);
        }
        // 求逆(对角线即协因数)
        std::vector<double> x0;
        std::vector<std::vector<double>> A2 = N;
        if (gaussSolve(A2, cc, x0))
        {
            // 用消元后上三角回代求逆对角线: 对每个单位向量解一次
            for (int k = 0; k < ncols; k++)
            {
                std::vector<double> e(ncols, 0.0);
                e[k] = 1.0;
                std::vector<std::vector<double>> M = N;
                std::vector<double> eb = e;
                std::vector<double> col;
                if (gaussSolve(M, eb, col))
                {
                    double qkk = col[k];
                    double sigma = (m_s0Plane > 0.0) ? m_s0Plane * std::sqrt(std::max(qkk, 0.0)) : 0.0;
                    for (int i = 0; i < np; i++)
                    {
                        if (ux[i] < 0) continue;
                        if (2 * ux[i] == k) m_points[i].sx = sigma * 1000.0;       // 换算 mm
                        if (2 * ux[i] + 1 == k) m_points[i].sy = sigma * 1000.0;
                    }
                }
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------
// 高程部分(线性, 单次解算)
// ---------------------------------------------------------------------
bool LeastSquaresAdjust::solveElev(std::wstring& err)
{
    if (m_vds.empty())
    {
        // 没有高差观测: 高程部分为空(不影响平面)
        return true;
    }
    int np = (int)m_points.size();
    std::vector<int> ux(np, -1);
    int nu = 0;
    for (int i = 0; i < np; i++)
    {
        if (!m_points[i].known)
        {
            ux[i] = nu;
            nu++;
        }
    }
    int nobs = (int)m_vds.size();
    if (nu == 0)
    {
        double pvv = 0.0;
        for (auto& v : m_vds)
        {
            const LsPoint& a = m_points[v.from];
            const LsPoint& b = m_points[v.to];
            double c = b.h - a.h;
            v.sigmaMm = kLsVdSigmaMm;
            v.residualMm = (v.value - c) * 1000.0;
            double t = v.residualMm / kLsVdSigmaMm;
            pvv += t * t;
        }
        m_redElev = nobs;
        m_s0Elev = std::sqrt(pvv / std::max(nobs, 1));
        return true;
    }
    // 已知点高程应至少 1 个: 检查
    {
        int nk = 0;
        for (const auto& p : m_points)
        {
            if (p.known) nk++;
        }
        if (nk == 0)
        {
            err = L"高程平差秩亏: 至少需要 1 个已知点高程";
            return false;
        }
    }
    std::vector<std::vector<double>> N(nu, std::vector<double>(nu, 0.0));
    std::vector<double> c(nu, 0.0);
    for (const auto& v : m_vds)
    {
        const LsPoint& a = m_points[v.from];
        const LsPoint& b = m_points[v.to];
        double comp = b.h - a.h;
        double resid = (v.value - comp) * 1000.0;   // mm
        // 系数按 mm/m(即 1000), 使法方程解出的改正数为米
        double w = 1.0 / (kLsVdSigmaMm * kLsVdSigmaMm);
        double wk = w * 1000.0 * 1000.0;
        double wc = w * 1000.0;
        int u1 = ux[v.from], u2 = ux[v.to];
        if (u1 >= 0) { c[u1] += -wc * resid; N[u1][u1] += wk; }
        if (u2 >= 0) { c[u2] += wc * resid; N[u2][u2] += wk; }
        if (u1 >= 0 && u2 >= 0)
        {
            N[u1][u2] -= wk;
            N[u2][u1] -= wk;
        }
    }
    std::vector<double> dx;
    std::vector<std::vector<double>> A = N;
    std::vector<double> bb = c;
    if (!gaussSolve(A, bb, dx))
    {
        err = L"高程平差秩亏: 至少需要 1 个已知点高程";
        return false;
    }
    for (int i = 0; i < np; i++)
    {
        if (ux[i] >= 0) m_points[i].h += dx[ux[i]];
    }
    double pvv = 0.0;
    for (auto& v : m_vds)
    {
        const LsPoint& a = m_points[v.from];
        const LsPoint& b = m_points[v.to];
        double comp = b.h - a.h;
        v.sigmaMm = kLsVdSigmaMm;
        v.residualMm = (v.value - comp) * 1000.0;
        double t = v.residualMm / kLsVdSigmaMm;
        pvv += t * t;
    }
    m_redElev = nobs - nu;
    m_s0Elev = (m_redElev > 0) ? std::sqrt(pvv / m_redElev) : 0.0;
    // 高程点位中误差(需在 σ0 求出之后)
    std::vector<std::vector<double>> A2 = N;
    std::vector<double> x0;
    if (gaussSolve(A2, bb, x0))
    {
        for (int k = 0; k < nu; k++)
        {
            std::vector<double> e(nu, 0.0);
            e[k] = 1.0;
            std::vector<std::vector<double>> M = N;
            std::vector<double> eb = e;
            std::vector<double> col;
            if (gaussSolve(M, eb, col))
            {
                double qkk = col[k];
                double sig = (m_s0Elev > 0.0) ? m_s0Elev * std::sqrt(std::max(qkk, 0.0)) : 0.0;
                for (int i = 0; i < np; i++)
                    if (ux[i] == k) m_points[i].sh = sig * 1000.0;   // mm
            }
        }
    }
    return true;
}
