#pragma once
// =====================================================================
// ls_adjust.h / ls_adjust.cpp —— 最小二乘严密平差(间接平差)
// 对导线(含闭合导线/导线网)的全部观测做整体平差:
//   水平角、距离、方位角、高差(先验中误差取仪器标称精度),
// 已知点坐标/高程作为起算数据固定, 输出平差后坐标/高程、
// 各观测残差、单位权中误差(后验)与点位中误差。
// 坐标约定与全程序一致: α = atan2(ΔX, ΔY), X 为东坐标、Y 为北坐标。
// =====================================================================
#include <vector>
#include <string>
#include "angle.h"

// 先验中误差(仪器标称精度)
constexpr double kLsAngleSigmaSec = 5.0;    // 水平角 5″
constexpr double kLsAzSigmaSec    = 5.0;    // 方位角 5″
constexpr double kLsDistSigmaFixMm = 2.0;   // 距离固定项 2mm
constexpr double kLsDistSigmaPpm   = 3.0;   // 距离比例项 3ppm
constexpr double kLsVdSigmaMm      = 5.0;   // 高差 5mm

// 平差点
struct LsPoint
{
    std::wstring name;
    bool known = false;             // 已知点: 坐标/高程固定
    double x = 0.0, y = 0.0, h = 0.0;
    double sx = 0.0, sy = 0.0, sh = 0.0;   // 平差后点位中误差
};

// 水平角观测: 测站 stn, 后视 back, 前视 fore(均为点下标), 一测回角值
struct LsAngleObs
{
    int stn = 0, back = 0, fore = 0;
    Angle value;
    double residualSec = 0.0;      // 平差后残差(″)
};

// 距离观测(平距)
struct LsDistObs
{
    int from = 0, to = 0;
    double value = 0.0;
    double sigmaMm = 0.0;          // 先验中误差(mm) = 2 + 3ppm·D
    double residualMm = 0.0;
};

// 方位角观测
struct LsAzObs
{
    int from = 0, to = 0;
    Angle value;
    double residualSec = 0.0;
};

// 高差观测
struct LsVdObs
{
    int from = 0, to = 0;
    double value = 0.0;
    double sigmaMm = 0.0;          // 先验中误差(mm)
    double residualMm = 0.0;
};

class LeastSquaresAdjust
{
public:
    // 执行平差; 成功返回 true(数据不足/秩亏时返回 false 并给出说明)
    bool compute(std::wstring& err);
    bool valid() const { return m_valid; }

    int iterations() const { return m_iters; }
    int redundancyPlane() const { return m_redPlane; }   // 平面多余观测数
    int redundancyElev() const { return m_redElev; }     // 高程多余观测数
    double sigma0Plane() const { return m_s0Plane; }     // 平面单位权中误差(后验)
    double sigma0Elev() const { return m_s0Elev; }       // 高程单位权中误差(后验)
    int angleObsCount() const { return (int)m_angles.size(); }
    int distObsCount() const { return (int)m_dists.size(); }
    int azObsCount() const { return (int)m_azs.size(); }
    int vdObsCount() const { return (int)m_vds.size(); }
    double sumDist() const { return m_sumD; }

    std::vector<LsPoint>& points() { return m_points; }
    const std::vector<LsPoint>& points() const { return m_points; }
    std::vector<LsAngleObs>& angles() { return m_angles; }
    const std::vector<LsAngleObs>& angles() const { return m_angles; }
    std::vector<LsDistObs>& dists() { return m_dists; }
    const std::vector<LsDistObs>& dists() const { return m_dists; }
    std::vector<LsAzObs>& azimuths() { return m_azs; }
    const std::vector<LsAzObs>& azimuths() const { return m_azs; }
    std::vector<LsVdObs>& vds() { return m_vds; }
    const std::vector<LsVdObs>& vds() const { return m_vds; }

private:
    bool solvePlane(std::wstring& err);
    bool solveElev(std::wstring& err);

    std::vector<LsPoint> m_points;
    std::vector<LsAngleObs> m_angles;
    std::vector<LsDistObs> m_dists;
    std::vector<LsAzObs> m_azs;
    std::vector<LsVdObs> m_vds;
    bool m_valid = false;
    int m_iters = 0;
    int m_redPlane = 0, m_redElev = 0;
    double m_s0Plane = 0.0, m_s0Elev = 0.0;
    double m_sumD = 0.0;
};
