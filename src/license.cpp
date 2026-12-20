// =====================================================================
// license.cpp —— 授权与防逆向模块实现
// =====================================================================
#include "license.h"
#include "util.h"
#include "activation.h"
#include <cstring>
#include <cwchar>
#include <cctype>

namespace
{
    // -----------------------------------------------------------------
    // 内置密钥盐(32 字节, 经 XOR 0x5A 混淆 + 倒序存储, 运行时还原)
    // 本仓库中的盐值为随机生成的公开占位值; 正式发行前请自行更换为
    // 自己的随机字节并重新签发所有授权密钥(旧密钥将全部失效)
    // -----------------------------------------------------------------
    const unsigned char g_saltXor[32] = {
        0x4F, 0x4E, 0x05, 0x0A, 0xCD, 0x25, 0xE8, 0x08,
        0xFA, 0x50, 0xAA, 0xE7, 0x4E, 0x9B, 0x83, 0x7C,
        0x80, 0x03, 0x39, 0xB4, 0xA4, 0xFC, 0xAD, 0x63,
        0x98, 0x17, 0xE5, 0xAD, 0xA3, 0xAA, 0x42, 0x25,
    };

    std::string decodeSecret()
    {
        std::string s(32, '\0');
        for (int i = 0; i < 32; i++)
            s[31 - i] = (char)(g_saltXor[i] ^ 0x5A);
        return s;
    }

    // -----------------------------------------------------------------
    // SHA-256(紧凑实现, 无外部依赖)
    // -----------------------------------------------------------------
    struct Sha256
    {
        unsigned h[8];
        unsigned long long len = 0;
        unsigned char buf[64];
        size_t buflen = 0;

