#pragma once
// =====================================================================
// observation.h / observation.cpp —— 测段观测数据类
// 一条测段(测站 i 照准点 i+1)的前视观测, 精细到盘位:
//   盘左/盘右: 水平度盘读数 HR、竖直角 V(高度角);
//   距离: 斜距 SD、平距 HD、高差 VD(可缺省)。
// 约定:
//   盘右 HR 与盘左相差约 180°(取平均时自动归算);
//   竖直角取平均 α = (盘左V − 盘右V)/2, 指标差 i = (盘左V + 盘右V)/2。
// =====================================================================
#include "angle.h"

// 一个盘位(盘左或盘右)的角度观测值
struct FaceObs
{
    bool hasHR = false;   // 水平度盘读数 HR
    Angle HR;
    bool hasV = false;    // 竖直角 V(高度角)
    Angle V;
};

// 2C = 盘左HR − (盘右HR − 180°), 归算到 (−180°,180°]; 缺任一盘返回 false
// (用于盘位差检核, 一般限差 ±60″)
bool twoC(const FaceObs& faceL, const FaceObs& faceR, Angle& out);

// 竖盘指标差(两盘都有 V 时), 自动识别两种盘位约定:
//   高度角(盘左+盘右 ≈ 0°):   i = (盘左V + 盘右V)/2
//   天顶距(盘左+盘右 ≈ 360°): i = (盘左V + 盘右V)/2 − 180°
// 输出归算后的小指标差(一般限差 ±15″); 缺任一盘返回 false
bool verticalIndexError(const FaceObs& faceL, const FaceObs& faceR, Angle& out);

// 测站的后视观测(测站 i 照准点 i−1), 存储于导线点中
struct BackObs
{
    FaceObs faceL, faceR;      // 盘左/盘右观测
    bool hasBeta = false;      // 直接水平角 β(可选, 输入后忽略盘位计算)
    Angle beta;
    // 对向(往返)三角高程: 返测高差 VD(测站 i → 点 i−1 方向, 即测段 i−1 的返测值);
    // 有值时与测段往测高差做往返较差检核, 并取往返均值参与高程平差
    bool hasVD = false;
    double VD = 0.0;
};

// 测段前视观测
class Observation
{
public:
    FaceObs faceL, faceR;      // 盘左/盘右观测
    bool hasSD = false;        // 斜距 SD(m)
    double SD = 0.0;
    bool hasHD = false;        // 平距 HD(m)
    double HD = 0.0;
    bool hasVD = false;        // 高差 VD(m)
    double VD = 0.0;

    // 有效平距: 优先 HD; 否则 SD*cos(平均竖直角); 都没有返回 false
    bool effectiveHD(double& out) const;
    // 有效高差: 优先 VD; 否则 SD*sin(平均V); 再否则 HD*tan(平均V)
    bool effectiveVD(double& out) const;
    // 平均水平度盘读数(盘右归算到盘左 −180° 后与盘左取平均; 单盘时用单盘值)
    bool meanHR(Angle& out) const;
    // 平均竖直角: 高度角约定 α = (盘左V − 盘右V)/2;
    // 天顶距约定(自动识别) α = 90° − Z = (盘右V − 盘左V)/2 − 90°;
    // 两盘都有时输出指标差 i(见 verticalIndexError); 只有单盘时按该盘直接换算
    bool meanVerticalAngle(Angle& out, Angle* indexError = nullptr) const;
};
