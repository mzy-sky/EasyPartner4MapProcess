// =====================================================================
// demo.cpp —— 演示模式实现
// =====================================================================
#include "demo.h"
#include "traverse.h"
#include "plane_adjust.h"
#include "elev_adjust.h"
#include "report.h"
#include "project_file.h"
#include "logger.h"
#include "util.h"
#include "xlsx_writer.h"
#include <cmath>
#include <memory>

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDeg2Rad = kPi / 180.0;
}

// ---------------------------------------------------------------------
// 构造演示数据(典型附和导线, 6 个点: A、T1~T4、B)
// ---------------------------------------------------------------------
void buildDemoTraverse(Traverse& tr)
{
    tr.setup(6);
    tr.points()[0].name = L"A";
    for (int i = 1; i <= 4; i++) tr.points()[i].name = L"T" + fmtInt(i);
    tr.points()[5].name = L"B";

    // 各测段平距与高差
    const double D[5] = { 225.853, 139.032, 172.571, 100.074, 102.485 };
    const double VD[5] = { -3.215, -1.576, 4.215, -2.451, 3.027 };

    // 已知点 A(起点)
    TraversePoint& A = tr.points()[0];
    A.known = true;
    A.x = 2507.687;
    A.y = 1215.630;
    A.h = 50.000;
    A.hasStartAz = true;
    A.startAz = Angle(237, 59, 30);

    // 各测段前视观测(盘左/盘右): HR、V(高度角, 含指标差)、距离
    // 一测回角值与旧版演示一致: 99°01′10″、167°45′40″、131°30′00″、130°29′20″
    {
        // 前视盘左 HR
        const Angle foreHR_L[5] = {
            Angle(237, 59, 30), Angle(99, 1, 8), Angle(213, 15, 38),
            Angle(71, 40, 18), Angle(140, 29, 16)
        };
        // 前视盘右 HR(与盘左约差 180°, 带微小 2C)
        const Angle foreHR_R[5] = {
            Angle(57, 59, 40), Angle(279, 1, 14), Angle(33, 15, 46),
            Angle(251, 40, 20), Angle(320, 29, 30)
        };
        // 竖直角指标差(秒)
        const double indexSec[5] = { +4.0, -2.0, +6.0, -3.0, +5.0 };
        for (int i = 0; i < 5; i++)
        {
            Observation& o = tr.segs()[i];
            // 平均竖直角 α = atan(VD/HD)
            Angle aMean(std::atan2(VD[i], D[i]) / kDeg2Rad);
            // 盘左 V_L = α + i, 盘右 V_R = i − α (按 α=(L−R)/2, i=(L+R)/2 约定)
            o.faceL.hasV = true;
            o.faceL.V = aMean + (indexSec[i] / 3600.0);
            o.faceR.hasV = true;
            o.faceR.V = Angle(indexSec[i] / 3600.0) - aMean;
            o.faceL.hasHR = true;
            o.faceL.HR = foreHR_L[i];
            o.faceR.hasHR = true;
            o.faceR.HR = foreHR_R[i];
            o.hasHD = true;
            o.HD = D[i];
            o.hasVD = true;
            o.VD = VD[i];
            o.hasSD = true;
            o.SD = std::hypot(D[i], VD[i]);
        }
    }

    // 中间测站 T1~T4: 后视观测(盘左/盘右 HR)
    {
        const Angle backHR_L[5] = {
            Angle(), Angle(0, 0, 0), Angle(45, 30, 0),
            Angle(300, 10, 20), Angle(10, 0, 0)
        };
        const Angle backHR_R[5] = {
            Angle(), Angle(180, 0, 2), Angle(225, 30, 4),
            Angle(120, 10, 18), Angle(190, 0, 6)
        };
        for (int i = 1; i <= 4; i++)
        {
            tr.points()[i].known = false;
            tr.points()[i].back.faceL.hasHR = true;
            tr.points()[i].back.faceL.HR = backHR_L[i];
            tr.points()[i].back.faceR.hasHR = true;
            tr.points()[i].back.faceR.HR = backHR_R[i];
        }
    }

    // 已知点 B(终点): 先按"一测回角值 − 4″"(闭合差 +16″ 平均分配)推算真值,
    // 再人为加入坐标误差(fx≈-0.050m, fy≈+0.040m)与高程误差(fh=-0.032m)
    {
        const Angle betaObs[4] = {
            Angle(99, 1, 10), Angle(167, 45, 40),
            Angle(131, 30, 0), Angle(130, 29, 20)
        };
        Angle az = A.startAz;
        double X = A.x, Y = A.y;
        double X4 = X, Y4 = Y;   // T4 坐标(终边起点), 供 B 点"坐标反算"参考数据
        for (int i = 0; i < 5; i++)
        {
            // 与平差计算一致: ΔX = D·sinα, ΔY = D·cosα (α = atan2(ΔX, ΔY))
            double rad = az.deg() * kDeg2Rad;
            X += D[i] * std::sin(rad);
            Y += D[i] * std::cos(rad);
            if (i == 3) { X4 = X; Y4 = Y; }
            if (i < 4)
                az = (az + Angle(betaObs[i].deg() - 4.0 / 3600.0) - Angle(180.0)).normalized();
        }
        TraversePoint& B = tr.points()[5];
        B.known = true;
        B.x = X + 0.050;
        B.y = Y - 0.040;
        B.h = 50.032;
        B.hasEndAz = true;
        B.endAz = Angle(46, 45, 24);
        B.hasEndAzRef = true;
        B.endAzRefX = X4;
        B.endAzRefY = Y4;
        // 末点后视观测(仅作记录展示, 不参与角度计算)
        B.back.faceL.hasHR = true;
        B.back.faceL.HR = Angle(0, 0, 0);
        B.back.faceR.hasHR = true;
        B.back.faceR.HR = Angle(180, 0, 10);
    }
}