        Sha256()
        {
            static const unsigned init[8] = {
                0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
            for (int i = 0; i < 8; i++) h[i] = init[i];
        }

        static unsigned ror(unsigned x, int n) { return (x >> n) | (x << (32 - n)); }

        void block(const unsigned char* p)
        {
            static const unsigned k[64] = {
                0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
                0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
                0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
                0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
                0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
                0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
                0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
                0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u };
            unsigned w[64];
            for (int i = 0; i < 16; i++)
                w[i] = ((unsigned)p[i * 4] << 24) | ((unsigned)p[i * 4 + 1] << 16) |
                       ((unsigned)p[i * 4 + 2] << 8) | (unsigned)p[i * 4 + 3];
            for (int i = 16; i < 64; i++)
            {
                unsigned s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
                unsigned s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            unsigned a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; i++)
            {
                unsigned s1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
                unsigned ch = (e & f) ^ (~e & g);
                unsigned t1 = hh + s1 + ch + k[i] + w[i];
                unsigned s0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
                unsigned mj = (a & b) ^ (a & c) ^ (b & c);
                unsigned t2 = s0 + mj;
                hh = g; g = f; f = e; e = d + t1;
                d = c; c = b; b = a; a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d;
            h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }

        void update(const void* data, size_t n)
        {
            const unsigned char* p = (const unsigned char*)data;
            len += (unsigned long long)n;
            while (n > 0)
            {
                size_t take = 64 - buflen;
                if (take > n) take = n;
                memcpy(buf + buflen, p, take);
                buflen += take;
                p += take;
                n -= take;
                if (buflen == 64)
                {
                    block(buf);
                    buflen = 0;
                }
            }
        }

        void final(unsigned char out[32])
        {
            unsigned char pad[72] = { 0x80 };
            unsigned long long bits = len * 8;
            size_t plen = (buflen < 56) ? (56 - buflen) : (120 - buflen);
            update(pad, plen);
            unsigned char lb[8];
            for (int i = 0; i < 8; i++)
                lb[i] = (unsigned char)(bits >> (56 - i * 8));
            update(lb, 8);
            for (int i = 0; i < 8; i++)
            {
                out[i * 4] = (unsigned char)(h[i] >> 24);
                out[i * 4 + 1] = (unsigned char)(h[i] >> 16);
                out[i * 4 + 2] = (unsigned char)(h[i] >> 8);
                out[i * 4 + 3] = (unsigned char)h[i];
            }
        }
    };

    std::string sha256Hex(const std::string& in)
    {
        Sha256 s;
        s.update(in.data(), in.size());
        unsigned char d[32];
        s.final(d);
        static const char* hex = "0123456789abcdef";
        std::string out;
        out.reserve(64);
        for (int i = 0; i < 32; i++)
        {
            out += hex[d[i] >> 4];
            out += hex[d[i] & 15];
        }
        return out;
    }

    // -----------------------------------------------------------------
    // CRC32(自身完整性校验)
    // -----------------------------------------------------------------
    unsigned crc32(const unsigned char* p, size_t n)
    {
        static unsigned table[256];
        static bool init = false;
        if (!init)
        {
            for (unsigned i = 0; i < 256; i++)
            {
                unsigned c = i;
                for (int k = 0; k < 8; k++)
                    c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                table[i] = c;
            }
            init = true;
        }
        unsigned c = 0xFFFFFFFFu;
        for (size_t i = 0; i < n; i++)
            c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    // 机器码/密钥归一化: 去空格与 '-', 转大写
    std::wstring normalize(const std::wstring& s)
    {
        std::wstring o;
        for (wchar_t ch : s)
        {
            if (ch == L'-' || ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n')
                continue;
            o += (wchar_t)towupper(ch);
        }
        return o;
    }

    // Base32(A-Z 2-7)
    std::wstring base32(const unsigned char* data, size_t n)
    {
        static const wchar_t* tbl = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        std::wstring o;
        unsigned acc = 0;
        int bits = 0;
        for (size_t i = 0; i < n; i++)
        {
            acc = (acc << 8) | data[i];
            bits += 8;
            while (bits >= 5)
            {
                bits -= 5;
                o += tbl[(acc >> bits) & 31];
            }
        }
        if (bits > 0)
            o += tbl[(acc << (5 - bits)) & 31];
        return o;
    }
}

// ---------------------------------------------------------------------
// 完整性校验槽: 编译链接后由 tools\patch_crc.ps1 把真实 CRC 写入后 8 字节
// 运行时: 在自身文件中定位 "CRC:", 清零 8 字节后计算 CRC32 比对
// ---------------------------------------------------------------------
extern "C" volatile const char g_integritySlot[13] = "CRC:00000000";

bool integrityOk()
{
    if (strncmp((const char*)g_integritySlot, "CRC:", 4) != 0)
        return false;
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, nullptr);
    if (size == INVALID_FILE_SIZE || size > 64u * 1024u * 1024u)
    {
        CloseHandle(h);
        return false;
    }
    std::string bytes(size, '\0');
    DWORD got = 0;
    BOOL ok = ReadFile(h, &bytes[0], size, &got, nullptr);
    CloseHandle(h);
    if (!ok || got != size) return false;

    // 排除数字签名证书表区域(签名在 CRC 之后追加, 校验时清零该区域)
    if (bytes.size() >= sizeof(IMAGE_DOS_HEADER))
    {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)bytes.data();
        if (dos->e_magic == IMAGE_DOS_SIGNATURE &&
            dos->e_lfanew > 0 && (size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS) <= bytes.size())
        {
            const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(bytes.data() + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE)
            {
                DWORD off = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_SECURITY].VirtualAddress;
                DWORD len = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_SECURITY].Size;
                // 签名时目录项本身也会更新: 一并清零保持与补丁时一致
                size_t entry = (size_t)dos->e_lfanew +
                               offsetof(IMAGE_NT_HEADERS, OptionalHeader) +
                               offsetof(IMAGE_OPTIONAL_HEADER, DataDirectory) +
                               IMAGE_DIRECTORY_ENTRY_SECURITY * sizeof(IMAGE_DATA_DIRECTORY);
                if (entry + sizeof(IMAGE_DATA_DIRECTORY) <= bytes.size())
                    memset(&bytes[entry], 0, sizeof(IMAGE_DATA_DIRECTORY));
                // 签名时 PE 校验和(CheckSum)也会重算: 同样清零
                size_t cs = (size_t)dos->e_lfanew +
                            offsetof(IMAGE_NT_HEADERS, OptionalHeader) +
                            offsetof(IMAGE_OPTIONAL_HEADER, CheckSum);
                if (cs + sizeof(DWORD) <= bytes.size())
                    memset(&bytes[cs], 0, sizeof(DWORD));
                // 证书表整体排除在 CRC 之外(截断到证书起点, 与补丁时的无证书文件一致)
                if (off > 0 && len > 0 && (size_t)off <= bytes.size())
                    bytes.resize((size_t)off);
            }
        }
    }

