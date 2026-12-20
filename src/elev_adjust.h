#pragma once
// =====================================================================
// elev_adjust.h / elev_adjust.cpp —— 高程导线近似平差类
// 计算方法(按《城市测量规范》/《工程测量标准》分段附合三角高程):
//   1. 由各测段高差 VD(或 SD·sinV、HD·tanV)求观测高差 h;
//   2. 按"相邻已知点分段"计算各段高差闭合差 fh = Σh - (H终 - H起),
//      分段限差 ±40√L mm(L 为该段长度, km);
//   3. 合格段: 改正数按边长成比例分配, 平差后高差取 3 位小数(段内末段凑整);
//      超限段: 不做改正分配(异常值屏蔽), 保留原观测值并给出粗差预警;
//   4. 依次推算各待定点高程(取 3 位小数);
//   5. 高程单位权中误差 μ = ±√([pvv]/(n-1)), 权 p = 1/D(km), 单位 mm,
//      仅由合格段统计; 存在超限段时 μ 不评定。
// =====================================================================
#include <vector>
#include <string>
#include "traverse.h"
#include "logger.h"

// 高差改正结果行: 测段 | 边长 | 观测高差 | 改正数 | 平差后高差 | 超限段(未分配改正) | 往返较差超限
struct ElevRow
{
    std::wstring side;
    double D = 0.0;
    double hObs = 0.0;        // 观测高差(对向观测取往返均值)
    double v = 0.0;
    double hAdj = 0.0;
    bool overLimit = false;   // 所在分段闭合差超限(未分配改正)
    bool forthBackBad = false; // 往返较差超限(粗差嫌疑)
};

// 分段高差闭合差行(相邻已知点之间)
struct ElevChainRow
{
    std::wstring label;     // "CP11→CP3"
    double sumD = 0.0;      // 段长(m)
    double fh = 0.0;        // 段闭合差(m)
    double limitMm = 0.0;   // 段限差(mm)
    bool ok = false;        // 本段是否合格(闭合差合格且无往返较差超限测段)
    std::wstring reason;    // 超限原因(空=合格)
};

// 高程平差值行
struct ElevCoordRow
{
    std::wstring pt;
    double h = 0.0;
    bool provisional = false;   // 所在分段超限: 高程为参考值(成果不可用, 需重测)
};

// 三角高程往返较差限差系数(mm/√km), 图根取 100
constexpr double kForthBackCoef = 100.0;

class ElevationAdjustment
{
public:
    // 执行高程近似平差; 成功返回 true
    bool compute(const Traverse& tr, Logger* log, std::wstring& err);

    // 设置高差闭合差限差系数(mm/√km), 默认图根 40
    void setFhCoef(double coef) { m_fhCoef = coef; }

    bool valid() const { return m_valid; }

    double fh() const { return m_fh; }                   // 全线高差闭合差(m, 信息)
    bool fhOk() const { return m_fhOk; }                 // 全部分段合格
    double fhLimitMm() const { return m_limitMm; }       // 全线限差(mm, 信息)
    double fhCoef() const { return m_fhCoef; }           // 限差系数(mm/√km)
    double sumD() const { return m_sumD; }               // 导线总长(m)
    const std::vector<ElevRow>& rows() const { return m_rows; }
    const std::vector<ElevChainRow>& chainRows() const { return m_chainRows; }
    bool anyChainOver() const { return m_anyOver; }
    const std::vector<ElevCoordRow>& coords() const { return m_coords; }
    double pvv() const { return m_pvv; }                 // [pvv] (mm², 仅合格段)
    double unitWeightErrorMm() const { return m_muMm; }  // 单位权中误差(mm)
    bool muValid() const { return m_muValid; }           // μ 是否可评定(存在超限段时不评定)
    double endComputedH() const { return m_endH; }       // 检核用终点高程

private:
    bool m_valid = false;
    double m_fh = 0.0;
    bool m_fhOk = false;
    double m_limitMm = 0.0;
    double m_fhCoef = 40.0;      // 高差闭合差限差系数(mm/√km)
    double m_sumD = 0.0;
    std::vector<ElevRow> m_rows;
    std::vector<ElevChainRow> m_chainRows;
    bool m_anyOver = false;
    std::vector<ElevCoordRow> m_coords;
    double m_pvv = 0.0;
    double m_muMm = 0.0;
    bool m_muValid = false;
    double m_endH = 0.0;
};
