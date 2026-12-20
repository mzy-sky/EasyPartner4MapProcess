// =====================================================================
// traverse.cpp —— 导线数据容器类实现
// =====================================================================
#include "traverse.h"
#include "util.h"

// ---------------------------------------------------------------------
// 新建导线
// ---------------------------------------------------------------------
void Traverse::setup(int n, int type)
{
    m_points.clear();
    m_segs.clear();
    m_travType = (type >= 0 && type <= 2) ? type : 0;
    if (n <= 0) return;
    for (int i = 0; i < n; i++)
    {
        TraversePoint p;
        p.name = L"P" + fmtInt(i + 1);   // 默认点名 P1、P2 ...
        m_points.push_back(p);
    }
    int sideNum = n - 1 + (isClosed() ? 1 : 0);   // 闭合导线多一条闭合边
    for (int i = 0; i < sideNum; i++)
        m_segs.push_back(Observation());
}

// ---------------------------------------------------------------------
// 显示文字
// ---------------------------------------------------------------------
std::wstring Traverse::pointLabel(int i) const
{
    if (i < 0 || i >= (int)m_points.size()) return L"?";
    return m_points[i].name + L"(" + m_points[i].typeText() + L")";
}

std::wstring Traverse::sideLabel(int i) const
{
    if (i < 0 || i >= (int)m_segs.size()) return L"?";
    return m_points[i].name + L"→" + m_points[sideEndIndex(i)].name;
}

int Traverse::sideEndIndex(int i) const
{
    if (i < 0 || i >= (int)m_segs.size()) return 0;
    if (isClosed() && i == (int)m_segs.size() - 1) return 0;   // 闭合边终点为起点
    return i + 1;
}

// ---------------------------------------------------------------------
// 半测回角值(β左/β右)
// ---------------------------------------------------------------------
bool Traverse::observedBetaFaces(int i, Angle& betaL, Angle& betaR,
                                 bool& hasL, bool& hasR) const
{
    int n = (int)m_points.size();
    if (i < 0 || i >= n || i >= (int)m_segs.size()) return false;
    if (!isClosed() && (i < 1 || i >= n - 1)) return false;   // 附合/网: 1..n-2
    const BackObs& b = m_points[i].back;
    const Observation& f = m_segs[i];
    hasL = b.faceL.hasHR && f.faceL.hasHR;
    hasR = b.faceR.hasHR && f.faceR.hasHR;
    if (hasL) betaL = (f.faceL.HR - b.faceL.HR).normalized();
    if (hasR) betaR = (f.faceR.HR - b.faceR.HR).normalized();
    return hasL || hasR;
}

// ---------------------------------------------------------------------
// 观测水平角 β(一测回角值)
// ---------------------------------------------------------------------
bool Traverse::observedBeta(int i, Angle& out) const
{
    int n = (int)m_points.size();
    if (i < 0 || i >= n || i >= (int)m_segs.size()) return false;
    if (!isClosed() && (i < 1 || i >= n - 1)) return false;
    // 直接 β 优先
    if (m_points[i].back.hasBeta)
    {
        out = m_points[i].back.beta.normalized();
        return true;
    }
    // 半测回角值取平均(单盘位时直接用该半测回值)
    Angle bL, bR;
    bool hasL = false, hasR = false;
    if (!observedBetaFaces(i, bL, bR, hasL, hasR)) return false;
    if (hasL && hasR)
    {
        out = meanOfTwoAngles(bL, bR);
        return true;
    }
    out = hasL ? bL : bR;
    return true;
}

// ---------------------------------------------------------------------
// 临时方位角与边长(供测站图绘制真实形状)
// ---------------------------------------------------------------------
bool Traverse::provisionalAzimuths(std::vector<Angle>& az, std::vector<double>& dist) const
{
    int n = (int)m_points.size();
    if (n < 2) return false;
    az.clear();
    dist.clear();
    if (!m_points[0].hasStartAz) return false;      // 需要起始方位角
    az.push_back(m_points[0].startAz.normalized());
    int sides = sideCount();
    int lastAngle = isClosed() ? n - 1 : n - 2;
    for (int i = 0; i < sides; i++)
    {
        double d = 0.0;
        if (!m_segs[i].effectiveHD(d)) return false;   // 需要每条边的平距
        dist.push_back(d);
        // 需要测站 i+1 的水平角(闭合导线末测站也有角, 方位角链闭合到起始边)
        if (i + 1 <= lastAngle)
        {
            Angle b;
            if (!observedBeta(i + 1, b)) return false;
            // 左角: α后 = α前 + β − 180°; 右角: α后 = α前 − β + 180°
            if (m_points[i + 1].leftAngle)
                az.push_back((az.back() + b - Angle(180.0)).normalized());
            else
                az.push_back((az.back() - b + Angle(180.0)).normalized());
        }
    }
    return true;
}

