#pragma once
// =====================================================================
// app.h / app.cpp —— 主应用程序窗口类
// 布局(Windows 工业软件风格):
//   顶部: 菜单栏 + 导航工具栏(按钮 + 误差评定选项)
//   左侧: 文件树(导线点/测段, 双击编辑, 右键重置)
//   中部: 标签页视图(图形 / 成果 / 日志), 可切换
//   下方: 固定输出缓冲区(消息/命令结果)
//   底部: 状态栏 + 命令输入行(类 AutoCAD 命令行)
// =====================================================================
#ifndef NOMINMAX
#define NOMINMAX    // 避免 windows.h 的 min/max 宏干扰 std::min/std::max
#endif
#include <windows.h>
#include <memory>
#include <string>
#include <vector>
#include "traverse.h"
#include "plane_adjust.h"
#include "elev_adjust.h"
#include "ls_adjust.h"
#include "logger.h"
#include "station_diagram.h"

// 控件 ID
constexpr int IDC_BTN_NEW     = 1001;   // 新建导线
constexpr int IDC_BTN_OPEN    = 1006;   // 打开工程(.ecppfm)
constexpr int IDC_BTN_SAVEPROJ = 1007;  // 保存工程(.ecppfm)
constexpr int IDC_BTN_COMPUTE = 1002;   // 平差计算
constexpr int IDC_BTN_SAVE    = 1003;   // 保存结果
constexpr int IDC_BTN_CSV     = 1015;   // 保存CSV(平差后完美数据)
constexpr int IDC_BTN_ITER    = 1016;   // 迭代精算(修正→重算→直至合格并导出)
constexpr int IDC_BTN_XLSX    = 1017;   // 导出记录表(XLSX 野外观测记录表)
constexpr int IDC_BTN_LOG     = 1004;   // 查看日志
constexpr int IDC_BTN_HELP    = 1005;   // 使用说明
constexpr int IDC_BTN_KNOWNS  = 1008;   // 已知点库
constexpr int IDC_BTN_TERM    = 1009;   // 内置终端
constexpr int IDC_STANDARD    = 1013;   // 误差评定标准下拉框
constexpr int IDC_STD_LABEL   = 1014;   // 误差评定标签
constexpr int IDC_ERRPCT      = 1018;   // 迭代精算随机误差百分比下拉框
constexpr int IDC_ERRPCT_LBL  = 1019;   // 随机误差百分比标签
constexpr int IDC_CANVAS      = 1010;   // 测站图
constexpr int IDC_RESULTS     = 1011;   // 成果显示
constexpr int IDC_STATUS      = 1012;   // 状态栏
constexpr int IDC_TREE        = 1020;   // 左侧文件树
constexpr int IDC_TABS        = 1021;   // 中部视图标签页(图形/成果/日志)
constexpr int IDC_LOGVIEW     = 1022;   // 日志视图(只读编辑框)
constexpr int IDC_BUFFER      = 1023;   // 底部固定输出缓冲区
constexpr int IDC_CMD_LABEL   = 1024;   // "命令:" 标签
constexpr int IDC_CMD_EDIT    = 1025;   // 命令输入框
constexpr int IDC_CMD_EXEC    = 1026;   // 命令输入框回车(内部通知)
constexpr int IDC_BTN_POINTS  = 1027;   // 展碎部点(功能区按钮)
constexpr int IDC_TRAV_PANEL  = 1028;   // CAD 状态栏面板: 导线
constexpr int IDC_STD_PANEL   = 1029;   // CAD 状态栏面板: 标准
constexpr int IDC_ERR_PANEL   = 1030;   // CAD 状态栏面板: 误差
constexpr int IDC_VIEW_PANEL  = 1031;   // CAD 状态栏面板: 视图

// 菜单命令 ID
constexpr int IDM_FILE_NEW      = 40001;  // 文件-新建导线
constexpr int IDM_FILE_OPEN     = 40002;  // 文件-打开工程
constexpr int IDM_FILE_SAVEPROJ = 40003;  // 文件-保存工程
constexpr int IDM_FILE_SAVERES  = 40004;  // 文件-保存结果(txt)
constexpr int IDM_FILE_SAVECSV  = 40005;  // 文件-保存CSV
constexpr int IDM_FILE_XLSX     = 40006;  // 文件-导出记录表
constexpr int IDM_FILE_EXIT     = 40007;  // 文件-退出
constexpr int IDM_VIEW_GRAPH    = 40010;  // 视图-图形
constexpr int IDM_VIEW_RESULT   = 40011;  // 视图-成果
constexpr int IDM_VIEW_LOG      = 40012;  // 视图-日志
constexpr int IDM_CALC_COMPUTE  = 40020;  // 计算-平差计算
constexpr int IDM_CALC_ITER     = 40021;  // 计算-迭代精算
constexpr int IDM_TOOLS_KNOWNS  = 40030;  // 工具-已知点库
constexpr int IDM_TOOLS_TERM    = 40031;  // 工具-内置终端
constexpr int IDM_TOOLS_DETAIL  = 40032;  // 工具-展野外碎部点
constexpr int IDM_HELP_ABOUT    = 40040;  // 帮助-使用说明

class TraverseApp
{
public:
    explicit TraverseApp(Logger* log) : m_log(log) {}

