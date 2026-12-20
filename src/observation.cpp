// =====================================================================
// observation.cpp —— 测段观测数据类实现
// =====================================================================
#include "observation.h"
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg2Rad = kPi / 180.0;
}

// ---------------------------------------------------------------------
// 2C = 盘左 − (盘右 − 180°)
// ---------------------------------------------------------------------
bool twoC(const FaceObs& faceL, const FaceObs& faceR, Angle& out)
{
    if (!faceL.hasHR || !faceR.hasHR) return false;
    out = (faceL.HR - (faceR.HR - 180.0)).signedNormalized();
    return true;
}

// ---------------------------------------------------------------------
// 竖盘指标差(自动识别高度角/天顶距两种盘位约定)
// ---------------------------------------------------------------------
bool verticalIndexError(const FaceObs& faceL, const FaceObs& faceR, Angle& out)
{
    if (!faceL.hasV || !faceR.hasV) return false;
    double s = faceL.V.deg() + faceR.V.deg();
    // 高度角: 盘左+盘右 ≈ 0°; 天顶距: 盘左+盘右 ≈ 360°
    if (s > 170.0)
        out = Angle((s - 360.0) * 0.5);
    else
        out = Angle(s * 0.5);
    return true;
}

// ---------------------------------------------------------------------
// 平均竖直角 α 与指标差(自动识别高度角/天顶距两种盘位约定)
//   高度角: α = (盘左V − 盘右V)/2,   i = (盘左V + 盘右V)/2
//   天顶距: α = 90° − Z,           i = (盘左V + 盘右V)/2 − 180°
//     其中 Z=(盘左V + 360° − 盘右V)/2, 故 α = (盘右V − 盘左V)/2 − 90°
// ---------------------------------------------------------------------
bool Observation::meanVerticalAngle(Angle& out, Angle* indexError) const
{
    if (faceL.hasV && faceR.hasV)
    {
        double s = faceL.V.deg() + faceR.V.deg();
        if (s > 170.0)
        {
            // 天顶距(盘左+盘右 ≈ 360°)
            out = (faceR.V - faceL.V) * 0.5 - 90.0;
            if (indexError) *indexError = Angle((s - 360.0) * 0.5);
        }
        else
        {
            // 高度角(盘左+盘右 ≈ 0°)
            out = (faceL.V - faceR.V) * 0.5;
            if (indexError) *indexError = Angle(s * 0.5);
        }
        return true;
    }
    if (faceL.hasV)          // 只有盘左: |V|>90° 视为天顶距 α=90°−V, 否则视为高度角 α=V
    {
        out = (faceL.V.deg() > 90.0) ? (Angle(90.0) - faceL.V) : faceL.V;
        return true;
    }
    if (faceR.hasV)          // 只有盘右: |V|>90° 视为天顶距 α=V−270°, 否则按 α=−V
    {
        out = (faceR.V.deg() > 90.0) ? (faceR.V - Angle(270.0)) : -faceR.V;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------
// 平均水平度盘读数(盘右归算到盘左后取平均)
// ---------------------------------------------------------------------
bool Observation::meanHR(Angle& out) const
{
    if (faceL.hasHR && faceR.hasHR)
    {
        out = meanOfTwoAngles(faceL.HR, faceR.HR - 180.0);
        return true;
    }
    if (faceL.hasHR)
    {
        out = faceL.HR.normalized();
        return true;
    }
    if (faceR.hasHR)
    {
        out = (faceR.HR - 180.0).normalized();
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------
// 有效平距: 优先 HD, 其次 SD*cos(平均竖直角)
// ---------------------------------------------------------------------
bool Observation::effectiveHD(double& out) const
{
    if (hasHD)
    {
        out = HD;
        return true;
    }
    if (hasSD)
    {
        Angle v;
        double rad = meanVerticalAngle(v) ? v.deg() * kDeg2Rad : 0.0;
        out = SD * std::cos(rad);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------
// 有效高差: 优先 VD, 其次 SD*sin(平均V), 再其次 HD*tan(平均V)
// ---------------------------------------------------------------------
bool Observation::effectiveVD(double& out) const
{
    if (hasVD)
    {
        out = VD;
        return true;
    }
    Angle v;
    if (!meanVerticalAngle(v)) return false;
    double rad = v.deg() * kDeg2Rad;
    if (hasSD)
    {
        out = SD * std::sin(rad);
        return true;
    }
    if (hasHD)
    {
        out = HD * std::tan(rad);
        return true;
    }
    return false;
}
