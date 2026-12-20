#pragma once
// =====================================================================
// plane_adjust.h / plane_adjust.cpp —— 平面坐标近似平差类
// 计算方法(附和导线简易平差):
//   1. 计算角度闭合差 fβ = Σβ测 - (α终 - α起 + n·180°);
//   2. 改正数按角度数平均分配, 取整秒(余数分配), 得平差后角值;
//   3. 用平差后角值推算各边坐标方位角(取整秒);
//   4. 用平差后方位角与边长计算坐标增量(ΔX=D·sinα, ΔY=D·cosα, 与
//      α=atan2(ΔX,ΔY) 的坐标反算约定一致), 计算坐标闭合差 fx、fy;
//   5. 坐标闭合差按"相邻已知点分段"分配(中间已知点坐标保持不变),
//      平差后增量取 3 位小数(链内末段凑整);
//   6. 依次推算各待定点坐标(取 3 位小数);
//   7. 计算导线全长相对闭合差 K = 1/N(N 为整数)。
// =====================================================================
#include <vector>
#include <string>
#include "angle.h"
#include "traverse.h"
#include "logger.h"

// 角度闭合差分配结果行: 测站 | 观测角值 | 改正数(秒) | 平差后角值
struct PlaneAngleRow
{
    std::wstring stn;      // 测站名
    Angle obs;             // 观测角值 β
    long long vSec = 0;    // 改正数(整秒)
    Angle adj;             // 平差后角值
    bool leftAngle = true; // 左角(true)或右角(false)
};

// 坐标方位角结果行: 测段 | 平差后方位角
struct PlaneAzimuthRow
{
    std::wstring side;     // 测段名
    Angle azimuth;         // 坐标方位角
};

// 坐标增量结果行: 测段 | 边长 | 观测增量 | 改正数 | 平差后增量
struct PlaneIncRow
{
    std::wstring side;
    double D = 0.0;
    double dxObs = 0.0, dyObs = 0.0;
    double vx = 0.0, vy = 0.0;
    double dxAdj = 0.0, dyAdj = 0.0;
};

// 待定点坐标结果行
struct PlaneCoordRow
{
    std::wstring pt;
    double x = 0.0, y = 0.0;
};

// 测站水平角观测检核行: 半测回角值(盘左/盘右)、一测回角值、2C
struct PlaneFaceRow
{
    std::wstring stn;
    bool hasL = false, hasR = false;
    Angle betaL, betaR;            // 半测回角值
    Angle betaMean;                // 一测回角值
    bool hasForeTwoC = false;      // 前视 2C(盘左 − (盘右−180°))
    long long foreTwoCSec = 0;
    bool hasBackTwoC = false;      // 后视 2C
    long long backTwoCSec = 0;
};

class PlaneAdjustment
{
public:
    // 执行平面近似平差; 成功返回 true
    bool compute(const Traverse& tr, Logger* log, std::wstring& err);

    // 设置限差标准(角度闭合差系数 ″/√n、相对闭合差分母 N), 默认图根(40, 4000)
    void setLimits(double fBetaCoef, double kDenom)
    {
        m_fBetaCoef = fBetaCoef;
        m_relLimitDen = kDenom;
    }

    bool valid() const { return m_valid; }

    // ---- 角度部分 ----
    int angleCount() const { return m_k; }               // 观测角个数 n
    const Angle& sumBetaObs() const { return m_sumBetaObs; }
    const Angle& sumBetaTheo() const { return m_sumBetaTheo; }
    long long fBetaSec() const { return m_fBetaSec; }    // 角度闭合差(整秒)
    double angleLimitSec() const { return m_angleLimitSec; }  // 限差 40″√n
    bool angleOk() const { return m_angleOk; }           // 闭合差是否合格
    const std::vector<PlaneAngleRow>& angleRows() const { return m_angleRows; }
    const std::vector<PlaneAzimuthRow>& azimuthRows() const { return m_azRows; }
    const std::vector<PlaneFaceRow>& faceRows() const { return m_faceRows; }

    // ---- 坐标部分 ----
    double fx() const { return m_fx; }
    double fy() const { return m_fy; }
    double fs() const { return m_fs; }                   // 导线全长闭合差
    double sumD() const { return m_sumD; }               // 导线总长
    long long relDenominator() const { return m_relDen; }// 相对闭合差分母 N(0 表示∞)
    double relLimitDen() const { return m_relLimitDen; } // 相对闭合差限差分母 N(1/N)
    bool relOk() const { return m_relOk; }               // 相对闭合差是否合格
    const std::vector<PlaneIncRow>& incRows() const { return m_incRows; }
    const std::vector<PlaneCoordRow>& coordRows() const { return m_coordRows; }
    // 检核: 由平差结果推算的终点坐标
    double endComputedX() const { return m_endX; }
    double endComputedY() const { return m_endY; }

private:
    bool m_valid = false;
    int m_k = 0;                        // 观测角个数
    double m_fBetaCoef = 40.0;          // 角度闭合差限差系数(″/√n)
    double m_relLimitDen = 4000.0;      // 相对闭合差限差分母 N(1/N)
    Angle m_sumBetaObs, m_sumBetaTheo;  // Σβ测、Σβ理
    long long m_fBetaSec = 0;           // 角度闭合差(整秒)
    double m_angleLimitSec = 0.0;       // 角度闭合差限差(秒)
    bool m_angleOk = false;
    std::vector<PlaneAngleRow> m_angleRows;
    std::vector<PlaneAzimuthRow> m_azRows;
    std::vector<PlaneFaceRow> m_faceRows;
    double m_fx = 0.0, m_fy = 0.0, m_fs = 0.0;
    double m_sumD = 0.0;
    long long m_relDen = 0;
    bool m_relOk = false;
    std::vector<PlaneIncRow> m_incRows;
    std::vector<PlaneCoordRow> m_coordRows;
    double m_endX = 0.0, m_endY = 0.0;
};
