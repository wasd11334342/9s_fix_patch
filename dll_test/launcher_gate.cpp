#include "launcher_gate.h"
#include "vmp_markers.h"

#include <windows.h>
#include <mbedtls/md.h>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace
{
constexpr uint32_t kGateMagic = 0x39534C47u; // "GLS9"
// v2：狀態尾端加上 HMAC-SHA256，必須搭配同樣是 v2 的啟動器。
constexpr uint32_t kGateVersion = 2;
constexpr uint32_t kMaxPids = 256;
constexpr DWORD kStartupWaitMs = 5000;
constexpr DWORD kHeartbeatTimeoutMs = 5000;
constexpr DWORD kWatchdogIntervalMs = 1000;
constexpr int kMaxConsecutiveFailures = 2;
constexpr wchar_t kMappingName[] = L"Local\\9sLauncherGate_v2";
constexpr wchar_t kMutexName[] = L"Local\\9sLauncherGateMutex_v2";
constexpr wchar_t kLauncherTitle[] = L"9s啟動器";
constexpr wchar_t kTestLauncherTitle[] = L"9s啟動器（測試）";
constexpr wchar_t kPermissionMappingName[] = L"Local\\9sLauncherPermission_v2";
constexpr wchar_t kPermissionMutexName[] = L"Local\\9sLauncherPermissionMutex_v2";
constexpr uint32_t kPermissionMagic = 0x39535052u; // "PRS9"
constexpr uint32_t kPermissionVersion = 2;
constexpr size_t kMacSize = 32;
// HMAC 輸入前綴，讓 Gate 與 Permission 的 MAC 不能互換使用。
constexpr unsigned char kGateMacLabel[] = {'9', 's', 'G', 'a', 't', 'e', '2'};
constexpr unsigned char kPermissionMacLabel[] = {'9', 's', 'P', 'e', 'r', 'm', '2'};

#pragma pack(push, 8)
struct GateState
{
    uint32_t magic;
    uint32_t version;
    uint32_t launcherPid;
    uint32_t allowedCount;
    uint64_t token;
    uint64_t heartbeat;
    uint32_t pids[kMaxPids];
    unsigned char mac[kMacSize];
};
#pragma pack(pop)

static_assert(sizeof(GateState) == 1088, "GateState layout must match 9s launcher");
static_assert(offsetof(GateState, mac) == 1056, "GateState MAC offset must match 9s launcher");

#pragma pack(push, 8)
struct PermissionState
{
    uint32_t magic;
    uint32_t version;
    uint32_t launcherPid;
    uint32_t permission;
    uint64_t token;
    unsigned char mac[kMacSize];
};
#pragma pack(pop)

static_assert(sizeof(PermissionState) == 56, "PermissionState layout must match 9s launcher");
static_assert(offsetof(PermissionState, mac) == 24, "PermissionState MAC offset must match 9s launcher");

// 與啟動器 GateMac.cs 共用的金鑰，拆成兩半 XOR 存放，只在虛擬化區段內組合。
// 兩邊必須同步修改。
constexpr unsigned char kKeyPartA[kMacSize] = {
    0xC5, 0x86, 0x98, 0x5E, 0xF1, 0xE7, 0x11, 0x7A, 0xEB, 0xAA, 0xA4, 0x6F, 0x49, 0x26, 0xB2, 0xF0,
    0xAF, 0xEA, 0x9A, 0xFA, 0x72, 0x40, 0xB1, 0xAA, 0xA4, 0xD5, 0x56, 0x7B, 0x53, 0x94, 0xBF, 0xC2};
constexpr unsigned char kKeyPartB[kMacSize] = {
    0xE4, 0x5C, 0x76, 0xFC, 0x30, 0xAA, 0xF5, 0xA2, 0x96, 0xD5, 0x2E, 0xFF, 0xCF, 0x8E, 0xA3, 0x90,
    0x21, 0x5D, 0x59, 0x33, 0xC9, 0xD0, 0xE4, 0xA5, 0x75, 0x75, 0x91, 0x55, 0x29, 0x63, 0x7B, 0x04};

__declspec(noinline) bool ComputeMac(
    const unsigned char* label,
    size_t labelLength,
    const void* data,
    size_t dataLength,
    unsigned char output[kMacSize])
{
    VMP_ULTRA("Gate.ComputeMac");
    volatile unsigned char key[kMacSize];
    for (size_t i = 0; i < kMacSize; ++i)
        key[i] = static_cast<unsigned char>(kKeyPartA[i] ^ kKeyPartB[i]);

    bool ok = false;
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_context_t context;
    mbedtls_md_init(&context);
    if (info &&
        mbedtls_md_setup(&context, info, 1) == 0 &&
        mbedtls_md_hmac_starts(&context, const_cast<const unsigned char*>(key), kMacSize) == 0 &&
        mbedtls_md_hmac_update(&context, label, labelLength) == 0 &&
        mbedtls_md_hmac_update(&context, static_cast<const unsigned char*>(data), dataLength) == 0 &&
        mbedtls_md_hmac_finish(&context, output) == 0)
    {
        ok = true;
    }
    mbedtls_md_free(&context);
    for (size_t i = 0; i < kMacSize; ++i)
        key[i] = 0;
    VMP_END();
    return ok;
}

__declspec(noinline) bool MacMatches(
    const unsigned char* label,
    size_t labelLength,
    const void* data,
    size_t dataLength,
    const unsigned char expected[kMacSize])
{
    VMP_ULTRA("Gate.MacMatches");
    unsigned char actual[kMacSize]{};
    bool ok = ComputeMac(label, labelLength, data, dataLength, actual);
    unsigned char diff = 0;
    for (size_t i = 0; i < kMacSize; ++i)
        diff |= static_cast<unsigned char>(actual[i] ^ expected[i]);
    ok = ok && diff == 0;
    VMP_END();
    return ok;
}

bool GateMacValid(const GateState& state)
{
    return MacMatches(
        kGateMacLabel, sizeof(kGateMacLabel), &state, offsetof(GateState, mac), state.mac);
}

bool PermissionMacValid(const PermissionState& state)
{
    return MacMatches(
        kPermissionMacLabel,
        sizeof(kPermissionMacLabel),
        &state,
        offsetof(PermissionState, mac),
        state.mac);
}

HANDLE g_mapping = nullptr;
void* g_view = nullptr;
HANDLE g_mutex = nullptr;
HANDLE g_permissionMapping = nullptr;
void* g_permissionView = nullptr;
HANDLE g_permissionMutex = nullptr;
uint64_t g_token = 0;
DWORD g_launcherPid = 0;
HWND g_launcherHwnd = nullptr;
volatile LONG g_watchdogStop = 0;
volatile LONG g_rushPermission = 1;

bool ReadState(GateState& state)
{
    if (!g_view)
        return false;

    if (g_mutex)
    {
        const DWORD wait = WaitForSingleObject(g_mutex, INFINITE);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
            return false;
    }

    std::memcpy(&state, g_view, sizeof(state));
    if (g_mutex)
        ReleaseMutex(g_mutex);
    return true;
}

bool HasPid(const GateState& state, DWORD pid)
{
    const uint32_t count = state.allowedCount < kMaxPids ? state.allowedCount : kMaxPids;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (state.pids[i] == pid)
            return true;
    }
    return false;
}

