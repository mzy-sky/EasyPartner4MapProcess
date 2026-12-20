#pragma once
// =====================================================================
// traverse_point.h / traverse_point.cpp —— 导线点类
// 属性: 点名、类型(已知点/待定点)、坐标 X/Y、高程 H;
//       首点可存起始边方位角、末点可存终边方位角;
//       后视观测(测站 i 照准点 i−1, 盘左/盘右 + 可选直接水平角 β)。
// =====================================================================
#include <string>
#include "angle.h"
#include "observation.h"

class TraversePoint
{
public:
    std::wstring name;             // 点名(可自定义)
    bool known = false;            // 是否为已知点
    double x = 0.0, y = 0.0;       // 平面坐标(已知点有效)
    double h = 0.0;                // 高程(已知点有效)

    bool hasStartAz = false;       // 首点: 起始边方位角 α起
    Angle startAz;
    bool hasEndAz = false;         // 末点: 终边方位角 α终
    Angle endAz;

    // 首点: 起始边方位角按两点坐标反算数据(未知 α起 时,
    // 输入起点坐标与起始边终点坐标, 自动反算 α起 = atan2(X2-X1, Y2-Y1))
    bool hasAzRef = false;
    double azRefX = 0.0, azRefY = 0.0;   // 起始边终点坐标(第二点)

    // 末点: 终边方位角按两点坐标反算数据(未知 α终 时,
    // 输入末点坐标与终边起点坐标, 自动反算 α终 = atan2(X末-X起, Y末-Y起))
    bool hasEndAzRef = false;
    double endAzRefX = 0.0, endAzRefY = 0.0;   // 终边起点坐标(倒数第二点)

    // 水平角类型: true=左角(前进方向左侧), false=右角(前进方向右侧)
    // 方位角推算: 左角 α后 = α前 + β − 180°; 右角 α后 = α前 − β + 180°
    bool leftAngle = true;

    BackObs back;                  // 后视观测(仅中间测站与末点有意义)

    // 类型文字
    std::wstring typeText() const { return known ? L"已知点" : L"待定点"; }
};
