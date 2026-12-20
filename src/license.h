#pragma once
// =====================================================================
// license.h / license.cpp —— 授权与防逆向模块
//  - 机器码: 由 MachineGuid + C盘卷序列号 + 计算机名派生(16 位十六进制)
//  - 密钥:   SHA-256(内置密钥盐 + 机器码) → Base32 → "EP4MP-XXXXX-..." 格式
//  - 授权:   license.key 存放于用户数据目录(EP4MP), 启动时验证
//  - 防逆向: 反调试检测 + 自身 exe CRC32 完整性校验(防补丁篡改)
//           内置密钥盐经 XOR 混淆存储, 关键字符串运行时解码
// =====================================================================
#include <string>
#include <windows.h>

// 机器码(16 位十六进制, 形如 XXXX-XXXX-XXXX-XXXX)
std::wstring machineCode();

// 由机器码生成授权密钥
std::wstring makeKey(const std::wstring& mc);

// 校验授权密钥是否与机器码匹配(忽略大小写/分隔符/前缀)
bool verifyKey(const std::wstring& mc, const std::wstring& key);

// 许可证存取与本地验证
bool loadLicense(std::wstring& key);
bool saveLicense(const std::wstring& key);
bool validateLocalLicense();

// ---- 防逆向 ----
// 检测调试器(IsDebuggerPresent / Remote / NtQueryInformationProcess)
bool debuggerDetected();

// 自身 exe 完整性校验(编译后由 tools\patch_crc.ps1 写入真实 CRC)
bool integrityOk();

// 启动授权门: 返回 true 继续运行, false 退出
// 发布版(EP4MP_RELEASE)严格验证; 开发版自动为本机签发(便于测试),
// 设 EP4MP_FORCE_LICENSE=1 可强制走激活对话框流程。
bool licenseGate(HINSTANCE hInst);
