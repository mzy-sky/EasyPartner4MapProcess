#pragma once
// =====================================================================
// traverse.h / traverse.cpp —— 导线数据容器类
// 管理 n 个导线点与 n-1 条测段, 提供:
//   数据完整性检查(平面/高程)、观测水平角 β 提取、
//   按观测数据推算的临时方位角(供"测站图"示意真实形状)。
// =====================================================================
#include <vector>
#include <string>
#include "traverse_point.h"
#include "observation.h"

class Traverse
{
public:
    // 导线类型: 0=附合导线(起终已知+起终方位角), 1=闭合导线(起点已知+起始方位角,
    // 末测段闭合至起点), 2=导线网(起终已知点, 起终方位角可选, 最小二乘整体平差)
    static constexpr int kAttaching = 0;
    static constexpr int kClosed    = 1;
    static constexpr int kNetwork   = 2;

    // 新建导线: n 个点(默认点名 P1..Pn); 附合/导线网 n-1 条测段,
    // 闭合导线 n 条测段(末测段为闭合边 Pn→P1)
    void setup(int n, int type = 0);

    int n() const { return (int)m_points.size(); }
    int travType() const { return m_travType; }
    void setTravType(int t) { m_travType = t; }
    bool isClosed() const { return m_travType == kClosed; }
    int sideCount() const { return (int)m_segs.size(); }   // 测段数(闭合导线含闭合边)

    // 误差评定标准在 limitSpecs() 表中的下标(0=不评定, 1=图根导线); 随工程保存
    int standardIdx = 1;

    // 迭代精算随机误差百分比(0~100): 精算生成的微小随机误差取对应限差的
    // 该百分比(0=无误差, 生成严格闭合的零误差数据); 随工程保存
    int errorPct = 30;

    const std::vector<TraversePoint>& points() const { return m_points; }
    std::vector<TraversePoint>& points() { return m_points; }
    const std::vector<Observation>& segs() const { return m_segs; }
    std::vector<Observation>& segs() { return m_segs; }

    // 导线点显示文字: "名(类型)", 如 "A(已知点)"
    std::wstring pointLabel(int i) const;
    // 测段显示文字: "点名→点名", 如 "A→T1"(闭合导线末测段为 "Pn→P1")
    std::wstring sideLabel(int i) const;
    // 测段 i 的终点下标(闭合导线末测段终点为 0, 其余为 i+1)
    int sideEndIndex(int i) const;

    // 提取测站 i 的观测水平角 β(一测回角值):
    //   直接 β 优先; 否则 半测回 β左 = 前视盘左HR − 后视盘左HR,
    //   半测回 β右 = 前视盘右HR − 后视盘右HR, 一测回角值取两半测回平均;
    //   只有一个盘位有数据时用该半测回值。
    //   附合/导线网: 1<=i<=n-2; 闭合导线: 0<=i<=n-1(末测站前视为闭合边)
    bool observedBeta(int i, Angle& out) const;

    // 提取测站 i 的半测回角值(β左/β右), 供成果报告显示盘位检核
    bool observedBetaFaces(int i, Angle& betaL, Angle& betaR,
                           bool& hasL, bool& hasR) const;

    // 用观测数据推算各边临时方位角与边长(用于测站图示意);
    // 需要起始方位角、全部中间角与全部边长, 缺任一数据返回 false
    bool provisionalAzimuths(std::vector<Angle>& az, std::vector<double>& dist) const;

    // 平面平差数据完整性检查: 返回空串表示通过, 否则返回错误说明(可能多条)
    std::wstring validatePlane() const;
    // 高程平差数据完整性检查
    std::wstring validateElev() const;

private:
    std::vector<TraversePoint> m_points;   // 导线点
    std::vector<Observation> m_segs;       // 测段观测数据(附合/网 n-1 条, 闭合 n 条)
    int m_travType = 0;                    // 导线类型(0 附合 / 1 闭合 / 2 导线网)
};
