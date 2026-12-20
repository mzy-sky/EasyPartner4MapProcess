// =====================================================================
// forms.cpp —— 输入窗体模块实现
// 角度输入统一采用"度/分/秒"三栏分格; 测站观测按测回法 ABBA 顺序:
//   ①后视盘左 → ②前视盘左 → ③前视盘右 → ④后视盘右
// 各数据组前设勾选框: 勾选=该项有数据(字段可用), 取消勾选=无数据(字段忽略)。
// 水平角可选"左角/右角"计算, 方位角推算与闭合差公式随之改变。
// 首点起始边方位角、末点终边方位角均可选"直接输入/坐标反算":
//   反算按 α = atan2(ΔX, ΔY) 实时计算并显示, 相邻已知点坐标自动预填。
// 标签宽度按文字自动测量, 避免字体遮挡。
// =====================================================================
#include "forms.h"
#include "util.h"
#include "angle.h"
#include "theme.h"
#include "known_points.h"
#include <commctrl.h>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <set>

namespace
{
    // 表单完成消息(由表单自身发送, 模态循环收到后退出)
    constexpr UINT WM_FORM_DONE = WM_APP + 50;
    constexpr int FID_EDIT_BASE = 4001;   // 通用表单编辑框 ID 基值
    constexpr int PID_NAME = 5001;        // 测站对话框: 点名编辑框
    constexpr int PID_RADIO_KNOWN = 5002; // 已知点单选
    constexpr int PID_RADIO_UNKNOWN = 5003;
    constexpr int PID_X = 5004, PID_Y = 5005, PID_H = 5006;
    constexpr int PID_RADIO_AZDIRECT = 5007; // 首点: 方位角来源-直接输入
    constexpr int PID_RADIO_AZCALC = 5008;   // 首点: 方位角来源-坐标反算
    constexpr int PID_AZREFX = 5009;         // 首点: 起始边终点坐标 X
    constexpr int PID_AZREFY = 5010;         // 首点: 起始边终点坐标 Y
    constexpr int CID_COORDS = 5101;         // [x]坐标
    constexpr int CID_BACKL = 5102;          // [x]①后视盘左
    constexpr int CID_FOREL = 5103;          // [x]②前视盘左
    constexpr int CID_FORER = 5104;          // [x]③前视盘右
    constexpr int CID_BACKR = 5105;          // [x]④后视盘右
    constexpr int CID_SD = 5106, CID_HD = 5107, CID_VD = 5108;   // [x]SD/HD/VD
    constexpr int CID_BETA = 5109;           // [x]直接水平角β
    constexpr int CID_BACKVD = 5112;         // [x]对向返测高差VD
    constexpr int PID_BACKVD = 5015;         // 对向返测高差VD编辑框
    constexpr int PID_RADIO_LEFT = 5110;     // 水平角类型-左角
    constexpr int PID_RADIO_RIGHT = 5111;    // 水平角类型-右角
    constexpr int PID_RADIO_ENDDIRECT = 5011; // 末点: 方位角来源-直接输入
    constexpr int PID_RADIO_ENDCALC = 5012;   // 末点: 方位角来源-坐标反算
    constexpr int PID_ENDREFX = 5013;         // 末点: 终边起点坐标 X
    constexpr int PID_ENDREFY = 5014;         // 末点: 终边起点坐标 Y
    constexpr int ID_SWAPXY = 5201;          // [⇄] 坐标 X/Y 一键对调
    constexpr int ID_SWAPXYREF = 5202;       // [⇄] 反算终点坐标 X/Y 一键对调
    constexpr int ID_SWAPENDREF = 5203;      // [⇄] 反算起点坐标 X/Y 一键对调
    constexpr int KID_LIST = 5301;           // 已知点库: 列表
    constexpr int KID_NAME = 5302;           // 已知点库: 点名
    constexpr int KID_X = 5303, KID_Y = 5304, KID_H = 5305, KID_NOTE = 5306;
    constexpr int KID_ADD = 5307, KID_DEL = 5308, KID_CLOSE = 5309;

    // 圆周率(方位角反算用)
    constexpr double kPi = 3.14159265358979323846;

    // 已子类化的度分秒编辑框集合(模态循环用于回车键前删的直达处理)
    std::set<HWND> s_dmsEdits;

    // 模态窗口样式
    constexpr DWORD kFormStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;

