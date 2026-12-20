#pragma once
// =====================================================================
// theme.h / theme.cpp —— UI 主题模块(Win11 风格)
// 统一的浅色配色(中性灰底 + 白色面板 + 强调蓝 #0067C0)、圆角按钮
// (含悬停/按下/禁用状态)、表单底色、Win11 圆角窗口支持。
// =====================================================================
#include <windows.h>

// ---- 主题配色(Win11 浅色) ----
inline COLORREF cBg()      { return RGB(243, 244, 247); }   // 主窗口背景(中性浅灰)
inline COLORREF cWhite()   { return RGB(255, 255, 255); }   // 工具栏/表单背景
inline COLORREF cLine()    { return RGB(231, 232, 236); }   // 分隔线
inline COLORREF cAccent()  { return RGB(0, 103, 192); }     // 强调蓝 #0067C0(主按钮)
inline COLORREF cAccentHot()   { return RGB(25, 121, 204); }
inline COLORREF cAccentDown()  { return RGB(0, 82, 155); }
inline COLORREF cHoverBg() { return RGB(243, 244, 247); }   // 次要按钮悬停底色
inline COLORREF cDownBg()  { return RGB(234, 235, 239); }   // 次要按钮按下底色
inline COLORREF cBtnLine() { return RGB(209, 210, 216); }   // 次要按钮描边
inline COLORREF cText()    { return RGB(28, 29, 32); }      // 主文字
inline COLORREF cTextSub() { return RGB(101, 105, 115); }   // 次要文字
inline COLORREF cTextDis() { return RGB(152, 156, 164); }   // 禁用文字

// 应用图标资源 ID
constexpr int IDI_APP = 1;

// 功能区按钮 PNG 图标资源 ID(RCDATA, 与 app.rc 对应)
constexpr int IDP_NEW = 2001;      // 新建导线
constexpr int IDP_OPEN = 2002;     // 打开工程
constexpr int IDP_SAVEPROJ = 2003; // 保存工程
constexpr int IDP_COMPUTE = 2004;  // 平差计算
constexpr int IDP_RESULT = 2005;   // 保存结果
constexpr int IDP_CSV = 2006;      // 保存CSV
constexpr int IDP_XLSX = 2007;     // 导出记录表

// 加载应用图标(HICON, 调用方不负责销毁)
HICON appIcon();

// 给按钮安装悬停跟踪子类化(扁平按钮热区高亮用)
void installButtonHover(HWND btn);

// 绘制 Win11 风格圆角按钮(在父窗口 WM_DRAWITEM 中调用)
// primary=true 为强调色实底按钮(如"确定"), false 为白底描边按钮
void drawThemedButton(HWND owner, const DRAWITEMSTRUCT* dis, bool primary);

// ---- 功能区(Ribbon)图标按钮与 CAD 状态栏面板 ----
// 图标种类(GDI 线稿图标)
enum class IconKind
{
    None,      // 无图标
    New,       // 新建(页面+加号)
    Open,      // 打开(文件夹)
    Save,      // 保存(软盘)
    Compute,   // 平差计算(计算器)
    Result,    // 保存结果(文档)
    Csv,       // 保存CSV(表格)
    Xlsx,      // 导出记录表(工作表)
    Iter,      // 迭代精算(循环箭头)
    Points,    // 展碎部点(散点)
};

// 绘制功能区大按钮(图标 + 下方文字, 参照 AutoCAD 功能栏):
// primary=true 为强调色实底, 否则白底、悬停浅蓝
void drawRibbonButton(HWND owner, const DRAWITEMSTRUCT* dis, IconKind icon, bool primary);

// 绘制 CAD 状态栏面板(扁平小块 + 右侧细分隔线 + 悬停高亮)
void drawStatusPanel(HWND owner, const DRAWITEMSTRUCT* dis);

// 表单/对话框共用底色处理(WM_CTLCOLORDLG/STATIC/BTN/EDIT/LISTBOX)
// 返回 FALSE 表示该消息未处理(由调用方继续默认处理)
LRESULT onFormCtlColor(UINT msg, WPARAM wp, LPARAM lp);

// 表单背景绘制(WM_PAINT): 纯白底(Win11 对话框风格)
void paintFormBackdrop(HWND hwnd);

// 主窗口背景绘制(WM_PAINT): 中性浅灰底 + 白色菜单/工具栏带 + 白色
// 底部缓冲区带 + 白色命令栏带 + 白色状态栏带 + 分隔线
// menuH/toolbarH: 顶部两带高度; bufferTop/bufferH: 底部缓冲区位置;
// cmdTop/cmdH: 命令栏位置; statusH: 状态栏带高度;
// seps: 功能区按钮组分隔线 x 坐标(可空)
void paintMainBackdrop(HWND hwnd, int menuH, int toolbarH,
                       int bufferTop, int bufferH, int cmdTop, int cmdH,
                       int statusH, const int* seps, int sepCount);

// 顶层窗口启用 Win11 圆角(DWMWA_WINDOW_CORNER_PREFERENCE, 动态加载 dwmapi,
// 老系统上安全忽略); 在窗口创建后调用一次
void applyWin11Corners(HWND hwnd);
