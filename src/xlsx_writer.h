#pragma once
// =====================================================================
// xlsx_writer.h / xlsx_writer.cpp —— 野外观测记录表(XLSX)导出
// 版式与《副本提取表格_野外观测记录测站名_.xlsx》一致:
// 每个中间测站一组(水平角观测 / 竖角观测 / 距离观测与高差计算),
// 每行带 3 组, 多行带依次后移 36 列。输出为标准 OOXML 工作簿
// (ZIP STORE 打包, 无外部依赖)。
// =====================================================================
#include <string>
#include "traverse.h"

// 将导线观测数据导出为"野外观测记录表"XLSX 文件;
// 成功返回 true, 失败返回 false 并给出错误说明
bool writeObservationXlsx(const std::wstring& path, const Traverse& tr, std::wstring& err);