    // 静态字体(所有表单共用, 20px 较大字号)
    HFONT formFont()
    {
        static HFONT f = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                     L"Microsoft YaHei UI");
        return f;
    }

    // 按表单字体测量文字宽度(像素)
    int measureText(const std::wstring& s)
    {
        HDC hdc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(hdc, formFont());
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(hdc, s.c_str(), (int)s.size(), &sz);
        SelectObject(hdc, old);
        ReleaseDC(nullptr, hdc);
        return sz.cx;
    }

    // 创建静态标签(宽度按文字自动计算, 超出父窗口时自动截断宽度, 避免出窗)
    HWND makeLabel(HWND parent, const std::wstring& text, int x, int y, int h)
    {
        int w = measureText(text) + 10;
        RECT prc = { 0, 0, 0, 0 };
        GetClientRect(parent, &prc);
        int maxW = prc.right - prc.left - x - 8;
        if (maxW < 20) maxW = 20;
        if (w > maxW) w = maxW;
        HWND lb = CreateWindowExW(0, L"STATIC", text.c_str(),
                                  WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                  x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(lb, WM_SETFONT, (WPARAM)formFont(), TRUE);
        return lb;
    }

    // 创建固定宽度的小标签(用于 ° ′ ″ 等符号, 避免与相邻编辑框重叠)
    HWND makeLabelFixed(HWND parent, const std::wstring& text, int x, int y, int w, int h)
    {
        HWND lb = CreateWindowExW(0, L"STATIC", text.c_str(),
                                  WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                  x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(lb, WM_SETFONT, (WPARAM)formFont(), TRUE);
        return lb;
    }

    // 创建编辑框并设置字体
    HWND makeEdit(HWND parent, const std::wstring& text, int x, int y, int w, int h, int id, bool tabstop)
    {
        HWND ed = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(),
                                  WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | (tabstop ? WS_TABSTOP : 0),
                                  x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)formFont(), TRUE);
        return ed;
    }

    // 创建按钮(扁平圆角主题样式, 宽度按文字自动计算)并设置字体
    HWND makeButton(HWND parent, const std::wstring& text, int x, int y, int h, int id, bool def)
    {
        int w = measureText(text) + 36;
        HWND bt = CreateWindowExW(0, L"BUTTON", text.c_str(),
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  BS_OWNERDRAW | BS_PUSHBUTTON,
                                  x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(bt, WM_SETFONT, (WPARAM)formFont(), TRUE);
        installButtonHover(bt);
        return bt;
    }

    // 创建单选按钮(宽度自适应)
    HWND makeRadio(HWND parent, const std::wstring& text, int x, int y, int h, int id, bool group)
    {
        int w = measureText(text) + 36;
        HWND r = CreateWindowExW(0, L"BUTTON", text.c_str(),
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTORADIOBUTTON |
                                 (group ? WS_GROUP : 0),
                                 x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                 GetModuleHandleW(nullptr), nullptr);
        SendMessageW(r, WM_SETFONT, (WPARAM)formFont(), TRUE);
        return r;
    }

    // 创建勾选框(数据前勾选: 勾选=有数据, 取消=无数据)
    HWND makeCheckbox(HWND parent, const std::wstring& text, int x, int y, int h, int id)
    {
        int w = measureText(text) + 32;
        HWND c = CreateWindowExW(0, L"BUTTON", text.c_str(),
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                 x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                 GetModuleHandleW(nullptr), nullptr);
        SendMessageW(c, WM_SETFONT, (WPARAM)formFont(), TRUE);
        return c;
    }

    // 在表单底部放置 确定/取消 按钮(右对齐, 宽度自适应)
    void placeOkCancel(HWND parent, int W, int y, int h)
    {
        int cw = measureText(L"取消") + 36;
        int ow = measureText(L"确定") + 36;
        makeButton(parent, L"取消", W - cw - 16, y, h, IDCANCEL, false);
        makeButton(parent, L"确定", W - cw - ow - 26, y, h, IDOK, true);
    }

    // 居中于父窗口
    void centerOn(HWND hwnd, HWND owner, int W, int H)
    {
        RECT orc = { 0, 0, 0, 0 };
        if (owner) GetWindowRect(owner, &orc);
        int x = orc.left + ((orc.right - orc.left) - W) / 2;
        int y = orc.top + ((orc.bottom - orc.top) - H) / 2;
        SetWindowPos(hwnd, nullptr, x, y, W, H, SWP_NOZORDER);
    }

    // 读取编辑框文字并去除首尾空白
    std::wstring editText(HWND h)
    {
        wchar_t buf[512] = { 0 };
        GetWindowTextW(h, buf, 512);
        return trim(buf);
    }

    // 解析数值(全串必须为合法数字)
    bool parseDouble(const std::wstring& s, double& out)
    {
        const wchar_t* cs = s.c_str();
        wchar_t* end = nullptr;
        double v = wcstod(cs, &end);
        if (end == cs || *end != 0) return false;
        out = v;
        return true;
    }

    // 解析整数
    bool parseInt(const std::wstring& s, long long& out)
    {
        double v = 0.0;
        if (!parseDouble(s, v)) return false;
        if (v != std::floor(v)) return false;
        out = (long long)v;
        return true;
    }

    // 模态消息循环
    void modalLoop(HWND hwnd)
    {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            // 表单窗口被外部销毁(如系统关闭)时安全退出, 防止模态循环永不结束
            if (!IsWindow(hwnd)) break;
            // 度分秒编辑框内的回车键直接交给编辑框(向前删除), 不走对话框默认按钮
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            {
                HWND focus = GetFocus();
                if (focus && GetParent(focus) == hwnd && s_dmsEdits.count(focus) > 0)
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                    continue;
                }
            }
            if (!IsDialogMessageW(hwnd, &msg))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (msg.message == WM_FORM_DONE) break;
        }
    }

    // 注册表单窗口类(带应用图标)
    bool registerFormClass(const wchar_t* name, WNDPROC proc)
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = appIcon();
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = name;
        return RegisterClassW(&wc) != 0;
    }

    // -----------------------------------------------------------------
    // 度分秒三栏编辑框(度/分/秒 各一栏, 带 ° ′ ″ 标签, 总宽约 184 像素)
    // 输入优化: 每栏输入到有效位数后自动跳到下一栏; 方向键可跨栏移动光标;
    // 回车键向前删除(等价 Delete)。通过窗口子类化实现, 不影响程序写值。
    // -----------------------------------------------------------------
    struct DmsGroupCtx
    {
        HWND deg = nullptr, min = nullptr, sec = nullptr;
        int alive = 0;   // 子类化存活计数(三栏全部销毁后释放)
    };

    // 统计文本中的数字字符个数(度栏允许负号, 不计入位数)
    int digitCountOf(const std::wstring& s)
    {
        int n = 0;
        for (wchar_t c : s)
            if (c >= L'0' && c <= L'9') n++;
        return n;
    }

    LRESULT CALLBACK dmsEditSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                     UINT_PTR idSubclass, DWORD_PTR refData)
    {
        DmsGroupCtx* g = (DmsGroupCtx*)refData;
        if (g)
        {
            int which = (hwnd == g->deg) ? 0 : (hwnd == g->min) ? 1 : 2;
            switch (msg)
            {
            case WM_KEYDOWN:
                if (wp == VK_RETURN)
                {
                    // 回车 = 向前删除: 删除光标后一个字符(空选区时先扩选一个)
                    DWORD sel = (DWORD)SendMessageW(hwnd, EM_GETSEL, 0, 0);
                    int s = LOWORD(sel), e = HIWORD(sel);
                    int len = GetWindowTextLengthW(hwnd);
                    if (s == e && s < len)
                        SendMessageW(hwnd, EM_SETSEL, s, s + 1);
                    SendMessageW(hwnd, EM_REPLACESEL, TRUE, (LPARAM)L"");
                    if (GetEnvironmentVariableW(L"EP4MP_DMS_DEBUG", nullptr, 0) > 0)
                    {
                        std::ofstream f(debugDir() + L"dms_debug.txt", std::ios::app);
                        std::wstring t = L"ENTERDEL text=[" + editText(hwnd) + L"]\n";
                        std::string u8 = wstringToUtf8(t);
                        f.write(u8.data(), (std::streamsize)u8.size());
                    }
                    return 0;   // 吞掉回车, 不触发对话框默认按钮
                }
                if (wp == VK_LEFT)
                {
                    // 光标已在最左且向左 → 移到上一栏末尾
                    DWORD sel = (DWORD)SendMessageW(hwnd, EM_GETSEL, 0, 0);
                    if (LOWORD(sel) == 0 && which > 0)
                    {
                        HWND prev = (which == 1) ? g->deg : g->min;
                        if (prev && IsWindowEnabled(prev))
                        {
                            SetFocus(prev);
                            int plen = GetWindowTextLengthW(prev);
                            SendMessageW(prev, EM_SETSEL, plen, plen);
                            if (GetEnvironmentVariableW(L"EP4MP_DMS_DEBUG", nullptr, 0) > 0)
                            {
                                std::ofstream f(debugDir() + L"dms_debug.txt", std::ios::app);
                                std::wstring t = L"LEFT ok=" + std::wstring(GetFocus() == prev ? L"1" : L"0") + L"\n";
                                std::string u8 = wstringToUtf8(t);
                                f.write(u8.data(), (std::streamsize)u8.size());
                            }
                            return 0;
                        }
                    }
                    break;
                }
                if (wp == VK_RIGHT)
                {
                    // 光标已在最右且向右 → 移到下一栏开头
                    DWORD sel = (DWORD)SendMessageW(hwnd, EM_GETSEL, 0, 0);
                    int len = GetWindowTextLengthW(hwnd);
                    if (LOWORD(sel) == HIWORD(sel) && (int)LOWORD(sel) >= len && which < 2)
                    {
                        HWND next = (which == 0) ? g->min : g->sec;
                        if (next && IsWindowEnabled(next))
                        {
                            SetFocus(next);
                            SendMessageW(next, EM_SETSEL, 0, 0);
                            if (GetEnvironmentVariableW(L"EP4MP_DMS_DEBUG", nullptr, 0) > 0)
                            {
                                std::ofstream f(debugDir() + L"dms_debug.txt", std::ios::app);
                                std::wstring t = L"RIGHT ok=" + std::wstring(GetFocus() == next ? L"1" : L"0") + L"\n";
                                std::string u8 = wstringToUtf8(t);
                                f.write(u8.data(), (std::streamsize)u8.size());
                            }
                            return 0;
                        }
                    }
                    break;
                }
                break;
            case WM_CHAR:
            {
                // 先交给默认处理, 再按"有效位数"决定是否自动跳到下一栏
                LRESULT res = DefSubclassProc(hwnd, msg, wp, lp);
                wchar_t c = (wchar_t)wp;
                if (which < 2 && c >= L'0' && c <= L'9')
                {
                    std::wstring t = editText(hwnd);
                    int need = (which == 0) ? 3 : 2;   // 度 3 位, 分 2 位
                    if (digitCountOf(t) >= need)
                    {
                        HWND next = (which == 0) ? g->min : g->sec;
                        if (next && IsWindowEnabled(next))
                        {
                            SetFocus(next);
                            SendMessageW(next, EM_SETSEL, 0, 0);
                            if (GetEnvironmentVariableW(L"EP4MP_DMS_DEBUG", nullptr, 0) > 0)
                            {
                                std::ofstream f(debugDir() + L"dms_debug.txt", std::ios::app);
                                std::wstring t = L"JUMP ok=" + std::wstring(GetFocus() == next ? L"1" : L"0") + L"\n";
                                std::string u8 = wstringToUtf8(t);
                                f.write(u8.data(), (std::streamsize)u8.size());
                            }
                        }
                    }
                }
                return res;
            }
            case WM_NCDESTROY:
            {
                RemoveWindowSubclass(hwnd, dmsEditSubclass, idSubclass);
                s_dmsEdits.erase(hwnd);
                if (--g->alive <= 0) delete g;
                return DefSubclassProc(hwnd, msg, wp, lp);
            }
            }
        }
        return DefSubclassProc(hwnd, msg, wp, lp);
    }

    DmsEdits makeDmsEdits(HWND parent, int x, int y)
    {
        DmsEdits e;
        e.deg = makeEdit(parent, L"", x, y, 44, 30, 0, true);
        makeLabelFixed(parent, L"°", x + 46, y + 8, 12, 16);
        e.min = makeEdit(parent, L"", x + 58, y, 44, 30, 0, true);
        makeLabelFixed(parent, L"′", x + 104, y + 8, 12, 16);
        e.sec = makeEdit(parent, L"", x + 116, y, 54, 30, 0, true);
        makeLabelFixed(parent, L"″", x + 172, y + 8, 14, 16);
        // 子类化三栏: 自动跳位 + 方向键跨栏 + 回车前删
        DmsGroupCtx* g = new DmsGroupCtx;
        g->deg = e.deg;
        g->min = e.min;
        g->sec = e.sec;
        HWND edits[3] = { e.deg, e.min, e.sec };
        for (HWND h : edits)
        {
            SetWindowSubclass(h, dmsEditSubclass, 1, (DWORD_PTR)g);
            s_dmsEdits.insert(h);
            g->alive++;
        }
        return e;
    }

    // 秒值显示(整秒不带小数, 带小数的秒保留有效数字)
    std::wstring fmtSec(double s)
    {
        wchar_t buf[32];
        swprintf(buf, 32, L"%g", s);
        return buf;
    }

    // 将角度写入三栏; has=false 时清空
    void setDmsEdits(const DmsEdits& e, bool has, const Angle& a)
    {
        if (!has)
        {
            SetWindowTextW(e.deg, L"");
            SetWindowTextW(e.min, L"");
            SetWindowTextW(e.sec, L"");
            return;
        }
        int d = 0, m = 0, s = 0;
        a.dms(d, m, s);
        bool neg = a.deg() < 0;
        // 负角: 度栏显示负号(如 -0 度 48 分 56 秒)
        std::wstring ds = (neg ? L"-" : L"") + fmtInt(d);
        SetWindowTextW(e.deg, ds.c_str());
        SetWindowTextW(e.min, fmtInt(m).c_str());
        SetWindowTextW(e.sec, fmtSec((double)s).c_str());
    }

    // 读取三栏: 三栏全空 → has=false(视为未输入);
    // 度栏有值时 分/秒 留空按 0 处理; 负角在度栏加负号(如 -0)
    bool readDmsEdits(const DmsEdits& e, bool& has, Angle& out,
                      std::wstring& err, const std::wstring& name)
    {
        std::wstring ds = editText(e.deg);
        std::wstring ms = editText(e.min);
        std::wstring ss = editText(e.sec);
        if (ds.empty() && ms.empty() && ss.empty())
        {
            has = false;
            return true;
        }
        if (ds.empty())
        {
            err = L"字段[" + name + L"]的度栏不能为空(分/秒栏留空按 0 处理)";
            return false;
        }
        long long deg = 0, min = 0;
        double sec = 0.0;
        if (!parseInt(ds, deg))
        {
            err = L"字段[" + name + L"]的度栏必须为整数(负角在度栏加负号, 如 -0)";
            return false;
        }
        if (!ms.empty() && !parseInt(ms, min))
        {
            err = L"字段[" + name + L"]的分栏必须为整数";
            return false;
        }
        if (min < 0 || min > 59)
        {
            err = L"字段[" + name + L"]的分栏必须在 0~59 之间";
            return false;
        }
        if (!ss.empty() && !parseDouble(ss, sec))
        {
            err = L"字段[" + name + L"]的秒栏必须为数值(可带小数)";
            return false;
        }
        if (sec < 0.0 || sec >= 60.0)
        {
            err = L"字段[" + name + L"]的秒栏必须在 0~60 之间";
            return false;
        }
        bool neg = ds.find(L'-') != std::wstring::npos;
        double v = (double)deg + (double)min / 60.0 + sec / 3600.0;
        if (neg) v = -v;
        out = Angle(v);
        has = true;
        return true;
    }
}

