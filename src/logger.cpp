// =====================================================================
// logger.cpp —— 日志系统实现
// =====================================================================
#include "logger.h"
#include "util.h"

// ---------------------------------------------------------------------
// 打开日志文件
// ---------------------------------------------------------------------
bool Logger::open(const std::wstring& filePath)
{
    close();
    m_path = filePath;
    m_file.open(filePath, std::ios::binary | std::ios::trunc);
    if (!m_file) return false;
    m_open = true;
    // 写入 UTF-8 BOM, 便于记事本识别
    const char bom[3] = { (char)0xEF, (char)0xBB, (char)0xBF };
    m_file.write(bom, 3);
    writeLine(LogLevel::Info, L"日志系统初始化完成, 日志文件: " + filePath);
    return true;
}

// ---------------------------------------------------------------------
// 关闭日志文件
// ---------------------------------------------------------------------
void Logger::close()
{
    if (m_open)
    {
        m_file.close();
        m_open = false;
    }
}

// ---------------------------------------------------------------------
// 级别标签
// ---------------------------------------------------------------------
std::wstring Logger::levelTag(LogLevel lv)
{
    switch (lv)
    {
    case LogLevel::Debug: return L"DEBUG";
    case LogLevel::Info:  return L"INFO ";
    case LogLevel::Warn:  return L"WARN ";
    case LogLevel::Error: return L"ERROR";
    }
    return L"INFO ";
}

// ---------------------------------------------------------------------
// 写入一条日志
// ---------------------------------------------------------------------
void Logger::log(LogLevel lv, const std::wstring& msg)
{
    writeLine(lv, msg);
}

// ---------------------------------------------------------------------
// 内部: 组装一行并写文件、进缓冲
// ---------------------------------------------------------------------
void Logger::writeLine(LogLevel lv, const std::wstring& msg)
{
    std::wstring line = nowString(true) + L" [" + levelTag(lv) + L"] " + msg;
    if (m_open)
    {
        std::string u8 = wstringToUtf8(line + L"\r\n");
        m_file.write(u8.data(), (std::streamsize)u8.size());
        m_file.flush();
    }
    m_buf.push_back(line);
    if (m_buf.size() > 500) m_buf.pop_front();   // 环形缓冲
}

// ---------------------------------------------------------------------
// 最近日志文本
// ---------------------------------------------------------------------
std::wstring Logger::recentText() const
{
    std::wstring s;
    for (const auto& line : m_buf)
    {
        s += line;
        s += L"\r\n";
    }
    return s;
}