    // 注册主窗口类
    static bool registerClass(HINSTANCE hInst);
    static const wchar_t* className() { return L"TraverseMainWindow"; }
    // 窗口过程
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    // 创建并显示主窗口
    bool create(HINSTANCE hInst, int nCmdShow);
    // 消息循环
    int run();

private:
    void onCreate(HWND hwnd);
    void onSize();
    void buildMenu(HWND hwnd);
    void onCommand(WPARAM wp);
    void onNotify(LPARAM lp);
    void onChartMsg(UINT msg, WPARAM wp);
    void rebuildTree();              // 重建左侧文件树
    int bufferTop() const;           // 底部缓冲区上沿 Y(像素)
    void selectView(int tab);        // 切换标签页视图(0图形/1成果/2日志)
    void refreshLogView();           // 刷新日志视图文本
    void appendBuffer(const std::wstring& text);  // 底部缓冲区追加输出
    void execCommandLine();          // 执行底部命令输入框内容
    static LRESULT CALLBACK cmdEditProc(HWND h, UINT m, WPARAM w, LPARAM l);
    void refreshStatusPanels();      // 刷新 CAD 状态栏面板文字
    void layoutStatusBar(int W);     // 状态栏面板/消息/命令行的布局
    void onStdPanelMenu();           // 标准面板弹出菜单
    void onErrPanelMenu();           // 误差面板弹出菜单
    void openDetailPlot();           // 展野外碎部点
    void onDropFiles(HDROP drop);    // 拖入文件: 点文件自动展点, .ecppfm 打开工程
    void onDropPath(const std::wstring& path);  // 拖入文件的共用分派逻辑
    void newTraverse();
    void applyNewTraverse(int n, int type = 0);
    void syncErrorPctCombo();        // 随机误差百分比下拉框与导线数据同步
    void openProject();
    bool applyProjectFile(const std::wstring& path, std::wstring& err);
    void saveProject();
    bool doCompute(bool silentErrors, std::wstring* failDetails = nullptr);
    void saveResults();
    void saveAdjustedCsv();
    void saveObservationXlsx();                          // 导出 XLSX 野外观测记录表
    void runPerfectIteration();                          // 迭代精算
    bool iteratePerfect(int maxIter, int& usedIters, std::wstring& failNote); // 修正→重算循环, 返回是否合格
    bool perStationWithinLimits(std::wstring& details);  // 各测站 2C/指标差 是否合限
    void syncKnownPointsToLibrary();                     // 已知点与库比对, 缺失时询问新增
    std::wstring csvPathOf(const std::wstring& projPath); // 工程路径 → 同名 CSV 路径
    std::wstring xlsxPathOf(const std::wstring& projPath); // 工程路径 → 同名 XLSX(记录表)路径
    void setColoredReport(const std::wstring& text);   // 成果区显示(超限标红/合格标绿)
    void showLog();
    void showHelp();
    void showKnownPoints();
    void showTerminal();
    std::wstring execTerminalCommand(const std::wstring& line);
    void setStatus(const std::wstring& s);

    HWND m_hwnd = nullptr;
    HWND m_canvas = nullptr;       // 测站图控件
    HWND m_results = nullptr;      // 成果显示(只读富文本编辑框)
    HWND m_status = nullptr;       // 状态栏
    HWND m_tree = nullptr;         // 左侧文件树
    HWND m_tabs = nullptr;         // 视图标签页
    HWND m_logView = nullptr;      // 日志视图
    HWND m_buffer = nullptr;       // 底部固定输出缓冲区
    HWND m_cmdEdit = nullptr;      // 命令输入框
    WNDPROC m_cmdOldProc = nullptr; // 命令输入框原窗口过程
    int m_menuH = 0;               // 菜单栏高度(像素, 创建后测量)
    int m_curTab = 0;              // 当前视图(0图形/1成果/2日志)
    HWND m_standardCombo = nullptr; // 误差评定标准下拉框
    HWND m_errorCombo = nullptr;    // 随机误差百分比下拉框(0=无误差)
    HWND m_travPanel = nullptr;     // CAD 状态栏面板: 导线
    HWND m_stdPanel = nullptr;      // CAD 状态栏面板: 标准
    HWND m_errPanel = nullptr;      // CAD 状态栏面板: 误差
    HWND m_viewPanel = nullptr;     // CAD 状态栏面板: 视图
    std::vector<std::wstring> m_cmdHistory;  // 命令历史
    int m_cmdHistIdx = -1;         // 命令历史游标(-1=未浏览)
    std::vector<int> m_groupSeps;  // 功能区按钮组分隔线 x 坐标
    std::wstring m_pendingDrop;    // 待打开的点文件路径(拖入后异步打开)
    int m_standardIdx = 1;         // 误差评定标准下标(0=不评定, 1=图根)
    HFONT m_font = nullptr;        // 界面字体
    HFONT m_resultsFont = nullptr; // 成果区字体

    StationDiagram m_chart;        // 测站图对象
    Traverse m_traverse;           // 导线数据
    std::unique_ptr<PlaneAdjustment> m_plane;   // 平面近似平差结果
    std::unique_ptr<ElevationAdjustment> m_elev; // 高程近似平差结果
    std::unique_ptr<LeastSquaresAdjust> m_ls;   // 最小二乘严密平差结果
    std::wstring m_report;         // 最新成果报告
    bool m_computed = false;       // 是否已成功平差
    bool m_dialogOpen = false;     // 是否有模态对话框正在打开(防重复点击重入)
    Logger* m_log = nullptr;       // 日志系统
};
