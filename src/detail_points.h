#pragma once
// =====================================================================
// detail_points.h / detail_points.cpp —— 野外碎部点数据
// 支持常见文本点文件:
//   .dat  (CASS 展点格式): 点名,编码,Y,X,H  (每行一条)
//   .txt/.csv             : 点名,X,Y,H[,编码] 或 X,Y,H[,编码]
// 分隔符: 逗号、空格或制表符; # 开头的行为注释。
// =====================================================================
#include <string>
#include <vector>

// 单个碎部点
struct DetailPoint
{
    std::wstring name;   // 点名(可空)
    std::wstring code;   // 编码(可空)
    double x = 0.0;      // 坐标 X
    double y = 0.0;      // 坐标 Y
    double h = 0.0;      // 高程 H
};

// 从文本文件读取碎部点(自动按扩展名识别格式), 返回点数(0 表示失败并给出原因)
int loadDetailPoints(const std::wstring& path, std::vector<DetailPoint>& out,
                     std::wstring& err);

// 把碎部点写出为 CSV(点名,X,Y,H,编码, UTF-8 带 BOM), 成功返回 true
bool saveDetailPointsCsv(const std::wstring& path,
                         const std::vector<DetailPoint>& pts, std::wstring& err);
