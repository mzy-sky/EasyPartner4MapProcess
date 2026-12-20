#pragma once
// =====================================================================
// angle.h / angle.cpp —— 角度类
// 内部以"十进制度"存储, 提供度分秒解析/输出、取整秒、归一化与加减运算。
// 输入支持两种格式:
//   1) 度.分秒 记法: 如 237.5930 表示 237°59′30″ (测量常用格式);
//   2) 度分秒符号记法: 如 237°59′30″、-1°30′00″。
// =====================================================================
#include <string>

class Angle
{
public:
    Angle() : m_deg(0.0) {}                      // 默认 0°
    explicit Angle(double deg) : m_deg(deg) {}   // 由十进制度构造
    Angle(int d, int m, double s);               // 由度/分/秒构造(自动处理正负号)

    // 解析角度字符串; 成功返回 true 并输出到 out, 失败返回 false 并给出错误信息
    static bool parse(const std::wstring& s, Angle& out, std::wstring& err);

    double deg() const { return m_deg; }         // 十进制度

    // 拆分为度/分/秒(秒四舍五入取整); d、m、s 均为绝对值(符号用 deg()<0 判断)
    void dms(int& d, int& m, int& s) const;

    // 总秒数(四舍五入到整秒)
    long long totalSecondsRounded() const;

    // 归算到 [0°, 360°)
    Angle normalized() const;
    // 归算到 (-180°, 180°]
    Angle signedNormalized() const;

    // 运算
    Angle operator+(const Angle& b) const { return Angle(m_deg + b.m_deg); }
    Angle operator-(const Angle& b) const { return Angle(m_deg - b.m_deg); }
    Angle& operator+=(const Angle& b) { m_deg += b.m_deg; return *this; }
    Angle& operator-=(const Angle& b) { m_deg -= b.m_deg; return *this; }
    Angle operator-() const { return Angle(-m_deg); }
    Angle operator+(double degOffset) const { return Angle(m_deg + degOffset); }
    Angle operator-(double degOffset) const { return Angle(m_deg - degOffset); }
    Angle operator*(double f) const { return Angle(m_deg * f); }

    // 输出 "d°mm′ss″"(整秒, 不带符号, 角度应已归一化到 [0,360))
    std::wstring toDms() const;
    // 输出带符号的 "±d°mm′ss″"
    std::wstring toDmsAbs() const;
    // 输出十进制度字符串
    std::wstring toDeg(int decimals = 4) const;

private:
    double m_deg;   // 十进制度
};

// 两角度取平均(自动处理跨越 0°/360° 的情况), 结果归算到 [0°,360°)
// 例: 359°59′50″ 与 0°00′10″ 的平均为 0°00′00″
Angle meanOfTwoAngles(const Angle& a, const Angle& b);
