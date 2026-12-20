#pragma once
// =====================================================================
// known_points.h / known_points.cpp —— 已知点库模块
// 已知点(点名、X、Y、H、备注)持久化于用户数据目录的"已知点库.txt"
// (UTF-8 带 BOM 纯文本, 每行: 点名,X,Y,H,备注)。程序启动时懒加载;
// 测站对话框输入点名时按点名精确检索, 命中则自动填入坐标/高程。
// =====================================================================
#include <string>
#include <vector>

struct KnownPoint
{
    std::wstring name;      // 点名(唯一键)
    double x = 0.0, y = 0.0, h = 0.0;
    std::wstring note;      // 备注(可空)
};

class KnownPointLib
{
public:
    // 全部已知点(懒加载, 首次调用时从文件读入)
    static const std::vector<KnownPoint>& all();
    // 按点名精确检索; 命中返回 true
    static bool find(const std::wstring& name, KnownPoint& out);
    // 添加或更新(按点名); 失败返回 false
    static bool upsert(const KnownPoint& p, std::wstring& err);
    // 按点名删除; 不存在时返回 false
    static bool remove(const std::wstring& name);
    // 库文件路径
    static std::wstring filePath();
private:
    static bool ensureLoaded();
    static bool save();
};
