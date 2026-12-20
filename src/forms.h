#pragma once
// =====================================================================
// forms.h / forms.cpp —— 输入窗体模块
// 角度一律采用"度/分/秒"三栏分格输入; 观测按测回法 ABBA 顺序录入:
//   ①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右
//   InputForm         通用字段表单(用于新建导线等简单输入)
//   StationDialog     测站观测(ABBA)对话框: 点名/类型/坐标/方位角 +
//                     四项盘位观测(HR、V) + SD/HD/VD + 可选直接β;
//                     首点起始边方位角与末点终边方位角均支持
//                     "直接输入 / 坐标反算"两种来源
//   NewTraverseDialog 新建导线对话框(输入点数)
//   LogViewer         日志查看对话框
// =====================================================================
#include <windows.h>
#include <string>
#include <vector>
#include <functional>
#include "traverse_point.h"
#include "observation.h"
#include "known_points.h"

// 度分秒三栏编辑框(度 / 分 / 秒 各占一栏)
struct DmsEdits
{
    HWND deg = nullptr;
    HWND min = nullptr;
    HWND sec = nullptr;
};

// 通用表单字段
struct FormField
{
    std::wstring label;      // 字段标签
    std::wstring initial;    // 初始值
    int kind = 0;            // 0=普通文本 1=角度(度.分秒) 2=数值 3=下拉选择
    std::vector<std::wstring> choices;   // kind=3 时的选项; 输出为选中项下标文本
};

// 通用输入表单(模态)
class InputForm
{
public:
    bool showModal(HWND owner, const std::wstring& title, const std::wstring& hint,
                   const std::vector<FormField>& fields, std::vector<std::wstring>& out);
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    static HFONT s_font;
    void onCreate(HWND hwnd);
    void onCommand(WPARAM wp);
    void closeWith(bool ok);
    bool collect(std::vector<std::wstring>& out, std::wstring& err);

    HWND m_hwnd = nullptr;
    bool m_ok = false;
    std::vector<FormField> m_fields;
    std::vector<HWND> m_edits;
    std::vector<std::wstring> m_out;   // 确定时的字段值
    std::wstring m_title, m_hint;
};

// 测站观测(ABBA)对话框
// 一次录入测站 i 的完整测回: 属性 + ①后视盘左 ②前视盘左 ③前视盘右 ④后视盘右
class StationDialog
{
public:
    // pt 为测站导线点(属性+后视), fore 为测站前视观测(末点传 nullptr),
    // forePt 为前视目标点(用于首点"坐标反算"自动预填已知坐标, 可传 nullptr),
    // backPt 为后视目标点(用于末点"坐标反算"自动预填已知坐标, 可传 nullptr);
    // index 为该点序号, totalN 为导线点数, backTarget/foreTarget 为后/前视目标点名;
    // focusFore=true 时初始焦点放在"②前视盘左HR"的度栏(由点击测段进入时使用)
    bool showModal(HWND owner, TraversePoint& pt, Observation* fore, const TraversePoint* forePt,
                   const TraversePoint* backPt, int index, int totalN,
                   const std::wstring& backTarget, const std::wstring& foreTarget, bool focusFore,
                   bool isClosed = false);
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    void onCreate(HWND hwnd);
    void onCommand(WPARAM wp);
    void closeWith(bool ok);
    bool collect(std::wstring& err);
    void updateEnable();
    void updateAzResult();         // 实时反算起始方位角并显示
    void updateAzSource();         // 反算模式切换: 自动预填前视已知点坐标
    void onTypeChanged();          // 类型切换: 已知点自动勾选[坐标], 待定点取消勾选
    void onNameChanged();          // 点名变化: 检索已知点库自动填坐标
    bool isKnownChecked() const;
    bool isChecked(HWND chk) const;