// =====================================================================
// 通用输入表单 InputForm
// =====================================================================
bool InputForm::s_registered = false;
HFONT InputForm::s_font = nullptr;

LRESULT CALLBACK InputForm::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    InputForm* f = (InputForm*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        // 必须调用 DefWindowProc 完成标题设置, 否则窗口标题为空
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        f = (InputForm*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (f) f->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (f) f->onCommand(wp);
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);   // 白底 + 顶部主题色条
        return 0;
    case WM_ERASEBKGND:
        return 1;                  // 由 WM_PAINT 统一绘制, 避免闪烁
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, LOWORD(wp) == IDOK);
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        // 点击标题栏 X 按钮 / Alt+F4: 等同取消, 保证模态循环正常退出并恢复主窗口
        if (f) f->closeWith(false);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void InputForm::onCreate(HWND hwnd)
{
    const int W = 720;
    int y = 16;
    // 字段标签 + 编辑框/下拉框(行距 40)
    for (size_t i = 0; i < m_fields.size(); i++)
    {
        makeLabel(hwnd, m_fields[i].label, 14, y + 8, 24);
        if (m_fields[i].kind == 3)
        {
            HWND cb = CreateWindowExW(0, L"COMBOBOX", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                      CBS_DROPDOWNLIST | WS_VSCROLL,
                                      280, y, 400, 300, hwnd,
                                      (HMENU)(INT_PTR)(FID_EDIT_BASE + (int)i),
                                      GetModuleHandleW(nullptr), nullptr);
            SendMessageW(cb, WM_SETFONT, (WPARAM)formFont(), TRUE);
            for (const std::wstring& c : m_fields[i].choices)
                SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)c.c_str());
            SendMessageW(cb, CB_SETCURSEL, 0, 0);
            m_edits.push_back(cb);
        }
        else
        {
            m_edits.push_back(makeEdit(hwnd, m_fields[i].initial, 280, y, 400, 30,
                                       FID_EDIT_BASE + (int)i, true));
        }
        y += 40;
    }
    // 提示文字(支持多行, 每行固定宽度防出窗)
    {
        std::wstring hint = m_hint;
        int li = 0;
        for (;;)
        {
            size_t nl = hint.find(L'\n');
            std::wstring line = (nl == std::wstring::npos) ? hint : hint.substr(0, nl);
            makeLabelFixed(hwnd, line, 14, y + 6 + li * 24, W - 28, 22);
            li++;
            if (nl == std::wstring::npos) break;
            hint = hint.substr(nl + 1);
        }
        // 确定/取消按钮
        placeOkCancel(hwnd, W, y + 68 + (li - 1) * 24, 36);
    }
    SetFocus(m_edits.empty() ? GetDlgItem(hwnd, IDOK) : m_edits[0]);
}

void InputForm::onCommand(WPARAM wp)
{
    switch (LOWORD(wp))
    {
    case IDOK:
    {
        std::wstring err;
        std::vector<std::wstring> out;
        if (collect(out, err))
        {
            m_out = out;
            closeWith(true);
        }
        else
        {
            MessageBoxW(m_hwnd, err.c_str(), L"输入有误", MB_OK | MB_ICONWARNING);
        }
        break;
    }
    case IDCANCEL:
        closeWith(false);
        break;
    }
}

bool InputForm::collect(std::vector<std::wstring>& out, std::wstring& err)
{
    out.clear();
    for (size_t i = 0; i < m_fields.size(); i++)
    {
        const FormField& f = m_fields[i];
        if (f.kind == 3)   // 下拉选择: 输出选中项下标
        {
            LRESULT sel = SendMessageW(m_edits[i], CB_GETCURSEL, 0, 0);
            out.push_back(sel >= 0 ? fmtInt((long long)sel) : L"0");
            continue;
        }
        std::wstring s = editText(m_edits[i]);
        if (!s.empty())
        {
            if (f.kind == 1)   // 角度
            {
                Angle a;
                std::wstring e;
                if (!Angle::parse(s, a, e))
                {
                    err = L"字段[" + f.label + L"]: " + e;
                    return false;
                }
            }
            else if (f.kind == 2)   // 数值
            {
                double v = 0.0;
                if (!parseDouble(s, v))
                {
                    err = L"字段[" + f.label + L"]必须为数值";
                    return false;
                }
            }
        }
        out.push_back(s);
    }
    return true;
}

void InputForm::closeWith(bool ok)
{
    m_ok = ok;
    PostMessageW(m_hwnd, WM_FORM_DONE, 0, 0);
}

