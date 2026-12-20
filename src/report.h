#pragma once
// =====================================================================
// report.h / report.cpp —— 成果报告组装模块
// 将输入数据摘要、平面平差结果、高程平差结果组装为完整的文本报告,
// 以"图示 + 分行表格"的形式呈现, 用于界面右侧显示与 txt 文件保存。
// =====================================================================
#include <string>
#include "traverse.h"
#include "plane_adjust.h"
#include "elev_adjust.h"
#include "ls_adjust.h"
#include "standards.h"

// 组装完整成果报告(plane/elev/ls 可为空指针, 表示该部分未计算);
// spec 为所选误差评定标准(空指针或下标 0 = 不评定);
// ls 为最小二乘严密平差结果(第三部分章节, 闭合导线/导线网的主要成果)
std::wstring buildReport(const Traverse& tr,
                         const PlaneAdjustment* plane,
                         const ElevationAdjustment* elev,
                         const LimitSpec* spec,
                         const LeastSquaresAdjust* ls = nullptr);

// 组装"平差后完美数据"CSV(导线点/测段/测站角的平差后成果与闭合差评定);
// 供【保存CSV】与终端 savecsv 指令写出为单独的结果文件(UTF-8 带 BOM);
// ls 非空时导线点坐标取最小二乘平差结果
std::wstring buildAdjustedCsv(const Traverse& tr,
                              const PlaneAdjustment* plane,
                              const ElevationAdjustment* elev,
                              const LimitSpec* spec,
                              const LeastSquaresAdjust* ls = nullptr);

// 各测站观测数据合限检查(2C 限差 ±60″, 竖盘指标差限差 ±15″, 自动识别
// 高度角/天顶距两种竖盘读数约定); 全部合限返回 true, 否则 details
// 逐项列出超限位置与数值
bool perStationWithinLimits(const Traverse& tr, std::wstring& details);

// 原始闭合差(供闭合导线/导线网评定; 附合导线用近似平差结果):
//   角度闭合差(闭合导线按 Σ(±β) − [(n−2)·180° − 360°·右角数];
//   附合/网有起终方位角时按 Σ(±β) − (α终 − α起 + n·180°));
//   坐标闭合差(由起始方位角与观测角推算链, 闭合导线闭合到起点);
//   高差闭合差(闭合导线 Σh − 0)
struct RawClosures
{
    bool valid = false;
    bool hasFBeta = false;
    long long fBetaSec = 0;
    double fBetaLimitSec = 0.0;
    bool hasK = false;
    double fx = 0.0, fy = 0.0, fs = 0.0, sumD = 0.0;
    bool hasFh = false;
    double fh = 0.0;
};
RawClosures computeRawClosures(const Traverse& tr);

// 由导线数据组装最小二乘平差观测(角度/距离/方位角/高差; 闭合导线含闭合边,
// 导线网起终方位角可选), 并给待定点推算近似坐标作为迭代初值;
// 成功返回 true
bool buildLeastSquaresFromTraverse(LeastSquaresAdjust& ls, const Traverse& tr,
                                   std::wstring& err);

// 把最小二乘平差结果反解为一条自洽的"完美"导线(全部点已知, 平差后坐标/高程;
// 方位角/平距/高差均由平差后坐标反解, 重算闭合差严格为零; 各测站盘位观测
// 修正到 2C/指标差合限且一测回角值=反解角值), 供迭代精算重新计算使用
bool buildAdjustedTraverseLs(Traverse& dst, const Traverse& src,
                             const LeastSquaresAdjust* ls);

// 把平差结果反解为一条自洽的"完美"导线(全部点已知, 平差后坐标/高程;
// 起终边方位角与各测段平距/高差均由平差后坐标反解, 重算闭合差严格为零;
// 各测站盘位观测修正到 2C/指标差合限且一测回角值=平差后角值),
// 供迭代精算重新计算使用
bool buildAdjustedTraverse(Traverse& dst, const Traverse& src,
                           const PlaneAdjustment* plane,
                           const ElevationAdjustment* elev);

// 生成"现实化"修正导线(供迭代精算): 在零误差修正(buildAdjustedTraverse)
// 基础上叠加随机微小误差, 幅度取对应限差的 errorPct%:
//   一测回角值 ±[15%,40%]·pct·fβ容、2C ±[15%,70%]·pct·60″、
//   竖盘指标差 ±[15%,70%]·pct·15″、平距/高差按 pct·闭合差预算/段,
// 使修正数据与真实外业观测相符, 且每个测站观测数据(2C ≤ ±60″、
// 指标差 ≤ ±15″)与整体闭合差(fβ、K、fh)仍然全部合限;
// errorPct = 0 时不做注入(保留严格闭合的零误差修正数据);
// 注入后按所选标准重算验证, 超限则扰动幅度逐次减半重试(最多 5 次),
// 全部失败时退回零误差修正数据(必然合格)。attemptsUsed 返回注入尝试次数。
bool buildRealisticTraverse(Traverse& dst, const Traverse& src,
                            const PlaneAdjustment* plane,
                            const ElevationAdjustment* elev,
                            const LimitSpec* spec, int errorPct, int& attemptsUsed);

// 同上, 但基于最小二乘平差结果(闭合导线/导线网使用)
bool buildRealisticTraverseLs(Traverse& dst, const Traverse& src,
                              const LeastSquaresAdjust* ls,
                              const LimitSpec* spec, int errorPct, int& attemptsUsed);