// ---------------------------------------------------------------------
// 平面平差数据完整性检查
// ---------------------------------------------------------------------
std::wstring Traverse::validatePlane() const
{
    std::wstring err;
    int n = (int)m_points.size();
    if (n < 3)
    {
        err += L"导线点数少于 3 个, 无法进行平面平差。\r\n";
        return err;
    }
    const TraversePoint& first = m_points.front();
    if (isClosed())
    {
        // 闭合导线: 起点已知 + 起始方位角; 各测站(含首末)水平角; 各测段(含闭合边)平距
        if (!first.known)
            err += L"首点[" + first.name + L"]必须设为已知点并输入坐标 X、Y。\r\n";
        if (!first.hasStartAz)
            err += L"首点[" + first.name + L"]缺少起始边方位角 α起(闭合导线定向)。\r\n";
        for (int i = 0; i < n; i++)
        {
            const TraversePoint& p = m_points[i];
            bool ok = p.back.hasBeta
                   || (p.back.faceL.hasHR && m_segs[i].faceL.hasHR)
                   || (p.back.faceR.hasHR && m_segs[i].faceR.hasHR);
            if (!ok)
                err += L"测站[" + p.name + L"]缺少水平角 β(闭合导线每个测站都需要后视与前视的盘左或盘右 HR, 或直接输入 β)。\r\n";
        }
        for (int i = 0; i < sideCount(); i++)
        {
            double d = 0.0;
            if (!m_segs[i].effectiveHD(d))
                err += L"测段" + sideLabel(i) + L"缺少平距 HD 或斜距 SD。\r\n";
        }
        return err;
    }
    // 附合导线 / 导线网
    if (!first.known)
        err += L"首点[" + first.name + L"]必须设为已知点并输入坐标 X、Y。\r\n";
    if (m_travType == kAttaching && !first.hasStartAz)
        err += L"首点[" + first.name + L"]缺少起始边方位角 α起。\r\n";
    // 末点: 已知点; 附合导线还需终边方位角
    const TraversePoint& last = m_points.back();
    if (!last.known)
        err += L"末点[" + last.name + L"]必须设为已知点并输入坐标 X、Y。\r\n";
    if (m_travType == kAttaching && !last.hasEndAz)
        err += L"末点[" + last.name + L"]缺少终边方位角 α终。\r\n";
    // 中间各测站: 水平角 β(后视+前视的盘左/盘右 HR, 或直接 β)
    for (int i = 1; i <= n - 2; i++)
    {
        const TraversePoint& p = m_points[i];
        bool ok = p.back.hasBeta
               || (p.back.faceL.hasHR && m_segs[i].faceL.hasHR)
               || (p.back.faceR.hasHR && m_segs[i].faceR.hasHR);
        if (!ok)
            err += L"测站[" + p.name + L"]缺少水平角 β(请输入后视与前视的盘左或盘右 HR, 或直接输入 β)。\r\n";
    }
    // 各测段: 平距 HD 或斜距 SD
    for (int i = 0; i < sideCount(); i++)
    {
        double d = 0.0;
        if (!m_segs[i].effectiveHD(d))
            err += L"测段" + sideLabel(i) + L"缺少平距 HD 或斜距 SD。\r\n";
    }
    return err;
}

// ---------------------------------------------------------------------
// 高程平差数据完整性检查
// ---------------------------------------------------------------------
std::wstring Traverse::validateElev() const
{
    std::wstring err;
    int n = (int)m_points.size();
    if (n < 2)
    {
        err += L"导线点数少于 2 个, 无法进行高程平差。\r\n";
        return err;
    }
    const TraversePoint& first = m_points.front();
    if (!first.known)
        err += L"首点[" + first.name + L"]必须设为已知点并输入高程 H。\r\n";
    if (isClosed())
    {
        // 闭合导线: 起点已知高程即可(闭合高差 Σh = 0)
        for (int i = 0; i < sideCount(); i++)
        {
            double h = 0.0;
            if (!m_segs[i].effectiveVD(h))
                err += L"测段" + sideLabel(i) + L"缺少高差 VD(或垂直角 V 与斜距 SD/平距 HD)。\r\n";
        }
        return err;
    }
    const TraversePoint& last = m_points.back();
    if (!last.known)
        err += L"末点[" + last.name + L"]必须设为已知点并输入高程 H。\r\n";
    for (int i = 0; i < sideCount(); i++)
    {
        double h = 0.0;
        if (!m_segs[i].effectiveVD(h))
            err += L"测段" + sideLabel(i) + L"缺少高差 VD(或垂直角 V 与斜距 SD/平距 HD)。\r\n";
    }
    return err;
}