    size_t pos = bytes.find("CRC:");
    if (pos == std::string::npos || pos + 12 > bytes.size())
        return false;
    unsigned expect = 0;
    for (int i = 0; i < 8; i++)
    {
        char c = bytes[pos + 4 + i];
        unsigned v;
        if (c >= '0' && c <= '9') v = (unsigned)(c - '0');
        else if (c >= 'A' && c <= 'F') v = (unsigned)(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') v = (unsigned)(c - 'a' + 10);
        else return false;
        expect = (expect << 4) | v;
    }
    for (int i = 0; i < 8; i++)
        bytes[pos + 4 + i] = '0';
    unsigned actual = crc32((const unsigned char*)bytes.data(), bytes.size());
    return actual == expect;
}

// ---------------------------------------------------------------------
// 反调试检测
// ---------------------------------------------------------------------
bool debuggerDetected()
{
    if (IsDebuggerPresent()) return true;
    BOOL remote = FALSE;
    if (CheckRemoteDebuggerPresent(GetCurrentProcess(), &remote) && remote)
        return true;
    typedef LONG(WINAPI * FnNt)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll)
    {
        FnNt fn = (FnNt)GetProcAddress(ntdll, "NtQueryInformationProcess");
        if (fn)
        {
            ULONG_PTR port = 0;
            LONG st = fn(GetCurrentProcess(), 7 /*ProcessDebugPort*/, &port,
                         sizeof(port), nullptr);
            if (st >= 0 && port != 0) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------
// 机器码: SHA256(MachineGuid|卷序列号|计算机名) 前 8 字节 → 16 位十六进制
// ---------------------------------------------------------------------
std::wstring machineCode()
{
    std::wstring raw;
    {
        wchar_t guid[256] = L"";
        DWORD cb = sizeof(guid);
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography",
                     L"MachineGuid", RRF_RT_REG_SZ, nullptr, guid, &cb);
        raw += guid;
    }
    {
        DWORD serial = 0;
        GetVolumeInformationW(L"C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
        wchar_t buf[16];
        swprintf(buf, 16, L"|%08X", serial);
        raw += buf;
    }
    {
        wchar_t name[MAX_COMPUTERNAME_LENGTH + 1] = L"";
        DWORD cb = MAX_COMPUTERNAME_LENGTH + 1;
        GetComputerNameW(name, &cb);
        raw += L"|";
        raw += name;
    }
    std::string u8 = wstringToUtf8(raw);
    std::string hex = sha256Hex(u8);
    std::wstring mc;
    for (int i = 0; i < 16; i++)
    {
        if (i > 0 && i % 4 == 0) mc += L"-";
        mc += (wchar_t)towupper(hex[i]);
    }
    return mc;
}

// ---------------------------------------------------------------------
// 密钥: Base32(SHA256(盐 + 机器码归一化)) 前 25 字符 → EP4MP-XXXXX-...
// ---------------------------------------------------------------------
std::wstring makeKey(const std::wstring& mc)
{
    std::string secret = decodeSecret();
    std::string in = secret + wstringToUtf8(normalize(mc));
    Sha256 s;
    s.update(in.data(), in.size());
    unsigned char d[32];
    s.final(d);
    std::wstring b32 = base32(d, 25);
    std::wstring key = L"EP4MP";
    for (size_t i = 0; i < 25; i++)
    {
        if (i % 5 == 0) key += L"-";
        key += b32[i];
    }
    return key;
}

bool verifyKey(const std::wstring& mc, const std::wstring& key)
{
    std::wstring k = normalize(key);
    const std::wstring pre = L"EP4MP";
    if (k.size() >= pre.size() && k.compare(0, pre.size(), pre) == 0)
        k = k.substr(pre.size());
    std::wstring expect = normalize(makeKey(mc));
    if (expect.size() >= pre.size())
        expect = expect.substr(pre.size());
    return k == expect;
}

// ---------------------------------------------------------------------
// 许可证存取(%LOCALAPPDATA%\EP4MP\license.key, 回退程序目录)
// ---------------------------------------------------------------------
std::wstring licensePath()
{
    std::wstring ad = appDataDir();
    if (!ad.empty()) return ad + L"license.key";
    return exeDir() + L"license.key";
}

bool loadLicense(std::wstring& key)
{
    std::wstring p = licensePath();
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, nullptr);
    if (size == INVALID_FILE_SIZE || size > 4096)
    {
        CloseHandle(h);
        return false;
    }
    std::string bytes(size, '\0');
    DWORD got = 0;
    BOOL ok = ReadFile(h, &bytes[0], size, &got, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    bytes.resize(got);
    bool utf8 = bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF &&
                (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF;
    if (utf8) bytes.erase(0, 3);
    int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    key.resize((size_t)len);
    MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), &key[0], len);
    key = trim(key);
    return !key.empty();
}

bool saveLicense(const std::wstring& key)
{
    return writeUtf8File(licensePath(), trim(key));
}

bool validateLocalLicense()
{
    std::wstring key;
    if (!loadLicense(key)) return false;
    return verifyKey(machineCode(), key);
}

// ---------------------------------------------------------------------
// 启动授权门
// ---------------------------------------------------------------------
bool licenseGate(HINSTANCE hInst)
{
    (void)hInst;
#ifdef EP4MP_RELEASE
    // 发布版: 严格验证, 无授权则弹激活对话框, 取消即退出
    if (validateLocalLicense()) return true;
    ActivationDialog dlg;
    if (!dlg.showModal(nullptr)) return false;
    return validateLocalLicense();
#else
    // 开发版: EP4MP_DEV=1 完全跳过; EP4MP_FORCE_LICENSE=1 强制走激活流程
    if (GetEnvironmentVariableW(L"EP4MP_DEV", nullptr, 0) > 0)
        return true;
    if (GetEnvironmentVariableW(L"EP4MP_FORCE_LICENSE", nullptr, 0) > 0)
    {
        if (validateLocalLicense()) return true;
        ActivationDialog dlg;
        if (!dlg.showModal(nullptr)) return false;
        return validateLocalLicense();
    }
    if (validateLocalLicense()) return true;
    // 开发构建: 自动为本机签发授权, 便于开发与自动化测试
    saveLicense(makeKey(machineCode()));
    return true;
#endif
}
