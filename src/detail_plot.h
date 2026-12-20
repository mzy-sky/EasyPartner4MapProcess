#pragma once
// =====================================================================
// detail_plot.h / detail_plot.cpp —— 展野外碎部点对话框
// 单独功能: 读入碎部点数据文件(.dat/.txt/.csv)并绘图展示,
// 支持缩放(滚轮)、平移(左键拖动)、双击复位、显示点名、导出 CSV。
// =====================================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include "detail_points.h"

class DetailPlotDialog
{
public:
    // 打开展点对话框; initialPath 非空时自动载入该文件
    bool showModal(HWND owner, const std::wstring& initialPath);

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;

    void onCreate(HWND hwnd);
    void onCommand(WPARAM wp);
    void onMouse(UINT msg, WPARAM wp, LPARAM lp);
    void loadFile(const std::wstring& path);
    void paintPlot(HDC hdc, RECT rc);
    void updateInfo();
    void fitView();

    HWND m_hwnd = nullptr;
    HWND m_btnOpen = nullptr, m_btnExport = nullptr, m_btnReset = nullptr;
    HWND m_chkNames = nullptr, m_staticInfo = nullptr, m_staticCursor = nullptr;
    HFONT m_font = nullptr, m_fontSmall = nullptr;

    std::vector<DetailPoint> m_pts;
    std::wstring m_path;
    double m_minX = 0, m_maxX = 0, m_minY = 0, m_maxY = 0, m_minH = 0, m_maxH = 0;
    double m_zoom = 1.0, m_panX = 0.0, m_panY = 0.0;
    bool m_showNames = true;
    bool m_dragging = false;
    POINT m_last = { 0, 0 };
};