bool HeartbeatFresh(uint64_t heartbeat)
{
    if (heartbeat == 0)
        return false;

    const uint64_t now = GetTickCount64();
    return now >= heartbeat && now - heartbeat <= kHeartbeatTimeoutMs;
}

bool ProcessAlive(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!process)
        return false;

    DWORD exitCode = 0;
    const bool alive = GetExitCodeProcess(process, &exitCode) && exitCode == STILL_ACTIVE;
    CloseHandle(process);
    return alive;
}

__declspec(noinline) bool WindowBelongsToLauncher(HWND hwnd, const GateState& state)
{
    VMP_VIRT("Gate.WindowBelongsToLauncher");
    bool ok = false;
    if (hwnd && IsWindow(hwnd))
    {
        DWORD ownerPid = 0;
        GetWindowThreadProcessId(hwnd, &ownerPid);

        wchar_t title[128]{};
        GetWindowTextW(hwnd, title, static_cast<int>(sizeof(title) / sizeof(title[0])));
        if (ownerPid == state.launcherPid)
        {
            ok = _wcsicmp(title, VMP_STR_W(kLauncherTitle)) == 0;
        }
        else
        {
            // 測試啟動器會把自己登記在 Gate PID 清單，Online 才能把 MSG_KEEPLIVE
            // 回給測試啟動器，而不是只回到正式啟動器。
            ok = HasPid(state, ownerPid) && _wcsicmp(title, VMP_STR_W(kTestLauncherTitle)) == 0;
        }
    }
    VMP_END();
    return ok;
}