bool InputForm::showModal(HWND owner, const std::wstring& title, const std::wstring& hint,
                          const std::vector<FormField>& fields, std::vector<std::wstring>& out)
{
    if (!s_registered)
    {
        if (!registerFormClass(L"TraverseInputForm", InputForm::wndProc)) return false;
        s_registered = true;
    }
    m_fields = fields;
    m_title = title;
    m_hint = hint;
    m_edits.clear();
    m_ok = false;
    m_out.clear();

    int W = 720;
    int hintLines = 1;
    for (wchar_t ch : hint)
        if (ch == L'\n') hintLines++;
    int y = (int)(16 + fields.size() * 40 + 6 + 56);
    int H = y + 68 + 36 + 14 + (hintLines - 1) * 24;
    m_hwnd = CreateWindowExW(0, L"TraverseInputForm", title.c_str(), kFormStyle,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    centerOn(m_hwnd, owner, W, H);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

    modalLoop(m_hwnd);

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    out = m_out;
    return m_ok;
}

// =====================================================================
// 测站观测(ABBA)对话框 StationDialog
// 一个测站一个完整测回: ①后视盘左 ②前视盘左 ③前视盘右 ④后视盘右
// 各数据组前有勾选框(勾选=有数据); 水平角可选左角/右角计算。
// =====================================================================
bool StationDialog::s_registered = false;

LRESULT CALLBACK StationDialog::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    StationDialog* d = (StationDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        // 必须调用 DefWindowProc 完成标题设置, 否则窗口标题为空
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        d = (StationDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (d) d->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (d)
        {
            WORD id = LOWORD(wp);
            if (id == IDOK || id == IDCANCEL || id == ID_SWAPXY || id == ID_SWAPXYREF || id == ID_SWAPENDREF)
            {
                d->onCommand(wp);              // 确定/取消/对调按钮
            }
            else if (HIWORD(wp) == BN_CLICKED)
            {
                // 点类型切换时联动坐标勾选框
                if (id == PID_RADIO_KNOWN || id == PID_RADIO_UNKNOWN)
                    d->onTypeChanged();
                d->updateEnable();             // 单选/勾选框变化
                d->updateAzSource();           // 切到"坐标反算"时自动预填已知坐标
                d->updateAzResult();
            }
            else if (HIWORD(wp) == EN_CHANGE)
            {
                if ((HWND)lp == d->m_editName)
                    d->onNameChanged();        // 点名变化: 检索已知点库
                else if ((HWND)lp == d->m_editX || (HWND)lp == d->m_editY || (HWND)lp == d->m_editH)
                {
                    if (!d->m_fillingCoords)
                        d->m_userTouchedCoords = true;   // 用户手改坐标
                }
                d->updateAzResult();           // 坐标编辑时实时反算
            }
        }
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);   // 白底 + 顶部主题色条
        return 0;
    case WM_ERASEBKGND:
        return 1;                  // 由 WM_PAINT 统一绘制, 避免闪烁
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, LOWORD(wp) == IDOK);
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        // 点击标题栏 X 按钮 / Alt+F4: 等同取消
        if (d) d->closeWith(false);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void StationDialog::onCreate(HWND hwnd)
{
    const int W = 800;
    bool mid = (m_index >= 1 && m_index <= m_total - 2);
    bool first = (m_index == 0);
    bool last = (m_index == m_total - 1 && !first && !m_isClosed);
    int y = 16;

    // 第 1 行: 点名(右侧为已知点库自动填入提示)
    makeLabel(hwnd, L"点名", 14, y + 8, 24);
    m_editName = makeEdit(hwnd, m_pt->name, 96, y, 170, 30, PID_NAME, true);
    m_nameHint = makeLabelFixed(hwnd, L"", 276, y + 8, 410, 24);
    y += 42;

    // 第 2 行: 点类型(单选)
    makeLabel(hwnd, L"点类型", 14, y + 8, 24);
    m_radioKnown = makeRadio(hwnd, L"已知点", 110, y, 28, PID_RADIO_KNOWN, true);
    m_radioUnknown = makeRadio(hwnd, L"待定点", 230, y, 28, PID_RADIO_UNKNOWN, false);
    SendMessageW(m_radioKnown, BM_SETCHECK, m_pt->known ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radioUnknown, BM_SETCHECK, m_pt->known ? BST_UNCHECKED : BST_CHECKED, 0);
    y += 42;

    // 第 3 行: [x]坐标 X/Y/H(带 X/Y 一键对调按钮; 加宽编辑框避免数值显示不全)
    m_chkCoords = makeCheckbox(hwnd, L"坐标", 14, y, 28, CID_COORDS);
    SendMessageW(m_chkCoords, BM_SETCHECK, m_pt->known ? BST_CHECKED : BST_UNCHECKED, 0);
    makeLabel(hwnd, L"X(m)", 96, y + 8, 24);
    m_editX = makeEdit(hwnd, fmtDouble(m_pt->x, 3), 156, y, 100, 30, PID_X, true);
    m_btnSwapXY = makeButton(hwnd, L"⇄", 262, y, 30, ID_SWAPXY, false);
    makeLabel(hwnd, L"Y(m)", 328, y + 8, 24);
    m_editY = makeEdit(hwnd, fmtDouble(m_pt->y, 3), 392, y, 100, 30, PID_Y, true);
    makeLabel(hwnd, L"H(m)", 492, y + 8, 24);
    m_editH = makeEdit(hwnd, fmtDouble(m_pt->h, 3), 556, y, 100, 30, PID_H, true);
    y += 42;

    // 第 4 行(仅首/末点): 方位角来源(直接输入 / 坐标反算)
    if (first)
    {
        makeLabel(hwnd, L"方位角来源", 14, y + 8, 24);
        m_radioAzDirect = makeRadio(hwnd, L"直接输入", 150, y, 28, PID_RADIO_AZDIRECT, true);
        m_radioAzCalc = makeRadio(hwnd, L"坐标反算", 270, y, 28, PID_RADIO_AZCALC, false);
        SendMessageW(m_radioAzDirect, BM_SETCHECK, m_pt->hasAzRef ? BST_UNCHECKED : BST_CHECKED, 0);
        SendMessageW(m_radioAzCalc, BM_SETCHECK, m_pt->hasAzRef ? BST_CHECKED : BST_UNCHECKED, 0);
        y += 42;
    }
    else if (last)
    {
        makeLabel(hwnd, L"方位角来源", 14, y + 8, 24);
        m_radioEndDirect = makeRadio(hwnd, L"直接输入", 150, y, 28, PID_RADIO_ENDDIRECT, true);
        m_radioEndCalc = makeRadio(hwnd, L"坐标反算", 270, y, 28, PID_RADIO_ENDCALC, false);
        SendMessageW(m_radioEndDirect, BM_SETCHECK, m_pt->hasEndAzRef ? BST_UNCHECKED : BST_CHECKED, 0);
        SendMessageW(m_radioEndCalc, BM_SETCHECK, m_pt->hasEndAzRef ? BST_CHECKED : BST_UNCHECKED, 0);
        y += 42;
    }

    // 第 5 行: 直接输入方位角(度分秒三栏)
    std::wstring azText = L"方位角(本点不适用)";
    if (m_index == 0) azText = L"起始边方位角 α起";
    else if (m_index == m_total - 1 && !m_isClosed) azText = L"终边方位角 α终";
    makeLabel(hwnd, azText, 14, y + 8, 24);
    m_azDms = makeDmsEdits(hwnd, 200, y);
    if (m_index == 0 && m_pt->hasStartAz) setDmsEdits(m_azDms, true, m_pt->startAz);
    if (m_index == m_total - 1 && !m_isClosed && m_pt->hasEndAz) setDmsEdits(m_azDms, true, m_pt->endAz);
    y += 42;

    // 第 6 行(仅首点): 按两点坐标反算(起点坐标取第 3 行, 此处输入起始边终点坐标)
    if (first)
    {
        makeLabel(hwnd, L"起始边终点坐标", 14, y + 8, 24);
        makeLabel(hwnd, L"X(m)", 196, y + 8, 24);
        m_editAzRefX = makeEdit(hwnd, m_pt->hasAzRef ? fmtDouble(m_pt->azRefX, 3) : L"",
                                256, y, 100, 30, PID_AZREFX, true);
        m_btnSwapRef = makeButton(hwnd, L"⇄", 362, y, 30, ID_SWAPXYREF, false);
        makeLabel(hwnd, L"Y(m)", 424, y + 8, 24);
        m_editAzRefY = makeEdit(hwnd, m_pt->hasAzRef ? fmtDouble(m_pt->azRefY, 3) : L"",
                                488, y, 100, 30, PID_AZREFY, true);
        y += 42;
        // 第 7 行(仅首点): 反算结果实时显示
        m_staticAzResult = makeLabel(hwnd, L"", 14, y + 8, 24);
        y += 42;
    }
    // 第 6 行(仅末点): 按两点坐标反算(末点坐标取第 3 行, 此处输入终边起点坐标)
    else if (last)
    {
        makeLabel(hwnd, L"终边起点坐标", 14, y + 8, 24);
        makeLabel(hwnd, L"X(m)", 196, y + 8, 24);
        m_editEndRefX = makeEdit(hwnd, m_pt->hasEndAzRef ? fmtDouble(m_pt->endAzRefX, 3) : L"",
                                 256, y, 100, 30, PID_ENDREFX, true);
        m_btnSwapEndRef = makeButton(hwnd, L"⇄", 362, y, 30, ID_SWAPENDREF, false);
        makeLabel(hwnd, L"Y(m)", 424, y + 8, 24);
        m_editEndRefY = makeEdit(hwnd, m_pt->hasEndAzRef ? fmtDouble(m_pt->endAzRefY, 3) : L"",
                                 488, y, 100, 30, PID_ENDREFY, true);
        y += 42;
        // 第 7 行(仅末点): 反算结果实时显示
        m_staticEndAzResult = makeLabel(hwnd, L"", 14, y + 8, 24);
        y += 42;
    }

    // ABBA 观测顺序说明(固定宽度 + 加高, 文字完整显示且不被下一行遮挡)
    makeLabelFixed(hwnd, L"观测顺序(ABBA): ①后视盘左→②前视盘左→③前视盘右→④后视盘右",
                   14, y + 1, W - 28, 28);
    y += 36;

    // 盘位观测行(勾选框 + HR三栏 + V三栏, 按 ABBA 顺序)
    m_chkBackL = makeCheckbox(hwnd, L"①后视盘左", 14, y, 28, CID_BACKL);
    SendMessageW(m_chkBackL, BM_SETCHECK,
                 (m_pt->back.faceL.hasHR || m_pt->back.faceL.hasV) ? BST_CHECKED : BST_UNCHECKED, 0);
    makeLabel(hwnd, L"HR", 150, y + 8, 24);
    m_backLHR = makeDmsEdits(hwnd, 190, y);
    makeLabel(hwnd, L"V", 380, y + 8, 24);
    m_backLV = makeDmsEdits(hwnd, 414, y);
    y += 42;

    m_chkForeL = makeCheckbox(hwnd, L"②前视盘左", 14, y, 28, CID_FOREL);
    SendMessageW(m_chkForeL, BM_SETCHECK,
                 (m_fore && (m_fore->faceL.hasHR || m_fore->faceL.hasV)) ? BST_CHECKED : BST_UNCHECKED, 0);
    makeLabel(hwnd, L"HR", 150, y + 8, 24);
    m_foreLHR = makeDmsEdits(hwnd, 190, y);
    makeLabel(hwnd, L"V", 380, y + 8, 24);
    m_foreLV = makeDmsEdits(hwnd, 414, y);
    y += 42;

    m_chkForeR = makeCheckbox(hwnd, L"③前视盘右", 14, y, 28, CID_FORER);
    SendMessageW(m_chkForeR, BM_SETCHECK,
                 (m_fore && (m_fore->faceR.hasHR || m_fore->faceR.hasV)) ? BST_CHECKED : BST_UNCHECKED, 0);
    makeLabel(hwnd, L"HR", 150, y + 8, 24);
    m_foreRHR = makeDmsEdits(hwnd, 190, y);
    makeLabel(hwnd, L"V", 380, y + 8, 24);
    m_foreRV = makeDmsEdits(hwnd, 414, y);
    y += 42;

    m_chkBackR = makeCheckbox(hwnd, L"④后视盘右", 14, y, 28, CID_BACKR);
    SendMessageW(m_chkBackR, BM_SETCHECK,
                 (m_pt->back.faceR.hasHR || m_pt->back.faceR.hasV) ? BST_CHECKED : BST_UNCHECKED, 0);
    makeLabel(hwnd, L"HR", 150, y + 8, 24);
    m_backRHR = makeDmsEdits(hwnd, 190, y);
    makeLabel(hwnd, L"V", 380, y + 8, 24);
    m_backRV = makeDmsEdits(hwnd, 414, y);
    y += 42;

    // 初始值(按 ABBA 顺序回填)
    setDmsEdits(m_backLHR, m_pt->back.faceL.hasHR, m_pt->back.faceL.HR);
    setDmsEdits(m_backLV, m_pt->back.faceL.hasV, m_pt->back.faceL.V);
    setDmsEdits(m_backRHR, m_pt->back.faceR.hasHR, m_pt->back.faceR.HR);
    setDmsEdits(m_backRV, m_pt->back.faceR.hasV, m_pt->back.faceR.V);
    if (m_fore)
    {
        setDmsEdits(m_foreLHR, m_fore->faceL.hasHR, m_fore->faceL.HR);
        setDmsEdits(m_foreLV, m_fore->faceL.hasV, m_fore->faceL.V);
        setDmsEdits(m_foreRHR, m_fore->faceR.hasHR, m_fore->faceR.HR);
        setDmsEdits(m_foreRV, m_fore->faceR.hasV, m_fore->faceR.V);
    }

    // 水平角类型: 左角/右角(仅中间测站适用)
    makeLabel(hwnd, L"水平角类型", 14, y + 8, 24);
    m_radioLeft = makeRadio(hwnd, L"左角", 150, y, 28, PID_RADIO_LEFT, true);
    m_radioRight = makeRadio(hwnd, L"右角", 270, y, 28, PID_RADIO_RIGHT, false);
    SendMessageW(m_radioLeft, BM_SETCHECK, m_pt->leftAngle ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radioRight, BM_SETCHECK, m_pt->leftAngle ? BST_UNCHECKED : BST_CHECKED, 0);
    y += 42;

    // 距离(前视, 各带勾选框)
    m_chkSD = makeCheckbox(hwnd, L"SD(m)", 14, y, 28, CID_SD);
    SendMessageW(m_chkSD, BM_SETCHECK, (m_fore && m_fore->hasSD) ? BST_CHECKED : BST_UNCHECKED, 0);
    m_editSD = makeEdit(hwnd, (m_fore && m_fore->hasSD) ? fmtDouble(m_fore->SD, 3) : L"",
                        116, y, 90, 30, 0, true);
    m_chkHD = makeCheckbox(hwnd, L"HD(m)", 218, y, 28, CID_HD);
    SendMessageW(m_chkHD, BM_SETCHECK, (m_fore && m_fore->hasHD) ? BST_CHECKED : BST_UNCHECKED, 0);
    m_editHD = makeEdit(hwnd, (m_fore && m_fore->hasHD) ? fmtDouble(m_fore->HD, 3) : L"",
                        322, y, 90, 30, 0, true);
    m_chkVD = makeCheckbox(hwnd, L"VD(m)", 424, y, 28, CID_VD);
    SendMessageW(m_chkVD, BM_SETCHECK, (m_fore && m_fore->hasVD) ? BST_CHECKED : BST_UNCHECKED, 0);
    m_editVD = makeEdit(hwnd, (m_fore && m_fore->hasVD) ? fmtDouble(m_fore->VD, 3) : L"",
                        528, y, 90, 30, 0, true);
    y += 42;

    // 直接水平角 β(可选, 仅中间测站适用, 带勾选框)
    m_chkBeta = makeCheckbox(hwnd, L"直接水平角β", 14, y, 28, CID_BETA);
    SendMessageW(m_chkBeta, BM_SETCHECK, m_pt->back.hasBeta ? BST_CHECKED : BST_UNCHECKED, 0);
    m_betaDms = makeDmsEdits(hwnd, 176, y);
    setDmsEdits(m_betaDms, m_pt->back.hasBeta, m_pt->back.beta);
    y += 42;

    // 对向(往返)三角高程: 返测高差 VD(本测站 → 后视目标方向, 即后视测段的返测值);
    // 有值时与后视测段往测高差做往返较差检核, 高程平差取往返均值
    m_chkBackVD = makeCheckbox(hwnd, L"对向返测VD(m)", 14, y, 28, CID_BACKVD);
    SendMessageW(m_chkBackVD, BM_SETCHECK, m_pt->back.hasVD ? BST_CHECKED : BST_UNCHECKED, 0);
    m_editBackVD = makeEdit(hwnd, m_pt->back.hasVD ? fmtDouble(m_pt->back.VD, 3) : L"",
                            250, y, 130, 30, PID_BACKVD, true);
    y += 42;

    // 提示(2 行, 固定宽度防出窗)
    makeLabelFixed(hwnd, L"勾选=有数据; 度/分/秒分栏输入, 负号在度栏, 输满自动跳下一栏。",
                   14, y + 2, W - 28, 22);
    makeLabelFixed(hwnd, L"盘右HR与盘左约差180°; 方向键跨栏移光标, 回车向前删除。",
                   14, y + 24, W - 28, 22);

    // 确定/取消按钮
    placeOkCancel(hwnd, W, y + 66, 36);

    updateEnable();
    updateAzResult();
    if (m_focusFore && m_fore)
        SetFocus(m_foreLHR.deg);
    else
        SetFocus(m_editName);
}

bool StationDialog::isKnownChecked() const
{
    return SendMessageW(m_radioKnown, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

bool StationDialog::isChecked(HWND chk) const
{
    return chk && SendMessageW(chk, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void StationDialog::onTypeChanged()
{
    // 切到"已知点"时自动勾选[坐标]; 切到"待定点"时取消勾选
    // 注意: 必须先启用复选框再设置勾选状态, 否则对禁用控件设置无效
    if (!m_chkCoords) return;
    bool known = isKnownChecked();
    EnableWindow(m_chkCoords, known);
    SendMessageW(m_chkCoords, BM_SETCHECK, known ? BST_CHECKED : BST_UNCHECKED, 0);
}

void StationDialog::onNameChanged()
{
    // 点名变化: 在已知点库中精确检索, 命中则自动填坐标/高程
    if (!m_nameHint) return;
    std::wstring name = editText(m_editName);
    KnownPoint kp;
    if (name.empty() || !KnownPointLib::find(name, kp))
    {
        m_autoActive = false;
        SetWindowTextW(m_nameHint, L"");
        return;
    }
    // 用户未手改坐标(或仍等于上次自动填入值)→ 填入; 手改过则不覆盖
    std::wstring xs = editText(m_editX), ys = editText(m_editY), hs = editText(m_editH);
    double xv = 0.0, yv = 0.0, hv = 0.0;
    bool stillAuto = m_autoActive && m_autoName == name &&
                     parseDouble(xs, xv) && parseDouble(ys, yv) && parseDouble(hs, hv) &&
                     xv == m_autoX && yv == m_autoY && hv == m_autoH;
    if (!m_userTouchedCoords || stillAuto)
    {
        // 命中已知点: 自动切到已知点并勾选坐标, 填入库中数值
        if (!isKnownChecked())
            SendMessageW(m_radioKnown, BM_CLICK, 0, 0);   // 触发联动勾选[坐标]
        else if (m_chkCoords && !isChecked(m_chkCoords))
            SendMessageW(m_chkCoords, BM_CLICK, 0, 0);
        m_fillingCoords = true;
        SetWindowTextW(m_editX, fmtDouble(kp.x, 3).c_str());
        SetWindowTextW(m_editY, fmtDouble(kp.y, 3).c_str());
        SetWindowTextW(m_editH, fmtDouble(kp.h, 3).c_str());
        m_fillingCoords = false;
        m_autoName = name;
        m_autoX = kp.x;
        m_autoY = kp.y;
        m_autoH = kp.h;
        m_autoActive = true;
        SetWindowTextW(m_nameHint, (L"✓ 已从已知点库填入坐标: " + kp.name).c_str());
    }
    else
    {
        m_autoActive = false;
        SetWindowTextW(m_nameHint, L"⚠ 已知点库中有此点, 手改坐标未覆盖");
    }
}

void StationDialog::updateEnable()
{
    bool known = isKnownChecked();
    bool coordsOn = known && isChecked(m_chkCoords);
    EnableWindow(m_chkCoords, known);
    EnableWindow(m_editX, coordsOn);
    EnableWindow(m_editY, coordsOn);
    EnableWindow(m_editH, coordsOn);
    EnableWindow(m_btnSwapXY, coordsOn);

    bool azApply = (m_index == 0 || (m_index == m_total - 1 && !m_isClosed));
    bool calcMode = false;
    if (m_index == 0 && m_radioAzCalc)
        calcMode = (SendMessageW(m_radioAzCalc, BM_GETCHECK, 0, 0) == BST_CHECKED);
    else if (m_index == m_total - 1 && !m_isClosed && m_radioEndCalc)
        calcMode = (SendMessageW(m_radioEndCalc, BM_GETCHECK, 0, 0) == BST_CHECKED);
    EnableWindow(m_azDms.deg, known && azApply && !calcMode);
    EnableWindow(m_azDms.min, known && azApply && !calcMode);
    EnableWindow(m_azDms.sec, known && azApply && !calcMode);
    if (m_index == 0)
    {
        EnableWindow(m_editAzRefX, known && calcMode);
        EnableWindow(m_editAzRefY, known && calcMode);
        EnableWindow(m_btnSwapRef, known && calcMode);
    }
    else if (m_index == m_total - 1 && !m_isClosed)
    {
        EnableWindow(m_editEndRefX, known && calcMode);
        EnableWindow(m_editEndRefY, known && calcMode);
        EnableWindow(m_btnSwapEndRef, known && calcMode);
    }

    // 盘位观测(勾选框决定字段可用性)
    bool backApply = (m_index >= 1) || m_isClosed;   // 闭合导线首站也有后视(闭合边方向)
    bool foreApply = (m_fore != nullptr);
    bool onBL = backApply && isChecked(m_chkBackL);
    bool onFL = foreApply && isChecked(m_chkForeL);
    bool onFR = foreApply && isChecked(m_chkForeR);
    bool onBR = backApply && isChecked(m_chkBackR);
    EnableWindow(m_chkBackL, backApply);
    EnableWindow(m_chkForeL, foreApply);
    EnableWindow(m_chkForeR, foreApply);
    EnableWindow(m_chkBackR, backApply);
    EnableWindow(m_backLHR.deg, onBL); EnableWindow(m_backLHR.min, onBL); EnableWindow(m_backLHR.sec, onBL);
    EnableWindow(m_backLV.deg, onBL);  EnableWindow(m_backLV.min, onBL);  EnableWindow(m_backLV.sec, onBL);
    EnableWindow(m_foreLHR.deg, onFL); EnableWindow(m_foreLHR.min, onFL); EnableWindow(m_foreLHR.sec, onFL);
    EnableWindow(m_foreLV.deg, onFL);  EnableWindow(m_foreLV.min, onFL);  EnableWindow(m_foreLV.sec, onFL);
    EnableWindow(m_foreRHR.deg, onFR); EnableWindow(m_foreRHR.min, onFR); EnableWindow(m_foreRHR.sec, onFR);
    EnableWindow(m_foreRV.deg, onFR);  EnableWindow(m_foreRV.min, onFR);  EnableWindow(m_foreRV.sec, onFR);
    EnableWindow(m_backRHR.deg, onBR); EnableWindow(m_backRHR.min, onBR); EnableWindow(m_backRHR.sec, onBR);
    EnableWindow(m_backRV.deg, onBR);  EnableWindow(m_backRV.min, onBR);  EnableWindow(m_backRV.sec, onBR);

    // 对向(往返)返测高差 VD
    EnableWindow(m_chkBackVD, backApply);
    EnableWindow(m_editBackVD, backApply && isChecked(m_chkBackVD));

    // 左角/右角(中间测站适用; 闭合导线末测站也适用)
    bool mid = (m_index >= 1 && m_index <= m_total - 2) ||
               (m_isClosed && m_index == m_total - 1);
    EnableWindow(m_radioLeft, mid);
    EnableWindow(m_radioRight, mid);

    // 距离(勾选框决定字段可用性)
    EnableWindow(m_chkSD, foreApply);
    EnableWindow(m_chkHD, foreApply);
    EnableWindow(m_chkVD, foreApply);
    EnableWindow(m_editSD, foreApply && isChecked(m_chkSD));
    EnableWindow(m_editHD, foreApply && isChecked(m_chkHD));
    EnableWindow(m_editVD, foreApply && isChecked(m_chkVD));

    // 直接 β
    EnableWindow(m_chkBeta, mid);
    bool onBeta = mid && isChecked(m_chkBeta);
    EnableWindow(m_betaDms.deg, onBeta);
    EnableWindow(m_betaDms.min, onBeta);
    EnableWindow(m_betaDms.sec, onBeta);
}

void StationDialog::updateAzSource()
{
    // 首点: 切到"坐标反算"时, 若前视目标(第二点)为已知点且未填, 自动预填其坐标(起始边终点)
    if (m_index == 0 && m_radioAzCalc)
    {
        bool calc = SendMessageW(m_radioAzCalc, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (calc && m_forePt && m_forePt->known &&
            editText(m_editAzRefX).empty() && editText(m_editAzRefY).empty())
        {
            SetWindowTextW(m_editAzRefX, fmtDouble(m_forePt->x, 3).c_str());
            SetWindowTextW(m_editAzRefY, fmtDouble(m_forePt->y, 3).c_str());
        }
        return;
    }
    // 末点: 切到"坐标反算"时, 若后视目标(倒数第二点)为已知点且未填, 自动预填其坐标(终边起点)
    if (m_index == m_total - 1 && m_radioEndCalc)
    {
        bool calc = SendMessageW(m_radioEndCalc, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (calc && m_backPt && m_backPt->known &&
            editText(m_editEndRefX).empty() && editText(m_editEndRefY).empty())
        {
            SetWindowTextW(m_editEndRefX, fmtDouble(m_backPt->x, 3).c_str());
            SetWindowTextW(m_editEndRefY, fmtDouble(m_backPt->y, 3).c_str());
        }
    }
}

void StationDialog::updateAzResult()
{
    // 首点"坐标反算": α起 = atan2(X2-X1, Y2-Y1), (X1,Y1)=起点(本点), (X2,Y2)=起始边终点
    if (m_index == 0 && m_staticAzResult && m_radioAzCalc)
    {
        bool calc = SendMessageW(m_radioAzCalc, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (!calc)
        {
            SetWindowTextW(m_staticAzResult, L"");
            return;
        }
        double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
        if (parseDouble(editText(m_editX), x1) && parseDouble(editText(m_editY), y1) &&
            parseDouble(editText(m_editAzRefX), x2) && parseDouble(editText(m_editAzRefY), y2))
        {
            // α起 = atan2(X2-X1, Y2-Y1), 归算到 [0°,360°)
            Angle az(std::atan2(x2 - x1, y2 - y1) * 180.0 / kPi);
            SetWindowTextW(m_staticAzResult, (L"反算 α起 = " + az.normalized().toDms()).c_str());
        }
        else
        {
            SetWindowTextW(m_staticAzResult, L"反算 α起 = —(请输入两点坐标)");
        }
        return;
    }
    // 末点"坐标反算": α终 = atan2(X末-X起, Y末-Y起), (X末,Y末)=末点(本点), (X起,Y起)=终边起点
    if (m_index == m_total - 1 && m_staticEndAzResult && m_radioEndCalc)
    {
        bool calc = SendMessageW(m_radioEndCalc, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (!calc)
        {
            SetWindowTextW(m_staticEndAzResult, L"");
            return;
        }
        double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
        if (parseDouble(editText(m_editEndRefX), x1) && parseDouble(editText(m_editEndRefY), y1) &&
            parseDouble(editText(m_editX), x2) && parseDouble(editText(m_editY), y2))
        {
            // α终 = atan2(X末-X起, Y末-Y起), 归算到 [0°,360°)
            Angle az(std::atan2(x2 - x1, y2 - y1) * 180.0 / kPi);
            SetWindowTextW(m_staticEndAzResult, (L"反算 α终 = " + az.normalized().toDms()).c_str());
        }
        else
        {
            SetWindowTextW(m_staticEndAzResult, L"反算 α终 = —(请输入两点坐标)");
        }
    }
}

void StationDialog::onCommand(WPARAM wp)
{
    switch (LOWORD(wp))
    {
    case ID_SWAPXY:
    {
        // 坐标 X/Y 输入框内容一键对调
        std::wstring xs = editText(m_editX);
        std::wstring ys = editText(m_editY);
        SetWindowTextW(m_editX, ys.c_str());
        SetWindowTextW(m_editY, xs.c_str());
        updateAzResult();   // 反算依赖坐标, 同步刷新
        break;
    }
    case ID_SWAPXYREF:
    {
        // 反算终点坐标 X/Y 一键对调
        std::wstring xs = editText(m_editAzRefX);
        std::wstring ys = editText(m_editAzRefY);
        SetWindowTextW(m_editAzRefX, ys.c_str());
        SetWindowTextW(m_editAzRefY, xs.c_str());
        updateAzResult();
        break;
    }
    case ID_SWAPENDREF:
    {
        // 反算起点坐标 X/Y 一键对调
        std::wstring xs = editText(m_editEndRefX);
        std::wstring ys = editText(m_editEndRefY);
        SetWindowTextW(m_editEndRefX, ys.c_str());
        SetWindowTextW(m_editEndRefY, xs.c_str());
        updateAzResult();
        break;
    }
    case IDOK:
    {
        std::wstring err;
        if (collect(err))
            closeWith(true);
        else
            MessageBoxW(m_hwnd, err.c_str(), L"输入有误", MB_OK | MB_ICONWARNING);
        break;
    }
    case IDCANCEL:
        closeWith(false);
        break;
    }
}

bool StationDialog::collect(std::wstring& err)
{
    // 点名
    std::wstring name = editText(m_editName);
    if (name.empty())
    {
        err = L"请输入点名";
        return false;
    }
    bool known = isKnownChecked();
    bool azApply = (m_index == 0 || (m_index == m_total - 1 && !m_isClosed));
    bool backApply = (m_index >= 1) || m_isClosed;
    bool foreApply = (m_fore != nullptr);
    bool mid = (m_index >= 1 && m_index <= m_total - 2) ||
               (m_isClosed && m_index == m_total - 1);   // 闭合导线末测站也有水平角

    // 坐标/高程(勾选坐标才有数据)
    double x = 0.0, y = 0.0, h = 0.0;
    if (known)
    {
        if (!isChecked(m_chkCoords))
        {
            err = L"已知点请勾选[坐标]并输入 X、Y、H";
            return false;
        }
        if (!parseDouble(editText(m_editX), x)) { err = L"坐标 X 必须为数值"; return false; }
        if (!parseDouble(editText(m_editY), y)) { err = L"坐标 Y 必须为数值"; return false; }
        if (!parseDouble(editText(m_editH), h)) { err = L"高程 H 必须为数值"; return false; }
    }

    // 起始/终边方位角
    Angle azA;
    bool hasAz = false;
    bool calcMode = false;
    double azRx = 0.0, azRy = 0.0;
    if (known && azApply)
    {
        if (m_index == 0 && m_radioAzCalc &&
            SendMessageW(m_radioAzCalc, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            // 按起点坐标与起始边终点坐标反算: α起 = atan2(X2-X1, Y2-Y1)
            calcMode = true;
            if (!parseDouble(editText(m_editAzRefX), azRx))
            {
                err = L"请输入起始边终点坐标 X";
                return false;
            }
            if (!parseDouble(editText(m_editAzRefY), azRy))
            {
                err = L"请输入起始边终点坐标 Y";
                return false;
            }
            azA = Angle(std::atan2(azRx - x, azRy - y) * 180.0 / kPi).normalized();
            hasAz = true;
        }
        else if (m_index == m_total - 1 && m_radioEndCalc &&
                 SendMessageW(m_radioEndCalc, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            // 按末点坐标与终边起点坐标反算: α终 = atan2(X末-X起, Y末-Y起)
            calcMode = true;
            if (!parseDouble(editText(m_editEndRefX), azRx))
            {
                err = L"请输入终边起点坐标 X";
                return false;
            }
            if (!parseDouble(editText(m_editEndRefY), azRy))
            {
                err = L"请输入终边起点坐标 Y";
                return false;
            }
            azA = Angle(std::atan2(x - azRx, y - azRy) * 180.0 / kPi).normalized();
            hasAz = true;
        }
        else
        {
            if (!readDmsEdits(m_azDms, hasAz, azA, err, (m_index == 0) ? L"起始边方位角" : L"终边方位角"))
                return false;
            if (!hasAz)
            {
                err = (m_index == 0) ? L"请输入起始边方位角 α起(度/分/秒)" : L"请输入终边方位角 α终(度/分/秒)";
                return false;
            }
        }
    }

    // ABBA 四项盘位观测(勾选框决定是否有数据)
    bool hasBLHR = false, hasBLV = false, hasFLHR = false, hasFLV = false;
    bool hasFRHR = false, hasFRV = false, hasBRHR = false, hasBRV = false;
    Angle blHR, blV, flHR, flV, frHR, frV, brHR, brV;
    if (backApply && isChecked(m_chkBackL))
    {
        if (!readDmsEdits(m_backLHR, hasBLHR, blHR, err, L"①后视盘左HR")) return false;
        if (!readDmsEdits(m_backLV, hasBLV, blV, err, L"①后视盘左V")) return false;
    }
    if (foreApply && isChecked(m_chkForeL))
    {
        if (!readDmsEdits(m_foreLHR, hasFLHR, flHR, err, L"②前视盘左HR")) return false;
        if (!readDmsEdits(m_foreLV, hasFLV, flV, err, L"②前视盘左V")) return false;
    }
    if (foreApply && isChecked(m_chkForeR))
    {
        if (!readDmsEdits(m_foreRHR, hasFRHR, frHR, err, L"③前视盘右HR")) return false;
        if (!readDmsEdits(m_foreRV, hasFRV, frV, err, L"③前视盘右V")) return false;
    }
    if (backApply && isChecked(m_chkBackR))
    {
        if (!readDmsEdits(m_backRHR, hasBRHR, brHR, err, L"④后视盘右HR")) return false;
        if (!readDmsEdits(m_backRV, hasBRV, brV, err, L"④后视盘右V")) return false;
    }
    // 对向(往返)返测高差 VD(后视方向; 与后视测段往测高差做往返较差检核)
    bool hasBackVD = false;
    double backVD = 0.0;
    if (backApply && isChecked(m_chkBackVD))
    {
        if (!parseDouble(editText(m_editBackVD), backVD))
        {
            err = L"对向返测高差 VD 必须为数值";
            return false;
        }
        hasBackVD = true;
    }

    // 距离(勾选框决定是否有数据; 缺失时平差前完整性检查会给出明确提示)
    double sd = 0.0, hd = 0.0, vd = 0.0;
    bool hasSD = false, hasHD = false, hasVD = false;
    if (foreApply)
    {
        if (isChecked(m_chkSD) && !editText(m_editSD).empty())
        {
            if (!parseDouble(editText(m_editSD), sd)) { err = L"斜距 SD 必须为数值"; return false; }
            hasSD = true;
        }
        if (isChecked(m_chkHD) && !editText(m_editHD).empty())
        {
            if (!parseDouble(editText(m_editHD), hd)) { err = L"平距 HD 必须为数值"; return false; }
            hasHD = true;
        }
        if (isChecked(m_chkVD) && !editText(m_editVD).empty())
        {
            if (!parseDouble(editText(m_editVD), vd)) { err = L"高差 VD 必须为数值"; return false; }
            hasVD = true;
        }
    }

    // 直接水平角 β(勾选才有数据)
    bool hasBeta = false;
    Angle betaA;
    if (mid && isChecked(m_chkBeta))
    {
        if (!readDmsEdits(m_betaDms, hasBeta, betaA, err, L"直接水平角β")) return false;
    }

    // ---- 写入测站导线点(属性 + 后视) ----
    m_pt->name = name;
    m_pt->known = known;
    m_pt->x = known ? x : 0.0;
    m_pt->y = known ? y : 0.0;
    m_pt->h = known ? h : 0.0;
    m_pt->hasStartAz = false;
    m_pt->hasEndAz = false;
    m_pt->hasAzRef = false;
    m_pt->hasEndAzRef = false;
    if (known && azApply)
    {
        if (m_index == 0)
        {
            m_pt->hasStartAz = true;
            m_pt->startAz = azA;
            m_pt->hasAzRef = calcMode;
            if (calcMode)
            {
                m_pt->azRefX = azRx;
                m_pt->azRefY = azRy;
            }
        }
        else
        {
            m_pt->hasEndAz = true;
            m_pt->endAz = azA;
            m_pt->hasEndAzRef = calcMode;
            if (calcMode)
            {
                m_pt->endAzRefX = azRx;
                m_pt->endAzRefY = azRy;
            }
        }
    }
    m_pt->back = BackObs();
    if (backApply)
    {
        m_pt->back.faceL.hasHR = hasBLHR;
        if (hasBLHR) m_pt->back.faceL.HR = blHR;
        m_pt->back.faceL.hasV = hasBLV;
        if (hasBLV) m_pt->back.faceL.V = blV;
        m_pt->back.faceR.hasHR = hasBRHR;
        if (hasBRHR) m_pt->back.faceR.HR = brHR;
        m_pt->back.faceR.hasV = hasBRV;
        if (hasBRV) m_pt->back.faceR.V = brV;
        // 对向(往返)返测高差 VD(后视方向)
        m_pt->back.hasVD = hasBackVD;
        if (hasBackVD) m_pt->back.VD = backVD;
    }
    m_pt->back.hasBeta = hasBeta && mid;
    if (m_pt->back.hasBeta) m_pt->back.beta = betaA;
    // 水平角类型: 左角/右角
    if (mid && m_radioRight)
        m_pt->leftAngle = (SendMessageW(m_radioRight, BM_GETCHECK, 0, 0) != BST_CHECKED);

    // ---- 写入测站前视观测(测段) ----
    if (m_fore)
    {
        *m_fore = Observation();
        m_fore->faceL.hasHR = hasFLHR; if (hasFLHR) m_fore->faceL.HR = flHR;
        m_fore->faceL.hasV = hasFLV;   if (hasFLV)   m_fore->faceL.V = flV;
        m_fore->faceR.hasHR = hasFRHR; if (hasFRHR) m_fore->faceR.HR = frHR;
        m_fore->faceR.hasV = hasFRV;   if (hasFRV)   m_fore->faceR.V = frV;
        m_fore->hasSD = hasSD; if (hasSD) m_fore->SD = sd;
        m_fore->hasHD = hasHD; if (hasHD) m_fore->HD = hd;
        m_fore->hasVD = hasVD; if (hasVD) m_fore->VD = vd;
    }

    // 首/末点非已知点时给出提示(不阻止)
    if (!known && azApply)
        MessageBoxW(m_hwnd, L"提示: 首、末点建议设为已知点, 否则无法进行平差计算。",
                    L"提示", MB_OK | MB_ICONINFORMATION);
    return true;
}

void StationDialog::closeWith(bool ok)
{
    m_ok = ok;
    PostMessageW(m_hwnd, WM_FORM_DONE, 0, 0);
}

bool StationDialog::showModal(HWND owner, TraversePoint& pt, Observation* fore,
                              const TraversePoint* forePt, const TraversePoint* backPt,
                              int index, int totalN,
                              const std::wstring& backTarget, const std::wstring& foreTarget,
                              bool focusFore, bool isClosed)
{
    if (!s_registered)
    {
        if (!registerFormClass(L"TraversePointDlg", StationDialog::wndProc)) return false;
        s_registered = true;
    }
    m_pt = &pt;
    m_fore = fore;
    m_forePt = forePt;
    m_backPt = backPt;
    m_index = index;
    m_total = totalN;
    m_backTarget = backTarget;
    m_foreTarget = foreTarget;
    m_focusFore = focusFore;
    m_isClosed = isClosed;
    m_ok = false;

    std::wstring title = L"测站观测(ABBA) (" + pt.name + L")";
    if (!backTarget.empty()) title += L"  后视: " + backTarget;
    if (!foreTarget.empty()) title += L"  前视: " + foreTarget;
    if (isClosed && index == totalN - 1) title += L"(闭合边→" + foreTarget + L")";

    const int W = 800;
    // 首点与末点比中间点多"方位角来源+反算坐标+结果"三行(闭合导线末点无终边方位角);
    // 另含一行"对向返测高差 VD"
    const int H = (((index == 0) || (index == totalN - 1 && !isClosed)) ? 760 : 634) + 42;
    m_hwnd = CreateWindowExW(0, L"TraversePointDlg", title.c_str(), kFormStyle,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    centerOn(m_hwnd, owner, W, H);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

    modalLoop(m_hwnd);

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return m_ok;
}

// =====================================================================
// 新建导线对话框 NewTraverseDialog
// =====================================================================
bool NewTraverseDialog::showModal(HWND owner, int& nOut, int& typeOut)
{
    for (;;)
    {
        std::vector<FormField> fields;
        fields.push_back({ L"导线点个数", L"6", 0 });
        FormField tf;
        tf.label = L"导线类型";
        tf.kind = 3;
        tf.choices = { L"附合导线 (首末已知 + 起终方位角)", L"闭合导线 (起点已知, 末测段闭合回起点)",
                       L"导线网 (起终已知, 方位角可选)" };
        fields.push_back(tf);
        std::vector<std::wstring> vals;
        InputForm form;
        if (!form.showModal(owner, L"新建导线",
                            L"附合导线: 首末点为已知点, 分别输入起/终边方位角。\n"
                            L"闭合导线: 首点已知并输入起始方位角, 末测段闭合回起点。\n"
                            L"导线网: 起终为已知点, 方位角可不输, 以最小二乘整体平差。",
                            fields, vals))
            return false;
        long long n = 0;
        if (!parseInt(vals[0], n) || n < 3 || n > 200)
        {
            MessageBoxW(owner, L"导线点个数必须为 3~200 之间的整数。", L"输入有误",
                        MB_OK | MB_ICONWARNING);
            continue;
        }
        nOut = (int)n;
        typeOut = (vals.size() > 1) ? (int)wcstol(vals[1].c_str(), nullptr, 10) : 0;
        return true;
    }
}

// =====================================================================
// 已知点库管理对话框 KnownPointDialog
// =====================================================================
bool KnownPointDialog::s_registered = false;

LRESULT CALLBACK KnownPointDialog::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    KnownPointDialog* d = (KnownPointDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        d = (KnownPointDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (d) d->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (d)
        {
            if (LOWORD(wp) == KID_ADD) d->onAdd();
            else if (LOWORD(wp) == KID_DEL) d->onDelete();
            else if (LOWORD(wp) == KID_CLOSE) PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
            else if (HIWORD(wp) == LBN_DBLCLK && LOWORD(wp) == KID_LIST) d->loadSelected();
        }
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, false);
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void KnownPointDialog::onCreate(HWND hwnd)
{
    makeLabel(hwnd, L"已存已知点(双击载入编辑框)", 14, 10, 24);
    m_list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY,
                             14, 36, 320, 300, hwnd, (HMENU)(INT_PTR)KID_LIST,
                             GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_list, WM_SETFONT, (WPARAM)formFont(), TRUE);
    makeLabel(hwnd, L"点名", 354, 40, 24);
    m_editName = makeEdit(hwnd, L"", 354, 62, 250, 30, KID_NAME, true);
    makeLabel(hwnd, L"X(m)", 354, 100, 24);
    m_editX = makeEdit(hwnd, L"", 354, 122, 250, 30, KID_X, true);
    makeLabel(hwnd, L"Y(m)", 354, 160, 24);
    m_editY = makeEdit(hwnd, L"", 354, 182, 250, 30, KID_Y, true);
    makeLabel(hwnd, L"H(m)", 354, 220, 24);
    m_editH = makeEdit(hwnd, L"", 354, 242, 250, 30, KID_H, true);
    makeLabel(hwnd, L"备注", 354, 280, 24);
    m_editNote = makeEdit(hwnd, L"", 354, 302, 250, 30, KID_NOTE, true);
    makeButton(hwnd, L"添加/更新", 354, 346, 30, KID_ADD, false);
    makeButton(hwnd, L"删除选中", 470, 346, 30, KID_DEL, false);
    makeButton(hwnd, L"关闭", 586, 346, 30, KID_CLOSE, false);
    refresh();
}

void KnownPointDialog::refresh()
{
    if (!m_list) return;
    SendMessageW(m_list, LB_RESETCONTENT, 0, 0);
    m_cache = KnownPointLib::all();
    for (const KnownPoint& p : m_cache)
    {
        std::wstring s = p.name + L"   X=" + fmtDouble(p.x, 3) + L"  Y=" + fmtDouble(p.y, 3) +
                         L"  H=" + fmtDouble(p.h, 3);
        SendMessageW(m_list, LB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
}

void KnownPointDialog::loadSelected()
{
    LRESULT i = SendMessageW(m_list, LB_GETCURSEL, 0, 0);
    if (i < 0 || (size_t)i >= m_cache.size()) return;
    const KnownPoint& p = m_cache[(size_t)i];
    SetWindowTextW(m_editName, p.name.c_str());
    SetWindowTextW(m_editX, fmtDouble(p.x, 3).c_str());
    SetWindowTextW(m_editY, fmtDouble(p.y, 3).c_str());
    SetWindowTextW(m_editH, fmtDouble(p.h, 3).c_str());
    SetWindowTextW(m_editNote, p.note.c_str());
}

void KnownPointDialog::onAdd()
{
    KnownPoint p;
    p.name = editText(m_editName);
    p.note = editText(m_editNote);
    std::wstring xs = editText(m_editX), ys = editText(m_editY), hs = editText(m_editH);
    if (p.name.empty())
    {
        MessageBoxW(m_hwnd, L"请输入点名。", L"已知点库", MB_OK | MB_ICONWARNING);
        return;
    }
    if (!parseDouble(xs, p.x) || !parseDouble(ys, p.y) || !parseDouble(hs, p.h))
    {
        MessageBoxW(m_hwnd, L"X/Y/H 必须为数值。", L"已知点库", MB_OK | MB_ICONWARNING);
        return;
    }
    std::wstring err;
    if (!KnownPointLib::upsert(p, err))
    {
        MessageBoxW(m_hwnd, err.c_str(), L"已知点库", MB_OK | MB_ICONERROR);
        return;
    }
    refresh();
    for (size_t i = 0; i < m_cache.size(); i++)
    {
        if (m_cache[i].name == p.name)
        {
            SendMessageW(m_list, LB_SETCURSEL, (WPARAM)i, 0);
            break;
        }
    }
}

void KnownPointDialog::onDelete()
{
    LRESULT i = SendMessageW(m_list, LB_GETCURSEL, 0, 0);
    if (i < 0 || (size_t)i >= m_cache.size()) return;
    if (MessageBoxW(m_hwnd, (L"确定删除已知点[" + m_cache[(size_t)i].name + L"]吗?").c_str(),
                    L"已知点库", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    KnownPointLib::remove(m_cache[(size_t)i].name);
    refresh();
}

bool KnownPointDialog::showModal(HWND owner)
{
    if (!s_registered)
    {
        if (!registerFormClass(L"TraverseKnownDlg", KnownPointDialog::wndProc)) return false;
        s_registered = true;
    }
    const int W = 680, H = 410;
    m_hwnd = CreateWindowExW(0, L"TraverseKnownDlg", L"已知点库管理", kFormStyle,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    centerOn(m_hwnd, owner, W, H);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

    modalLoop(m_hwnd);

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return true;
}

// =====================================================================
// 日志查看对话框 LogViewer
// =====================================================================
bool LogViewer::s_registered = false;

LRESULT CALLBACK LogViewer::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LogViewer* v = (LogViewer*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        // 必须调用 DefWindowProc 完成标题设置, 否则窗口标题为空
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        v = (LogViewer*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (v)
        {
            v->m_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", v->m_text.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                                        ES_MULTILINE | ES_READONLY,
                                        12, 12, 10, 10, hwnd, nullptr,
                                        GetModuleHandleW(nullptr), nullptr);
            SendMessageW(v->m_edit, WM_SETFONT, (WPARAM)formFont(), TRUE);
            v->m_close = makeButton(hwnd, L"关闭", 0, 0, 36, IDCANCEL, true);
            v->onSize();
        }
        return 0;
    case WM_SIZE:
        if (v) v->onSize();
        return 0;
    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = 520;
        mmi->ptMinTrackSize.y = 400;
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);   // 白底(Win11 对话框风格)
        return 0;
    case WM_ERASEBKGND:
        return 1;                  // 由 WM_PAINT 统一绘制, 避免闪烁
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, true);   // 关闭按钮为主按钮样式
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        // 点击标题栏 X 按钮 / Alt+F4: 直接结束模态循环
        PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void LogViewer::onSize()
{
    if (!m_hwnd || !m_edit) return;
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;
    MoveWindow(m_edit, 12, 12, W - 24, H - 66, TRUE);
    int bw = measureText(L"关闭") + 36;
    MoveWindow(m_close, W - bw - 16, H - 46, bw, 36, TRUE);
}

bool LogViewer::showModal(HWND owner, const std::wstring& title, const std::wstring& text)
{
    if (!s_registered)
    {
        if (!registerFormClass(L"TraverseLogViewer", LogViewer::wndProc)) return false;
        s_registered = true;
    }
    m_text = text;
    const int W = 940, H = 640;
    m_hwnd = CreateWindowExW(0, L"TraverseLogViewer", title.c_str(),
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME |
                             WS_MAXIMIZEBOX | WS_VISIBLE,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    centerOn(m_hwnd, owner, W, H);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

    modalLoop(m_hwnd);

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return true;
}

// =====================================================================
// 内置终端对话框 TerminalDialog
// =====================================================================
bool TerminalDialog::s_registered = false;

namespace
{
    constexpr int TID_OUT = 5401;   // 输出区
    constexpr int TID_IN = 5402;    // 输入行
    constexpr int TID_CLS = 5403;   // 清屏
}

LRESULT CALLBACK TerminalDialog::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    TerminalDialog* d = (TerminalDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CREATE:
        d = (TerminalDialog*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (d) d->onCreate(hwnd);
        return 0;
    case WM_COMMAND:
        if (d)
        {
            if (LOWORD(wp) == IDOK) d->runLine();          // 输入行回车 / 运行按钮
            else if (LOWORD(wp) == TID_CLS)
            {
                SetWindowTextW(d->m_out, L"");
            }
            else if (LOWORD(wp) == IDCANCEL) PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        }
        return 0;
    case WM_PAINT:
        paintFormBackdrop(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        drawThemedButton(hwnd, (LPDRAWITEMSTRUCT)lp, LOWORD(wp) == IDOK);
        return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
        return onFormCtlColor(msg, wp, lp);
    case WM_CLOSE:
        PostMessageW(hwnd, WM_FORM_DONE, 0, 0);
        return 0;
    case WM_FORM_DONE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void TerminalDialog::onCreate(HWND hwnd)
{
    const int W = 860;
    makeLabelFixed(hwnd, L"自定义指令与 Python 自动化(输入 help 查看指令; 回车执行)", 14, 8, W - 28, 22);
    m_out = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                            ES_MULTILINE | ES_READONLY,
                            14, 34, W - 28, 396, hwnd, (HMENU)(INT_PTR)TID_OUT,
                            GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_out, WM_SETFONT, (WPARAM)formFont(), TRUE);
    m_in = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                           14, 442, W - 28, 30, hwnd, (HMENU)(INT_PTR)TID_IN,
                           GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_in, WM_SETFONT, (WPARAM)formFont(), TRUE);
    makeButton(hwnd, L"运行(回车)", 14, 480, 30, IDOK, true);
    makeButton(hwnd, L"清屏", 150, 480, 30, TID_CLS, false);
    makeButton(hwnd, L"关闭", 286, 480, 30, IDCANCEL, false);
    SetFocus(m_in);
    append(L"EP4MP 内置终端已就绪。输入 help 查看可用指令。\r\n");
}

void TerminalDialog::append(const std::wstring& text)
{
    SetWindowTextW(m_out, (editText(m_out) + text).c_str());
    int len = GetWindowTextLengthW(m_out);
    SendMessageW(m_out, EM_SETSEL, len, len);
    SendMessageW(m_out, EM_SCROLLCARET, 0, 0);
}

void TerminalDialog::runLine()
{
    if (!m_in || !m_out) return;
    std::wstring line = editText(m_in);
    SetWindowTextW(m_in, L"");
    SetFocus(m_in);
    if (line.empty()) return;
    append(L"> " + line + L"\r\n");
    std::wstring res = m_exec ? m_exec(line) : std::wstring(L"(无执行器)");
    if (!res.empty()) append(res + L"\r\n");
}

bool TerminalDialog::showModal(HWND owner, const std::wstring& title,
                               const std::function<std::wstring(const std::wstring&)>& exec)
{
    if (!s_registered)
    {
        if (!registerFormClass(L"TraverseTerminalDlg", TerminalDialog::wndProc)) return false;
        s_registered = true;
    }
    m_exec = exec;
    const int W = 860, H = 540;
    m_hwnd = CreateWindowExW(0, L"TraverseTerminalDlg", title.c_str(), kFormStyle,
                             0, 0, W, H, owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    applyWin11Corners(m_hwnd);
    centerOn(m_hwnd, owner, W, H);
    EnableWindow(owner, FALSE);
    ShowWindow(m_hwnd, SW_SHOW);

    modalLoop(m_hwnd);

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return true;
}
