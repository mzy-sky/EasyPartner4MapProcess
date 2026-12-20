#pragma once
// =====================================================================
// demo.h / demo.cpp —— 演示模式(无界面验证)
// 构造一组典型附和导线数据(6 点: A、T1~T4、B)并完成平面/高程全部计算,
// 将成果报告写入"演示计算_结果.txt", 运行日志写入"导线平差日志.txt"。
// 用法: traverse.exe --demo
// 另含工程文件往返测试: traverse.exe --projecttest
// =====================================================================
#include "traverse.h"

// 执行演示模式, 返回进程退出码(0=成功)
int runDemo();

// 构造演示导线数据(供演示模式与测试复用)
void buildDemoTraverse(Traverse& tr);

// 执行工程文件(.ecppfm)保存/载入往返测试, 返回进程退出码(0=成功)
int runProjectTest();

// 无界面计算: 载入工程文件 → 按工程内所选标准平差 → 写出成果报告
// 用法: EP4MP.exe --compute 输入.ecppfm [输出.txt]
// 供内置终端与 Python 脚本自动化调用; 返回进程退出码(0=成功)
int runHeadlessCompute(const std::wstring& inFile, const std::wstring& outFile);

// 无界面迭代精算: 载入工程 → 修正→重算直至全部合格 → 导出
// 完美工程(.ecppfm)+同名 CSV+野外观测记录表(XLSX)
// 用法: EP4MP.exe --perfect 输入.ecppfm 输出.ecppfm
// 返回进程退出码(0=成功, 非 0 表示失败, 原因写入日志)
int runHeadlessPerfect(const std::wstring& inFile, const std::wstring& outFile);