__declspec(noinline) HWND LauncherHwndFromCommandLine()
{
    VMP_VIRT("Gate.LauncherHwndFromCommandLine");
    HWND result = nullptr;
    const wchar_t* commandLine = GetCommandLineW();

    // 路徑可能含空白且未加引號；從第一個 .EXE 後面找 argv[1]（啟動器 HWND）。
    const wchar_t* cursor = nullptr;
    for (const wchar_t* p = commandLine; p && *p; ++p)
    {
        if (p[0] == L'.' &&
            (p[1] == L'e' || p[1] == L'E') &&
            (p[2] == L'x' || p[2] == L'X') &&
            (p[3] == L'e' || p[3] == L'E'))
        {
            cursor = p + 4;
            break;
        }
    }

    if (cursor)
    {
        while (*cursor == L' ' || *cursor == L'\t' || *cursor == L'"')
            ++cursor;

        uintptr_t value = 0;
        bool hasDigit = false;
        while (*cursor >= L'0' && *cursor <= L'9')
        {
            value = value * 10 + static_cast<uintptr_t>(*cursor - L'0');
            hasDigit = true;
            ++cursor;
        }
        if (hasDigit && value != 0)
            result = reinterpret_cast<HWND>(value);
    }
    VMP_END();
    return result;
}

__declspec(noinline) bool ValidateState(const GateState& state, DWORD selfPid)
{
    VMP_ULTRA("Gate.ValidateState");
    const bool ok =
        state.magic == kGateMagic &&
        state.version == kGateVersion &&
        state.launcherPid != 0 &&
        state.token != 0 &&
        GateMacValid(state) &&
        HeartbeatFresh(state.heartbeat) &&
        HasPid(state, selfPid) &&
        ProcessAlive(state.launcherPid) &&
        WindowBelongsToLauncher(g_launcherHwnd, state);
    VMP_END();
    return ok;
}

bool ReadPermissionState(PermissionState& state)
{
    if (!g_permissionView)
        return false;

    if (g_permissionMutex)
    {
        const DWORD wait = WaitForSingleObject(g_permissionMutex, INFINITE);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
            return false;
    }

    std::memcpy(&state, g_permissionView, sizeof(state));
    if (g_permissionMutex)
        ReleaseMutex(g_permissionMutex);
    return true;
}

__declspec(noinline) uint32_t ReadRushPermission()
{
    VMP_ULTRA("Gate.ReadRushPermission");
    PermissionState state{};
    const bool valid =
        ReadPermissionState(state) &&
        state.magic == kPermissionMagic &&
        state.version == kPermissionVersion &&
        state.token == g_token &&
        state.launcherPid == g_launcherPid &&
        PermissionMacValid(state);
    const uint32_t permission = valid && state.permission == 2 ? 2u : 1u;
    VMP_END();
    return permission;
}

void RefreshRushPermission()
{
    InterlockedExchange(&g_rushPermission, static_cast<LONG>(ReadRushPermission()));
}

