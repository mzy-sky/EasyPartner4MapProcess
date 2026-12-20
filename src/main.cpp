// =====================================================================
// main.cpp —— 程序入口
// 默认启动图形界面; 命令行参数 --demo 进入演示模式(无界面验证)。
// 启动顺序: 解析参数 → --machinecode → 日志 → 防调试/完整性/授权门。
// =====================================================================
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <cwchar>
#include "app.h"
#include "demo.h"
#include "logger.h"
#include "util.h"
#include "station_diagram.h"
#include "license.h"

int wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow)
{
    // 高 DPI 显示
    SetProcessDPIAware();

    // ---- 解析命令行: --demo 演示模式, --projecttest 工程文件往返测试,
    //      --compute 输入.ecppfm [输出.txt] 无界面计算(供脚本自动化),
    //      --perfect 输入.ecppfm 输出.ecppfm 无界面迭代精算,
    //      --machinecode 输出本机机器码(machinecode.txt) ----
    bool demo = false;
    bool projectTest = false;
    bool machineCodeOut = false;
    std::wstring computeIn, computeOut;
    std::wstring perfectIn, perfectOut;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv)
        {
            for (int i = 1; i < argc; i++)
            {
                if (wcscmp(argv[i], L"--demo") == 0 ||
                    wcscmp(argv[i], L"-demo") == 0 ||
                    wcscmp(argv[i], L"/demo") == 0)
                    demo = true;
                if (wcscmp(argv[i], L"--projecttest") == 0)
                    projectTest = true;
                if (wcscmp(argv[i], L"--machinecode") == 0)
                    machineCodeOut = true;
                if (wcscmp(argv[i], L"--compute") == 0)
                {
                    if (i + 1 < argc) computeIn = argv[i + 1];
                    if (i + 2 < argc) computeOut = argv[i + 2];
                    i += 2;
                }
                if (wcscmp(argv[i], L"--perfect") == 0)
                {
                    if (i + 1 < argc) perfectIn = argv[i + 1];
                    if (i + 2 < argc) perfectOut = argv[i + 2];
                    i += 2;
                }
            }
            LocalFree(argv);
        }
    }
    if (machineCodeOut)
    {
        // 输出机器码(供密钥生成器使用; 无需授权)
        writeUtf8File(exeDir() + L"machinecode.txt", machineCode());
        return 0;
    }

    // ---- 初始化日志系统(优先写用户数据目录, 失败回退到程序目录) ----
    Logger log;
    std::wstring logPath = exeDir() + L"导线平差日志.txt";
    std::wstring ad = appDataDir();
    if (!ad.empty()) logPath = ad + L"导线平差日志.txt";
    if (!log.open(logPath) && !log.open(exeDir() + L"导线平差日志.txt"))
    {
        MessageBoxW(nullptr, L"无法创建日志文件(请检查目录是否可写)。", L"错误",
                    MB_OK | MB_ICONERROR);
        return 1;
    }
    log.info(L"========== EP4MP(附和导线近似平差) 启动 ==========");

    // ---- 防逆向: 反调试 + 自身完整性校验 ----
    if (debuggerDetected())
    {
        log.error(L"检测到调试环境, 程序退出");
        MessageBoxW(nullptr, L"检测到调试环境, 程序已退出。", L"EP4MP",
                    MB_OK | MB_ICONERROR);
        return 9;
    }
    if (!integrityOk())
    {
        log.error(L"程序文件完整性校验失败(可能被篡改)");
        MessageBoxW(nullptr, L"程序文件完整性校验失败(可能被篡改)。", L"EP4MP",
                    MB_OK | MB_ICONERROR);
        return 8;
    }

    // ---- 正版验证(授权门) ----
    if (!licenseGate(hInst))
    {
        log.info(L"正版验证未通过, 用户退出");
        return 0;
    }
    log.info(L"正版验证通过");

    if (demo) return runDemo();
    if (projectTest) return runProjectTest();
    if (!computeIn.empty()) return runHeadlessCompute(computeIn, computeOut);
    if (!perfectIn.empty())
    {
        if (perfectOut.empty())
        {
            perfectOut = perfectIn + L"_完美.ecppfm";
            const std::wstring ext = L".ecppfm";
            if (perfectIn.size() > ext.size() &&
                perfectIn.compare(perfectIn.size() - ext.size(), ext.size(), ext) == 0)
                perfectOut = perfectIn.substr(0, perfectIn.size() - ext.size()) + L"_完美.ecppfm";
        }
        return runHeadlessPerfect(perfectIn, perfectOut);
    }

    // ---- 注册窗口类与公共控件 ----
    if (!TraverseApp::registerClass(hInst) || !StationDiagram::registerClass(hInst))
    {
        log.error(L"窗口类注册失败");
        return 1;
    }
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES |
                                 ICC_TREEVIEW_CLASSES | ICC_TAB_CLASSES };
    InitCommonControlsEx(&icc);

    // ---- 创建主窗口并进入消息循环 ----
    TraverseApp app(&log);
    if (!app.create(hInst, nCmdShow))
    {
        log.error(L"主窗口创建失败");
        return 1;
    }
    int rc = app.run();
    log.info(L"程序退出, 返回码 " + fmtInt(rc));
    return rc;
}
