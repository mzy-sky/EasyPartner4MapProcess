#pragma once
#ifndef NOMINMAX
#define NOMINMAX    // 避免 windows.h 的 min/max 宏干扰 std::min/std::max
#endif
// =====================================================================
// station_diagram.h / station_diagram.cpp —— "测站图"控件
// 一种自定义图形控件, 用于显示与编辑附和导线:
//   1. 新建导线后, 生成一条直线, 上面等间距排列导线点(初始示意);
//   2. 输入观测数据后, 按真实角度与长度自动调整图形形状(变形);
//   3. 导线点: 已知点画实心圆, 待定点画空心圆, 点旁显示点名与类型;
//   4. 测段旁显示已输入的 HR、HD、VD、V 等数据(角度/距离显示在对应位置);
//   5. 左键点击导线点/测段、右键重置, 通过自定义消息通知父窗口。
// =====================================================================
#include <windows.h>
#include <vector>
#include "traverse.h"
#include "plane_adjust.h"
#include "elev_adjust.h"
#include "logger.h"

// 控件通知父窗口的自定义消息(wParam = 点/测段索引)
constexpr UINT SDM_POINT_CLICK  = WM_APP + 1;   // 左键点击导线点
constexpr UINT SDM_SEG_CLICK    = WM_APP + 2;   // 左键点击测段
constexpr UINT SDM_POINT_RCLICK = WM_APP + 3;   // 右键点击导线点(重置)
constexpr UINT SDM_SEG_RCLICK   = WM_APP + 4;   // 右键点击测段(重置)

class StationDiagram
{
public:
    // 窗口类名
    static const wchar_t* className() { return L"StationDiagramCtrl"; }
    // 注册窗口类
    static bool registerClass(HINSTANCE hInst);
    // 窗口过程
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    // 绑定数据源(导线数据与平差结果指针; elev 用于三维预览的高程)
    void attach(Traverse* tr, const PlaneAdjustment* plane, Logger* log = nullptr,
                const ElevationAdjustment* elev = nullptr)
    {
        m_tr = tr;
        m_plane = plane;
        m_log = log;
        m_elev = elev;
    }

    // 三维预览模式开关(由画布上的视图控制条切换)
    void setView3d(bool v)
    {
        m_view3d = v;
        if (m_hwnd)
        {
            recalcLayout(m_clientW, m_clientH);
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }
    bool view3d() const { return m_view3d; }

private:
    // 布局点: 世界坐标(米, x 向东 / y 向北)与屏幕坐标(像素)
    struct LayoutPt
    {
        double wx = 0.0, wy = 0.0;
        int sx = 0, sy = 0;
    };

    void onCreate(HWND hwnd);
    void paint(HDC hdc);
    void recalcLayout(int cx, int cy);
    void recalcLayout3d();                       // 三维投影布局(世界坐标→屏幕布局坐标)
    std::vector<double> pointHeights() const;    // 各点高程(平差值或按高差递推)
    void onLButtonDown(int x, int y);
    void onLButtonUp(int x, int y);
    void onLButtonDblClk(int x, int y);
    void onRButtonDown(int x, int y);
    void onMouseMove(int x, int y);
    void onMouseLeave();
    void onMouseWheel(int delta, int x, int y);
    void onPanStart(int x, int y);
    void onPanMove(int x, int y);
    void onPanEnd();
    void resetView();
    void refreshHover();
    void drawHoverBubble(HDC hdc);
    void drawAngleArcs(HDC hdc);                 // 角上圆弧标记 + 角度标注(2D)
    void drawViewChips(HDC hdc);                 // 视图控制条(2D/3D 切换、角度标注开关)
    void chipRects(int W, int H, RECT& c3, RECT& ca) const;
    void drawChip(HDC hdc, const RECT& rc, bool active, const std::wstring& text);
    int hitPoint(int x, int y) const;
    int hitSegment(int x, int y) const;
    // 视图变换: 屏幕坐标 <-> 布局(世界)坐标
    void toScreen(int wx, int wy, int& sx, int& sy) const
    {
        sx = (int)(wx * m_zoom + m_panX + 0.5);
        sy = (int)(wy * m_zoom + m_panY + 0.5);
    }
    void toWorld(int sx, int sy, int& wx, int& wy) const
    {
        wx = (int)((sx - m_panX) / m_zoom + 0.5);
        wy = (int)((sy - m_panY) / m_zoom + 0.5);
    }
    // 悬浮气泡内容: 导线点/测段的数据信息
    std::vector<std::wstring> pointInfoLines(int i) const;
    std::vector<std::wstring> segInfoLines(int i) const;

    HWND m_hwnd = nullptr;
    HFONT m_font = nullptr;        // 常规字体(气泡标题)
    HFONT m_fontSmall = nullptr;   // 小字体(气泡数据行)
    Traverse* m_tr = nullptr;
    const PlaneAdjustment* m_plane = nullptr;
    const ElevationAdjustment* m_elev = nullptr; // 高程平差结果(三维预览)
    Logger* m_log = nullptr;       // 日志(诊断用)

    std::vector<LayoutPt> m_pts;   // 导线点布局(2D)
    std::vector<LayoutPt> m_pts3d; // 导线点三维投影布局
    std::vector<LayoutPt> m_pts3g; // 三维底面投影(竖直投影线落点)
    std::vector<double> m_hs;      // 各点高程(m)
    std::vector<Angle> m_az;       // 绘制用方位角
    std::vector<double> m_dd;      // 绘制用边长
    bool m_shaped = false;         // 是否按真实形状绘制
    int m_clientW = 0, m_clientH = 0;

    // 三维预览状态
    bool m_view3d = false;         // 三维预览模式
    bool m_showAngles = true;      // 角度标注(角上圆弧)开关
    double m_yaw = 0.7;            // 3D 水平旋转角(rad, 默认约 40°)
    double m_pitch = 0.52;         // 3D 俯仰角(rad, 默认约 30°)
    double m_hExagg = 1.0;         // 3D 垂直夸大系数(按数据自动计算)
    bool m_rotating = false;       // 3D 左键拖动旋转视角中
    bool m_rotMoved = false;       // 拖动是否超过点击阈值(未超=点击)
    int m_rotStartX = 0, m_rotStartY = 0;
    double m_rotOrgYaw = 0.0, m_rotOrgPitch = 0.0;

    // 视图状态: 缩放(0.2~8)与平移(像素)
    double m_zoom = 1.0;
    double m_panX = 0.0, m_panY = 0.0;
    bool m_panning = false;        // 中键/按住 Ctrl 拖动平移中
    int m_panStartX = 0, m_panStartY = 0;
    double m_panOrgX = 0.0, m_panOrgY = 0.0;
    int m_lastMouseX = 0, m_lastMouseY = 0;

    // 悬停状态: 0=无 1=导线点 2=测段
    int m_hoverType = 0;
    int m_hoverIndex = -1;
    int m_hoverX = 0, m_hoverY = 0;
    bool m_leaveTracked = false;
};