void CloseGateHandles()
{
    if (g_permissionView)
    {
        UnmapViewOfFile(g_permissionView);
        g_permissionView = nullptr;
    }
    if (g_permissionMutex)
    {
        CloseHandle(g_permissionMutex);
        g_permissionMutex = nullptr;
    }
    if (g_permissionMapping)
    {
        CloseHandle(g_permissionMapping);
        g_permissionMapping = nullptr;
    }
    if (g_view)
    {
        UnmapViewOfFile(g_view);
        g_view = nullptr;
    }
    if (g_mutex)
    {
        CloseHandle(g_mutex);
        g_mutex = nullptr;
    }
    if (g_mapping)
    {
        CloseHandle(g_mapping);
        g_mapping = nullptr;
    }
}

DWORD WINAPI WatchdogThread(LPVOID)
{
    VMP_VIRT("Gate.WatchdogThread");
    const DWORD selfPid = GetCurrentProcessId();
    int failures = 0;
    bool terminate = false;

    while (!terminate && InterlockedCompareExchange(&g_watchdogStop, 0, 0) == 0)
    {
        Sleep(kWatchdogIntervalMs);

        GateState state{};
        const bool ok =
            ReadState(state) &&
            state.token == g_token &&
            state.launcherPid == g_launcherPid &&
            ValidateState(state, selfPid);

        if (ok)
        {
            failures = 0;
            RefreshRushPermission();
        }
        else if (++failures >= kMaxConsecutiveFailures)
        {
            terminate = true;
        }
    }
    VMP_END();

    if (terminate)
        LauncherGate::TerminateSelf();
    return 0;
}
}

namespace LauncherGate
{
__declspec(noinline) bool ValidateAndStart()
{
    VMP_ULTRA("Gate.ValidateAndStart");
    bool accepted = false;
    GateState state{};

    g_mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, VMP_STR_W(kMappingName));
    if (g_mapping)
        g_view = MapViewOfFile(g_mapping, FILE_MAP_READ, 0, 0, sizeof(GateState));

    if (g_view)
    {
        g_mutex = OpenMutexW(MUTEX_MODIFY_STATE | SYNCHRONIZE, FALSE, VMP_STR_W(kMutexName));
        g_launcherHwnd = LauncherHwndFromCommandLine();
    }

    if (g_launcherHwnd)
    {
        const DWORD selfPid = GetCurrentProcessId();
        const ULONGLONG deadline = GetTickCount64() + kStartupWaitMs;
        for (;;)
        {
            if (ReadState(state) && ValidateState(state, selfPid))
            {
                accepted = true;
                break;
            }
            if (GetTickCount64() >= deadline)
                break;
            Sleep(50);
        }
    }

    if (accepted)
    {
        g_token = state.token;
        g_launcherPid = state.launcherPid;

        g_permissionMapping =
            OpenFileMappingW(FILE_MAP_READ, FALSE, VMP_STR_W(kPermissionMappingName));
        if (g_permissionMapping)
        {
            g_permissionView = MapViewOfFile(
                g_permissionMapping,
                FILE_MAP_READ,
                0,
                0,
                sizeof(PermissionState));
            g_permissionMutex =
                OpenMutexW(SYNCHRONIZE, FALSE, VMP_STR_W(kPermissionMutexName));
        }
        RefreshRushPermission();

        HANDLE watchdog = CreateThread(nullptr, 0, WatchdogThread, nullptr, 0, nullptr);
        if (watchdog)
            CloseHandle(watchdog);
        else
            accepted = false;
    }

    if (!accepted)
        CloseGateHandles();
    VMP_END();
    return accepted;
}

__declspec(noinline) uint32_t GetRushPermission()
{
    VMP_MUTATE("Gate.GetRushPermission");
    const uint32_t permission = g_rushPermission == 2 ? 2u : 1u;
    VMP_END();
    return permission;
}

void TerminateSelf()
{
    TerminateProcess(GetCurrentProcess(), 0x39A00001u);
    ExitProcess(0x39A00001u);
}
}
