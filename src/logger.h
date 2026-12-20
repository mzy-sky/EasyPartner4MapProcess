#pragma once
// =====================================================================
// logger.h / logger.cpp —— 日志系统
// 功能: 将带时间戳、级别的日志写入 UTF-8 日志文件,
//       同时在内存中保留最近若干条, 供图形界面"查看日志"显示。
// =====================================================================
#include <string>
#include <deque>
#include <fstream>

// 日志级别
enum class LogLevel { Debug, Info, Warn, Error };

class Logger
{
public:
    Logger() = default;
    ~Logger() { close(); }

    // 打开日志文件(覆盖旧文件); 失败返回 false
    bool open(const std::wstring& filePath);
    // 关闭日志文件
    void close();

    // 写入一条日志
    void log(LogLevel lv, const std::wstring& msg);
    void debug(const std::wstring& msg) { log(LogLevel::Debug, msg); }
    void info(const std::wstring& msg)  { log(LogLevel::Info, msg); }
    void warn(const std::wstring& msg)  { log(LogLevel::Warn, msg); }
    void error(const std::wstring& msg) { log(LogLevel::Error, msg); }

    // 返回内存中的最近日志文本(供界面显示)
    std::wstring recentText() const;
    const std::wstring& path() const { return m_path; }

    // 级别标签
    static std::wstring levelTag(LogLevel lv);

private:
    void writeLine(LogLevel lv, const std::wstring& msg);

    std::ofstream m_file;                  // 日志文件流
    std::deque<std::wstring> m_buf;        // 内存环形缓冲(最近 500 条)
    std::wstring m_path;                   // 日志文件路径
    bool m_open = false;
};
