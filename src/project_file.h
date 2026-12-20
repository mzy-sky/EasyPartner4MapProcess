#pragma once
// =====================================================================
// project_file.h / project_file.cpp —— 工程文件(.ecppfm)读写模块
// 将整条导线的全部数据(点名/类型/坐标/高程/起终边方位角/反算数据/
// 后视与前视盘位观测/距离/直接β/左-右角设置)保存为 UTF-8 文本工程文件,
// 下次可直接打开恢复, 无需重设导线。
// 文件为带版本号的纯文本格式, 便于人工检查与后续扩展。
// =====================================================================
#include <string>
#include "traverse.h"

class ProjectFile
{
public:
    // 保存工程到 .ecppfm 文件; 失败返回 false 并给出错误说明
    static bool save(const Traverse& tr, const std::wstring& path, std::wstring& err);
    // 从 .ecppfm 文件载入工程; 失败返回 false 并给出错误说明
    static bool load(Traverse& tr, const std::wstring& path, std::wstring& err);
};
