#pragma once
// =====================================================================
// util.h / util.cpp —— 通用工具函数
// 功能: 可执行文件目录、UTF-8 文件写出、时间字符串、数值/角度格式化等
// =====================================================================
#include <string>
#include "angle.h"

// 获取当前可执行文件所在目录(末尾带反斜杠)
std::wstring exeDir();

// 调试输出目录(末尾带反斜杠): 优先取环境变量 EP4MP_DEBUG_DIR,
// 未设置时回退到可执行文件所在目录。仅用于自动化测试的调试标记输出。
std::wstring debugDir();

// 获取用户数据目录(%LOCALAPPDATA%\EP4MP\, 自动创建);
// 安装到受保护目录时日志/成果文件应写在这里, 失败返回空串
std::wstring appDataDir();

// 结果保存目录: 返回用户设置的结果目录; 未设置时返回默认目录
// (%LOCALAPPDATA%\EP4MP\结果\, 自动创建), 失败返回空串。
// 设置持久化在 %LOCALAPPDATA%\EP4MP\EP4MP.ini 的 [结果] 目录项
std::wstring resultsDir();
void setResultsDir(const std::wstring& dir);

// 宽字符串(UTF-16) -> UTF-8 字节串(用于写出 txt 文件)
std::string wstringToUtf8(const std::wstring& s);

// 以 UTF-8(带 BOM, 便于记事本识别中文) 方式写出文本文件
bool writeUtf8File(const std::wstring& path, const std::wstring& content);

// 当前时间字符串 "yyyy-MM-dd HH:mm:ss" 或带毫秒 "yyyy-MM-dd HH:mm:ss.mmm"
std::wstring nowString(bool withMs = false);

// 去掉字符串首尾空白
std::wstring trim(const std::wstring& s);

// 固定小数位数格式化(如 3 位小数: "12.345")
std::wstring fmtDouble(double v, int decimals);

// 带符号固定小数(正数加 '+', 如 "+0.040")
std::wstring fmtSigned(double v, int decimals);

// 带符号整数(正数加 '+', 如 "+16")
std::wstring fmtSignedInt(long long v);

// 整数转字符串
std::wstring fmtInt(long long v);

// 右侧补空格对齐(用于表格排版)
std::wstring padLeft(const std::wstring& s, size_t width);

// 角度按 "ddd°mm′ss″" 输出(取整秒); degWidth>0 时度值补零到指定宽度, withSign 为负角加负号
std::wstring fmtDms(const Angle& a, int degWidth = 0, bool withSign = false);