// ---------------------------------------------------------------------
// 演示模式(无界面): 完整计算并输出成果报告
// ---------------------------------------------------------------------
int runDemo()
{
    // 优先写用户数据目录, 失败回退到程序目录
    std::wstring dir = appDataDir();
    if (dir.empty()) dir = exeDir();
    std::wstring logPath = dir + L"导线平差日志.txt";
    std::wstring outPath = dir + L"演示计算_结果.txt";

    Logger log;
    if (!log.open(logPath)) return 2;
    log.info(L"========== 演示模式启动(无界面) ==========");

    // 构造演示数据
    Traverse tr;
    buildDemoTraverse(tr);

    // ---- 数据完整性检查 ----
    std::wstring pe = tr.validatePlane();
    std::wstring ee = tr.validateElev();
    if (!pe.empty())
    {
        log.error(L"演示数据平面检查未通过: " + pe);
        return 3;
    }
    if (!ee.empty())
    {
        log.error(L"演示数据高程检查未通过: " + ee);
        return 3;
    }

    // ---- 平差计算 ----
    PlaneAdjustment plane;
    ElevationAdjustment elev;
    std::wstring err;
    if (!plane.compute(tr, &log, err))
    {
        log.error(L"平面平差失败: " + err);
        return 4;
    }
    if (!elev.compute(tr, &log, err))
    {
        log.error(L"高程平差失败: " + err);
        return 4;
    }

    // ---- 生成成果报告文件 ----
    std::wstring report = buildReport(tr, &plane, &elev, &limitSpecs()[1]);
    if (!writeUtf8File(outPath, report))
    {
        log.error(L"结果文件写入失败: " + outPath);
        return 5;
    }
    log.info(L"演示计算完成, 结果文件: " + outPath);
    log.close();
    return 0;
}