    HWND m_hwnd = nullptr;
    HWND m_editName = nullptr, m_radioKnown = nullptr, m_radioUnknown = nullptr;
    HWND m_nameHint = nullptr;     // 已知点库自动填入提示
    // 已知点库自动填入记录(点名改变或用户手改坐标后不再覆盖)
    std::wstring m_autoName;
    double m_autoX = 0.0, m_autoY = 0.0, m_autoH = 0.0;
    bool m_autoActive = false;
    bool m_userTouchedCoords = false;   // 用户是否手改过 X/Y/H
    bool m_fillingCoords = false;       // 程序自动填入中(抑制 EN_CHANGE 标记)
    HWND m_editX = nullptr, m_editY = nullptr, m_editH = nullptr;
    HWND m_btnSwapXY = nullptr;       // [⇄] 坐标 X/Y 一键对调
    HWND m_chkCoords = nullptr;                            // [x]坐标
    HWND m_radioAzDirect = nullptr, m_radioAzCalc = nullptr;   // 首点: 方位角来源单选
    HWND m_editAzRefX = nullptr, m_editAzRefY = nullptr;       // 首点: 起始边终点坐标
    HWND m_btnSwapRef = nullptr;      // [⇄] 反算终点坐标 X/Y 一键对调
    HWND m_staticAzResult = nullptr;                          // 首点: 反算结果实时显示
    HWND m_radioEndDirect = nullptr, m_radioEndCalc = nullptr;  // 末点: 方位角来源单选
    HWND m_editEndRefX = nullptr, m_editEndRefY = nullptr;      // 末点: 终边起点坐标
    HWND m_btnSwapEndRef = nullptr;   // [⇄] 反算起点坐标 X/Y 一键对调
    HWND m_staticEndAzResult = nullptr;                       // 末点: 反算结果实时显示
    DmsEdits m_azDms;                        // 起始/终边方位角
    HWND m_chkBackL = nullptr, m_chkForeL = nullptr, m_chkForeR = nullptr, m_chkBackR = nullptr;
    DmsEdits m_backLHR, m_backLV;            // ①后视盘左 HR、V
    DmsEdits m_foreLHR, m_foreLV;            // ②前视盘左 HR、V
    DmsEdits m_foreRHR, m_foreRV;            // ③前视盘右 HR、V
    DmsEdits m_backRHR, m_backRV;            // ④后视盘右 HR、V
    HWND m_radioLeft = nullptr, m_radioRight = nullptr;   // 水平角类型: 左角/右角
    HWND m_chkSD = nullptr, m_chkHD = nullptr, m_chkVD = nullptr;
    HWND m_editSD = nullptr, m_editHD = nullptr, m_editVD = nullptr;
    HWND m_chkBeta = nullptr;
    DmsEdits m_betaDms;                      // 直接水平角 β(可选)
    HWND m_chkBackVD = nullptr, m_editBackVD = nullptr;   // 对向(往返)返测高差 VD
    TraversePoint* m_pt = nullptr;
    Observation* m_fore = nullptr;           // 测站前视观测(末点为 nullptr)
    const TraversePoint* m_forePt = nullptr; // 前视目标点(用于首点反算预填已知坐标)
    const TraversePoint* m_backPt = nullptr; // 后视目标点(用于末点反算预填已知坐标)
    int m_index = 0, m_total = 0;
    std::wstring m_backTarget, m_foreTarget;
    bool m_focusFore = false;
    bool m_isClosed = false;
    bool m_ok = false;
};

// 新建导线对话框(输入点数与导线类型: 0 附合 / 1 闭合 / 2 导线网)
class NewTraverseDialog
{
public:
    bool showModal(HWND owner, int& nOut, int& typeOut);
};

// 已知点库管理对话框(列表 + 添加/更新/删除)
class KnownPointDialog
{
public:
    bool showModal(HWND owner);
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    void onCreate(HWND hwnd);
    void refresh();          // 重载列表
    void loadSelected();     // 双击: 选中项填入编辑框
    void onAdd();            // 添加/更新
    void onDelete();         // 删除选中
    HWND m_hwnd = nullptr;
    HWND m_list = nullptr;
    HWND m_editName = nullptr, m_editX = nullptr, m_editY = nullptr, m_editH = nullptr;
    HWND m_editNote = nullptr;
    std::vector<KnownPoint> m_cache;
};

// 日志查看对话框(可缩放, 编辑区随窗口自适应)
class LogViewer
{
public:
    bool showModal(HWND owner, const std::wstring& title, const std::wstring& text);
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    void onSize();                   // 窗口尺寸变化时重排编辑区与按钮
    HWND m_hwnd = nullptr;
    HWND m_edit = nullptr;
    HWND m_close = nullptr;
    std::wstring m_text;
};

// 内置终端对话框: 输入一行指令 → 交给主程序执行(exec 回调) → 显示输出;
// 支持自定义指令(help/open/compute/save/standard/known 等)与
// "py 脚本.py [参数]" 调用 Python 实现自动化。
class TerminalDialog
{
public:
    // exec: 执行一行指令并返回输出文本(由主程序提供)
    bool showModal(HWND owner, const std::wstring& title,
                   const std::function<std::wstring(const std::wstring&)>& exec);
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    void onCreate(HWND hwnd);
    void runLine();                  // 执行输入行
    void append(const std::wstring& text);   // 追加输出
    HWND m_hwnd = nullptr;
    HWND m_out = nullptr;            // 输出区(只读多行)
    HWND m_in = nullptr;             // 输入行
    std::function<std::wstring(const std::wstring&)> m_exec;
};