// 角度容差比较(1e-9 度, 约 0.0036″, 远低于显示精度)
bool angEq(const Angle& a, const Angle& b)
{
    return std::fabs(a.deg() - b.deg()) < 1e-9;
}
// ---------------------------------------------------------------------
// 工程文件往返测试(无界面): 构造演示导线 -> 保存 .ecppfm -> 载入 -> 逐项比对
// ---------------------------------------------------------------------
int runProjectTest()
{
    std::wstring dir = appDataDir();
    if (dir.empty()) dir = exeDir();
    std::wstring logPath = dir + L"导线平差日志.txt";
    std::wstring projPath = dir + L"工程往返测试.ecppfm";

    Logger log;
    if (!log.open(logPath)) return 2;
    log.info(L"========== 工程文件往返测试启动 ==========");

    Traverse tr;
    buildDemoTraverse(tr);

    // 保存
    std::wstring err;
    if (!ProjectFile::save(tr, projPath, err))
    {
        log.error(L"工程保存失败: " + err);
        return 3;
    }
    log.info(L"工程已保存: " + projPath);

    // 载入
    Traverse ld;
    if (!ProjectFile::load(ld, projPath, err))
    {
        log.error(L"工程载入失败: " + err);
        return 4;
    }

    // 逐项比对
    int n = tr.n();
    bool ok = (ld.n() == n);
    for (int i = 0; ok && i < n; i++)
    {
        const TraversePoint& a = tr.points()[i];
        const TraversePoint& b = ld.points()[i];
        ok = a.name == b.name && a.known == b.known &&
             a.x == b.x && a.y == b.y && a.h == b.h &&
             a.hasStartAz == b.hasStartAz && (!a.hasStartAz || angEq(a.startAz, b.startAz)) &&
             a.hasEndAz == b.hasEndAz && (!a.hasEndAz || angEq(a.endAz, b.endAz)) &&
             a.hasAzRef == b.hasAzRef && (!a.hasAzRef || (a.azRefX == b.azRefX && a.azRefY == b.azRefY)) &&
             a.hasEndAzRef == b.hasEndAzRef && (!a.hasEndAzRef || (a.endAzRefX == b.endAzRefX && a.endAzRefY == b.endAzRefY)) &&
             a.back.faceL.hasHR == b.back.faceL.hasHR && (!a.back.faceL.hasHR || angEq(a.back.faceL.HR, b.back.faceL.HR)) &&
             a.back.faceL.hasV == b.back.faceL.hasV && (!a.back.faceL.hasV || angEq(a.back.faceL.V, b.back.faceL.V)) &&
             a.back.faceR.hasHR == b.back.faceR.hasHR && (!a.back.faceR.hasHR || angEq(a.back.faceR.HR, b.back.faceR.HR)) &&
             a.back.faceR.hasV == b.back.faceR.hasV && (!a.back.faceR.hasV || angEq(a.back.faceR.V, b.back.faceR.V)) &&
             a.back.hasVD == b.back.hasVD && (!a.back.hasVD || a.back.VD == b.back.VD) &&
             a.back.hasBeta == b.back.hasBeta && (!a.back.hasBeta || angEq(a.back.beta, b.back.beta)) &&
             a.leftAngle == b.leftAngle;
        if (!ok)
        {
            log.error(L"比对失败: 导线点 " + fmtInt(i));
            return 5;
        }
    }
    // 导线级设置: 导线类型 + 误差评定标准 + 迭代精算随机误差百分比
    ok = tr.travType() == ld.travType() && tr.standardIdx == ld.standardIdx && tr.errorPct == ld.errorPct;
    if (!ok)
    {
        log.error(L"比对失败: 导线级设置(导线类型/误差评定标准/随机误差百分比)");
        return 5;
    }
    for (int i = 0; ok && i < n - 1; i++)
    {
        const Observation& a = tr.segs()[i];
        const Observation& b = ld.segs()[i];
        ok = a.faceL.hasHR == b.faceL.hasHR && (!a.faceL.hasHR || angEq(a.faceL.HR, b.faceL.HR)) &&
             a.faceL.hasV == b.faceL.hasV && (!a.faceL.hasV || angEq(a.faceL.V, b.faceL.V)) &&
             a.faceR.hasHR == b.faceR.hasHR && (!a.faceR.hasHR || angEq(a.faceR.HR, b.faceR.HR)) &&
             a.faceR.hasV == b.faceR.hasV && (!a.faceR.hasV || angEq(a.faceR.V, b.faceR.V)) &&
             a.hasSD == b.hasSD && (!a.hasSD || a.SD == b.SD) &&
             a.hasHD == b.hasHD && (!a.hasHD || a.HD == b.HD) &&
             a.hasVD == b.hasVD && (!a.hasVD || a.VD == b.VD);
        if (!ok)
        {
            log.error(L"比对失败: 测段 " + fmtInt(i));
            return 5;
        }
    }

    // 载入后应能直接平差(结果与直接构造一致)
    std::wstring pe = ld.validatePlane();
    std::wstring ee = ld.validateElev();
    if (!pe.empty() || !ee.empty())
    {
        log.error(L"载入后数据检查未通过: " + pe + ee);
        return 6;
    }

    // 大幅度超限修正自检: 人为制造大闭合差与超限盘位差,
    // 验证修正后各测站合限、一测回角值=平差后角值、已知点坐标不变、重算闭合差为零
    {
        Traverse big = tr;
        int bn = big.n();
        // 大角度闭合差: 终边方位角人为减小 60″ → fβ ≈ +76″
        big.points()[bn - 1].endAz = big.points()[bn - 1].endAz - (60.0 / 3600.0);
        // 大坐标闭合差: 终点坐标平移约 1.1m
        big.points()[bn - 1].x += 1.0;
        big.points()[bn - 1].y += 0.5;
        // 超限盘位差与指标差: 测段 1 盘右 HR +100″(2C 超限), V 两盘 +40″(指标差超限)
        big.segs()[1].faceR.HR = big.segs()[1].faceR.HR + (100.0 / 3600.0);
        big.segs()[1].faceL.V = big.segs()[1].faceL.V + (40.0 / 3600.0);
        big.segs()[1].faceR.V = big.segs()[1].faceR.V + (40.0 / 3600.0);
        std::wstring e2;
        PlaneAdjustment bp;
        bp.setLimits(40.0, 4000.0);
        if (!bp.compute(big, &log, e2))
        {
            log.error(L"大幅度超限自检: 平差失败 " + e2);
            return 8;
        }
        ElevationAdjustment be;
        if (!be.compute(big, &log, e2))
        {
            log.error(L"大幅度超限自检: 高程平差失败 " + e2);
            return 8;
        }
        Traverse fixed;
        if (!buildAdjustedTraverse(fixed, big, &bp, &be))
        {
            log.error(L"大幅度超限自检: 修正数据生成失败");
            return 8;
        }
        // 已知点坐标不变(控制条件)
        if (fixed.points()[0].x != big.points()[0].x || fixed.points()[0].y != big.points()[0].y ||
            fixed.points()[bn - 1].x != big.points()[bn - 1].x || fixed.points()[bn - 1].y != big.points()[bn - 1].y)
        {
            log.error(L"大幅度超限自检: 已知点坐标被改动");
            return 8;
        }
        // 各测站 2C ≤ 60″, 指标差 ≤ 15″
        bool stnOk = true;
        for (int i = 0; i < bn - 1; i++)
        {
            const Observation& o = fixed.segs()[i];
            if (o.faceL.hasHR && o.faceR.hasHR &&
                std::llabs((o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded()) > 60)
                stnOk = false;
            Angle idx;
            if (verticalIndexError(o.faceL, o.faceR, idx) &&
                std::llabs(idx.totalSecondsRounded()) > 15)
                stnOk = false;
        }
        for (int i = 1; i < bn; i++)
        {
            const BackObs& b = fixed.points()[i].back;
            if (b.faceL.hasHR && b.faceR.hasHR &&
                std::llabs((b.faceL.HR - (b.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded()) > 60)
                stnOk = false;
            Angle idx;
            if (verticalIndexError(b.faceL, b.faceR, idx) &&
                std::llabs(idx.totalSecondsRounded()) > 15)
                stnOk = false;
        }
        if (!stnOk)
        {
            log.error(L"大幅度超限自检: 修正后仍有测站超限");
            return 8;
        }
        // 重算修正后数据: 角度闭合差应为零
        PlaneAdjustment rp;
        rp.setLimits(40.0, 4000.0);
        if (!rp.compute(fixed, &log, e2) || rp.fBetaSec() != 0)
        {
            log.error(L"大幅度超限自检: 重算角度闭合差非零");
            return 8;
        }
        log.info(L"大幅度超限修正自检通过: 已知点坐标不变、各测站合限、重算 fβ=0″");
    }

    // 实测数据典型形态自检: 天顶距竖盘读数 + 中间已知点(CP3、CP28) +
    // 半测回相差数分钟的粗差(2C 超限)+ 首测段高差符号错误(大幅度超限)
    {
        Traverse z;
        z.setup(5);
        z.standardIdx = 1;
        std::vector<double> zx = { 491495.534, 491574.265, 0.0, 491760.075, 491801.063 };
        std::vector<double> zy = { 3778844.202, 3778786.275, 0.0, 3778554.051, 3778477.998 };
        std::vector<double> zh = { 581.489, 587.760, 0.0, 661.690, 669.844 };
        std::vector<bool> zk = { true, true, false, true, true };
        for (int i = 0; i < 5; i++)
        {
            z.points()[i].name = (i == 2) ? L"T111"
                : (i == 0) ? L"CP11" : (i == 1) ? L"CP3" : (i == 3) ? L"CP28" : L"CP30";
            z.points()[i].known = zk[i];
            z.points()[i].x = zx[i];
            z.points()[i].y = zy[i];
            z.points()[i].h = zh[i];
        }
        z.points()[0].hasStartAz = true;
        z.points()[0].startAz = Angle(126, 20, 38.727450610371307);
        z.points()[4].hasEndAz = true;
        z.points()[4].endAz = Angle(151, 40, 40.795339329284616);
        // 后视盘位(天顶距读数: 盘左+盘右 ≈ 360°)
        {
            struct BackV { int lhd, lhm, lhs, rhd, rhm, rhs, lvd, lvm, lvs, rvd, rvm, rvs; };
            const BackV bs[4] = {
                { 0, 0, 0, 179, 59, 50, 93, 35, 40, 266, 24, 40 },
                { 0, 0, 9, 179, 59, 19, 101, 14, 45, 258, 44, 51 },
                { 80, 21, 22, 260, 20, 59, 108, 25, 20, 251, 34, 34 },
                { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
            };
            for (int i = 1; i <= 4; i++)
            {
                const BackV& b = bs[i - 1];
                if (i == 4) continue;   // 末点 CP30 无后视观测(与实测文件一致)
                z.points()[i].back.faceL.hasHR = true;
                z.points()[i].back.faceL.HR = Angle(b.lhd, b.lhm, b.lhs);
                z.points()[i].back.faceR.hasHR = true;
                z.points()[i].back.faceR.HR = Angle(b.rhd, b.rhm, b.rhs);
                z.points()[i].back.faceL.hasV = true;
                z.points()[i].back.faceL.V = Angle(b.lvd, b.lvm, b.lvs);
                z.points()[i].back.faceR.hasV = true;
                z.points()[i].back.faceR.V = Angle(b.rvd, b.rvm, b.rvs);
            }
        }
        // 前视(测段)盘位与距离; 测段 0 无盘位, 且 VD 符号错误(-6.135 实为 +6.271)
        {
            struct SegV { int lhd, lhm, lhs, rhd, rhm, rhs, lvd, lvm, lvs, rvd, rvm, rvs; };
            const SegV ss[4] = {
                { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
                { 184, 2, 18, 3, 57, 34, 78, 39, 50, 281, 20, 40 },
                { 226, 40, 30, 46, 46, 0, 70, 42, 40, 289, 17, 16 },
                { 234, 58, 11, 54, 58, 10, 84, 29, 48, 275, 29, 48 }
            };
            const double sd[4] = { 97.941, 243.220, 82.684, 86.815 };
            const double hd[4] = { 97.749, 238.471, 78.043, 86.415 };
            const double vd[4] = { -6.135, 47.829, 27.312, 8.321 };
            for (int i = 0; i < 4; i++)
            {
                Observation& o = z.segs()[i];
                if (i >= 1)
                {
                    o.faceL.hasHR = true;
                    o.faceL.HR = Angle(ss[i].lhd, ss[i].lhm, ss[i].lhs);
                    o.faceR.hasHR = true;
                    o.faceR.HR = Angle(ss[i].rhd, ss[i].rhm, ss[i].rhs);
                    o.faceL.hasV = true;
                    o.faceL.V = Angle(ss[i].lvd, ss[i].lvm, ss[i].lvs);
                    o.faceR.hasV = true;
                    o.faceR.V = Angle(ss[i].rvd, ss[i].rvm, ss[i].rvs);
                }
                o.hasSD = true; o.SD = sd[i];
                o.hasHD = true; o.HD = hd[i];
                o.hasVD = true; o.VD = vd[i];
            }
        }
        std::wstring e2;
        PlaneAdjustment zp;
        zp.setLimits(40.0, 4000.0);
        if (!zp.compute(z, &log, e2))
        {
            log.error(L"实测形态自检: 平面平差失败 " + e2);
            return 9;
        }
        ElevationAdjustment ze;
        ze.setFhCoef(40.0);
        if (!ze.compute(z, &log, e2))
        {
            log.error(L"实测形态自检: 高程平差失败 " + e2);
            return 9;
        }
        // 规范行为自检: 存在米级粗差的分段应判超限、不分配改正数、μ 不评定
        if (ze.fhOk() || !ze.anyChainOver() || ze.muValid())
        {
            log.error(L"实测形态自检: 粗差段未按规范拦截(应超限、不分配改正、μ 不评定)");
            return 9;
        }
        for (const auto& r : ze.rows())
        {
            if (r.overLimit && r.v != 0.0)
            {
                log.error(L"实测形态自检: 超限段仍分配了改正数");
                return 9;
            }
        }
        log.info(L"实测形态自检: 超限段规范拦截通过(不分配改正数, μ 不评定)");
        Traverse fz;
        if (!buildAdjustedTraverse(fz, z, &zp, &ze))
        {
            log.error(L"实测形态自检: 修正数据生成失败");
            return 9;
        }
        // 中间已知点 CP3、CP28 及起终点坐标保持不变
        for (int i = 0; i < 5; i++)
        {
            if (!z.points()[i].known) continue;
            if (fz.points()[i].x != z.points()[i].x || fz.points()[i].y != z.points()[i].y ||
                fz.points()[i].h != z.points()[i].h)
            {
                log.error(L"实测形态自检: 已知点[" + z.points()[i].name + L"]坐标/高程被改动");
                return 9;
            }
        }
        PlaneAdjustment rp2;
        rp2.setLimits(40.0, 4000.0);
        ElevationAdjustment re2;
        re2.setFhCoef(40.0);
        if (!rp2.compute(fz, &log, e2) || !re2.compute(fz, &log, e2))
        {
            log.error(L"实测形态自检: 修正后重算失败 " + e2);
            return 9;
        }
        std::wstring perNote2;
        if (rp2.fBetaSec() != 0 || !rp2.relOk() || !re2.fhOk() ||
            !perStationWithinLimits(fz, perNote2))
        {
            log.error(L"实测形态自检: 修正后重算仍超限 — fβ=" + fmtSignedInt(rp2.fBetaSec())
                      + L"″, K=1/" + fmtInt(rp2.relDenominator()) + L", fh="
                      + fmtDouble(re2.fh() * 1000.0, 1) + L"mm, " + perNote2);
            return 9;
        }
        log.info(L"实测形态自检通过: 天顶距识别、中间已知点保持不变、粗差修正后重算全部合格");

        // 现实化注入自检: 修正数据应含现场限差内的随机微小误差(不为 0 误差),
        // 且每个测站观测数据与导线整体仍全部合限(以 40% 限差幅度验证)
        {
            Traverse fz2;
            int attempts2 = 0;
            const LimitSpec* sp1 = &limitSpecs()[1];
            if (!buildRealisticTraverse(fz2, z, &zp, &ze, sp1, 40, attempts2))
            {
                log.error(L"实测形态自检: 现实化修正数据生成失败");
                return 9;
            }
            PlaneAdjustment rp3;
            rp3.setLimits(40.0, 4000.0);
            ElevationAdjustment re3;
            re3.setFhCoef(40.0);
            if (!rp3.compute(fz2, &log, e2) || !re3.compute(fz2, &log, e2))
            {
                log.error(L"实测形态自检: 现实化数据重算失败 " + e2);
                return 9;
            }
            std::wstring perNote3;
            if (!rp3.angleOk() || !rp3.relOk() || !re3.fhOk() ||
                !perStationWithinLimits(fz2, perNote3))
            {
                log.error(L"实测形态自检: 现实化数据重算仍超限 — " + perNote3);
                return 9;
            }
            bool hasNoise = rp3.fBetaSec() != 0 || re3.fh() != 0.0;
            for (int i = 0; i < 4 && !hasNoise; i++)
            {
                const Observation& o = fz2.segs()[i];
                if (o.faceL.hasHR && o.faceR.hasHR &&
                    (o.faceL.HR - (o.faceR.HR - 180.0)).signedNormalized().totalSecondsRounded() != 0)
                    hasNoise = true;
            }
            if (!hasNoise)
            {
                log.error(L"实测形态自检: 现实化数据仍为 0 误差");
                return 9;
            }
            // 中间已知点坐标仍保持不变(随机误差只作用于观测值)
            for (int i = 0; i < 5; i++)
            {
                if (!z.points()[i].known) continue;
                if (fz2.points()[i].x != z.points()[i].x || fz2.points()[i].y != z.points()[i].y ||
                    fz2.points()[i].h != z.points()[i].h)
                {
                    log.error(L"实测形态自检: 现实化数据改动已知点[" + z.points()[i].name + L"]坐标/高程");
                    return 9;
                }
            }
            log.info(L"实测形态自检: 现实化注入通过(fβ=" + fmtSignedInt(rp3.fBetaSec())
                     + L"″, K=1/" + fmtInt(rp3.relDenominator()) + L", fh="
                     + fmtDouble(re3.fh() * 1000.0, 1) + L"mm, 注入尝试 " + fmtInt(attempts2)
                     + L" 次), 不为 0 误差且全部合限");
        }
    }

    // 闭合导线自检: 正方形闭合导线, 最小二乘严密平差 + 反解重算闭合差为零
    {
        Traverse c;
        c.setup(4, Traverse::kClosed);
        c.points()[0].name = L"K1";
        c.points()[0].known = true;
        c.points()[0].x = 1000.0; c.points()[0].y = 1000.0; c.points()[0].h = 100.0;
        c.points()[0].hasStartAz = true;
        c.points()[0].startAz = Angle(0, 0, 0);
        for (int i = 1; i < 4; i++) c.points()[i].name = L"K" + fmtInt(i + 1);
        const double vd100[4] = { 1.0, -1.0, 0.5, -0.5 };
        for (int i = 0; i < 4; i++)
        {
            // 方位角 0/90/180/270(北/东/南/西), 边长 100m 正方形
            double az = 90.0 * i;
            c.segs()[i].hasHD = true; c.segs()[i].HD = 100.0;
            c.segs()[i].hasVD = true; c.segs()[i].VD = vd100[i];
            c.segs()[i].faceL.hasHR = true; c.segs()[i].faceL.HR = Angle(az);
            c.segs()[i].faceR.hasHR = true; c.segs()[i].faceR.HR = Angle(az + 180.0);
            int backLeg = (i == 0) ? 3 : i - 1;
            double azBack = 90.0 * backLeg + 180.0;   // 指向后视点方向
            c.points()[i].back.faceL.hasHR = true;
            c.points()[i].back.faceL.HR = Angle(azBack);
            c.points()[i].back.faceR.hasHR = true;
            c.points()[i].back.faceR.HR = Angle(azBack + 180.0);
        }
        std::wstring e;
        if (!c.validatePlane().empty() || !c.validateElev().empty())
        {
            log.error(L"闭合导线自检: 数据完整性检查未通过");
            return 10;
        }
        LeastSquaresAdjust lc;
        if (!buildLeastSquaresFromTraverse(lc, c, e) || !lc.compute(e))
        {
            log.error(L"闭合导线自检: 最小二乘失败 " + e);
            return 10;
        }
        RawClosures rc = computeRawClosures(c);
        if (rc.fBetaSec != 0)
        {
            log.error(L"闭合导线自检: 角度闭合差非零 fβ=" + fmtSignedInt(rc.fBetaSec));
            return 10;
        }
        if (rc.fs > 0.001)
        {
            log.error(L"闭合导线自检: 坐标闭合差过大");
            return 10;
        }
        if (std::fabs(lc.points()[1].y - 1100.0) > 0.01 || std::fabs(lc.points()[3].x - 1100.0) > 0.01)
        {
            log.error(L"闭合导线自检: 平差坐标不符");
            return 10;
        }
        Traverse cf;
        if (!buildAdjustedTraverseLs(cf, c, &lc))
        {
            log.error(L"闭合导线自检: 反解失败");
            return 10;
        }
        LeastSquaresAdjust lc2;
        if (!buildLeastSquaresFromTraverse(lc2, cf, e) || !lc2.compute(e))
        {
            log.error(L"闭合导线自检: 反解重算失败 " + e);
            return 10;
        }
        RawClosures rc2 = computeRawClosures(cf);
        if (rc2.fBetaSec != 0 || rc2.fs > 1e-6 || std::fabs(rc2.fh) > 1e-6)
        {
            log.error(L"闭合导线自检: 反解重算闭合差非零");
            return 10;
        }
        log.info(L"闭合导线自检通过: 最小二乘严密平差 + 反解重算闭合差为零(σ0="
                 + fmtDouble(lc.sigma0Plane(), 2) + L")");
    }

    // 导线网自检: 无起终方位角的附合网, 最小二乘整体平差(起终已知点定向)
    {
        Traverse w;
        buildDemoTraverse(w);
        w.setTravType(Traverse::kNetwork);
        w.points()[0].hasStartAz = false;
        w.points()[w.n() - 1].hasEndAz = false;
        // 去掉演示数据人为注入的终点坐标/高程误差(验证明净数据下 σ0 接近 1)
        w.points()[w.n() - 1].x -= 0.050;
        w.points()[w.n() - 1].y += 0.040;
        w.points()[w.n() - 1].h = 50.0;
        std::wstring e;
        if (!w.validatePlane().empty())
        {
            log.error(L"导线网自检: 数据完整性检查未通过");
            return 10;
        }
        LeastSquaresAdjust lw;
        if (!buildLeastSquaresFromTraverse(lw, w, e) || !lw.compute(e))
        {
            log.error(L"导线网自检: 最小二乘失败 " + e);
            return 10;
        }
        if (lw.sigma0Plane() > 5.0)
        {
            log.error(L"导线网自检: 单位权中误差过大 σ0=" + fmtDouble(lw.sigma0Plane(), 2)
                      + L", 迭代=" + fmtInt(lw.iterations()) + L", 多余观测=" + fmtInt(lw.redundancyPlane()));
            for (const auto& a : lw.angles())
                log.error(L"  角残差 " + lw.points()[a.stn].name + L": " + fmtDouble(a.residualSec, 1) + L"″");
            for (const auto& d : lw.dists())
                log.error(L"  距残差 " + lw.points()[d.from].name + L"→" + lw.points()[d.to].name
                          + L": " + fmtDouble(d.residualMm, 1) + L"mm (σ=" + fmtDouble(d.sigmaMm, 1) + L"mm)");
            for (const auto& p : lw.points())
                log.error(L"  点 " + p.name + L": X=" + fmtDouble(p.x, 3) + L", Y=" + fmtDouble(p.y, 3));
            return 10;
        }
        log.info(L"导线网自检通过: 无定向导线网最小二乘整体平差(σ0="
                 + fmtDouble(lw.sigma0Plane(), 2) + L", 迭代 " + fmtInt(lw.iterations()) + L" 次)");
    }

    // 对向(往返)三角高程自检: 往返均值参与平差; 往返较差超限测段拦截(粗差筛查)
    {
        Traverse t;
        buildDemoTraverse(t);
        // 各测段补返测高差(≈ −往测, 往返较差 0.5mm, 合格)
        for (int i = 0; i < t.n() - 1; i++)
        {
            t.points()[i + 1].back.hasVD = true;
            t.points()[i + 1].back.VD = -t.segs()[i].VD + 0.0005;
        }
        ElevationAdjustment et;
        et.setFhCoef(40.0);
        std::wstring e;
        if (!et.compute(t, &log, e))
        {
            log.error(L"对向观测自检: 高程平差失败 " + e);
            return 11;
        }
        if (!et.fhOk() || et.anyChainOver() || !et.muValid())
        {
            log.error(L"对向观测自检: 合格对向数据被判超限");
            return 11;
        }
        // 制造往返较差超限(0.5m): 测段 2 的返测值故意改大
        t.points()[3].back.VD += 0.5;
        ElevationAdjustment et2;
        et2.setFhCoef(40.0);
        if (!et2.compute(t, &log, e))
        {
            log.error(L"对向观测自检: 高程平差失败 " + e);
            return 11;
        }
        bool found = false;
        for (const auto& r : et2.rows())
            if (r.forthBackBad) found = true;
        if (!found || et2.fhOk())
        {
            log.error(L"对向观测自检: 往返较差超限未拦截");
            return 11;
        }
        log.info(L"对向观测自检通过: 往返均值参与平差, 往返较差超限测段被拦截(粗差筛查)");
    }

    log.info(L"工程文件往返测试全部通过 (点数=" + fmtInt(n) + L")");
    log.close();
    return 0;
}

// ---------------------------------------------------------------------
// 无界面计算: 载入工程 → 按工程内所选标准平差 → 写出成果报告
// ---------------------------------------------------------------------
int runHeadlessCompute(const std::wstring& inFile, const std::wstring& outFile)
{
    // 日志优先写用户数据目录
    std::wstring dir = appDataDir();
    if (dir.empty()) dir = exeDir();
    Logger log;
    if (!log.open(dir + L"导线平差日志.txt"))
    {
        if (!log.open(exeDir() + L"导线平差日志.txt")) return 10;
    }
    log.info(L"========== 无界面计算启动 ==========");

    Traverse tr;
    std::wstring err;
    if (!ProjectFile::load(tr, inFile, err))
    {
        log.error(L"工程载入失败: " + inFile + L" " + err);
        log.close();
        return 1;
    }
    log.info(L"工程已载入: " + inFile + L" (点数=" + fmtInt(tr.n()) + L")");

    // 所选误差评定标准(与界面计算一致)
    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = tr.standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = spec ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;

    // 平面/高程分别检查并计算
    std::wstring planeErr = tr.validatePlane();
    std::wstring elevErr = tr.validateElev();
    std::unique_ptr<PlaneAdjustment> plane;
    std::unique_ptr<ElevationAdjustment> elev;
    if (!tr.isClosed())
    {
        if (!planeErr.empty())
            log.warn(L"平面数据不完整: " + planeErr);
        else if (tr.travType() == Traverse::kAttaching ||
                 (tr.points()[0].hasStartAz && tr.points().back().hasEndAz))
        {
            auto p = std::make_unique<PlaneAdjustment>();
            p->setLimits(fBetaCoef, kDen);
            std::wstring e;
            if (!p->compute(tr, &log, e))
                log.error(L"平面平差失败: " + e);
            else
                plane = std::move(p);
        }
        if (!elevErr.empty())
            log.warn(L"高程数据不完整: " + elevErr);
        else
        {
            auto el = std::make_unique<ElevationAdjustment>();
            el->setFhCoef(fhCoef);
            std::wstring e;
            if (!el->compute(tr, &log, e))
                log.error(L"高程平差失败: " + e);
            else
                elev = std::move(el);
        }
    }
    // 最小二乘严密平差(附合/闭合/导线网均执行)
    std::unique_ptr<LeastSquaresAdjust> ls;
    {
        auto l = std::make_unique<LeastSquaresAdjust>();
        std::wstring e;
        if (!planeErr.empty())
            log.warn(L"最小二乘平差跳过(平面数据不完整)");
        else if (!buildLeastSquaresFromTraverse(*l, tr, e) || !l->compute(e))
            log.error(L"最小二乘平差失败: " + e);
        else
            ls = std::move(l);
    }

    // 组装报告并写出(UTF-8 带 BOM)
    std::wstring report = buildReport(tr, plane.get(), elev.get(), spec, ls.get());
    std::wstring out = outFile.empty() ? (inFile + L".结果.txt") : outFile;
    if (!writeUtf8File(out, report))
    {
        log.error(L"成果文件写出失败: " + out);
        log.close();
        return 2;
    }
    log.info(L"无界面计算完成, 成果: " + out);
    log.close();
    return 0;
}

// ---------------------------------------------------------------------
// 无界面迭代精算: 载入工程 → 修正→重算直至全部合格 → 导出工程+CSV+记录表
// ---------------------------------------------------------------------
int runHeadlessPerfect(const std::wstring& inFile, const std::wstring& outFile)
{
    std::wstring dir = appDataDir();
    if (dir.empty()) dir = exeDir();
    Logger log;
    if (!log.open(dir + L"导线平差日志.txt"))
    {
        if (!log.open(exeDir() + L"导线平差日志.txt")) return 10;
    }
    log.info(L"========== 无界面迭代精算启动 ==========");

    Traverse tr;
    std::wstring err;
    if (!ProjectFile::load(tr, inFile, err))
    {
        log.error(L"工程载入失败: " + inFile + L" " + err);
        log.close();
        return 1;
    }
    log.info(L"工程已载入: " + inFile + L" (点数=" + fmtInt(tr.n()) + L")");

    // 误差评定标准(与界面一致)
    const std::vector<LimitSpec>& specs = limitSpecs();
    int si = tr.standardIdx;
    if (si < 0 || si >= (int)specs.size()) si = 1;
    const LimitSpec* spec = (si > 0 && specs[si].kDenom > 0) ? &specs[si] : nullptr;
    double fBetaCoef = spec ? spec->fBetaCoef : 40.0;
    double kDen = spec ? spec->kDenom : 4000.0;
    double fhCoef = (spec && spec->fhCoef > 0) ? spec->fhCoef : 40.0;

    const int maxIter = 30;
    int iters = 0;
    bool done = false;
    for (int it = 1; it <= maxIter; it++)
    {
        iters = it;
        std::wstring planeErr = tr.validatePlane();
        std::wstring elevErr = tr.validateElev();
        if (!planeErr.empty() || !elevErr.empty())
        {
            log.error(L"迭代精算无法进行, 数据不完整:\r\n" + planeErr + elevErr);
            log.close();
            return 3;
        }
        std::unique_ptr<PlaneAdjustment> plane;
        std::unique_ptr<ElevationAdjustment> elev;
        std::unique_ptr<LeastSquaresAdjust> ls;
        std::wstring e;
        if (tr.isClosed())
        {
            // 闭合导线: 最小二乘严密平差
            ls = std::make_unique<LeastSquaresAdjust>();
            if (!buildLeastSquaresFromTraverse(*ls, tr, e) || !ls->compute(e))
            {
                log.error(L"最小二乘平差失败: " + e);
                log.close();
                return 4;
            }
        }
        else
        {
            if (tr.travType() == Traverse::kAttaching ||
                (tr.points()[0].hasStartAz && tr.points().back().hasEndAz))
            {
                auto p = std::make_unique<PlaneAdjustment>();
                p->setLimits(fBetaCoef, kDen);
                if (!p->compute(tr, &log, e))
                {
                    log.error(L"平面平差失败: " + e);
                    log.close();
                    return 4;
                }
                plane = std::move(p);
            }
            auto el = std::make_unique<ElevationAdjustment>();
            el->setFhCoef(fhCoef);
            if (!el->compute(tr, &log, e))
            {
                log.error(L"高程平差失败: " + e);
                log.close();
                return 4;
            }
            elev = std::move(el);
            ls = std::make_unique<LeastSquaresAdjust>();
            if (!buildLeastSquaresFromTraverse(*ls, tr, e) || !ls->compute(e))
            {
                log.error(L"最小二乘平差失败: " + e);
                log.close();
                return 4;
            }
        }
        bool allOk = true;
        if (plane)
        {
            if (!plane->angleOk()) allOk = false;
            if (!plane->relOk()) allOk = false;
        }
        else
        {
            RawClosures rc = computeRawClosures(tr);
            int k = tr.isClosed() ? tr.n() : tr.n() - 2;
            if (rc.hasFBeta && std::llabs(rc.fBetaSec) > fBetaCoef * std::sqrt((double)std::max(k, 1)) + 1e-9)
                allOk = false;
            if (rc.hasK && rc.fs > 1e-12 && rc.fs / std::max(rc.sumD, 1e-12) > 1.0 / kDen)
                allOk = false;
        }
        if (elev)
        {
            if (spec && spec->fhCoef > 0 && !elev->fhOk()) allOk = false;
        }
        else if (spec && spec->fhCoef > 0)
        {
            RawClosures rc = computeRawClosures(tr);
            if (rc.hasFh && std::fabs(rc.fh) * 1000.0 > fhCoef * std::sqrt(std::max(rc.sumD, 0.0) / 1000.0) + 1e-9)
                allOk = false;
        }
        std::wstring perNote;
        if (!perStationWithinLimits(tr, perNote))
        {
            allOk = false;
            log.warn(L"迭代精算: 测站观测数据超限 — " + perNote);
        }
        // 随机误差百分比 > 0 时, 即使第 1 轮已合格也强制执行一次修正,
        // 以按所选幅度生成随机微小误差
        if (allOk && !(it == 1 && tr.errorPct > 0))
        {
            done = true;
            log.info(L"迭代精算: 第 " + fmtInt(it) + L" 轮全部合格");
            break;
        }
        Traverse perfect;
        int attempts = 0;
        bool built;
        if (ls && ls->valid())
            built = buildRealisticTraverseLs(perfect, tr, ls.get(), spec, tr.errorPct, attempts);
        else
            built = buildRealisticTraverse(perfect, tr, plane.get(), elev.get(), spec, tr.errorPct, attempts);
        if (!built)
        {
            log.error(L"迭代精算: 修正数据反解失败(待定点坐标缺失或平差结果不完整)");
            log.close();
            return 5;
        }
        tr = std::move(perfect);
        log.info(L"迭代精算: 第 " + fmtInt(it) + L" 轮修正完成(随机误差幅度="
                 + fmtInt(tr.errorPct) + L"%限差, 注入尝试 " + fmtInt(attempts) + L" 次), 重新计算中…");
    }
    if (!done)
    {
        log.error(L"迭代精算未完成: 已修正 " + fmtInt(maxIter) + L" 轮仍超限");
        log.close();
        return 6;
    }

    // ---- 导出: 完美工程 + 同名 CSV + 野外观测记录表(XLSX) ----
    if (!ProjectFile::save(tr, outFile, err))
    {
        log.error(L"完美工程保存失败: " + err);
        log.close();
        return 7;
    }
    log.info(L"完美工程已保存: " + outFile);

    const std::wstring ext = L".ecppfm";
    std::wstring base = outFile;
    if (base.size() > ext.size() &&
        base.compare(base.size() - ext.size(), ext.size(), ext) == 0)
        base = base.substr(0, base.size() - ext.size());
    std::wstring csvPath = base + L".csv";
    std::wstring xlsxPath = base + L"_野外观测记录表.xlsx";

    // 以完美数据重算, 供 CSV/状态输出
    PlaneAdjustment fp;
    fp.setLimits(fBetaCoef, kDen);
    ElevationAdjustment fe;
    fe.setFhCoef(fhCoef);
    LeastSquaresAdjust fls;
    std::wstring e;
    if (!tr.isClosed())
    {
        if (tr.travType() == Traverse::kAttaching ||
            (tr.points()[0].hasStartAz && tr.points().back().hasEndAz))
            fp.compute(tr, &log, e);
        fe.compute(tr, &log, e);
    }
    buildLeastSquaresFromTraverse(fls, tr, e);
    fls.compute(e);
    std::wstring csv = buildAdjustedCsv(tr, tr.isClosed() ? nullptr : &fp,
                                        tr.isClosed() ? nullptr : &fe, spec, &fls);
    if (!writeUtf8File(csvPath, csv))
        log.warn(L"完美数据 CSV 写出失败: " + csvPath);
    else
        log.info(L"完美数据 CSV 已导出: " + csvPath);
    std::wstring xlsxErr;
    if (!writeObservationXlsx(xlsxPath, tr, xlsxErr))
        log.error(L"野外观测记录表 XLSX 写出失败: " + xlsxPath + L" " + xlsxErr);
    else
        log.info(L"野外观测记录表 XLSX 已导出: " + xlsxPath);

    log.info(L"无界面迭代精算完成: 共 " + fmtInt(iters) + L" 轮, 工程=" + outFile);
    log.close();
    return 0;
}
