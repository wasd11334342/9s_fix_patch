#include <windows.h>
#include <mshtml.h>
#include <oleacc.h>
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "native_optimization.h"
#include "launcher_gate.h"
#include "vmp_markers.h"

void AutoOpenRecvDispatch(uint32_t opcode);

namespace
{
HMODULE g_selfModule = nullptr;
wchar_t g_patchStatusMessage[2048]{};

struct MemoryPatch
{
    const char* name;
    uintptr_t offset;
    const BYTE* bytes;
    size_t size;
};

struct PatchResult
{
    const MemoryPatch* patch;
    void* address;
    bool applied;
};

struct CodeBuffer
{
    BYTE* data;
    size_t capacity;
    size_t size;
    uintptr_t address;
};

using CodeBuilder = bool (*)(uintptr_t base, CodeBuffer& code);

struct JumpPatch
{
    const char* name;
    uintptr_t hookOffset;
    size_t overwriteSize;
    size_t codeCapacity;
    CodeBuilder buildCode;
};

struct JumpPatchResult
{
    const JumpPatch* patch;
    void* hookAddress;
    void* codeAddress;
    size_t codeSize;
    bool applied;
};

uintptr_t g_mainBase = 0;

DWORD NextLocalDay0101Tick()
{
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    const uint64_t elapsedSeconds =
        static_cast<uint64_t>(localTime.wHour) * 3600 +
        static_cast<uint64_t>(localTime.wMinute) * 60 +
        localTime.wSecond;
    const uint64_t remainingMs =
        (86400ULL - elapsedSeconds) * 1000ULL + 60000ULL;
    return GetTickCount() + static_cast<DWORD>(remainingMs);
}

bool IsNativeEntryReady()
{
    if (g_mainBase == 0) {
        return false;
    }
    HWND mainHwnd = *reinterpret_cast<HWND volatile*>(g_mainBase + 0x2300A4);
    if (!mainHwnd || !IsWindow(mainHwnd)) {
        return false;
    }
    HWND startHwnd = GetDlgItem(mainHwnd, 1010);
    return startHwnd && IsWindowEnabled(startHwnd) != FALSE;
}

namespace DailySign
{
volatile LONG g_dailySignNeedSign = 0;
volatile LONG g_dailySignBonusBits = 0;
volatile LONG g_dailySignLastQuery = 0;
uint32_t g_dailySignBonusPayload = 0;

const wchar_t kDailySignLogFormat[] = L"%s";
const wchar_t kDailySignLogDaily[] = L"\x6BCF\x65E5\x7C3D\x5230";
const wchar_t kDailySignLogBonus[] = L"\x7D2F\x7A4D\x7C3D\x5230";
}

namespace PrizePool
{
volatile LONG g_id = 0;
volatile LONG g_count = 0;
volatile LONG g_state = 0;
volatile LONG g_lastQuery = 0;
volatile LONG g_pending = 0;
volatile LONG g_router3Ea4Hits = 0;
volatile LONG g_routerSwitchSeen = 0;
volatile LONG g_routerPendingSets = 0;
uint32_t g_now = 0;
uint32_t g_payload[2]{};

const BYTE kQueryPayload[] = { 0x00, 0x00, 0x4E, 0x49, 0x14, 0x1B, 0x9E, 0x38 };
const wchar_t kLogFormat[] = L"%s";
const wchar_t kLogCase[] = { 0x734E, 0x6C60, 0x653E, 0x9001, 0x0000 };
}

namespace WeeklyReward
{
constexpr DWORD kQueryInterval = 0x00133AE0;
volatile LONG g_activity = 0;
volatile LONG g_nextData = -1;
volatile LONG g_pendingNext = 0;
volatile LONG g_cmdSendNext = 0;
volatile LONG g_lastSentData = -1;
volatile LONG g_recvLen = 0;
volatile LONG g_lastQueryTick = 0;
volatile LONG g_rewardCmdSend = 0;
volatile LONG g_rewardNextId = 0;
volatile LONG g_rewardNextIndex = 0;
volatile LONG g_rewardLastSentId = -1;
volatile LONG g_rewardCount = 0;
volatile LONG g_rewardCandidateCount = 0;
volatile LONG g_rewardStates[7]{};
BYTE g_packetDump[2048]{};
uint32_t g_nextPayload = 0;
uint32_t g_rewardPayload = 0;

const wchar_t kLogFormat[] = L"%s";
const wchar_t kRecvLogFormat[] = {
    0x5468, 0x5E38, 0x4EFB, 0x52D9, 0x0020, 0x7A4D, 0x5206, 0x0020,
    0x0025, 0x0069, 0x0000
};
const wchar_t kRewardLogFormat[] = {
    0x5468, 0x5E38, 0x734E, 0x52F5, 0x0020, 0x7B2C, 0x0025, 0x0069,
    0x500B, 0x7D2F, 0x7A4D, 0x734E, 0x52F5, 0x0000
};
}

namespace Jrnt
{
volatile LONG g_this = 0;
volatile LONG g_didWork = 0;
volatile LONG g_pendingOpen = 0;
volatile LONG g_bribeTaskActive = 0;
volatile LONG g_bribeTaskTarget = 0;
volatile LONG g_bribeTaskSchedule = 0;
volatile LONG g_bribeSnapshotGeneration = 0;
volatile LONG g_bribeConsumedGeneration = 0;
uint32_t g_ids[4] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0 };
BYTE g_claimPending[4]{};
BYTE g_payloadZero = 0;
BYTE g_payload4F37 = 0;
uint32_t g_payload4F36 = 0;

const BYTE kBribeTaskName[] = {
    0xE8, 0xA0, 0xBB, 0xE6, 0x97, 0x8F, 0xE5, 0xA4, 0x96, 0xE4, 0xBA, 0xA4
};
const BYTE kBribeTaskDescription[] = {
    0xE6, 0x94, 0xB6, 0xE8, 0xB2, 0xB7, 0xE8, 0xA0, 0xBB, 0xE6, 0x97, 0x8F
};

const wchar_t kLogOpen[] = {
    0x570B, 0x5BB6, 0x52D5, 0x54E1, 0x0020, 0x958B, 0x555F, 0x5BF6, 0x7BB1, 0x0000
};
const wchar_t kLogClaim[] = {
    0x570B, 0x5BB6, 0x52D5, 0x54E1, 0x0020, 0x9818, 0x53D6, 0x5BF6, 0x7BB1, 0x0000
};
}

namespace Xyfp
{
constexpr size_t kMaxPatterns = 5;
constexpr size_t kMaxLayers = 6;
constexpr DWORD kClaimRetryMs = 60000;

uint32_t g_payload4C83 = 0;
BYTE g_payload4C86[8]{};
BYTE g_payload145A[0x2F] = {
    0x00, 0x00, 0x00, 0x00, 0x24, 0x00, 0x05
};
BYTE g_payload4C87[0x0C] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x01
};
volatile LONG g_day = 0;
volatile LONG g_stamina = 0;
volatile LONG g_patternCount = 0;
volatile LONG g_payload8Count = 0;
volatile LONG g_candidateStage = 0;
volatile LONG g_clearCount = 0;
uint32_t g_stageIds[kMaxPatterns]{};
uint32_t g_stageStates[kMaxPatterns]{};
uint32_t g_stageRewardStates[kMaxPatterns]{};
volatile LONG g_stageCount = 0;
volatile LONG g_claimActionArmed = 0;
volatile LONG g_claimSentTick[kMaxLayers][kMaxPatterns]{};
BYTE g_payload8s[kMaxPatterns * 8]{};

const wchar_t kLogBattleFormat[] = {
    0x79D8, 0x5883, 0x6230, 0x9B42, 0x0020, 0x0025, 0x0064, 0x0000
};
const wchar_t kLogSweepFormat[] = {
    0x6230, 0x9B42, 0x79D8, 0x5883, 0x0020, 0x6383, 0x8569, 0x0020, 0x0025, 0x0064, 0x0000
};
const wchar_t kLogClaimFormat[] = {
    0x79D8, 0x5883, 0x6230, 0x9B42, 0x0020,
    0x7B2C, 0x0025, 0x0064, 0x5C64, 0x0020,
    0x7B2C, 0x0025, 0x0064, 0x95DC, 0x0020,
    0x9818, 0x53D6, 0x734E, 0x52F5, 0x0000
};
}

namespace PersonalTask
{
volatile LONG g_level = 0;
volatile LONG g_pendingPromo = 0;
uint16_t g_rewardIds[4]{};
BYTE g_rewardValid[4]{};
BYTE g_claimPending[4]{};
volatile LONG g_didWork = 0;
BYTE g_payloadZero = 0;
uint32_t g_payload4E62 = 0;

const wchar_t kLogPromoMid[] = {
    0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x4E2D,
    0x7D1A, 0x6649, 0x5347, 0x734E, 0x52F5, 0x0000
};
const wchar_t kLogPromoHigh[] = {
    0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x9AD8,
    0x7D1A, 0x6649, 0x5347, 0x734E, 0x52F5, 0x0000
};
const wchar_t kLogPromoFinal[] = {
    0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7D42,
    0x6975, 0x6649, 0x5347, 0x734E, 0x52F5, 0x0000
};
const wchar_t kLogSmallMid[3][20] = {
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0031, 0x0020, 0x500B, 0x0020, 0x4E2D, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0032, 0x0020, 0x500B, 0x0020, 0x4E2D, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0033, 0x0020, 0x500B, 0x0020, 0x4E2D, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
};
const wchar_t kLogSmallHigh[3][20] = {
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0031, 0x0020, 0x500B, 0x0020, 0x9AD8, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0032, 0x0020, 0x500B, 0x0020, 0x9AD8, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0033, 0x0020, 0x500B, 0x0020, 0x9AD8, 0x7D1A, 0x0020, 0x734E, 0x52F5, 0x0000 },
};
const wchar_t kLogSmallFinal[3][20] = {
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0031, 0x0020, 0x500B, 0x0020, 0x7D42, 0x6975, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0032, 0x0020, 0x500B, 0x0020, 0x7D42, 0x6975, 0x0020, 0x734E, 0x52F5, 0x0000 },
    { 0x500B, 0x4EBA, 0x4EFB, 0x52D9, 0x0020, 0x9818, 0x53D6, 0x7B2C, 0x0020, 0x0033, 0x0020, 0x500B, 0x0020, 0x7D42, 0x6975, 0x0020, 0x734E, 0x52F5, 0x0000 },
};
}

namespace TaskDispatch
{
constexpr size_t kMaxTaskCount = 16;
constexpr DWORD kConfigWaitMs = 0x2710;

struct TaskId
{
    BYTE bytes[8]{};
};

struct TaskInfo
{
    TaskId id{};
    uint32_t quality = 0;
    uint32_t status = 0;
    uint32_t rank = 0x63;
};

volatile LONG g_parseError = 0;
volatile LONG g_currentDispatch = 0;
volatile LONG g_maxDispatch = 0;
volatile LONG g_freeSlots = 0;
volatile LONG g_unassignedCount = 0;
volatile LONG g_dispatchedCount = 0;
volatile LONG g_unassignedSeen = 0;
volatile LONG g_dispatchedSeen = 0;
TaskInfo g_unassigned[kMaxTaskCount]{};
TaskInfo g_dispatched[kMaxTaskCount]{};
volatile LONG g_claimPending = 0;
TaskId g_claimTaskId{};
volatile LONG g_bestPending = 0;
TaskId g_bestTaskId{};
volatile LONG g_bestRank = 0x63;
volatile LONG g_bestQuality = 0;
volatile LONG g_configReady = 0;
TaskId g_configTaskId{};
uint32_t g_4B45PayloadLen = 0;
BYTE g_4B45Payload[1024]{};
volatile LONG g_skipCount = 0;
TaskId g_skipIds[kMaxTaskCount]{};
volatile LONG g_senderTickCount = 0;
volatile LONG g_senderSendCount = 0;
volatile LONG g_senderLastOpcode = 0;
TaskId g_senderLastTaskId{};
volatile LONG g_waitConfig = 0;
volatile LONG g_waitTick = 0;
TaskId g_waitTaskId{};
BYTE g_payloadZero = 0;
TaskId g_payload4B47{};
TaskId g_payload4B4A{};

const wchar_t kLogClaim[] = {
    0x4EFB, 0x52D9, 0x6D3E, 0x9063, 0x0020, 0x9818, 0x734E, 0x0000
};
const wchar_t kLogDispatch[] = {
    0x4EFB, 0x52D9, 0x6D3E, 0x9063, 0x0020, 0x57F7, 0x884C, 0x0000
};

void SendTick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

uint16_t ReadBe16Unaligned(const BYTE* address);
uint32_t ReadBe32Unaligned(const BYTE* address);
DWORD GetGameTick();

namespace GameLog
{
template <typename... Args>
void Write(const wchar_t* format, Args... args);
}

namespace TaskDispatchUi
{
extern volatile LONG g_dianFengZhuLuSwitch;
extern volatile LONG g_huanJingSwitch;
extern volatile LONG g_crossJiudingRewardSwitch;
extern volatile LONG g_crossArenaSignupSwitch;
extern volatile LONG g_supremeVoteSwitch;
bool TryGetConfigPath(const wchar_t** pathOut);
void WriteSwitch(uint32_t value);
}

namespace AlBattle
{
size_t CopyReadyHeroUuids(BYTE* output, size_t capacity);
}

namespace DianFengZhuLu
{
constexpr DWORD kResponseTimeoutMs = 15000;
constexpr DWORD kBattlePollMs = 15000;
constexpr DWORD kIdlePollMs = 5000;
constexpr DWORD kMaxResetSeconds = 7 * 24 * 60 * 60;
constexpr uint32_t kMinChallengePower = 10;
constexpr DWORD kDefaultPowerRecoverSeconds = 60;
constexpr size_t kMaxHeroes = 16;

enum State : LONG
{
    kIdle = 0,
    kWaitingPanel = 1,
    kSendSelection = 2,
    kWaitingFormation = 3,
    kSendFormation = 4,
    kWaitingFormationSave = 5,
    kRepeatChallenge = 6,
    kStartBattle = 7,
    kWaitingBattle = 8,
    kSendBuffReplace = 9,
    kWaitingBuffReplace = 10,
    kWaitingBuffList = 11,
    kWaitingRecovery = 12,
    kSendRecoverySkip = 13,
    kSendFastBattleRetry = 14,
    kSendRecover = 15,
    kSendSegPrize = 16,
    kSendStartSweep = 17,
    kCloseBattleResult = 18
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) return false;
        cursor += length;
        return true;
    }

    bool ReadUtf(const BYTE*& text, uint16_t& length)
    {
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) return false;
        text = cursor;
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        const BYTE* text = nullptr;
        uint16_t length = 0;
        return ReadUtf(text, length);
    }
};

struct Hero
{
    uint32_t heroId = 0;
    uint32_t uuidHigh = 0;
    uint32_t uuidLow = 0;
    uint32_t currentHp = 0;
    uint32_t hpMax = 0;
    bool disabled = false;
};

struct PanelOption
{
    uint32_t optionLv = 0;
    int32_t score = 0;
    wchar_t buffName[128]{};
};

volatile LONG g_tickRunning = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_state = kIdle;
volatile LONG g_deadlineTick = 0;
volatile LONG g_nextTick = 0;
volatile LONG g_resetDeadlineTick = 0;
volatile LONG g_dailyPauseDate = 0;
volatile LONG g_weeklyPaused = 0;
volatile LONG g_selectedOption = 0;
volatile LONG g_selectionMode = 0;
volatile LONG g_battleId = 0;
volatile LONG g_replaceTemplateId = 0;
volatile LONG g_recoverTarget = 0;
volatile LONG g_recoverType = 0;
volatile LONG g_pendingLog = 0;
volatile LONG g_parseError = 0;
volatile LONG g_battleActive = 0;
volatile LONG g_battleInfoSeen = 0;
volatile LONG g_battleLogQueued = 0;
volatile LONG g_fastBattleRetrySent = 0;
volatile LONG g_battleStartTick = 0;
volatile LONG g_battleResultCloseDeadline = 0;
Hero g_heroes[kMaxHeroes]{};
size_t g_heroCount = 0;
wchar_t g_stageText[32] = L"?";
wchar_t g_battleStageText[32] = L"?";
wchar_t g_buffText[128] = L"?";
wchar_t g_lastBuffLogStage[32]{};
wchar_t g_lastBuffLogText[128]{};
PanelOption g_options[16]{};
size_t g_optionCount = 0;
volatile LONG g_selectionTry = 0;
wchar_t g_selectionStageText[32]{};
volatile LONG g_selectionRaidType = 0;

bool IsEnabled()
{
    if (TaskDispatchUi::g_dianFengZhuLuSwitch == 0 || g_mainBase == 0) {
        return false;
    }
    return *reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x230284) != 0;
}

LONG DateKey(const SYSTEMTIME& time)
{
    return static_cast<LONG>(time.wYear * 10000 + time.wMonth * 100 + time.wDay);
}

bool TickReached(DWORD now, LONG target)
{
    return target == 0 || static_cast<LONG>(now - static_cast<DWORD>(target)) >= 0;
}

void WriteU16(BYTE*& cursor, uint16_t value)
{
    *cursor++ = static_cast<BYTE>((value >> 8) & 0xFF);
    *cursor++ = static_cast<BYTE>(value & 0xFF);
}

void WriteU32(BYTE*& cursor, uint32_t value)
{
    *cursor++ = static_cast<BYTE>((value >> 24) & 0xFF);
    *cursor++ = static_cast<BYTE>((value >> 16) & 0xFF);
    *cursor++ = static_cast<BYTE>((value >> 8) & 0xFF);
    *cursor++ = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(opcode, payload, payloadLength);
}

void CopyUtfToWide(const BYTE* text, uint16_t length, wchar_t* output, size_t capacity)
{
    if (!output || capacity == 0) return;
    output[0] = L'\0';
    if (!text || length == 0) return;
    int count = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(text), length,
        output, static_cast<int>(capacity - 1));
    if (count < 0) count = 0;
    output[count] = L'\0';
}

void ExtractStage(const BYTE* text, uint16_t length)
{
    wchar_t title[128]{};
    CopyUtfToWide(text, length, title, _countof(title));
    for (size_t index = 0; title[index] != L'\0'; ++index) {
        if (title[index] < L'0' || title[index] > L'9') continue;
        size_t out = 0;
        while (title[index] != L'\0' && out + 1 < _countof(g_stageText)) {
            const wchar_t ch = title[index];
            if ((ch >= L'0' && ch <= L'9') || ch == L'-') {
                g_stageText[out++] = ch;
                ++index;
                continue;
            }
            break;
        }
        g_stageText[out] = L'\0';
        if (out != 0) return;
    }
    wcscpy_s(g_stageText, L"?");
}

bool ParseUnsignedField(const char* json, const char* key, uint32_t& value)
{
    const char* found = strstr(json, key);
    if (!found) return false;
    found += strlen(key);
    while (*found == ' ' || *found == '\"' || *found == ':') ++found;
    uint64_t result = 0;
    bool any = false;
    while (*found >= '0' && *found <= '9') {
        any = true;
        result = result * 10 + static_cast<unsigned>(*found - '0');
        ++found;
    }
    value = static_cast<uint32_t>(result);
    return any;
}

bool ParseHeroExtra(const BYTE* text, uint16_t length, Hero& hero)
{
    char json[768]{};
    const size_t copyLength = length < sizeof(json) - 1 ? length : sizeof(json) - 1;
    memcpy(json, text, copyLength);
    json[copyLength] = '\0';
    ParseUnsignedField(json, "heroId", hero.heroId);
    const char* uuid = strstr(json, "heroUUID");
    if (uuid) {
        uuid = strchr(uuid, ':');
        if (uuid) {
            ++uuid;
            while (*uuid == ' ' || *uuid == '\"') ++uuid;
            uint64_t high = 0;
            while (*uuid >= '0' && *uuid <= '9') high = high * 10 + static_cast<unsigned>(*uuid++ - '0');
            if (*uuid == ',') ++uuid;
            uint64_t low = 0;
            while (*uuid >= '0' && *uuid <= '9') low = low * 10 + static_cast<unsigned>(*uuid++ - '0');
            hero.uuidHigh = static_cast<uint32_t>(high);
            hero.uuidLow = static_cast<uint32_t>(low);
        }
    }
    hero.disabled = strstr(json, "\"disabled\":true") != nullptr ||
        strstr(json, "\"disabled\":1") != nullptr;
    return hero.heroId != 0 && (hero.uuidHigh != 0 || hero.uuidLow != 0);
}

bool SkipBuff(PacketReader& reader, wchar_t* name, size_t nameCapacity, uint32_t* templateId)
{
    const BYTE* text = nullptr;
    uint16_t length = 0;
    uint32_t id = 0;
    uint32_t ignored = 0;
    uint16_t descCount = 0;
    if (!reader.ReadUtf(text, length) || !reader.ReadU32(id) || !reader.ReadU32(ignored) ||
        !reader.ReadU16(descCount)) return false;
    if (name) CopyUtfToWide(text, length, name, nameCapacity);
    if (templateId) *templateId = id;
    for (uint16_t index = 0; index < descCount; ++index) {
        if (!reader.SkipUtf()) return false;
    }
    return reader.ReadU32(ignored) && reader.SkipUtf();
}

bool ParsePanel(const BYTE* payload, uint32_t payloadLength, uint32_t& raidType,
    uint32_t& currentPower, uint32_t& resetSeconds, uint16_t& optionCount,
    uint32_t& currentScore, uint32_t& powerRecoverPeriod,
    uint32_t& onSegPrize, uint32_t& segPrized, uint32_t& onSweep)
{
    PacketReader reader{ payload, payload + payloadLength };
    const BYTE* title = nullptr;
    uint16_t titleLength = 0;
    uint32_t ignored = 0;
    if (!reader.ReadUtf(title, titleLength) || !reader.ReadU32(resetSeconds) ||
        !reader.ReadU32(raidType) || !reader.ReadU32(ignored) || !reader.ReadU32(currentPower) ||
        !reader.ReadU16(optionCount)) return false;
    ExtractStage(title, titleLength);
    g_optionCount = 0;
    for (uint16_t optionIndex = 0; optionIndex < optionCount; ++optionIndex) {
        uint32_t optionLv = 0;
        uint32_t npcIcon = 0;
        uint32_t rawScore = 0;
        uint32_t soldierId = 0;
        uint16_t descCount = 0;
        if (!reader.ReadU32(optionLv) || !reader.ReadU32(npcIcon) || !reader.ReadU32(rawScore) ||
            !reader.ReadU32(soldierId) || !reader.ReadU16(descCount)) return false;
        for (uint16_t descIndex = 0; descIndex < descCount; ++descIndex) {
            if (!reader.SkipUtf()) return false;
        }
        if (!reader.SkipUtf() || !reader.SkipUtf()) return false;
        const BYTE* optionBuffName = nullptr;
        uint16_t optionBuffLength = 0;
        if (!reader.ReadUtf(optionBuffName, optionBuffLength)) return false;
        if (g_optionCount < _countof(g_options)) {
            PanelOption& option = g_options[g_optionCount++];
            option.optionLv = optionLv;
            option.score = static_cast<int32_t>(rawScore);
            CopyUtfToWide(optionBuffName, optionBuffLength, option.buffName, _countof(option.buffName));
        }
        if (!reader.Skip(12) || !reader.SkipUtf()) return false;
    }
    uint32_t totalScore = 0;
    if (!reader.SkipUtf() || !reader.ReadU32(currentScore) || !reader.ReadU32(totalScore)) return false;
    // 依 AS 結構跳過中段列表，讀取第 22 個參數 powerRecoverPeriod。
    auto skipUtfList = [&reader](uint16_t count) {
        for (uint16_t index = 0; index < count; ++index) {
            if (!reader.SkipUtf()) return false;
        }
        return true;
    };
    uint16_t listCount = 0;
    if (!reader.ReadU16(listCount)) return false;
    for (uint16_t index = 0; index < listCount; ++index) {
        uint32_t ignored = 0;
        uint16_t descCount = 0;
        if (!reader.SkipUtf() || !reader.ReadU32(ignored) || !reader.ReadU32(ignored) ||
            !reader.ReadU16(descCount)) return false;
        if (!skipUtfList(descCount) || !reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    if (!reader.ReadU16(listCount)) return false;
    for (uint16_t index = 0; index < listCount; ++index) {
        BYTE ignoredByte = 0;
        uint16_t bonusCount = 0;
        uint32_t ignored = 0;
        if (!reader.ReadByte(ignoredByte) || !reader.ReadU16(bonusCount)) return false;
        for (uint16_t bonusIndex = 0; bonusIndex < bonusCount; ++bonusIndex) {
            uint16_t ignored16 = 0;
            if (!reader.ReadU16(ignored16) || !reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
        }
        if (!reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    if (!reader.ReadU16(listCount)) return false;
    for (uint16_t index = 0; index < listCount; ++index) {
        BYTE notify = 0;
        BYTE sweep = 0;
        uint32_t ignored = 0;
        uint16_t rowCount = 0;
        if (!reader.ReadByte(notify) || !reader.ReadU32(ignored) || !reader.ReadU16(rowCount)) return false;
        for (uint16_t rowIndex = 0; rowIndex < rowCount; ++rowIndex) {
            if (!reader.ReadU32(ignored) || !reader.ReadU32(ignored) ||
                !reader.ReadU32(ignored) || !reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
        }
        if (!reader.ReadU32(ignored) || !reader.ReadU32(ignored) || !reader.ReadByte(sweep) ||
            !reader.SkipUtf() || !reader.SkipUtf() || !reader.SkipUtf()) return false;
        if (index == 0) {
            onSweep = sweep != 0 ? 1 : 0;
        }
    }
    BYTE ignoredByte = 0;
    BYTE onSegPrizeByte = 0;
    BYTE segPrizedByte = 0;
    uint16_t limitCount = 0;
    if (!reader.ReadByte(onSegPrizeByte) || !reader.ReadByte(segPrizedByte) ||
        !reader.ReadU16(limitCount)) return false;
    onSegPrize = onSegPrizeByte != 0 ? 1 : 0;
    segPrized = segPrizedByte != 0 ? 1 : 0;
    for (uint16_t index = 0; index < limitCount; ++index) {
        uint16_t ignored16 = 0;
        uint32_t ignored = 0;
        if (!reader.ReadU16(ignored16) || !reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    if (!reader.ReadU32(ignored) || !reader.ReadByte(ignoredByte) ||
        !reader.ReadU32(ignored) || !reader.ReadU32(ignored) || !reader.ReadU32(ignored) ||
        !reader.ReadU16(listCount) || !skipUtfList(listCount) ||
        !reader.ReadU32(powerRecoverPeriod) || !reader.SkipUtf()) return false;
    // 依需求積分（abs(score)）由低到高排序，選獎勵時從最低積分優先
    std::sort(g_options, g_options + g_optionCount,
        [](const PanelOption& a, const PanelOption& b) {
            const int64_t costA = a.score < 0 ? -static_cast<int64_t>(a.score) : a.score;
            const int64_t costB = b.score < 0 ? -static_cast<int64_t>(b.score) : b.score;
            if (costA != costB) return costA < costB;
            return a.optionLv < b.optionLv;
        });
    return true;
}

bool ParseRole(PacketReader& reader, Hero* hero)
{
    uint32_t ignored = 0;
    uint16_t ignored16 = 0;
    uint16_t tacticCount = 0;
    if (!reader.SkipUtf() || !reader.ReadU32(ignored)) return false;
    uint32_t currentHp = 0;
    uint32_t hpMax = 0;
    if (!reader.ReadU32(currentHp) || !reader.ReadU32(hpMax) || !reader.ReadU32(ignored) ||
        !reader.ReadU16(ignored16) || !reader.SkipUtf() || !reader.ReadU16(tacticCount)) return false;
    for (uint16_t index = 0; index < tacticCount; ++index) {
        if (!reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    if (!reader.ReadU32(ignored)) return false;
    const BYTE* extra = nullptr;
    uint16_t extraLength = 0;
    if (!reader.ReadUtf(extra, extraLength)) return false;
    if (hero) {
        hero->currentHp = currentHp;
        hero->hpMax = hpMax;
        return ParseHeroExtra(extra, extraLength, *hero);
    }
    return true;
}

bool ParseFormation(const BYTE* payload, uint32_t payloadLength, BYTE& offon,
    uint32_t& battleId, Hero* heroes, size_t& heroCount)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t ownCount = 0;
    uint16_t enemyCount = 0;
    if (!reader.ReadByte(offon) || !reader.ReadU16(ownCount)) return false;
    heroCount = 0;
    for (uint16_t index = 0; index < ownCount; ++index) {
        Hero parsed{};
        if (!ParseRole(reader, &parsed)) return false;
        if (heroCount < kMaxHeroes) heroes[heroCount++] = parsed;
    }
    if (!reader.ReadU16(enemyCount)) return false;
    for (uint16_t index = 0; index < enemyCount; ++index) {
        if (!ParseRole(reader, nullptr)) return false;
    }
    return reader.ReadU32(battleId) && reader.SkipUtf();
}

bool ParseRecoveryFormation(const BYTE* payload, uint32_t payloadLength,
    uint32_t& recoverType, Hero* heroes, size_t& heroCount, uint32_t& recoverRate)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU32(recoverType) || !reader.ReadU16(count)) return false;
    heroCount = 0;
    for (uint16_t index = 0; index < count; ++index) {
        Hero hero{};
        if (!ParseRole(reader, &hero)) return false;
        if (heroCount < kMaxHeroes) heroes[heroCount++] = hero;
    }
    return reader.ReadU32(recoverRate) && reader.SkipUtf();
}

bool ParseBuffSelection(const BYTE* payload, uint32_t payloadLength, wchar_t* selectedName,
    size_t nameCapacity, uint32_t& replaceTemplateId)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t selectedCount = 0;
    uint16_t currentCount = 0;
    if (!reader.ReadU16(selectedCount)) return false;
    for (uint16_t index = 0; index < selectedCount; ++index) {
        if (!SkipBuff(reader, index == 0 ? selectedName : nullptr, nameCapacity, nullptr)) return false;
    }
    if (!reader.ReadU16(currentCount)) return false;
    replaceTemplateId = 0;
    for (uint16_t index = 0; index < currentCount; ++index) {
        if (!SkipBuff(reader, nullptr, 0, index == 0 ? &replaceTemplateId : nullptr)) return false;
    }
    return reader.SkipUtf();
}

struct BattleResultSearch
{
    DWORD processId = 0;
    bool clicked = false;
};

BOOL CALLBACK FindBattleResultButton(HWND hwnd, LPARAM context)
{
    auto* search = reinterpret_cast<BattleResultSearch*>(context);
    if (!search || !hwnd || !IsWindowVisible(hwnd)) return TRUE;

    DWORD ownerPid = 0;
    GetWindowThreadProcessId(hwnd, &ownerPid);
    if (ownerPid != search->processId) return TRUE;

    if (GetWindow(hwnd, GW_CHILD)) {
        EnumChildWindows(hwnd, [](HWND child, LPARAM childContext) -> BOOL {
            auto* state = reinterpret_cast<BattleResultSearch*>(childContext);
            if (!state || !IsWindowVisible(child) || !IsWindowEnabled(child)) return TRUE;

            wchar_t className[64]{};
            GetClassNameW(child, className, _countof(className));
            if (_wcsicmp(className, L"Button") != 0) return TRUE;

            wchar_t text[64]{};
            GetWindowTextW(child, text, _countof(text));
            if (_wcsicmp(text, L"確定") != 0 &&
                _wcsicmp(text, L"确定") != 0 &&
                _wcsicmp(text, L"OK") != 0) return TRUE;

            SendMessageW(child, BM_CLICK, 0, 0);
            state->clicked = true;
            return FALSE;
        }, context);
    }

    return search->clicked ? FALSE : TRUE;
}

bool TryClickBattleResultConfirm()
{
    BattleResultSearch search{ GetCurrentProcessId(), false };
    EnumWindows(FindBattleResultButton, reinterpret_cast<LPARAM>(&search));
    return search.clicked;
}

void PauseForReset()
{
    InterlockedExchange(&g_battleActive, 0);
    InterlockedExchange(&g_battleInfoSeen, 0);
    InterlockedExchange(&g_battleLogQueued, 0);
    InterlockedExchange(&g_fastBattleRetrySent, 0);
    InterlockedExchange(&g_battleStartTick, 0);
    InterlockedExchange(&g_battleResultCloseDeadline, 0);
    InterlockedExchange(&g_weeklyPaused, 1);
    InterlockedExchange(&g_state, kIdle);
}

void ResetTransient()
{
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextTick, 0);
    InterlockedExchange(&g_pendingLog, 0);
    InterlockedExchange(&g_battleActive, 0);
    InterlockedExchange(&g_battleInfoSeen, 0);
    InterlockedExchange(&g_battleLogQueued, 0);
    InterlockedExchange(&g_fastBattleRetrySent, 0);
    InterlockedExchange(&g_battleStartTick, 0);
    InterlockedExchange(&g_battleResultCloseDeadline, 0);
    g_heroCount = 0;
    g_lastBuffLogStage[0] = L'\0';
    g_lastBuffLogText[0] = L'\0';
    InterlockedExchange(&g_selectionTry, 0);
    g_selectionStageText[0] = L'\0';
    InterlockedExchange(&g_selectionRaidType, 0);
}

void QueueBuffLogOnce()
{
    if (wcscmp(g_lastBuffLogStage, g_stageText) == 0 &&
        wcscmp(g_lastBuffLogText, g_buffText) == 0) {
        return;
    }
    wcscpy_s(g_lastBuffLogStage, g_stageText);
    wcscpy_s(g_lastBuffLogText, g_buffText);
    InterlockedExchange(&g_pendingLog, 2);
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_wasEnabled, enabled ? 1 : 0);
    InterlockedExchange(&g_weeklyPaused, 0);
    InterlockedExchange(&g_dailyPauseDate, 0);
    ResetTransient();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!IsEnabled()) return;
    const uint32_t packetOpcode = opcode & 0xFFFF;
    const DWORD now = GetGameTick();
    if (packetOpcode == 0x1464 && g_battleActive != 0) {
        InterlockedExchange(&g_battleActive, 0);
        InterlockedExchange(&g_battleInfoSeen, 0);
        InterlockedExchange(&g_battleLogQueued, 0);
        InterlockedExchange(&g_fastBattleRetrySent, 0);
        InterlockedExchange(&g_battleStartTick, 0);
        InterlockedExchange(&g_battleResultCloseDeadline, static_cast<LONG>(now + 5000));
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + 500));
        InterlockedExchange(&g_state, kCloseBattleResult);
        return;
    }
    // 巔峰逐鹿的通用進戰回包是 1460 GC_ENTER_BATTLEFIELD。
    // 1468 battleType=37 保留為相容條件；LOG 只在這兩種確認回包後排入。
    const bool enterBattlefield = packetOpcode == 0x1460;
    const bool dianfengBattleInfo = packetOpcode == 0x1468 &&
        payload && payloadLength >= 9 && payload[8] == 37;
    if (g_battleActive != 0 && g_state == kWaitingBattle &&
        (enterBattlefield || dianfengBattleInfo)) {
        InterlockedExchange(&g_battleInfoSeen, 1);
        if (InterlockedCompareExchange(&g_battleLogQueued, 1, 0) == 0) {
            InterlockedExchange(&g_pendingLog, 1);
        }
        return;
    }
    if (packetOpcode == 0x52BA) {
        const LONG priorState = g_state;
        uint32_t raidType = 0;
        uint32_t currentPower = 0;
        uint32_t resetSeconds = 0;
        uint16_t optionCount = 0;
        uint32_t currentScore = 0;
        uint32_t powerRecoverPeriod = 0;
        uint32_t onSegPrize = 0;
        uint32_t segPrized = 0;
        uint32_t onSweep = 0;
        if (!ParsePanel(payload, payloadLength, raidType, currentPower, resetSeconds,
                optionCount, currentScore, powerRecoverPeriod, onSegPrize, segPrized, onSweep)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        const DWORD boundedSeconds = resetSeconds > kMaxResetSeconds ? kMaxResetSeconds : resetSeconds;
        InterlockedExchange(&g_resetDeadlineTick, static_cast<LONG>(now + boundedSeconds * 1000));
        if (raidType != 2) {
            g_lastBuffLogStage[0] = L'\0';
            g_lastBuffLogText[0] = L'\0';
        }
        if (priorState == kWaitingPanel && g_battleActive != 0) {
            const bool sameStage = wcscmp(g_stageText, g_battleStageText) == 0;
            const bool insideRetryWindow = g_battleStartTick != 0 &&
                now - static_cast<DWORD>(g_battleStartTick) <= 120000;
            if (sameStage && insideRetryWindow && g_battleInfoSeen != 0 &&
                InterlockedCompareExchange(&g_fastBattleRetrySent, 1, 0) == 0) {
                InterlockedExchange(&g_state, kSendFastBattleRetry);
                return;
            }
            InterlockedExchange(&g_battleActive, 0);
            InterlockedExchange(&g_battleInfoSeen, 0);
            InterlockedExchange(&g_battleLogQueued, 0);
            InterlockedExchange(&g_battleStartTick, 0);
        }
        if (onSegPrize != 0) {
            if (segPrized == 0) {
                InterlockedExchange(&g_state, kSendSegPrize);
            } else {
                InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
                InterlockedExchange(&g_state, kIdle);
            }
            return;
        }
        if (onSweep != 0) {
            InterlockedExchange(&g_state, kSendStartSweep);
            return;
        }
        if (currentPower == 0) {
            SYSTEMTIME localTime{};
            GetLocalTime(&localTime);
            InterlockedExchange(&g_dailyPauseDate, DateKey(localTime));
            InterlockedExchange(&g_state, kIdle);
            return;
        }
        if (currentPower < kMinChallengePower) {
            const DWORD recoverSeconds = powerRecoverPeriod != 0
                ? powerRecoverPeriod : kDefaultPowerRecoverSeconds;
            DWORD waitSeconds = (kMinChallengePower - currentPower) * recoverSeconds;
            if (waitSeconds < 30) waitSeconds = 30;
            if (waitSeconds > 600) waitSeconds = 600;
            InterlockedExchange(&g_battleActive, 0);
            InterlockedExchange(&g_battleInfoSeen, 0);
            InterlockedExchange(&g_battleLogQueued, 0);
            InterlockedExchange(&g_fastBattleRetrySent, 0);
            InterlockedExchange(&g_battleStartTick, 0);
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + waitSeconds * 1000));
            InterlockedExchange(&g_state, kIdle);
            return;
        }
        if (optionCount == 0 || g_optionCount == 0) {
            PauseForReset();
            return;
        }
        if (raidType == 1) {
            // 難度選擇：重置獎勵重試狀態，選第一個（最低難度）
            InterlockedExchange(&g_selectionTry, 0);
            g_selectionStageText[0] = L'\0';
            InterlockedExchange(&g_selectionRaidType, 0);
            InterlockedExchange(&g_selectedOption, static_cast<LONG>(g_options[0].optionLv));
            InterlockedExchange(&g_selectionMode, 1);
            InterlockedExchange(&g_state, kSendSelection);
            return;
        }
        // raidType 2/3：獎勵／恢復選擇，依需求積分由低到高；卡住則重試同一項、再卡則遞進下一項
        if (wcscmp(g_selectionStageText, g_stageText) != 0 ||
            g_selectionRaidType != static_cast<LONG>(raidType)) {
            wcscpy_s(g_selectionStageText, g_stageText);
            InterlockedExchange(&g_selectionRaidType, static_cast<LONG>(raidType));
            InterlockedExchange(&g_selectionTry, 0);
        }
        uint32_t affordableLv[16]{};
        size_t affordableCount = 0;
        for (size_t index = 0; index < g_optionCount; ++index) {
            const int64_t cost = g_options[index].score < 0 ?
                -static_cast<int64_t>(g_options[index].score) : g_options[index].score;
            if (cost <= static_cast<int64_t>(currentScore)) {
                if (affordableCount < _countof(affordableLv)) {
                    affordableLv[affordableCount++] = g_options[index].optionLv;
                }
            }
        }
        if (affordableCount == 0) {
            InterlockedExchange(&g_pendingLog, 3);
            InterlockedExchange(&g_state, kSendRecoverySkip);
            return;
        }
        const LONG tryIndex = g_selectionTry;
        const size_t optionIndex = static_cast<size_t>(tryIndex) / 2;
        if (optionIndex >= affordableCount) {
            InterlockedExchange(&g_pendingLog, 3);
            InterlockedExchange(&g_state, kSendRecoverySkip);
            return;
        }
        const uint32_t chosenLv = affordableLv[optionIndex];
        InterlockedExchange(&g_selectedOption, static_cast<LONG>(chosenLv));
        InterlockedExchange(&g_selectionMode, static_cast<LONG>(raidType));
        if (raidType == 2) {
            for (size_t index = 0; index < g_optionCount; ++index) {
                if (g_options[index].optionLv == chosenLv) {
                    wcscpy_s(g_buffText, g_options[index].buffName[0] ? g_options[index].buffName : L"?");
                    break;
                }
            }
        }
        InterlockedExchange(&g_selectionTry, tryIndex + 1);
        InterlockedExchange(&g_state, kSendSelection);
        return;
    }
    if (packetOpcode == 0x52BC) {
        BYTE offon = 0;
        uint32_t battleId = 0;
        Hero heroes[kMaxHeroes]{};
        size_t heroCount = 0;
        if (!ParseFormation(payload, payloadLength, offon, battleId, heroes, heroCount)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        // 戰前及保存陣容統一使用當前兵力高到低的順序。
        std::stable_sort(heroes, heroes + heroCount, [](const Hero& left, const Hero& right) {
            const bool leftUsable = left.currentHp != 0 && !left.disabled;
            const bool rightUsable = right.currentHp != 0 && !right.disabled;
            if (leftUsable != rightUsable) return leftUsable;
            if (left.currentHp != right.currentHp) return left.currentHp > right.currentHp;
            if (left.uuidHigh != right.uuidHigh) return left.uuidHigh < right.uuidHigh;
            return left.uuidLow < right.uuidLow;
        });
        size_t usableCount = 0;
        for (size_t index = 0; index < heroCount; ++index) {
            if (heroes[index].currentHp != 0 && !heroes[index].disabled) ++usableCount;
        }
        if (usableCount == 0) {
            PauseForReset();
            return;
        }
        memcpy(g_heroes, heroes, sizeof(heroes));
        g_heroCount = heroCount;
        InterlockedExchange(&g_battleId, static_cast<LONG>(battleId));
        if (g_state == kWaitingFormationSave) {
            InterlockedExchange(&g_state, kRepeatChallenge);
        } else if (offon == 0) {
            InterlockedExchange(&g_state, kSendFormation);
        } else {
            InterlockedExchange(&g_state, kStartBattle);
        }
        return;
    }
    if (packetOpcode == 0x52BE) {
        uint32_t replaceTemplateId = 0;
        wchar_t selectedName[128]{};
        if (!ParseBuffSelection(payload, payloadLength, selectedName, _countof(selectedName), replaceTemplateId)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        if (selectedName[0]) wcscpy_s(g_buffText, selectedName);
        if (g_state == kWaitingBuffReplace) {
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
            InterlockedExchange(&g_state, kWaitingBattle);
        } else if (replaceTemplateId != 0) {
            InterlockedExchange(&g_replaceTemplateId, static_cast<LONG>(replaceTemplateId));
            InterlockedExchange(&g_state, kSendBuffReplace);
        } else {
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
            InterlockedExchange(&g_state, kWaitingBattle);
        }
        return;
    }
    if (packetOpcode == 0x52C0 && g_state == kWaitingRecovery) {
        uint32_t recoverType = 0;
        uint32_t recoverRate = 0;
        Hero heroes[kMaxHeroes]{};
        size_t heroCount = 0;
        if (!ParseRecoveryFormation(payload, payloadLength, recoverType, heroes, heroCount, recoverRate)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        uint32_t target = 0;
        bool hasTarget = false;
        if (recoverType == 2) {
            // 全體恢復：52C1(0)
            target = 0;
            hasTarget = true;
        } else if (recoverType == 3) {
            // 復活：第一個陣亡武將 (currentHp == 0)
            for (size_t index = 0; index < heroCount; ++index) {
                if (heroes[index].currentHp == 0 && !heroes[index].disabled) {
                    target = heroes[index].heroId;
                    hasTarget = true;
                    break;
                }
            }
        } else if (recoverType == 1) {
            // 治療：第一個受傷武將 (0 < currentHp < hpMax)
            for (size_t index = 0; index < heroCount; ++index) {
                if (heroes[index].currentHp > 0 &&
                    heroes[index].hpMax > heroes[index].currentHp &&
                    !heroes[index].disabled) {
                    target = heroes[index].heroId;
                    hasTarget = true;
                    break;
                }
            }
        }
        if (hasTarget) {
            // 恢復選項成功命中（有可恢復武將）：重置選獎勵重試計數，下一輪恢復仍從最低積分選
            InterlockedExchange(&g_selectionTry, 0);
            InterlockedExchange(&g_recoverTarget, static_cast<LONG>(target));
            InterlockedExchange(&g_recoverType, static_cast<LONG>(recoverType));
            InterlockedExchange(&g_pendingLog, 4);
            InterlockedExchange(&g_state, kSendRecover);
        } else {
            size_t aliveCount = 0;
            for (size_t index = 0; index < heroCount; ++index) {
                if (heroes[index].currentHp != 0 && !heroes[index].disabled) ++aliveCount;
            }
            if (heroCount != 0 && aliveCount == 0) {
                PauseForReset();
            } else {
                InterlockedExchange(&g_state, kSendRecoverySkip);
            }
        }
    }
}

void DrainPendingLog()
{
    const LONG pending = InterlockedExchange(&g_pendingLog, 0);
    if (pending == 1) {
        GameLog::Write(L"\x5DD4\x5CF0\x9010\x9E7F \x6311\x6230 %s", g_stageText);
    } else if (pending == 2) {
        GameLog::Write(L"\x5DD4\x5CF0\x9010\x9E7F \x9078\x64C7 %s", g_buffText);
    } else if (pending == 3) {
        GameLog::Write(L"\x9010\x9E7F\x5DD4\x5CF0 \x7A4D\x5206\x4E0D\x8DB3");
    } else if (pending == 4) {
        const LONG recoverType = g_recoverType;
        if (recoverType == 3) {
            GameLog::Write(L"\x5DD4\x5CF0\x9010\x9E7F \x5FA9\x6D3B");
        } else if (recoverType == 2) {
            GameLog::Write(L"\x5DD4\x5CF0\x9010\x9E7F \x5168\x9AD4\x6062\x5FA9");
        } else {
            GameLog::Write(L"\x5DD4\x5CF0\x9010\x9E7F \x6CBB\x7642");
        }
    }
}

void QueryPanel(DWORD now)
{
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(&g_state, kWaitingPanel);
    SendPacket(0x52B9, nullptr, 0);
}

void TickImpl()
{
    DrainPendingLog();
    if (!IsEnabled()) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) ResetTransient();
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) ResetTransient();
    const DWORD now = GetGameTick();

    if (g_weeklyPaused) {
        if (!TickReached(now, g_resetDeadlineTick)) return;
        InterlockedExchange(&g_weeklyPaused, 0);
        InterlockedExchange(&g_resetDeadlineTick, 0);
    }
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    const LONG today = DateKey(localTime);
    if (g_dailyPauseDate == today) return;
    if (g_dailyPauseDate != 0 && g_dailyPauseDate != today) InterlockedExchange(&g_dailyPauseDate, 0);

    LONG state = g_state;
    if ((state == kWaitingPanel || state == kWaitingFormation || state == kWaitingFormationSave ||
            state == kWaitingBuffList || state == kWaitingBuffReplace ||
            state == kWaitingRecovery) && TickReached(now, g_deadlineTick)) {
        InterlockedExchange(&g_state, kIdle);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        state = kIdle;
    }
    if (state == kSendSelection) {
        const LONG mode = g_selectionMode;
        BYTE payload[4]{};
        BYTE* cursor = payload;
        WriteU32(cursor, static_cast<uint32_t>(g_selectedOption));
        if (mode == 2) {
            QueueBuffLogOnce();
        }
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state,
            mode == 2 ? kWaitingBuffList : (mode == 3 ? kWaitingRecovery : kWaitingFormation));
        SendPacket(0x52BB, payload, sizeof(payload));
        return;
    }
    if (state == kSendRecoverySkip) {
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x52C4, nullptr, 0);
        return;
    }
    if (state == kSendSegPrize) {
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x52C2, nullptr, 0);
        return;
    }
    if (state == kSendStartSweep) {
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x52C3, nullptr, 0);
        return;
    }
    if (state == kCloseBattleResult) {
        if (!TickReached(now, g_nextTick)) return;
        if (TryClickBattleResultConfirm() ||
            TickReached(now, g_battleResultCloseDeadline)) {
            InterlockedExchange(&g_battleResultCloseDeadline, 0);
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + 1000));
            InterlockedExchange(&g_state, kWaitingBattle);
        } else {
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + 500));
        }
        return;
    }
    if (state == kSendRecover) {
        BYTE payload[4]{};
        BYTE* cursor = payload;
        WriteU32(cursor, static_cast<uint32_t>(g_recoverTarget));
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x52C1, payload, sizeof(payload));
        return;
    }
    if (state == kSendFastBattleRetry) {
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kBattlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x37A4, nullptr, 0);
        return;
    }
    if (state == kSendFormation) {
        BYTE payload[2 + kMaxHeroes * 4 + 4]{};
        BYTE* cursor = payload;
        WriteU16(cursor, static_cast<uint16_t>(g_heroCount));
        for (size_t index = 0; index < g_heroCount; ++index) WriteU32(cursor, g_heroes[index].heroId);
        WriteU32(cursor, static_cast<uint32_t>(g_selectedOption));
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, kWaitingFormationSave);
        SendPacket(0x52BD, payload, static_cast<uint32_t>(cursor - payload));
        return;
    }
    if (state == kRepeatChallenge) {
        BYTE payload[4]{};
        BYTE* cursor = payload;
        WriteU32(cursor, static_cast<uint32_t>(g_selectedOption));
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, kWaitingFormation);
        SendPacket(0x52BB, payload, sizeof(payload));
        return;
    }
    if (state == kStartBattle) {
        BYTE payload[4 + 1 + 2 + kMaxHeroes * 8]{};
        BYTE* cursor = payload;
        WriteU32(cursor, static_cast<uint32_t>(g_battleId));
        *cursor++ = 37;
        BYTE* countCursor = cursor;
        cursor += 2;
        uint16_t usableCount = 0;
        for (size_t index = 0; index < g_heroCount; ++index) {
            const Hero& hero = g_heroes[index];
            if (hero.currentHp == 0 || hero.disabled) continue;
            WriteU32(cursor, hero.uuidHigh);
            WriteU32(cursor, hero.uuidLow);
            ++usableCount;
        }
        WriteU16(countCursor, usableCount);
        if (usableCount == 0) {
            PauseForReset();
            return;
        }
        wcscpy_s(g_battleStageText, g_stageText);
        InterlockedExchange(&g_battleActive, 1);
        InterlockedExchange(&g_battleInfoSeen, 0);
        InterlockedExchange(&g_battleLogQueued, 0);
        InterlockedExchange(&g_fastBattleRetrySent, 0);
        InterlockedExchange(&g_battleStartTick, static_cast<LONG>(now));
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kBattlePollMs));
        InterlockedExchange(&g_state, kWaitingBattle);
        SendPacket(0x145A, payload, static_cast<uint32_t>(cursor - payload));
        SendPacket(0x37A4, nullptr, 0);
        return;
    }
    if (state == kSendBuffReplace) {
        BYTE payload[4]{};
        BYTE* cursor = payload;
        WriteU32(cursor, static_cast<uint32_t>(g_replaceTemplateId));
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, kWaitingBuffReplace);
        SendPacket(0x52BF, payload, sizeof(payload));
        return;
    }
    if (state == kWaitingBattle) {
        if (TickReached(now, g_nextTick)) QueryPanel(now);
        return;
    }
    if (state == kIdle && TickReached(now, g_nextTick)) QueryPanel(now);
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) return;
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace HuanJing
{
constexpr DWORD kIdlePollMs = 3000;
constexpr DWORD kResponseTimeoutMs = 15000;
constexpr DWORD kMoveStepDelayMs = 1200;
constexpr DWORD kFastBattleDelayMs = 2000;
constexpr DWORD kAfterBattleDelayMs = 1800;
constexpr DWORD kNoCandidateDelayMs = 30000;
constexpr size_t kMaxCityId = 4095;
constexpr size_t kMaxHeroes = 16;
// 幻境難度：普通/中級/高級，grade 1~3（49D8 回包會給「有無下一難度」，此為後備上限）
constexpr LONG kMaxDreamGrade = 3;
constexpr DWORD kNoCandidateBackoffMinMs = 3000;
constexpr DWORD kNoCandidateBackoffMaxMs = 300000;
constexpr DWORD kSkipLogRepeatMs = 10000;

enum State : LONG
{
    kIdle = 0,
    kWaitingMap = 1,
    kWaitingProgressReward = 2,
    kWaitingPreview = 3,
    kWaitingCityInfo = 4,
    kWaitingMoveAck = 5,
    kMoveStepDelay = 6,
    kWaitingBattleInfo = 7,
    kFastBattleDelay = 8,
    kWaitingTreasure = 9,
    kRefreshAfterBattle = 10
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t size)
    {
        if (!cursor || size > static_cast<size_t>(end - cursor)) return false;
        cursor += size;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

struct Candidate
{
    uint32_t cityId = 0;
    std::vector<uint16_t> path;
};

struct HeroUuid
{
    BYTE bytes[8]{};
};

volatile LONG g_tickRunning = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_state = kIdle;
volatile LONG g_nextTick = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_grade = 0;
volatile LONG g_currentCity = 0;
volatile LONG g_currentTimes = -1;
volatile LONG g_haveMap = 0;
volatile LONG g_haveCurrentCity = 0;
volatile LONG g_progressReward = 0;
volatile LONG g_checkingCity = 0;
volatile LONG g_moveTarget = 0;
volatile LONG g_battleId = 0;
volatile LONG g_dailyPauseDate = 0;
volatile LONG g_timesExhausted = 0;
volatile LONG g_hasNextGrade = -1; // 49D8 回包：是否有下一難度（-1 未知，0 無，1 有）
volatile LONG g_passLogGrade = -1; // 49D8 節流 Log：上次記錄的 grade
volatile LONG g_passLogHasNext = -1; // 49D8 節流 Log：上次記錄的 hasNext
volatile LONG g_passLogTick = 0; // 49D8 節流 Log：上次記錄的 tick
volatile LONG g_parseErrors = 0;
volatile LONG g_routerHits = 0;
volatile LONG g_roadLoaded = 0;
volatile LONG g_roadLoadFailed = 0;
volatile LONG g_roadLastError = 0;
volatile LONG g_testBypassReady = 0;
volatile LONG g_testMoveSends = 0;
volatile LONG g_testStepSends = 0;
volatile LONG g_testBattleInfoSends = 0;
volatile LONG g_testStartBattleSends = 0;
volatile LONG g_testBattleEnds = 0;
volatile LONG g_noCandidateBackoff = kNoCandidateBackoffMinMs;
volatile LONG g_skipLogCity = 0;
volatile LONG g_skipLogTick = 0;
volatile LONG g_queryLogCity = 0;
volatile LONG g_queryLogTick = 0;
// 已領取過的累積通關獎勵檔位（cityNum = 累計佔領城市數），防伺服器更新延遲導致重複領取
BYTE g_claimedProgress[kMaxCityId + 1]{};
std::vector<uint16_t> g_adjacency[kMaxCityId + 1];
BYTE g_cityUnlocked[kMaxCityId + 1]{};
BYTE g_cityCountry[kMaxCityId + 1]{};
BYTE g_cityOccupied[kMaxCityId + 1]{};
wchar_t g_cityNames[kMaxCityId + 1][32]{};
volatile LONG g_cityNamesLoaded = 0;
volatile LONG g_cityNamesLoadFailed = 0;
BYTE g_myCountry = 0;
std::vector<Candidate> g_candidates;
std::vector<uint16_t> g_movePath;
size_t g_moveIndex = 0;
HeroUuid g_heroes[kMaxHeroes]{};
size_t g_heroCount = 0;
SRWLOCK g_lock = SRWLOCK_INIT;

bool IsEnabled()
{
    if (TaskDispatchUi::g_huanJingSwitch == 0 || g_mainBase == 0) {
        return false;
    }
    return *reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x230284) != 0;
}

bool TickReached(DWORD now, LONG target)
{
    return target == 0 || static_cast<LONG>(now - static_cast<DWORD>(target)) >= 0;
}

LONG DateKey(const SYSTEMTIME& time)
{
    return static_cast<LONG>(time.wYear * 10000 + time.wMonth * 100 + time.wDay);
}

void WriteU16(BYTE*& cursor, uint16_t value)
{
    *cursor++ = static_cast<BYTE>((value >> 8) & 0xFF);
    *cursor++ = static_cast<BYTE>(value & 0xFF);
}

void WriteU32(BYTE*& cursor, uint32_t value)
{
    *cursor++ = static_cast<BYTE>((value >> 24) & 0xFF);
    *cursor++ = static_cast<BYTE>((value >> 16) & 0xFF);
    *cursor++ = static_cast<BYTE>((value >> 8) & 0xFF);
    *cursor++ = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void SendOneU32(uint32_t opcode, uint32_t value)
{
    BYTE payload[4]{};
    BYTE* cursor = payload;
    WriteU32(cursor, value);
    SendPacket(opcode, payload, sizeof(payload));
}

void SendTwoU32(uint32_t opcode, uint32_t first, uint32_t second)
{
    BYTE payload[8]{};
    BYTE* cursor = payload;
    WriteU32(cursor, first);
    WriteU32(cursor, second);
    SendPacket(opcode, payload, sizeof(payload));
}

void SetWaiting(State state, DWORD now, DWORD timeout = kResponseTimeoutMs)
{
    InterlockedExchange(&g_state, state);
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + timeout));
}

void ResetTransient()
{
    AcquireSRWLockExclusive(&g_lock);
    g_candidates.clear();
    g_movePath.clear();
    g_moveIndex = 0;
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_nextTick, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_grade, 0);
    InterlockedExchange(&g_currentCity, 0);
    InterlockedExchange(&g_currentTimes, -1);
    InterlockedExchange(&g_haveMap, 0);
    InterlockedExchange(&g_haveCurrentCity, 0);
    InterlockedExchange(&g_progressReward, 0);
    InterlockedExchange(&g_checkingCity, 0);
    InterlockedExchange(&g_moveTarget, 0);
    InterlockedExchange(&g_battleId, 0);
    InterlockedExchange(&g_noCandidateBackoff, static_cast<LONG>(kNoCandidateBackoffMinMs));
    InterlockedExchange(&g_hasNextGrade, -1);
    std::memset(g_claimedProgress, 0, sizeof(g_claimedProgress));
}

bool AppendRoadEdge(uint16_t first, uint16_t second)
{
    if (first == 0 || second == 0 || first > kMaxCityId || second > kMaxCityId) return false;
    g_adjacency[first].push_back(second);
    g_adjacency[second].push_back(first);
    return true;
}

bool ParseRoadBytes(const char* data, size_t size)
{
    if (!data || size == 0) return false;
    size_t edgeCount = 0;
    const char* cursor = data;
    const char* end = data + size;
    static constexpr char marker[] = "city=\"";
    while (cursor + sizeof(marker) < end) {
        const char* found = std::strstr(cursor, marker);
        if (!found || found >= end) break;
        const char* number = found + sizeof(marker) - 1;
        uint32_t first = 0;
        uint32_t second = 0;
        bool firstDigit = false;
        while (number < end && *number >= '0' && *number <= '9') {
            firstDigit = true;
            first = first * 10 + static_cast<uint32_t>(*number++ - '0');
        }
        if (!firstDigit || number >= end || *number++ != '-') {
            cursor = found + 1;
            continue;
        }
        bool secondDigit = false;
        while (number < end && *number >= '0' && *number <= '9') {
            secondDigit = true;
            second = second * 10 + static_cast<uint32_t>(*number++ - '0');
        }
        if (secondDigit && AppendRoadEdge(static_cast<uint16_t>(first), static_cast<uint16_t>(second))) {
            ++edgeCount;
        }
        cursor = number;
    }
    return edgeCount > 0;
}

std::wstring ExecutableDirectory()
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return std::wstring();
        }
        if (length < buffer.size() - 1) {
            std::wstring path(buffer.data(), length);
            const size_t slash = path.find_last_of(L"\\/");
            return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
        }
        if (buffer.size() >= 32768) {
            return std::wstring();
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring BuildLocalDreamlandPath(const wchar_t* fileName)
{
    const std::wstring root = ExecutableDirectory();
    if (root.empty() || !fileName || !*fileName) return std::wstring();
    std::wstring path = root;
    if (path.back() != L'\\' && path.back() != L'/') {
        path += L'\\';
    }
    path += L"dreamland\\";
    path += fileName;
    return path;
}

HANDLE OpenLocalDreamlandConfig(const wchar_t* fileName)
{
    const std::wstring path = BuildLocalDreamlandPath(fileName);
    if (path.empty()) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    return CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
}

bool LoadRoadGraph()
{
    if (g_roadLoaded != 0) return true;

    HANDLE file = OpenLocalDreamlandConfig(L"road.xml");
    if (file == INVALID_HANDLE_VALUE) {
        InterlockedExchange(&g_roadLoadFailed, 1);
        const DWORD openError = GetLastError();
        const LONG errorKey = static_cast<LONG>(openError == 0 ? ERROR_FILE_NOT_FOUND : openError);
        if (InterlockedExchange(&g_roadLastError, errorKey) != errorKey) {
            GameLog::Write(L"\x5E7B\x5883\xFF1A\x7121\x6CD5\x8B80\x53D6 road.xml");
        }
        return false;
    }

    LARGE_INTEGER fileSize{};
    bool success = GetFileSizeEx(file, &fileSize) != FALSE &&
        fileSize.QuadPart > 0 && fileSize.QuadPart <= 4 * 1024 * 1024;
    std::vector<char> bytes;
    if (success) {
        bytes.resize(static_cast<size_t>(fileSize.QuadPart) + 1);
        DWORD read = 0;
        success = ReadFile(file, bytes.data(), static_cast<DWORD>(fileSize.QuadPart), &read, nullptr) != FALSE &&
            read == static_cast<DWORD>(fileSize.QuadPart);
        bytes[read] = '\0';
    }
    CloseHandle(file);

    if (success) {
        success = ParseRoadBytes(bytes.data(), static_cast<size_t>(fileSize.QuadPart));
    }
    if (!success) {
        InterlockedExchange(&g_roadLoadFailed, 1);
        const LONG errorKey = static_cast<LONG>(ERROR_BAD_FORMAT);
        if (InterlockedExchange(&g_roadLastError, errorKey) != errorKey) {
            GameLog::Write(L"\x5E7B\x5883\xFF1A\x7121\x6CD5\x8B80\x53D6 road.xml");
        }
        return false;
    }

    InterlockedExchange(&g_roadLoadFailed, 0);
    InterlockedExchange(&g_roadLastError, 0);
    InterlockedExchange(&g_roadLoaded, 1);
    return true;
}

// city.xml 每行：<city id="1" name="敦煌" intro="null" terrain="3" x="328" y="155"/>
// 解析 id 與 name（UTF-8），建立 cityId → 中文名對應，供 Log 顯示。
bool ParseCityNamesBytes(const char* data, size_t size)
{
    if (!data || size == 0) return false;
    size_t parsed = 0;
    const char* cursor = data;
    const char* end = data + size;
    static constexpr char idMarker[] = "<city id=\"";
    static constexpr char nameMarker[] = "name=\"";
    while (cursor < end) {
        const char* city = std::strstr(cursor, idMarker);
        if (!city || city >= end) break;
        const char* number = city + sizeof(idMarker) - 1;
        uint32_t id = 0;
        bool idDigit = false;
        while (number < end && *number >= '0' && *number <= '9') {
            idDigit = true;
            id = id * 10 + static_cast<uint32_t>(*number++ - '0');
        }
        if (!idDigit || id == 0 || id > kMaxCityId) {
            cursor = city + 1;
            continue;
        }
        const char* name = std::strstr(number, nameMarker);
        if (!name || name >= end) break;
        const char* value = name + sizeof(nameMarker) - 1;
        const char* close = value;
        while (close < end && *close != '"') ++close;
        if (close == value || close >= end) {
            cursor = city + 1;
            continue;
        }
        // UTF-8 → wchar_t
        const int nameLen = static_cast<int>(close - value);
        wchar_t buffer[32]{};
        const int converted = MultiByteToWideChar(CP_UTF8, 0, value, nameLen, buffer, 31);
        if (converted > 0 && converted < 31) {
            buffer[converted] = 0;
            wcscpy_s(g_cityNames[id], 32, buffer);
            ++parsed;
        }
        cursor = close + 1;
    }
    return parsed > 0;
}

bool LoadCityNames()
{
    if (g_cityNamesLoaded != 0) return true;

    HANDLE file = OpenLocalDreamlandConfig(L"city.xml");
    if (file == INVALID_HANDLE_VALUE) {
        InterlockedExchange(&g_cityNamesLoadFailed, 1);
        return false;
    }

    LARGE_INTEGER fileSize{};
    bool success = GetFileSizeEx(file, &fileSize) != FALSE &&
        fileSize.QuadPart > 0 && fileSize.QuadPart <= 4 * 1024 * 1024;
    std::vector<char> bytes;
    if (success) {
        bytes.resize(static_cast<size_t>(fileSize.QuadPart) + 1);
        DWORD read = 0;
        success = ReadFile(file, bytes.data(), static_cast<DWORD>(fileSize.QuadPart), &read, nullptr) != FALSE &&
            read == static_cast<DWORD>(fileSize.QuadPart);
        bytes[read] = '\0';
    }
    CloseHandle(file);

    if (success) {
        success = ParseCityNamesBytes(bytes.data(), static_cast<size_t>(fileSize.QuadPart));
    }
    if (!success) {
        InterlockedExchange(&g_cityNamesLoadFailed, 1);
        return false;
    }

    InterlockedExchange(&g_cityNamesLoadFailed, 0);
    InterlockedExchange(&g_cityNamesLoaded, 1);
    return true;
}

const wchar_t* CityName(uint32_t cityId)
{
    if (cityId == 0 || cityId > kMaxCityId) return L"";
    if (g_cityNames[cityId][0] == 0) return L"";
    return g_cityNames[cityId];
}

std::vector<uint16_t> FindShortestPath(uint16_t start, uint16_t target)
{
    std::vector<uint16_t> empty;
    if (start == 0 || target == 0 || start > kMaxCityId || target > kMaxCityId) return empty;
    if (start == target) return std::vector<uint16_t>{ start };

    uint16_t previous[kMaxCityId + 1]{};
    BYTE visited[kMaxCityId + 1]{};
    uint16_t queue[kMaxCityId + 1]{};
    size_t head = 0;
    size_t tail = 0;
    queue[tail++] = start;
    visited[start] = 1;

    while (head < tail) {
        const uint16_t current = queue[head++];
        for (uint16_t next : g_adjacency[current]) {
            if (next == 0 || next > kMaxCityId || visited[next]) continue;
            // 移動路徑中途只能走「已佔領」城市（49E3 cityState != 0），未佔領/敵城只能當最終目標，
            // 目標城市豁免；避免路徑穿越未佔領城市導致伺服器拒絕移動而斷線
            if (next != target && next != start && g_cityOccupied[next] == 0) continue;
            visited[next] = 1;
            previous[next] = current;
            if (next == target) {
                head = tail;
                break;
            }
            if (tail < _countof(queue)) queue[tail++] = next;
        }
    }
    if (!visited[target]) return empty;

    std::vector<uint16_t> path;
    for (uint16_t city = target; city != 0; city = previous[city]) {
        path.push_back(city);
        if (city == start) break;
    }
    if (path.empty() || path.back() != start) return empty;
    std::reverse(path.begin(), path.end());
    return path;
}

bool SkipBuff(PacketReader& reader)
{
    uint32_t ignored = 0;
    BYTE byte = 0;
    return reader.ReadU32(ignored) && reader.SkipUtf() && reader.ReadU32(ignored) &&
        reader.SkipUtf() && reader.ReadU32(ignored) && reader.ReadByte(byte) && reader.SkipUtf();
}

bool ParseMap(const BYTE* payload, uint32_t payloadLength, LONG& grade, LONG& currentTimes,
    LONG& progressReward, uint32_t& initCityId)
{
    PacketReader reader{ payload, payload + payloadLength };
    BYTE parsedUnlocked[kMaxCityId + 1]{};
    BYTE parsedCountry[kMaxCityId + 1]{};
    uint16_t cityCount = 0;
    if (!reader.ReadU16(cityCount) || cityCount > 512) return false;
    for (uint16_t index = 0; index < cityCount; ++index) {
        uint16_t cityId = 0;
        BYTE initCountry = 0;
        BYTE country = 0;
        BYTE unlocked = 0;
        BYTE fighting = 0;
        uint16_t buffCount = 0;
        if (!reader.ReadU16(cityId) || !reader.ReadByte(initCountry) || !reader.ReadByte(country) ||
            !reader.ReadByte(unlocked) || !reader.ReadByte(fighting) || !reader.ReadU16(buffCount) ||
            buffCount > 256) return false;
        if (cityId > 0 && cityId <= kMaxCityId) {
            parsedUnlocked[cityId] = unlocked != 0 ? 1 : 0;
            parsedCountry[cityId] = country;
        }
        for (uint16_t buff = 0; buff < buffCount; ++buff) {
            if (!SkipBuff(reader)) return false;
        }
        if (!reader.SkipUtf()) return false;
    }

    uint16_t dreamCityCount = 0;
    if (!reader.ReadU16(dreamCityCount) || dreamCityCount > 512) return false;
    for (uint16_t index = 0; index < dreamCityCount; ++index) {
        uint16_t cityId = 0;
        uint32_t heroHead = 0;
        if (!reader.ReadU16(cityId) || !reader.ReadU32(heroHead) || !reader.SkipUtf()) return false;
    }

    uint32_t initCity = 0;
    uint32_t country = 0;
    uint32_t parsedGrade = 0;
    uint32_t parsedTimes = 0;
    uint32_t maxTimes = 0;
    uint32_t killed = 0;
    BYTE parsedProgress = 0;
    if (!reader.ReadU32(initCity) || !reader.ReadU32(country) || !reader.ReadU32(parsedGrade) ||
        !reader.SkipUtf() || !reader.ReadU32(parsedTimes) || !reader.ReadU32(maxTimes) ||
        !reader.ReadU32(killed) || !reader.ReadByte(parsedProgress) || !reader.SkipUtf()) return false;
    initCityId = initCity;

    grade = static_cast<LONG>(parsedGrade);
    currentTimes = static_cast<LONG>(parsedTimes);
    progressReward = parsedProgress != 0 ? 1 : 0;
    AcquireSRWLockExclusive(&g_lock);
    std::memcpy(g_cityUnlocked, parsedUnlocked, sizeof(g_cityUnlocked));
    std::memcpy(g_cityCountry, parsedCountry, sizeof(g_cityCountry));
    g_myCountry = static_cast<BYTE>(country & 0xFF);
    ReleaseSRWLockExclusive(&g_lock);
    return grade > 0;
}

bool ParseSyncCharacter(const BYTE* payload, uint32_t payloadLength, LONG& grade, LONG& currentCity)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t parsedGrade = 0;
    uint32_t ignored = 0;
    uint32_t parsedCity = 0;
    if (!reader.ReadU32(parsedGrade) || !reader.Skip(8) || !reader.ReadU32(ignored) ||
        !reader.ReadU32(parsedCity) || !reader.SkipUtf()) return false;
    grade = static_cast<LONG>(parsedGrade);
    currentCity = static_cast<LONG>(parsedCity);
    return grade > 0 && currentCity > 0;
}

bool ParseProgressReward(const BYTE* payload, uint32_t payloadLength, uint32_t& grade, uint32_t& claimCity)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t rewardCount = 0;
    claimCity = 0;
    if (!reader.ReadU32(grade) || !reader.ReadU16(rewardCount) || rewardCount > 256) return false;
    for (uint16_t index = 0; index < rewardCount; ++index) {
        uint32_t cityNum = 0;
        uint32_t rewardState = 0;
        uint16_t bonusCount = 0;
        if (!reader.ReadU32(cityNum) || !reader.ReadU32(rewardState) ||
            !reader.ReadU16(bonusCount) || bonusCount > 256) return false;
        for (uint16_t bonus = 0; bonus < bonusCount; ++bonus) {
            uint16_t type = 0;
            uint32_t value = 0;
            if (!reader.ReadU16(type) || !reader.ReadU32(value) || !reader.SkipUtf()) return false;
        }
        if (!reader.SkipUtf()) return false;
        // 跳過已領取過的檔位（伺服器更新延遲時 rewardState 可能仍為 1，避免重複領取）
        const bool alreadyClaimed = cityNum <= kMaxCityId && g_claimedProgress[cityNum] != 0;
        if (claimCity == 0 && rewardState == 1 && !alreadyClaimed) claimCity = cityNum;
    }
    return reader.SkipUtf();
}

bool ParsePreview(const BYTE* payload, uint32_t payloadLength, uint32_t& grade, std::vector<uint32_t>& cityIds)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU32(grade) || !reader.ReadU16(count) || count > 512) return false;
    cityIds.clear();
    for (uint16_t index = 0; index < count; ++index) {
        uint32_t cityId = 0;
        uint32_t cityState = 0;
        uint32_t treasureState = 0;
        if (!reader.ReadU32(cityId) || !reader.SkipUtf() || !reader.SkipUtf() ||
            !reader.ReadU32(cityState) || !reader.ReadU32(treasureState) || !reader.SkipUtf()) return false;
        // 記錄每城是否已佔領（cityState != 0 = 已佔領），供 BFS 判斷「中途只能走已佔領城」
        if (cityId > 0 && cityId <= kMaxCityId) {
            g_cityOccupied[cityId] = (cityState != 0) ? 1 : 0;
        }
        if (cityState == 0) cityIds.push_back(cityId);
    }
    return reader.SkipUtf();
}

// 49D8 (GC_ENTER_DREAM_PASS)：進圖/通關後伺服器推送的難度資訊
// [grade int][hasPrev byte][hasNext byte][msg UTF]
bool ParsePass(const BYTE* payload, uint32_t payloadLength, LONG& grade, LONG& hasNext)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t parsedGrade = 0;
    BYTE hasPrev = 0;
    BYTE next = 0;
    if (!reader.ReadU32(parsedGrade) || !reader.ReadByte(hasPrev) || !reader.ReadByte(next) ||
        !reader.SkipUtf()) return false;
    grade = static_cast<LONG>(parsedGrade);
    hasNext = next != 0 ? 1 : 0;
    return grade > 0;
}

bool ParseCityInfo(const BYTE* payload, uint32_t payloadLength,
    bool& unlocked, BYTE& state)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t ignored = 0;
    uint16_t count = 0;
    unlocked = true;
    state = 0xFF;
    // 49DB 回包結構（AS DreamlandGCMessage.GC_DREAM_LAND_CITY_INFO）：
    // [grade int][gradeName UTF][heroId int][heroName UTF][descs short+UTF*]
    // [preCities short + (cityId int, name UTF, alreadyHave byte, extra UTF)*]
    // [bonuses short + (type short, value int, extra UTF)*][state byte][limit int][limitDesc UTF][extra UTF]
    // 注意：回包「不含」被查的城市 id，第一個 int 是 grade（實測查 61/99/54/20/102/144/189 恆為 1）。
    // 城市 id 由請求端 g_checkingCity 決定（AS onCityInfo 也只用 _checkingCityId，忽略回包首參數）。
    if (!reader.ReadU32(ignored) || !reader.SkipUtf() || !reader.ReadU32(ignored) ||
        !reader.SkipUtf() || !reader.ReadU16(count) || count > 256) return false;
    for (uint16_t index = 0; index < count; ++index) {
        if (!reader.SkipUtf()) return false;
    }
    if (!reader.ReadU16(count) || count > 256) return false;
    for (uint16_t index = 0; index < count; ++index) {
        BYTE alreadyHave = 0;
        if (!reader.ReadU32(ignored) || !reader.SkipUtf() || !reader.ReadByte(alreadyHave) ||
            !reader.SkipUtf()) return false;
        if (alreadyHave == 0) unlocked = false;
    }
    if (!reader.ReadU16(count) || count > 256) return false;
    for (uint16_t index = 0; index < count; ++index) {
        uint16_t type = 0;
        if (!reader.ReadU16(type) || !reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    return reader.ReadByte(state) && reader.ReadU32(ignored) && reader.SkipUtf() && reader.SkipUtf();
}

bool ParseBattleInfo(const BYTE* payload, uint32_t payloadLength, uint32_t& battleId,
    BYTE& battleType, uint16_t& currentTimes)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t roleCount = 0;
    if (!reader.ReadU16(roleCount) || roleCount > 256) return false;
    for (uint16_t role = 0; role < roleCount; ++role) {
        uint32_t ignored = 0;
        uint16_t ignored16 = 0;
        uint16_t tacticCount = 0;
        if (!reader.SkipUtf() || !reader.ReadU32(ignored) || !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) || !reader.ReadU32(ignored) || !reader.ReadU16(ignored16) ||
            !reader.SkipUtf() || !reader.ReadU16(tacticCount) || tacticCount > 256) return false;
        for (uint16_t tactic = 0; tactic < tacticCount; ++tactic) {
            if (!reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
        }
        if (!reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    uint32_t mapId = 0;
    uint32_t ignored = 0;
    BYTE packetBattleType = 0;
    uint16_t terrain = 0;
    if (!reader.ReadU32(battleId) || !reader.ReadU32(mapId) ||
        !reader.ReadByte(packetBattleType) || !reader.SkipUtf() || !reader.ReadU16(terrain) ||
        !reader.ReadU32(ignored) || !reader.ReadU32(ignored) || !reader.SkipUtf() ||
        !reader.SkipUtf()) return false;
    battleType = packetBattleType;
    currentTimes = static_cast<uint16_t>(g_currentTimes > 0 ? g_currentTimes : 0);
    return true;
}

bool ParseHero(PacketReader& reader, size_t index, HeroUuid& output, bool& usable)
{
    const BYTE* uuid = reader.cursor;
    if (!reader.Skip(8) || !reader.SkipUtf() || !reader.SkipUtf() || !reader.Skip(0x1A)) return false;
    BYTE heroState = 0;
    uint16_t roleType = 0;
    BYTE bonusType = 0;
    uint32_t ignored = 0;
    uint16_t tacticCount = 0;
    if (!reader.ReadByte(heroState) || !reader.ReadU16(roleType) || !reader.ReadByte(bonusType) ||
        !reader.SkipUtf() || !reader.ReadU32(ignored) || !reader.ReadU16(tacticCount) ||
        tacticCount > 256) return false;
    for (uint16_t tactic = 0; tactic < tacticCount; ++tactic) {
        if (!reader.ReadU32(ignored) || !reader.SkipUtf()) return false;
    }
    if (!reader.SkipUtf()) return false;
    std::memcpy(output.bytes, uuid, sizeof(output.bytes));
    usable = index < 5 && heroState == 1 && roleType != 4;
    return true;
}

bool ParseHeroList(PacketReader& reader, bool store)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count) || count > 256) return false;
    for (uint16_t index = 0; index < count; ++index) {
        HeroUuid uuid{};
        bool usable = false;
        if (!ParseHero(reader, index, uuid, usable)) return false;
        if (store && usable && g_heroCount < kMaxHeroes) {
            g_heroes[g_heroCount++] = uuid;
        }
    }
    return true;
}

void HandleHeroList(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 0x12) return;
    PacketReader reader{ payload + 0x10, payload + payloadLength };
    HeroUuid parsed[kMaxHeroes]{};
    HeroUuid old[kMaxHeroes]{};
    std::memcpy(old, g_heroes, sizeof(old));
    const size_t oldCount = g_heroCount;
    g_heroCount = 0;
    if (!ParseHeroList(reader, true) || !ParseHeroList(reader, false)) {
        std::memcpy(g_heroes, old, sizeof(old));
        g_heroCount = oldCount;
        InterlockedIncrement(&g_parseErrors);
    }
}

void SendEnterMap(uint32_t grade, DWORD now)
{
    SendOneU32(0x49D5, grade);
    SetWaiting(kWaitingMap, now);
}

void SendProgressQuery(DWORD now)
{
    SendOneU32(0x49E0, static_cast<uint32_t>(g_grade));
    SetWaiting(kWaitingProgressReward, now);
}

void SendPreview(DWORD now)
{
    if (g_grade <= 0 || g_currentCity <= 0) {
        SendEnterMap(0, now);
        return;
    }
    SendOneU32(0x49E2, static_cast<uint32_t>(g_grade));
    SetWaiting(kWaitingPreview, now);
}

void SendNextCandidate(DWORD now)
{
    Candidate candidate{};
    bool hasCandidate = false;
    AcquireSRWLockExclusive(&g_lock);
    if (!g_candidates.empty()) {
        candidate = g_candidates.front();
        g_candidates.erase(g_candidates.begin());
        hasCandidate = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (!hasCandidate) {
        InterlockedExchange(&g_checkingCity, 0);
        LONG backoff = g_noCandidateBackoff;
        if (backoff < static_cast<LONG>(kNoCandidateBackoffMinMs)) {
            backoff = static_cast<LONG>(kNoCandidateBackoffMinMs);
        }
        LONG nextBackoff = backoff * 2;
        if (nextBackoff > static_cast<LONG>(kNoCandidateBackoffMaxMs)) {
            nextBackoff = static_cast<LONG>(kNoCandidateBackoffMaxMs);
        }
        InterlockedExchange(&g_noCandidateBackoff, nextBackoff);
        InterlockedExchange(&g_state, kIdle);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + backoff));
        GameLog::Write(L"\x5E7B\x5883\xFF1A\x6C92\x6709\x53EF\x79FB\x52D5\x7684\x672A\x4F54\x9818\x57CE\x6C60\xFF0C%u\x79D2\x5F8C\x91CD\x67E5", backoff / 1000);
        return;
    }
    InterlockedExchange(&g_noCandidateBackoff, static_cast<LONG>(kNoCandidateBackoffMinMs));
    InterlockedExchange(&g_checkingCity, static_cast<LONG>(candidate.cityId));
    AcquireSRWLockExclusive(&g_lock);
    g_movePath = candidate.path;
    g_moveIndex = 0;
    ReleaseSRWLockExclusive(&g_lock);
    // 診斷 LOG：查詢城市（相同城市 10 秒內不重複，供確認 49DA 請求與 49DB 回包對應）
    {
        const DWORD lastQuery = static_cast<DWORD>(g_queryLogTick);
        if (candidate.cityId != static_cast<uint32_t>(g_queryLogCity) ||
            now - lastQuery >= kSkipLogRepeatMs) {
            InterlockedExchange(&g_queryLogCity, static_cast<LONG>(candidate.cityId));
            InterlockedExchange(&g_queryLogTick, static_cast<LONG>(now));
            GameLog::Write(L"\x5E7B\x5883\xFF1A\x67E5\x57CE\x6C60 %u\xFF08%s\xFF09",
                static_cast<unsigned>(candidate.cityId), CityName(candidate.cityId));
        }
    }
    // AS 權威（AutoDreamlandFeature.checkNextCandidate）：49DA = [grade][cityId]
    // DreamlandCGMessage.CG_DREAM_LAND_CITY_INFO(grade, cityId) → writeInt(grade); writeInt(cityId)
    SendTwoU32(0x49DA, static_cast<uint32_t>(g_grade), candidate.cityId);
    SetWaiting(kWaitingCityInfo, now);
}

void SendMoveRequest(DWORD now)
{
    std::vector<uint16_t> path;
    AcquireSRWLockShared(&g_lock);
    path = g_movePath;
    ReleaseSRWLockShared(&g_lock);
    if (path.size() < 2 || path.size() > kMaxCityId) {
        SendNextCandidate(now);
        return;
    }
    const uint16_t target = path.back();
    if (target == 0 || target > kMaxCityId) {
        SendNextCandidate(now);
        return;
    }
    // 依目前所在城市重新計算路徑：中途城市必須已解鎖且為我方國家（目標豁免），
    // 對齊 AS 在 49DB 通過後重新以 A* 計算路徑的行為。
    // 注意：地圖 unlocked 是「城市解鎖/可通行」語意，不是「已佔領」，
    // 因此不可用 unlocked 判斷目標是否可挑戰（目標由 49E3 cityState 與 49DB state 保證未佔領）。
    const uint16_t currentCityNow = static_cast<uint16_t>(g_currentCity);
    if (currentCityNow == target) {
        // 玩家已位於目標城市（例如手動移動完成）：不需要再移動，直接請求戰鬥資訊
        InterlockedIncrement(&g_testBattleInfoSends);
        SendTwoU32(0x49DC, static_cast<uint32_t>(g_grade), static_cast<uint32_t>(target));
        SetWaiting(kWaitingBattleInfo, now);
        return;
    }
    std::vector<uint16_t> fresh = FindShortestPath(currentCityNow, target);
    if (fresh.size() < 2) {
        SendNextCandidate(now);
        return;
    }
    path = fresh;
    AcquireSRWLockExclusive(&g_lock);
    g_movePath = fresh;
    g_moveIndex = 0;
    ReleaseSRWLockExclusive(&g_lock);

    std::vector<BYTE> payload(8 + path.size() * 2);
    BYTE* cursor = payload.data();
    // WPE 確認：49D2 = [grade(int)][target(short)][count(short)][path(short[])]
    WriteU32(cursor, static_cast<uint32_t>(g_grade));
    WriteU16(cursor, path.back());
    WriteU16(cursor, static_cast<uint16_t>(path.size()));
    for (uint16_t city : path) WriteU16(cursor, city);
    InterlockedIncrement(&g_testMoveSends);
    SendPacket(0x49D2, payload.data(), static_cast<uint32_t>(cursor - payload.data()));

    AcquireSRWLockExclusive(&g_lock);
    g_moveIndex = 1;
    const uint16_t firstStep = g_movePath[g_moveIndex];
    ReleaseSRWLockExclusive(&g_lock);
    BYTE stepPayload[6]{};
    cursor = stepPayload;
    // WPE 確認：49D3 = [grade(int)][city(short)]
    WriteU32(cursor, static_cast<uint32_t>(g_grade));
    WriteU16(cursor, firstStep);
    InterlockedIncrement(&g_testStepSends);
    SendPacket(0x49D3, stepPayload, sizeof(stepPayload));
    InterlockedExchange(&g_moveTarget, path.back());
    SetWaiting(kWaitingMoveAck, now);
    GameLog::Write(L"\x5E7B\x5883\xFF1A\x79FB\x52D5\x81F3\x57CE\x6C60 %u\xFF08%s\xFF09",
        static_cast<unsigned>(path.back()), CityName(path.back()));
}

void SendNextMoveStep(DWORD now)
{
    uint16_t nextCity = 0;
    bool finalReached = false;
    AcquireSRWLockExclusive(&g_lock);
    if (g_moveIndex + 1 < g_movePath.size()) {
        ++g_moveIndex;
        nextCity = g_movePath[g_moveIndex];
    } else {
        finalReached = true;
    }
    ReleaseSRWLockExclusive(&g_lock);

    if (finalReached) {
        InterlockedIncrement(&g_testBattleInfoSends);
        SendTwoU32(0x49DC, static_cast<uint32_t>(g_grade), static_cast<uint32_t>(g_moveTarget));
        SetWaiting(kWaitingBattleInfo, now);
        return;
    }

    BYTE payload[6]{};
    BYTE* cursor = payload;
    // WPE 確認：49D3 = [grade(int)][city(short)]
    WriteU32(cursor, static_cast<uint32_t>(g_grade));
    WriteU16(cursor, nextCity);
    InterlockedIncrement(&g_testStepSends);
    SendPacket(0x49D3, payload, sizeof(payload));
    SetWaiting(kWaitingMoveAck, now);
}

void SendStartBattle(uint32_t battleId, DWORD now)
{
    HeroUuid heroes[kMaxHeroes]{};
    const size_t heroCount = AlBattle::CopyReadyHeroUuids(
        reinterpret_cast<BYTE*>(heroes), kMaxHeroes);
    if (heroCount == 0) {
        InterlockedExchange(&g_state, kIdle);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        GameLog::Write(L"\x5E7B\x5883\xFF1A\x5C1A\x7121\x53EF\x4E0A\x9663\x6B66\x5C07");
        return;
    }
    BYTE payload[4 + 1 + 2 + kMaxHeroes * 8]{};
    BYTE* cursor = payload;
    WriteU32(cursor, battleId);
    *cursor++ = 33;
    WriteU16(cursor, static_cast<uint16_t>(heroCount));
    for (size_t index = 0; index < heroCount; ++index) {
        std::memcpy(cursor, heroes[index].bytes, sizeof(heroes[index].bytes));
        cursor += sizeof(heroes[index].bytes);
    }
    InterlockedIncrement(&g_testStartBattleSends);
    SendPacket(0x145A, payload, static_cast<uint32_t>(cursor - payload));
    InterlockedExchange(&g_battleId, static_cast<LONG>(battleId));
    InterlockedExchange(&g_state, kFastBattleDelay);
    InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kFastBattleDelayMs));
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    GameLog::Write(L"\x5E7B\x5883\xFF1A\x958B\x59CB\x6230\x9B25");
}

void HandleMap(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    LONG grade = 0;
    LONG currentTimes = 0;
    LONG progress = 0;
    uint32_t initCityId = 0;
    if (!ParseMap(payload, payloadLength, grade, currentTimes, progress, initCityId)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    InterlockedExchange(&g_grade, grade);
    InterlockedExchange(&g_currentTimes, currentTimes);
    InterlockedExchange(&g_progressReward, progress);
    InterlockedExchange(&g_haveMap, 1);
    // 進圖後若尚未收到 49D9 角色同步，先以地圖初始城市當作目前位置，避免卡在等同步
    if (g_haveCurrentCity == 0 && initCityId != 0 && initCityId <= kMaxCityId) {
        InterlockedExchange(&g_currentCity, static_cast<LONG>(initCityId));
        InterlockedExchange(&g_haveCurrentCity, 1);
    }
    InterlockedExchange(&g_noCandidateBackoff, static_cast<LONG>(kNoCandidateBackoffMinMs));

    if (currentTimes <= 0) {
        // 挑戰次數用完：暫停到隔日 0 點（每日重置）後自動恢復，直到所有難度都通關才永久停。
        // 註：g_dailyPauseDate 為「今天日期」，TickImpl 在跨天後清除並恢復掃描。
        SYSTEMTIME localTime{};
        GetLocalTime(&localTime);
        InterlockedExchange(&g_dailyPauseDate, DateKey(localTime));
        ResetTransient();
        GameLog::Write(L"\x5E7B\x5883\xFF1A\x6311\x6230\x6B21\x6578\x5DF2\x7528\x5B8C\xFF0C\x9694\x65E5\x6062\x5FA9");
        return;
    }
    if (g_state != kWaitingMap) {
        return;
    }
    if (progress != 0) {
        SendProgressQuery(now);
        return;
    }
    if (g_haveCurrentCity != 0) SendPreview(now);
}

// 49D8 難度資訊：記錄有無下一難度，供「當前難度已通關」時切換難度用
void HandlePass(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    LONG grade = 0;
    LONG hasNext = 0;
    if (!ParsePass(payload, payloadLength, grade, hasNext)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    InterlockedExchange(&g_hasNextGrade, hasNext);
    // 節流 Log：確認 49D8 是否到達及 hasNext 值，供實機核對難度推進
    if (grade != g_passLogGrade || hasNext != g_passLogHasNext ||
        now - static_cast<DWORD>(g_passLogTick) >= kSkipLogRepeatMs) {
        InterlockedExchange(&g_passLogGrade, grade);
        InterlockedExchange(&g_passLogHasNext, hasNext);
        InterlockedExchange(&g_passLogTick, static_cast<LONG>(now));
        GameLog::Write(L"\x5E7B\x5883\xFF1A\x96E3\x5EA6\x8CC7\x8A0A grade=%d hasNext=%d", grade, hasNext);
    }
}

// 判斷是否有下一難度：以已確認的難度上限（grade 1/2/3，最高 3）為準。
// 49D8 的 hasNext 僅在「明確說 0（無下一難度）」時提前停；未知(-1)或說 1 都以 g_grade < 3 兜底，
// 避免 49D8 未到達或時序錯亂導致誤判「還有下一難度」而反覆切難度空轉。
bool HasNextGrade()
{
    const LONG hasNext = g_hasNextGrade;
    if (hasNext == 0) return false;
    return g_grade < kMaxDreamGrade;
}

// 切換到下一難度：重置當前難度地圖/位置狀態後進圖 grade+1
void SendNextGrade(DWORD now)
{
    const LONG nextGrade = g_grade + 1;
    std::memset(g_cityOccupied, 0, sizeof(g_cityOccupied));
    InterlockedExchange(&g_haveMap, 0);
    InterlockedExchange(&g_haveCurrentCity, 0);
    InterlockedExchange(&g_currentCity, 0);
    InterlockedExchange(&g_checkingCity, 0);
    InterlockedExchange(&g_hasNextGrade, -1);
    AcquireSRWLockExclusive(&g_lock);
    g_candidates.clear();
    g_movePath.clear();
    g_moveIndex = 0;
    ReleaseSRWLockExclusive(&g_lock);
    GameLog::Write(L"\x5E7B\x5883\xFF1A\x96E3\x5EA6 %u \x5DF2\x901A\x95DC\xFF0C\x5207\x63DB\x4E0B\x4E00\x96E3\x5EA6 %u",
        static_cast<unsigned>(g_grade), static_cast<unsigned>(nextGrade));
    SendEnterMap(static_cast<uint32_t>(nextGrade), now);
}

void HandleSync(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    LONG grade = 0;
    LONG city = 0;
    if (!ParseSyncCharacter(payload, payloadLength, grade, city)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    InterlockedExchange(&g_grade, grade);
    InterlockedExchange(&g_currentCity, city);
    InterlockedExchange(&g_haveCurrentCity, 1);
    InterlockedExchange(&g_noCandidateBackoff, static_cast<LONG>(kNoCandidateBackoffMinMs));
    if (g_state == kWaitingMap && g_haveMap != 0 &&
        g_currentTimes > 0 && g_progressReward == 0) SendPreview(now);
}

void HandleProgress(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    if (g_state != kWaitingProgressReward) return;
    uint32_t grade = 0;
    uint32_t claimCity = 0;
    if (!ParseProgressReward(payload, payloadLength, grade, claimCity)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    if (claimCity != 0) {
        // 標記已領取，避免伺服器更新延遲時重複領取同一檔位
        if (claimCity <= kMaxCityId) g_claimedProgress[claimCity] = 1;
        SendTwoU32(0x49E5, grade, claimCity);
        InterlockedExchange(&g_state, kWaitingProgressReward);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + 700));
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        GameLog::Write(L"\x5E7B\x5883\xFF1A\x9818\x53D6\x7D2F\x7A4D\x901A\x95DC\x734E\x52F5 %u",
            static_cast<unsigned>(claimCity));
        return;
    }
    SendPreview(now);
}

void HandlePreview(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    if (g_state != kWaitingPreview) return;
    uint32_t grade = 0;
    std::vector<uint32_t> cityIds;
    if (!ParsePreview(payload, payloadLength, grade, cityIds) || !LoadRoadGraph()) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    std::vector<Candidate> candidates;
    const uint16_t current = static_cast<uint16_t>(g_currentCity);
    // 玩家所在城市若為未佔領（cityState == 0），表示已移動到可挑戰城市，
    // 直接請求戰鬥資訊，不再把它排除在候選之外
    if (current != 0 && current <= kMaxCityId && g_cityOccupied[current] == 0) {
        InterlockedIncrement(&g_testBattleInfoSends);
        SendTwoU32(0x49DC, static_cast<uint32_t>(g_grade), static_cast<uint32_t>(current));
        SetWaiting(kWaitingBattleInfo, now);
        return;
    }
    for (uint32_t cityId : cityIds) {
        if (cityId == static_cast<uint32_t>(current) || cityId > kMaxCityId) continue;
        Candidate candidate{};
        candidate.cityId = cityId;
        candidate.path = FindShortestPath(current, static_cast<uint16_t>(cityId));
        if (candidate.path.size() > 1) candidates.push_back(candidate);
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& first, const Candidate& second) {
        if (first.path.size() != second.path.size()) return first.path.size() < second.path.size();
        return first.cityId < second.cityId;
    });
    // 難度已通關的判準：49E3 中「除目前城市外」沒有 cityState==0 的未佔領城市。
    // 若只是有未佔領城市但找不到路徑（前置未完成），則走 SendNextCandidate 退避，不切難度。
    bool anyUnoccupiedElsewhere = false;
    for (uint32_t cityId : cityIds) {
        if (cityId != static_cast<uint32_t>(current) && cityId <= kMaxCityId) {
            anyUnoccupiedElsewhere = true;
            break;
        }
    }
    if (!anyUnoccupiedElsewhere) {
        if (HasNextGrade()) {
            SendNextGrade(now);
        } else {
            InterlockedExchange(&g_timesExhausted, 1);
            ResetTransient();
            GameLog::Write(L"\x5E7B\x5883\xFF1A\x6240\x6709\x96E3\x5EA6\x5DF2\x901A\x95DC");
        }
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    g_candidates.swap(candidates);
    ReleaseSRWLockExclusive(&g_lock);
    SendNextCandidate(now);
}

void HandleCityInfo(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    if (g_state != kWaitingCityInfo) return;
    // 49DB 回包不含城市 id，以請求端記下的 g_checkingCity 為準（AS onCityInfo 亦然）
    const uint32_t cityId = static_cast<uint32_t>(g_checkingCity);
    bool unlocked = false;
    BYTE state = 0xFF;
    if (!ParseCityInfo(payload, payloadLength, unlocked, state)) {
        InterlockedIncrement(&g_parseErrors);
        SendNextCandidate(now);
        return;
    }
    if (state == 0 && unlocked) {
        SendMoveRequest(now);
    } else {
        // 前置未完成或已佔領：節流記錄一次 LOG 後跳下一個候選
        const DWORD lastSkipTick = static_cast<DWORD>(g_skipLogTick);
        if (cityId != static_cast<uint32_t>(g_skipLogCity) ||
            now - lastSkipTick >= kSkipLogRepeatMs) {
            InterlockedExchange(&g_skipLogCity, static_cast<LONG>(cityId));
            InterlockedExchange(&g_skipLogTick, static_cast<LONG>(now));
            GameLog::Write(L"\x5E7B\x5883\xFF1A\x7565\x904E\x57CE\x6C60 %u\xFF08%s\xFF09\xFF08\x524D\x7F6E\x672A\x5B8C\x6210\x6216\x5DF2\x64C1\x6709\xFF09",
                cityId, CityName(cityId));
        }
        SendNextCandidate(now);
    }
}

void HandleMoveAck(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    // GC_DREAM_LAND_START_MOVE / 49D4：任何移動開始都同步目前所在城市，
    // 包括玩家手動移動的回包，避免 DLL 用過期位置找候選/算路徑。
    // 只有 DLL 自己移動（kWaitingMoveAck）時才推進下一步，手動移動只同步位置。
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t grade = 0;
    uint16_t fromCity = 0;
    uint16_t toCity = 0;
    if (!reader.ReadU32(grade) || !reader.ReadU16(fromCity) || !reader.ReadU16(toCity) ||
        !reader.SkipUtf()) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    InterlockedExchange(&g_currentCity, toCity);
    InterlockedExchange(&g_haveCurrentCity, 1);
    if (g_state != kWaitingMoveAck) {
        // 手動移動：位置已同步，重置退避後等待既有流程繼續（不推進 DLL 自己的移動步驟）
        InterlockedExchange(&g_noCandidateBackoff, static_cast<LONG>(kNoCandidateBackoffMinMs));
        return;
    }
    InterlockedExchange(&g_state, kMoveStepDelay);
    InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kMoveStepDelayMs));
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
}

void HandleBattleInfo(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    if (g_state != kWaitingBattleInfo) return;
    uint32_t battleId = 0;
    BYTE battleType = 0;
    uint16_t currentTimes = 0;
    if (!ParseBattleInfo(payload, payloadLength, battleId, battleType, currentTimes)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    if (battleType != 33 || battleId == 0 || currentTimes == 0) {
        SendEnterMap(static_cast<uint32_t>(g_grade), now);
        return;
    }
    SendStartBattle(battleId, now);
}

void HandleTreasure(const BYTE* payload, uint32_t payloadLength, DWORD now)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t grade = 0;
    uint16_t count = 0;
    if (!reader.ReadU32(grade) || !reader.ReadU16(count) || count > 256) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    for (uint16_t index = 0; index < count; ++index) {
        uint32_t cityId = 0;
        if (!reader.ReadU32(cityId)) {
            InterlockedIncrement(&g_parseErrors);
            return;
        }
        SendTwoU32(0x49DF, grade, cityId);
    }
    if (!reader.SkipUtf()) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }
    if (g_state == kWaitingTreasure) {
        InterlockedExchange(&g_state, kRefreshAfterBattle);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kAfterBattleDelayMs));
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    }
}

void HandleBattleEnd(DWORD now)
{
    if (g_state != kWaitingTreasure && g_state != kFastBattleDelay) {
        return;
    }
    InterlockedIncrement(&g_testBattleEnds);
    InterlockedExchange(&g_state, kRefreshAfterBattle);
    InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kAfterBattleDelayMs));
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    const uint32_t packetOpcode = opcode & 0xFFFF;
    if (!IsEnabled()) return;
    const DWORD now = GetGameTick();
    switch (packetOpcode) {
        case 0x49D9:
            InterlockedIncrement(&g_routerHits);
            HandleSync(payload, payloadLength, now);
            break;
        case 0x49D6:
            InterlockedIncrement(&g_routerHits);
            HandleMap(payload, payloadLength, now);
            break;
        case 0x49E1:
            InterlockedIncrement(&g_routerHits);
            HandleProgress(payload, payloadLength, now);
            break;
        case 0x49E3:
            InterlockedIncrement(&g_routerHits);
            HandlePreview(payload, payloadLength, now);
            break;
        case 0x49DB:
            InterlockedIncrement(&g_routerHits);
            HandleCityInfo(payload, payloadLength, now);
            break;
        case 0x49D4:
            InterlockedIncrement(&g_routerHits);
            HandleMoveAck(payload, payloadLength, now);
            break;
        case 0x1468:
            HandleBattleInfo(payload, payloadLength, now);
            break;
        case 0x1464:
            HandleBattleEnd(now);
            break;
        case 0x49D7:
            InterlockedIncrement(&g_routerHits);
            HandleTreasure(payload, payloadLength, now);
            break;
        case 0x49D8:
            InterlockedIncrement(&g_routerHits);
            HandlePass(payload, payloadLength, now);
            break;
        default:
            break;
    }
}

void OnEnabledChanged(LONG enabled)
{
    if (enabled == 0) {
        InterlockedExchange(&g_wasEnabled, 0);
        ResetTransient();
    } else if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        ResetTransient();
    }
}

void TickImpl()
{
    if (!IsEnabled()) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) ResetTransient();
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) ResetTransient();
    // IsNativeEntryReady() checks whether the 开掛 button (ID 1010) is Enabled.
    // That is inverted: the button is enabled when 开掛 is OFF and disabled when ON.
    // Master switch is 0x230284 (checked in IsEnabled). Do not gate on button enabled state.

    // 所有難度已通關：永久停止，直到重新開啟程式（g_timesExhausted 為 DLL 全域，載入時歸零）
    if (g_timesExhausted != 0) return;

    // 挑戰次數用完的每日暫停：同一天不執行，隔日 0 點重置後自動恢復
    if (g_dailyPauseDate != 0) {
        SYSTEMTIME localTime{};
        GetLocalTime(&localTime);
        const LONG today = DateKey(localTime);
        if (g_dailyPauseDate == today) return;
        InterlockedExchange(&g_dailyPauseDate, 0);
    }

    const DWORD now = GetGameTick();
    const LONG state = g_state;
    if (state != kIdle && TickReached(now, g_deadlineTick)) {
        ResetTransient();
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdlePollMs));
        return;
    }
    if (!TickReached(now, g_nextTick)) return;

    switch (state) {
        case kIdle:
            if (!LoadRoadGraph()) {
                InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kNoCandidateDelayMs));
                return;
            }
            LoadCityNames(); // 載入 cityId → 中文名對應（僅供 Log，失敗不影響流程）
            if (g_haveMap != 0 && g_haveCurrentCity != 0 && g_currentTimes > 0) {
                // 已在地圖且所在城市已知：直接重新預覽候選城市，避免每次重進圖造成空轉
                SendPreview(now);
            } else {
                SendEnterMap(0, now);
            }
            break;
        case kWaitingProgressReward:
            SendProgressQuery(now);
            break;
        case kMoveStepDelay:
            SendNextMoveStep(now);
            break;
        case kFastBattleDelay:
            SendPacket(0x37A4, nullptr, 0);
            SetWaiting(kWaitingTreasure, now, 30000);
            break;
        case kRefreshAfterBattle:
            SendEnterMap(static_cast<uint32_t>(g_grade), now);
            break;
        default:
            break;
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) return;
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace CrossJiudingReward
{
constexpr uint32_t kEnterOpcode = 20170;
constexpr uint32_t kOpenMapOpcode = 20171;
constexpr uint32_t kNoticePanelOpcode = 20178;
constexpr uint32_t kProvisionPanelOpcode = 20192;
constexpr uint32_t kProvisionPanelResultOpcode = 20193;
constexpr uint32_t kProvisionRewardOpcode = 20194;
constexpr DWORD kResponseTimeoutMs = 15000;
constexpr DWORD kRetryDelayMs = 60000;
constexpr int32_t kMaxServerWaitSeconds = 7 * 24 * 60 * 60;

enum State : LONG
{
    kIdle = 0,
    kWaitingEntry = 1,
    kSendPanel = 2,
    kWaitingPanel = 3,
    kSendClaim = 4,
    kWaitingClaim = 5,
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool AtEnd() const
    {
        return cursor == end;
    }
};

volatile LONG g_tickRunning = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_state = kIdle;
volatile LONG g_deadlineTick = 0;
volatile LONG g_nextTick = 0;
volatile LONG g_pendingLogCount = 0;
volatile LONG g_parseErrorCount = 0;
volatile LONG g_entryQueryCount = 0;
volatile LONG g_panelQueryCount = 0;
volatile LONG g_claimCount = 0;
volatile LONG g_successCount = 0;

const wchar_t kLogFormat[] = L"%s";
const wchar_t kRewardLog[] = L"\x4E5D\x9F0E\x9818\x734E";

bool IsEnabled()
{
    return TaskDispatchUi::g_crossJiudingRewardSwitch != 0;
}

bool TickReached(DWORD now, LONG target)
{
    return target == 0 || static_cast<LONG>(now - static_cast<DWORD>(target)) >= 0;
}

void SendPacket(uint32_t opcode)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, nullptr, 0);
}

void ScheduleFromServerSeconds(DWORD now, int32_t seconds)
{
    DWORD target = NextLocalDay0101Tick();
    if (seconds > 0 && seconds <= kMaxServerWaitSeconds) {
        target = now + (static_cast<DWORD>(seconds) + 1) * 1000;
    }
    InterlockedExchange(&g_nextTick, static_cast<LONG>(target));
}

bool ParseNoticePanel(const BYTE* payload, uint32_t payloadLength, int32_t& leftTime)
{
    if (!payload || payloadLength < 8) {
        return false;
    }
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t rawLeftTime = 0;
    uint16_t ruleCount = 0;
    if (!reader.ReadU32(rawLeftTime) || !reader.ReadU16(ruleCount)) {
        return false;
    }
    for (uint16_t index = 0; index < ruleCount; ++index) {
        if (!reader.SkipUtf()) {
            return false;
        }
    }
    if (!reader.SkipUtf() || !reader.AtEnd()) {
        return false;
    }
    leftTime = static_cast<int32_t>(rawLeftTime);
    return true;
}

bool ParseProvisionPanel(const BYTE* payload, uint32_t payloadLength, int32_t& leftTime)
{
    if (!payload || payloadLength < 18) {
        return false;
    }
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t countryId = 0;
    uint32_t cityCount = 0;
    uint32_t rawLeftTime = 0;
    uint16_t bonusCount = 0;
    if (!reader.ReadU32(countryId) ||
        !reader.SkipUtf() ||
        !reader.SkipUtf() ||
        !reader.ReadU32(cityCount) ||
        !reader.ReadU32(rawLeftTime) ||
        !reader.ReadU16(bonusCount)) {
        return false;
    }
    for (uint16_t index = 0; index < bonusCount; ++index) {
        if (!reader.Skip(6) || !reader.SkipUtf()) {
            return false;
        }
    }
    if (!reader.SkipUtf() || !reader.SkipUtf() || !reader.AtEnd()) {
        return false;
    }
    leftTime = static_cast<int32_t>(rawLeftTime);
    return true;
}

void DrainPendingLog()
{
    LONG count = InterlockedExchange(&g_pendingLogCount, 0);
    while (count-- > 0) {
        GameLog::Write(kLogFormat, kRewardLog);
    }
}

void ResetState()
{
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextTick, 0);
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_wasEnabled, enabled != 0 ? 1 : 0);
    ResetState();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    const uint32_t packetOpcode = opcode & 0xFFFF;
    const LONG state = g_state;
    const DWORD now = GetGameTick();

    if (packetOpcode == kOpenMapOpcode && state == kWaitingEntry) {
        InterlockedExchange(&g_deadlineTick, 0);
        InterlockedExchange(&g_state, kSendPanel);
        return;
    }

    if (packetOpcode == kNoticePanelOpcode && state == kWaitingEntry) {
        int32_t leftTime = 0;
        if (!ParseNoticePanel(payload, payloadLength, leftTime)) {
            InterlockedIncrement(&g_parseErrorCount);
            leftTime = 0;
        }
        ScheduleFromServerSeconds(now, leftTime);
        InterlockedExchange(&g_deadlineTick, 0);
        InterlockedExchange(&g_state, kIdle);
        return;
    }

    if (packetOpcode != kProvisionPanelResultOpcode ||
        (state != kWaitingPanel && state != kWaitingClaim)) {
        return;
    }

    int32_t leftTime = 0;
    if (!ParseProvisionPanel(payload, payloadLength, leftTime)) {
        InterlockedIncrement(&g_parseErrorCount);
        InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kRetryDelayMs));
        InterlockedExchange(&g_deadlineTick, 0);
        InterlockedExchange(&g_state, kIdle);
        return;
    }

    if (state == kWaitingClaim) {
        InterlockedIncrement(&g_pendingLogCount);
        InterlockedIncrement(&g_successCount);
    }

    InterlockedExchange(&g_deadlineTick, 0);
    if (leftTime <= 0) {
        InterlockedExchange(&g_state, kSendClaim);
    } else {
        ScheduleFromServerSeconds(now, leftTime);
        InterlockedExchange(&g_state, kIdle);
    }
}

void TickImpl()
{
    DrainPendingLog();
    if (!IsEnabled()) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) {
            ResetState();
        }
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        ResetState();
    }

    const DWORD now = GetGameTick();
    LONG state = g_state;
    if ((state == kWaitingEntry || state == kWaitingPanel || state == kWaitingClaim) &&
        TickReached(now, g_deadlineTick)) {
        if (state == kWaitingEntry) {
            InterlockedExchange(&g_nextTick, static_cast<LONG>(NextLocalDay0101Tick()));
        } else {
            InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kRetryDelayMs));
        }
        InterlockedExchange(&g_deadlineTick, 0);
        InterlockedExchange(&g_state, kIdle);
        state = kIdle;
    }

    if (state == kSendPanel) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, kWaitingPanel);
        InterlockedIncrement(&g_panelQueryCount);
        SendPacket(kProvisionPanelOpcode);
        return;
    }
    if (state == kSendClaim) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, kWaitingClaim);
        InterlockedIncrement(&g_claimCount);
        SendPacket(kProvisionRewardOpcode);
        return;
    }
    if (state != kIdle || !TickReached(now, g_nextTick)) {
        return;
    }

    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(&g_state, kWaitingEntry);
    InterlockedIncrement(&g_entryQueryCount);
    SendPacket(kEnterOpcode);
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace BattleToken
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace ZhaoXianNaKe
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace ActivityLogin
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool BuildDailyGuardCode(uintptr_t base, CodeBuffer& code);
}

namespace NativeLogHook
{
bool BuildCode(uintptr_t base, CodeBuffer& code);
}

namespace TeamBattleReward
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace CrossJiudingReward
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace DianFengZhuLu
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace HuanJing
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace CrossLeagueSignup
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace CrossArenaSignup
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace SupremeVote
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
}

namespace CrossArenaSignup
{

constexpr uint32_t kEnter = 0x2B03;
constexpr uint32_t kSignupPanel = 0x2B04;
constexpr uint32_t kSignup = 0x2B07;

const wchar_t kSignupLog[] =
    L"\x722D\x9738\x8CFD \x5831\x540D";
const wchar_t kAlreadySignupLog[] =
    L"\x722D\x9738\x8CFD\x5DF2\x5831\x540D";
const wchar_t kNotSignupPeriodLog[] =
    L"\x722D\x9738\x8CFD\x4E0D\x518D\x5831\x540D\x671F\x9593";

enum PendingAction : LONG
{
    kNoAction = 0,
    kSendSignup,
    kLogAlreadySignup,
    kLogNotSignupPeriod
};

volatile LONG g_queryIssued = 0;
volatile LONG g_waiting = 0;
volatile LONG g_resolved = 0;
volatile LONG g_pendingAction = kNoAction;
volatile LONG g_pauseUntil = 0;

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool SkipUtf()
    {
        if (!CanRead(2)) return false;
        const uint16_t length = ReadBe16Unaligned(cursor);
        cursor += 2;
        if (!CanRead(length)) return false;
        cursor += length;
        return true;
    }
};

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(opcode, payload, payloadLength);
}

bool ParseSignupPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    int32_t& signupState,
    int32_t& leftTime)
{
    if (!payload || payloadLength < 11) return false;
    Reader reader{ payload, payload + payloadLength };
    BYTE state = 0;
    uint32_t remaining = 0;
    uint32_t minLevel = 0;
    if (!reader.ReadByte(state) ||
        !reader.ReadU32(remaining) ||
        !reader.ReadU32(minLevel) ||
        !reader.SkipUtf()) {
        return false;
    }
    signupState = static_cast<int32_t>(state);
    leftTime = static_cast<int32_t>(remaining);
    return true;
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) != kSignupPanel || g_waiting == 0 || g_resolved != 0) return;

    int32_t signupState = 0;
    int32_t leftTime = 0;
    if (!ParseSignupPanel(payload, payloadLength, signupState, leftTime)) return;
    if (InterlockedCompareExchange(&g_resolved, 1, 0) != 0) return;

    InterlockedExchange(&g_waiting, 0);
    if (signupState == 0 && leftTime > 0) {
        InterlockedExchange(&g_pendingAction, kSendSignup);
    } else if (signupState == 1) {
        InterlockedExchange(&g_pendingAction, kLogAlreadySignup);
    } else {
        InterlockedExchange(&g_pendingAction, kLogNotSignupPeriod);
    }
}

void StopUntilTomorrow()
{
    InterlockedExchange(&g_pauseUntil, static_cast<LONG>(NextLocalDay0101Tick()));
    InterlockedExchange(&g_queryIssued, 0);
    InterlockedExchange(&g_waiting, 0);
    InterlockedExchange(&g_resolved, 0);
    InterlockedExchange(&g_pendingAction, kNoAction);
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_queryIssued, 0);
    InterlockedExchange(&g_waiting, 0);
    InterlockedExchange(&g_resolved, 0);
    InterlockedExchange(&g_pendingAction, kNoAction);
    InterlockedExchange(&g_pauseUntil, 0);
    (void)enabled;
}

void Tick()
{
    if (g_mainBase == 0 || TaskDispatchUi::g_crossArenaSignupSwitch == 0) return;

    const DWORD now = GetTickCount();
    const DWORD pauseUntil = static_cast<DWORD>(g_pauseUntil);
    if (pauseUntil != 0 && static_cast<LONG>(now - pauseUntil) < 0) {
        return;
    }
    if (pauseUntil != 0) {
        InterlockedExchange(&g_pauseUntil, 0);
    }

    const LONG action = InterlockedExchange(&g_pendingAction, kNoAction);
    switch (action) {
    case kSendSignup:
        SendPacket(kSignup, nullptr, 0);
        GameLog::Write(L"%s", kSignupLog);
        StopUntilTomorrow();
        return;
    case kLogAlreadySignup:
        GameLog::Write(L"%s", kAlreadySignupLog);
        StopUntilTomorrow();
        return;
    case kLogNotSignupPeriod:
        GameLog::Write(L"%s", kNotSignupPeriodLog);
        StopUntilTomorrow();
        return;
    default:
        break;
    }

    if (InterlockedCompareExchange(&g_queryIssued, 1, 0) != 0) return;

    const BYTE enterMode = 0;
    InterlockedExchange(&g_resolved, 0);
    InterlockedExchange(&g_waiting, 1);
    SendPacket(kEnter, &enterMode, sizeof(enterMode));
}

}

namespace SupremeVote
{

constexpr uint32_t kPortal = 0x2C44;
constexpr uint32_t kContestInfo = 0x2C43;
constexpr uint32_t kCheersPanel = 0x2C42;
constexpr uint32_t kContestPanel = 0x2C4A;
constexpr uint32_t kCheersPanelResult = 0x2C49;
constexpr uint32_t kScheduleResult = 0x2C4E;
constexpr uint32_t kRequestConsume = 0x0204;
constexpr uint32_t kConsumeCost = 0x0206;
constexpr uint32_t kConsumeTypeCheers = 48;
constexpr size_t kScheduleNodeCount = 31;
constexpr size_t kMaxMatchCount = (kScheduleNodeCount - 1) / 2;
constexpr DWORD kRetryIntervalMs = 300000;
constexpr DWORD kStageTimeoutMs = 15000;

enum State : LONG
{
    kIdle = 0,
    kNeedPortal,
    kWaitingSchedule,
    kNeedContestInfo,
    kWaitingContestInfo,
    kNeedCheersPanel,
    kWaitingCheersPanel,
    kNeedConsume,
    kWaitingConsume,
    kWaitingConsumeResult
};

volatile LONG g_state = kIdle;
volatile LONG g_tickRunning = 0;
volatile LONG g_currentMatch = 0;
volatile LONG g_doneMask = 0;
volatile LONG g_currentBattleId = 0;
volatile LONG g_currentNodeId = 0;
volatile LONG g_observationMask = 0;
volatile LONG g_observationPending = 0;
volatile LONG g_observationBattleId = 0;
volatile LONG g_observationPanelType = 0;
volatile LONG g_observationLeftState = 0;
volatile LONG g_observationLeftAble = 0;
volatile LONG g_observationLeftNodeId = 0;
volatile LONG g_observationRightState = 0;
volatile LONG g_observationRightAble = 0;
volatile LONG g_observationRightNodeId = 0;
volatile LONG g_observationAction = 0;
volatile LONG g_cheersObservationPending = 0;
volatile LONG g_cheersObservationBattleId = 0;
volatile LONG g_cheersObservationNodeId = 0;
volatile LONG g_cheersObservationGold = 0;
volatile LONG g_consumeObservationPending = 0;
volatile LONG g_consumeObservationBattleId = 0;
volatile LONG g_consumeObservationNodeId = 0;
volatile LONG g_consumeObservationCost = 0;
volatile LONG g_verifyPending = 0;
volatile LONG g_successLogPending = 0;
volatile LONG g_retrySoon = 0;
volatile DWORD g_stageDeadline = 0;
volatile DWORD g_nextScheduleTick = 0;
uint32_t g_matchIds[kMaxMatchCount]{};
uint32_t g_lastMatchIds[kMaxMatchCount]{};

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) return false;
        cursor += bytes;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

struct Contestant
{
    uint32_t nodeId = 0;
    BYTE cheersState = 0;
    BYTE cheerAble = 0;
};

struct ScheduleEntry
{
    uint32_t id = 0;
    uint32_t state = 0;
    bool hasParticipant = false;
};

bool TimeReached(DWORD now, DWORD target)
{
    return static_cast<LONG>(now - target) >= 0;
}

void WriteBe16(BYTE* output, uint16_t value)
{
    output[0] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[1] = static_cast<BYTE>(value & 0xFF);
}

void WriteBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(opcode, payload, payloadLength);
}

void SendU32(uint32_t opcode, uint32_t value)
{
    BYTE payload[4]{};
    WriteBe32(payload, value);
    SendPacket(opcode, payload, sizeof(payload));
}

void SendPair(uint32_t opcode, uint32_t first, uint32_t second)
{
    BYTE payload[8]{};
    WriteBe32(payload, first);
    WriteBe32(payload + 4, second);
    SendPacket(opcode, payload, sizeof(payload));
}

void SendPortal()
{
    BYTE payload[5]{};
    payload[0] = 0;
    WriteBe32(payload + 1, 0xFFFFFFFFu);
    SendPacket(kPortal, payload, sizeof(payload));
}

void SendConsume(uint32_t opcode, uint32_t battleId, uint32_t nodeId)
{
    BYTE payload[14]{};
    WriteBe32(payload, kConsumeTypeCheers);
    WriteBe16(payload + 4, 2);
    WriteBe32(payload + 6, battleId);
    WriteBe32(payload + 10, nodeId);
    SendPacket(opcode, payload, sizeof(payload));
}

void BeginConsumeRequest()
{
    const DWORD now = GetTickCount();
    g_stageDeadline = now + kStageTimeoutMs;
    InterlockedExchange(&g_state, kWaitingConsumeResult);
    SendConsume(
        kRequestConsume,
        static_cast<uint32_t>(g_currentBattleId),
        static_cast<uint32_t>(g_currentNodeId));
}

void ScheduleRetry(DWORD now)
{
    std::memset(g_matchIds, 0, sizeof(g_matchIds));
    InterlockedExchange(&g_currentMatch, 0);
    InterlockedExchange(&g_currentBattleId, 0);
    InterlockedExchange(&g_currentNodeId, 0);
    InterlockedExchange(&g_verifyPending, 0);
    InterlockedExchange(&g_retrySoon, 0);
    g_nextScheduleTick = now + kRetryIntervalMs;
    InterlockedExchange(&g_state, kIdle);
}

void StopUntilTomorrow()
{
    std::memset(g_matchIds, 0, sizeof(g_matchIds));
    InterlockedExchange(&g_currentMatch, 0);
    InterlockedExchange(&g_currentBattleId, 0);
    InterlockedExchange(&g_currentNodeId, 0);
    InterlockedExchange(&g_doneMask, 0);
    InterlockedExchange(&g_verifyPending, 0);
    InterlockedExchange(&g_retrySoon, 0);
    g_nextScheduleTick = NextLocalDay0101Tick();
    InterlockedExchange(&g_state, kIdle);
}

void AdvanceMatch(bool markDone)
{
    LONG index = g_currentMatch;
    if (index >= 0 && index < static_cast<LONG>(kMaxMatchCount) && markDone) {
        InterlockedOr(&g_doneMask, 1L << index);
    }
    InterlockedExchange(&g_verifyPending, 0);

    ++index;
    while (index < static_cast<LONG>(kMaxMatchCount)) {
        if ((g_doneMask & (1L << index)) == 0 && g_matchIds[index] != 0) {
            InterlockedExchange(&g_currentMatch, index);
            InterlockedExchange(&g_currentBattleId, static_cast<LONG>(g_matchIds[index]));
            InterlockedExchange(&g_currentNodeId, 0);
            InterlockedExchange(&g_state, kNeedContestInfo);
            return;
        }
        ++index;
    }

    if (InterlockedExchange(&g_retrySoon, 0) != 0) {
        ScheduleRetry(GetTickCount());
    } else {
        StopUntilTomorrow();
    }
}

void StartCurrentScan()
{
    LONG index = 0;
    while (index < static_cast<LONG>(kMaxMatchCount)) {
        if ((g_doneMask & (1L << index)) == 0 && g_matchIds[index] != 0) {
            InterlockedExchange(&g_currentMatch, index);
            InterlockedExchange(&g_currentBattleId, static_cast<LONG>(g_matchIds[index]));
            InterlockedExchange(&g_currentNodeId, 0);
            InterlockedExchange(&g_state, kNeedContestInfo);
            return;
        }
        ++index;
    }
    StopUntilTomorrow();
}

bool ParseSchedule(const BYTE* payload, uint32_t payloadLength, uint32_t output[kMaxMatchCount])
{
    if (!payload || payloadLength < 2) return false;
    Reader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU16(count) || count != kScheduleNodeCount) return false;

    std::memset(output, 0, sizeof(uint32_t) * kMaxMatchCount);
    ScheduleEntry entries[kScheduleNodeCount]{};
    for (uint16_t index = 0; index < count; ++index) {
        uint32_t id = 0;
        uint32_t ignored = 0;
        uint32_t state = 0;
        BYTE group = 0;
        uint16_t nameLength = 0;
        if (!reader.ReadU32(id) || !reader.ReadByte(group) || !reader.Skip(8) ||
            !reader.ReadU16(nameLength) || !reader.Skip(nameLength) ||
            !reader.ReadU32(ignored) || !reader.ReadU32(state) ||
            !reader.ReadU32(ignored) || !reader.SkipUtf() || !reader.SkipUtf() ||
            !reader.SkipUtf()) {
            return false;
        }
        entries[index].id = id;
        entries[index].state = state;
        entries[index].hasParticipant = nameLength > 0;
    }

    size_t outputIndex = 0;
    for (size_t parentIndex = 0; parentIndex < kMaxMatchCount; ++parentIndex) {
        const size_t leftIndex = parentIndex * 2 + 1;
        const size_t rightIndex = (parentIndex + 1) * 2;
        if (rightIndex >= kScheduleNodeCount || outputIndex >= kMaxMatchCount) break;
        if (entries[parentIndex].id != 0 &&
            entries[leftIndex].hasParticipant &&
            entries[rightIndex].hasParticipant &&
            entries[leftIndex].state > 0 &&
            entries[rightIndex].state > 0) {
            output[outputIndex++] = entries[parentIndex].id;
        }
    }

    uint32_t ignored = 0;
    BYTE ignoredByte = 0;
    return reader.SkipUtf() && reader.ReadU32(ignored) &&
        reader.ReadByte(ignoredByte) && reader.ReadByte(ignoredByte) &&
        reader.ReadByte(ignoredByte) && reader.SkipUtf();
}

bool ReadContestant(Reader& reader, Contestant& contestant)
{
    uint32_t ignored = 0;
    return reader.ReadU32(contestant.nodeId) &&
        reader.ReadU32(ignored) &&
        reader.ReadU32(ignored) &&
        reader.ReadByte(contestant.cheersState) &&
        reader.ReadU32(ignored) &&
        reader.ReadByte(contestant.cheerAble) &&
        reader.SkipUtf();
}

bool ParseContestPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& battleId,
    Contestant contestants[2],
    BYTE& contestPanelType)
{
    if (!payload || payloadLength < 6) return false;
    Reader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU32(battleId) || !reader.ReadU16(count) || count > 16) return false;

    for (uint16_t index = 0; index < count; ++index) {
        Contestant contestant{};
        if (!ReadContestant(reader, contestant)) return false;
        if (index < 2) contestants[index] = contestant;
    }
    if (count < 2) return false;

    uint32_t ignored = 0;
    BYTE ignoredByte = 0;
    return reader.ReadU32(ignored) && reader.ReadByte(ignoredByte) &&
        reader.ReadU32(ignored) && reader.ReadU32(ignored) &&
        reader.ReadByte(ignoredByte) && reader.ReadByte(contestPanelType) &&
        reader.SkipUtf();
}

bool ParseCheersPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& battleId,
    uint32_t& nodeId,
    int32_t& gold)
{
    if (!payload || payloadLength < 19) return false;
    Reader reader{ payload, payload + payloadLength };
    uint32_t coupon = 0;
    uint32_t rawGold = 0;
    BYTE ignoredByte = 0;
    return reader.ReadU32(battleId) && reader.ReadU32(nodeId) &&
        reader.ReadU32(coupon) && reader.ReadU32(rawGold) &&
        reader.ReadByte(ignoredByte) && reader.SkipUtf() &&
        (gold = static_cast<int32_t>(rawGold), true);
}

bool ParseConsumeCost(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& battleId,
    uint32_t& nodeId,
    uint32_t& cost)
{
    if (!payload || payloadLength < 20) return false;
    Reader reader{ payload, payload + payloadLength };
    uint32_t consumeType = 0;
    uint16_t count = 0;
    if (!reader.ReadU32(consumeType) || consumeType != kConsumeTypeCheers ||
        !reader.ReadU16(count) || count > 16) {
        return false;
    }

    battleId = 0;
    nodeId = 0;
    for (uint16_t index = 0; index < count; ++index) {
        uint32_t value = 0;
        if (!reader.ReadU32(value)) return false;
        if (index == 0) battleId = value;
        if (index == 1) nodeId = value;
    }
    return count >= 2 && reader.ReadU32(cost) && reader.SkipUtf();
}

void PublishContestObservation(
    uint32_t battleId,
    const Contestant contestants[2],
    BYTE contestPanelType,
    LONG action)
{
    const LONG index = InterlockedCompareExchange(&g_currentMatch, 0, 0);
    if (index < 0 || index >= static_cast<LONG>(kMaxMatchCount)) return;
    const LONG bit = 1L << index;
    if ((InterlockedOr(&g_observationMask, bit) & bit) != 0) return;

    InterlockedExchange(&g_observationBattleId, static_cast<LONG>(battleId));
    InterlockedExchange(&g_observationPanelType, static_cast<LONG>(contestPanelType));
    InterlockedExchange(&g_observationLeftState, static_cast<LONG>(contestants[0].cheersState));
    InterlockedExchange(&g_observationLeftAble, static_cast<LONG>(contestants[0].cheerAble));
    InterlockedExchange(&g_observationLeftNodeId, static_cast<LONG>(contestants[0].nodeId));
    InterlockedExchange(&g_observationRightState, static_cast<LONG>(contestants[1].cheersState));
    InterlockedExchange(&g_observationRightAble, static_cast<LONG>(contestants[1].cheerAble));
    InterlockedExchange(&g_observationRightNodeId, static_cast<LONG>(contestants[1].nodeId));
    InterlockedExchange(&g_observationAction, action);
    InterlockedExchange(&g_observationPending, 1);
}

void FlushContestObservation()
{
    InterlockedExchange(&g_observationPending, 0);
}

void PublishCheersObservation(uint32_t battleId, uint32_t nodeId, int32_t gold)
{
    InterlockedExchange(&g_cheersObservationBattleId, static_cast<LONG>(battleId));
    InterlockedExchange(&g_cheersObservationNodeId, static_cast<LONG>(nodeId));
    InterlockedExchange(&g_cheersObservationGold, static_cast<LONG>(gold));
    InterlockedExchange(&g_cheersObservationPending, 1);
}

void FlushCheersObservation()
{
    InterlockedExchange(&g_cheersObservationPending, 0);
}

void PublishConsumeObservation(uint32_t battleId, uint32_t nodeId, uint32_t cost)
{
    InterlockedExchange(&g_consumeObservationBattleId, static_cast<LONG>(battleId));
    InterlockedExchange(&g_consumeObservationNodeId, static_cast<LONG>(nodeId));
    InterlockedExchange(&g_consumeObservationCost, static_cast<LONG>(cost));
    InterlockedExchange(&g_consumeObservationPending, 1);
}

void FlushConsumeObservation()
{
    InterlockedExchange(&g_consumeObservationPending, 0);
}

void FlushSuccessLog()
{
    if (InterlockedExchange(&g_successLogPending, 0) == 0) return;
    GameLog::Write(L"爭霸戰 助威");
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    const uint32_t packet = opcode & 0xFFFF;
    const LONG state = g_state;

    if (packet == kScheduleResult && state == kWaitingSchedule) {
        uint32_t matches[kMaxMatchCount]{};
        if (!ParseSchedule(payload, payloadLength, matches)) return;
        if (std::memcmp(matches, g_lastMatchIds, sizeof(matches)) != 0) {
            std::memcpy(g_lastMatchIds, matches, sizeof(matches));
            InterlockedExchange(&g_doneMask, 0);
        }
        std::memcpy(g_matchIds, matches, sizeof(g_matchIds));
        StartCurrentScan();
        return;
    }

    if (packet == kContestPanel && state == kWaitingContestInfo) {
        uint32_t battleId = 0;
        Contestant contestants[2]{};
        BYTE contestPanelType = 0;
        if (!ParseContestPanel(
                payload,
                payloadLength,
                battleId,
                contestants,
                contestPanelType) ||
            battleId != static_cast<uint32_t>(g_currentBattleId)) {
            return;
        }

        const bool leftCheered = contestPanelType == 1 &&
            contestants[0].cheersState == 2;
        const bool leftEligible = contestPanelType == 1 &&
            contestants[0].cheersState == 1;
        PublishContestObservation(
            battleId,
            contestants,
            contestPanelType,
            leftEligible ? 2 : (leftCheered ? 1 : 0));

        if (leftEligible) {
            if (InterlockedExchange(&g_verifyPending, 0) != 0) {
                InterlockedExchange(&g_retrySoon, 1);
                AdvanceMatch(false);
                return;
            }
            InterlockedExchange(&g_currentNodeId, static_cast<LONG>(contestants[0].nodeId));
            InterlockedExchange(&g_state, kNeedCheersPanel);
        } else if (leftCheered) {
            if (InterlockedExchange(&g_verifyPending, 0) != 0) {
                InterlockedExchange(&g_successLogPending, 1);
            }
            AdvanceMatch(true);
        } else {
            AdvanceMatch(false);
        }
        return;
    }

    if (packet == kCheersPanelResult &&
        (state == kWaitingCheersPanel || state == kWaitingConsumeResult)) {
        uint32_t battleId = 0;
        uint32_t nodeId = 0;
        int32_t gold = 0;
        if (!ParseCheersPanel(payload, payloadLength, battleId, nodeId, gold) ||
            battleId != static_cast<uint32_t>(g_currentBattleId) ||
            nodeId != static_cast<uint32_t>(g_currentNodeId)) {
            return;
        }
        PublishCheersObservation(battleId, nodeId, gold);
        if (state == kWaitingConsumeResult) {
            InterlockedExchange(&g_verifyPending, 1);
            InterlockedExchange(&g_state, kNeedContestInfo);
        } else if (gold == 0) {
            InterlockedExchange(&g_state, kNeedConsume);
        } else {
            AdvanceMatch(true);
        }
        return;
    }

    if (packet == kConsumeCost &&
        (state == kWaitingConsume || state == kWaitingConsumeResult)) {
        uint32_t battleId = 0;
        uint32_t nodeId = 0;
        uint32_t cost = 0;
        if (!ParseConsumeCost(payload, payloadLength, battleId, nodeId, cost) ||
            battleId != static_cast<uint32_t>(g_currentBattleId) ||
            nodeId != static_cast<uint32_t>(g_currentNodeId)) {
            return;
        }
        PublishConsumeObservation(battleId, nodeId, cost);
        if (cost == 0) {
            InterlockedExchange(&g_verifyPending, 1);
            InterlockedExchange(&g_state, kNeedContestInfo);
        } else {
            AdvanceMatch(true);
        }
        return;
    }
}

void TickImpl()
{
    if (g_mainBase == 0 || TaskDispatchUi::g_supremeVoteSwitch == 0) return;

    FlushContestObservation();
    FlushCheersObservation();
    FlushConsumeObservation();
    FlushSuccessLog();

    const DWORD now = GetTickCount();
    LONG state = g_state;
    if (state == kIdle) {
        if (!TimeReached(now, g_nextScheduleTick)) return;
        InterlockedExchange(&g_state, kNeedPortal);
        state = kNeedPortal;
    }

    if ((state == kWaitingSchedule || state == kWaitingContestInfo ||
         state == kWaitingCheersPanel || state == kWaitingConsume ||
         state == kWaitingConsumeResult) &&
        TimeReached(now, g_stageDeadline)) {
        if (state == kWaitingSchedule) {
            ScheduleRetry(now);
        } else {
            InterlockedExchange(&g_retrySoon, 1);
            AdvanceMatch(false);
        }
        return;
    }

    switch (state) {
    case kNeedPortal:
        SendPortal();
        g_stageDeadline = now + kStageTimeoutMs;
        InterlockedExchange(&g_state, kWaitingSchedule);
        break;
    case kNeedContestInfo:
        SendU32(kContestInfo, static_cast<uint32_t>(g_currentBattleId));
        g_stageDeadline = now + kStageTimeoutMs;
        InterlockedExchange(&g_state, kWaitingContestInfo);
        break;
    case kNeedCheersPanel:
        SendPair(
            kCheersPanel,
            static_cast<uint32_t>(g_currentBattleId),
            static_cast<uint32_t>(g_currentNodeId));
        g_stageDeadline = now + kStageTimeoutMs;
        InterlockedExchange(&g_state, kWaitingCheersPanel);
        break;
    case kNeedConsume:
        BeginConsumeRequest();
        break;
    default:
        break;
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) return;
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_currentMatch, 0);
    InterlockedExchange(&g_currentBattleId, 0);
    InterlockedExchange(&g_currentNodeId, 0);
    InterlockedExchange(&g_doneMask, 0);
    InterlockedExchange(&g_observationMask, 0);
    InterlockedExchange(&g_observationPending, 0);
    InterlockedExchange(&g_cheersObservationPending, 0);
    InterlockedExchange(&g_consumeObservationPending, 0);
    InterlockedExchange(&g_verifyPending, 0);
    InterlockedExchange(&g_successLogPending, 0);
    InterlockedExchange(&g_retrySoon, 0);
    std::memset(g_matchIds, 0, sizeof(g_matchIds));
    std::memset(g_lastMatchIds, 0, sizeof(g_lastMatchIds));
    if (enabled != 0) {
        g_nextScheduleTick = 0;
    }
}

}

namespace CountryTransport
{
extern volatile LONG g_uiSwitch;
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool HandleUiCommand(WPARAM wParam);
void RefreshPersistentSwitch();
void EnsureCheckbox(HWND parent, int x, int y, int width, int height);
void SetCheckboxFont(HFONT font);
void ShowCheckbox();
void DestroyCheckbox();
bool PersistSwitch(LONG value);
}

namespace SecretTreasure
{
extern volatile LONG g_uiSwitch;
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
void OnEnabledChanged(LONG enabled);
bool HandleUiCommand(WPARAM wParam);
void RefreshPersistentSwitch();
void EnsureCheckbox(HWND parent, int x, int y, int width, int height);
void SetCheckboxFont(HFONT font);
void ShowCheckbox();
void DestroyCheckbox();
bool PersistSwitch(LONG value);
}

namespace AutoOpenBox
{
extern volatile LONG g_uiSwitch;
void Tick();
void ConfirmTick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool HandleUiCommand(WPARAM wParam);
void RefreshPersistentSwitch();
void EnsureCheckbox(HWND parent, int x, int y, int width, int height);
void SetCheckboxFont(HFONT font);
void ShowCheckbox();
void DestroyCheckbox();
bool PersistSwitch(LONG value);
}

namespace CountryDonate
{
extern volatile LONG g_uiSwitch;
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool HandleUiCommand(WPARAM wParam);
void RefreshPersistentSwitch();
void EnsureCheckbox(HWND parent, int x, int y, int width, int height);
void SetCheckboxFont(HFONT font);
void ShowCheckbox();
void DestroyCheckbox();
bool PersistSwitch(LONG value);
}

namespace CountryDonate
{

constexpr UINT kCheckboxId = 0x7B12;
constexpr uint32_t kCountryQueryOpcode = 0x3AAD;
constexpr uint32_t kCountryPanelOpcode = 0x3AAE;
constexpr uint32_t kCountryDonateOpcode = 0x3AAF;
constexpr uint32_t kGuardQueryOpcode = 0x418A;
constexpr uint32_t kGuardPanelOpcode = 0x418B;
constexpr uint32_t kGuardDonateOpcode = 0x418C;
constexpr DWORD kQueryIntervalMs = 60000;
constexpr DWORD kResponseTimeoutMs = 15000;
constexpr DWORD kPendingSendTimeoutMs = 45000;
constexpr uint16_t kMaxResources = 32;
const wchar_t kConfigSection[] = L"MAIN";
const wchar_t kConfigKey[] = L"bCountryDonate";
const wchar_t kCheckboxText[] = L"\x5EFA\x7BC9\x7981\x885B\x8ECD";

enum Phase : LONG
{
    kIdle = 0,
    kWaitingInitial,
    kWaitingRefresh
};

volatile LONG g_uiSwitch = 0;
volatile LONG g_uiSwitchKeyReady = 0;
volatile LONG g_uiSwitchDirty = 0;
volatile LONG g_enabled = 0;
volatile LONG g_nextQueryTick = 0;
volatile LONG g_countryPhase = kIdle;
volatile LONG g_countryDeadline = 0;
volatile LONG g_countryPendingRefreshes = 0;
volatile LONG g_countryResponsePending = 0;
volatile LONG g_countryPendingMask = 0;
volatile LONG g_guardPhase = kIdle;
volatile LONG g_guardDeadline = 0;
volatile LONG g_guardPendingRefreshes = 0;
volatile LONG g_guardResponsePending = 0;
volatile LONG g_guardPendingMask = 0;
volatile LONG g_pendingLogs = 0;
HWND g_checkboxHwnd = nullptr;

enum DonationLog : LONG
{
    kCountrySilverLog = 1L << 0,
    kCountryWoodLog = 1L << 1,
    kGuardSilverLog = 1L << 2,
    kGuardWoodLog = 1L << 3
};

class Reader
{
public:
    Reader(const BYTE* data, uint32_t length)
        : cursor_(data), end_(data ? data + length : nullptr)
    {
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor_ || cursor_ + 2 > end_) return false;
        value = ReadBe16Unaligned(cursor_);
        cursor_ += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor_ || cursor_ + 4 > end_) return false;
        value = ReadBe32Unaligned(cursor_);
        cursor_ += 4;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        if (!ReadU16(length) || !cursor_ ||
            length > static_cast<size_t>(end_ - cursor_)) {
            return false;
        }
        cursor_ += length;
        return true;
    }

private:
    const BYTE* cursor_ = nullptr;
    const BYTE* end_ = nullptr;
};

bool TimeReached(DWORD now, DWORD target)
{
    return static_cast<LONG>(now - target) >= 0;
}

void ClearCountryState()
{
    InterlockedExchange(&g_countryPhase, kIdle);
    InterlockedExchange(&g_countryDeadline, 0);
    InterlockedExchange(&g_countryPendingRefreshes, 0);
    InterlockedExchange(&g_countryResponsePending, 0);
    InterlockedExchange(&g_countryPendingMask, 0);
}

void ClearGuardState()
{
    InterlockedExchange(&g_guardPhase, kIdle);
    InterlockedExchange(&g_guardDeadline, 0);
    InterlockedExchange(&g_guardPendingRefreshes, 0);
    InterlockedExchange(&g_guardResponsePending, 0);
    InterlockedExchange(&g_guardPendingMask, 0);
}

void DrainPendingLogs()
{
    const LONG pending = InterlockedExchange(&g_pendingLogs, 0);
    if ((pending & kCountrySilverLog) != 0) {
        GameLog::Write(L"建築捐獻 銀幣");
    }
    if ((pending & kCountryWoodLog) != 0) {
        GameLog::Write(L"建築捐獻 木材");
    }
    if ((pending & kGuardSilverLog) != 0) {
        GameLog::Write(L"禁衛軍捐獻 銀幣");
    }
    if ((pending & kGuardWoodLog) != 0) {
        GameLog::Write(L"禁衛軍捐獻 木材");
    }
}

void SetEnabled(LONG enabled)
{
    const LONG next = enabled != 0 ? 1 : 0;
    const LONG previous = InterlockedExchange(&g_enabled, next);
    if (previous != next) {
        ClearCountryState();
        ClearGuardState();
        InterlockedExchange(&g_nextQueryTick, 0);
    }
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(
                kConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_uiSwitchKeyReady, 1);
    InterlockedExchange(&g_uiSwitchDirty, 0);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_uiSwitch, 0);
            SetEnabled(0);
            return PersistSwitch(0);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kConfigSection,
            kConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_uiSwitch, enabled);
        SetEnabled(enabled);
        InterlockedExchange(&g_uiSwitchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RefreshPersistentSwitch()
{
    if (g_uiSwitchKeyReady != 0) return;
    const bool ready = g_uiSwitchDirty != 0
        ? PersistSwitch(g_uiSwitch)
        : LoadSwitch();
    if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        SendMessageW(
            g_checkboxHwnd,
            BM_SETCHECK,
            g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
    }
}

void SyncUiSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) return;
    const LONG value =
        SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_uiSwitch, value);
    SetEnabled(value);
    InterlockedExchange(&g_uiSwitchDirty, 1);
    PersistSwitch(value);
}

bool HandleUiCommand(WPARAM wParam)
{
    if (LOWORD(wParam) != kCheckboxId) return false;
    SyncUiSwitch();
    return true;
}

void EnsureCheckbox(HWND parent, int x, int y, int width, int height)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) return;
    g_checkboxHwnd = CreateWindowExW(
        0,
        L"Button",
        kCheckboxText,
        0x50018003,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
        nullptr,
        nullptr);
}

void SetCheckboxFont(HFONT font)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd) && font) {
        SendMessageW(
            g_checkboxHwnd,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(font),
            TRUE);
    }
}

void ShowCheckbox()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) return;
    SendMessageW(
        g_checkboxHwnd,
        BM_SETCHECK,
        g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
        0);
    ShowWindow(g_checkboxHwnd, SW_SHOW);
}

void DestroyCheckbox()
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        DestroyWindow(g_checkboxHwnd);
    }
    g_checkboxHwnd = nullptr;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(
        opcode,
        payload,
        payloadLength);
}

void SendCountryDonation(uint16_t type)
{
    BYTE payload[2] = {
        static_cast<BYTE>((type >> 8) & 0xFF),
        static_cast<BYTE>(type & 0xFF),
    };
    SendPacket(kCountryDonateOpcode, payload, sizeof(payload));
}

void SendGuardDonation(uint32_t type)
{
    BYTE payload[4] = {
        static_cast<BYTE>((type >> 24) & 0xFF),
        static_cast<BYTE>((type >> 16) & 0xFF),
        static_cast<BYTE>((type >> 8) & 0xFF),
        static_cast<BYTE>(type & 0xFF),
    };
    SendPacket(kGuardDonateOpcode, payload, sizeof(payload));
}

bool ParseCountryPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& donateMask)
{
    donateMask = 0;
    Reader reader(payload, payloadLength);
    uint16_t itemCount = 0;
    if (!reader.SkipUtf() ||
        !reader.ReadU16(itemCount) ||
        itemCount > kMaxResources) {
        return false;
    }

    for (uint16_t itemIndex = 0; itemIndex < itemCount; ++itemIndex) {
        uint16_t bonusCount = 0;
        if (!reader.ReadU16(bonusCount) || bonusCount > kMaxResources) {
            return false;
        }

        uint16_t firstType = 0;
        for (uint16_t bonusIndex = 0; bonusIndex < bonusCount; ++bonusIndex) {
            uint16_t type = 0;
            uint32_t value = 0;
            if (!reader.ReadU16(type) ||
                !reader.ReadU32(value) ||
                !reader.SkipUtf()) {
                return false;
            }
            if (bonusIndex == 0) firstType = type;
        }

        uint32_t maxDonate = 0;
        uint32_t curDonate = 0;
        uint32_t leftTime = 0;
        uint32_t maxCd = 0;
        if (!reader.ReadU32(maxDonate) ||
            !reader.ReadU32(curDonate) ||
            !reader.ReadU32(leftTime) ||
            !reader.ReadU32(maxCd) ||
            !reader.SkipUtf()) {
            return false;
        }

        if ((firstType == 3 || firstType == 4) &&
            curDonate < maxDonate &&
            leftTime < maxCd) {
            donateMask |= 1u << firstType;
        }
    }

    uint16_t extraType = 0;
    uint32_t extraValue = 0;
    return reader.ReadU16(extraType) &&
        reader.ReadU32(extraValue) &&
        reader.SkipUtf() &&
        reader.SkipUtf();
}

bool ParseGuardPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& donateMask)
{
    donateMask = 0;
    Reader reader(payload, payloadLength);
    uint32_t ignored = 0;
    uint16_t resourceCount = 0;
    if (!reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU16(resourceCount) ||
        resourceCount > kMaxResources) {
        return false;
    }

    for (uint16_t index = 0; index < resourceCount; ++index) {
        uint32_t type = 0;
        uint32_t valueHigh = 0;
        uint32_t valueLow = 0;
        uint32_t maxHigh = 0;
        uint32_t maxLow = 0;
        uint32_t valuePerTime = 0;
        uint32_t countDown = 0;
        uint32_t cdLimit = 0;
        if (!reader.ReadU32(type) ||
            !reader.ReadU32(valueHigh) ||
            !reader.ReadU32(valueLow) ||
            !reader.ReadU32(maxHigh) ||
            !reader.ReadU32(maxLow) ||
            !reader.ReadU32(valuePerTime) ||
            !reader.ReadU32(countDown) ||
            !reader.ReadU32(cdLimit) ||
            !reader.SkipUtf()) {
            return false;
        }

        if ((type == 3 || type == 4) &&
            (valueHigh != maxHigh || valueLow != maxLow) &&
            countDown < cdLimit) {
            donateMask |= 1u << type;
        }
    }

    return reader.ReadU32(ignored) &&
        reader.ReadU32(ignored) &&
        reader.ReadU32(ignored) &&
        reader.SkipUtf();
}

void SendCountryMask(uint32_t mask)
{
    LONG sent = 0;
    if ((mask & (1u << 3)) != 0) {
        SendCountryDonation(3);
        InterlockedOr(&g_pendingLogs, kCountrySilverLog);
        ++sent;
    }
    if ((mask & (1u << 4)) != 0) {
        SendCountryDonation(4);
        InterlockedOr(&g_pendingLogs, kCountryWoodLog);
        ++sent;
    }
    InterlockedExchange(&g_countryPendingRefreshes, sent);
    if (sent > 0) {
        InterlockedExchange(
            &g_countryDeadline,
            static_cast<LONG>(GetTickCount() + kResponseTimeoutMs));
        InterlockedExchange(&g_countryPhase, kWaitingRefresh);
    } else {
        InterlockedExchange(&g_countryDeadline, 0);
        InterlockedExchange(&g_countryPhase, kIdle);
    }
}

void SendGuardMask(uint32_t mask)
{
    LONG sent = 0;
    if ((mask & (1u << 3)) != 0) {
        SendGuardDonation(3);
        InterlockedOr(&g_pendingLogs, kGuardSilverLog);
        ++sent;
    }
    if ((mask & (1u << 4)) != 0) {
        SendGuardDonation(4);
        InterlockedOr(&g_pendingLogs, kGuardWoodLog);
        ++sent;
    }
    InterlockedExchange(&g_guardPendingRefreshes, sent);
    if (sent > 0) {
        InterlockedExchange(
            &g_guardDeadline,
            static_cast<LONG>(GetTickCount() + kResponseTimeoutMs));
        InterlockedExchange(&g_guardPhase, kWaitingRefresh);
    } else {
        InterlockedExchange(&g_guardDeadline, 0);
        InterlockedExchange(&g_guardPhase, kIdle);
    }
}

void ConsumePendingActions()
{
    if (InterlockedExchange(&g_countryResponsePending, 0) != 0) {
        const uint32_t mask = static_cast<uint32_t>(
            InterlockedExchange(&g_countryPendingMask, 0));
        SendCountryMask(mask);
    }
    if (InterlockedExchange(&g_guardResponsePending, 0) != 0) {
        const uint32_t mask = static_cast<uint32_t>(
            InterlockedExchange(&g_guardPendingMask, 0));
        SendGuardMask(mask);
    }
}

void HandleRecvPacket(
    uint32_t opcode,
    const BYTE* payload,
    uint32_t payloadLength)
{
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return;

    const uint32_t packet = opcode & 0xFFFF;
    if (packet == kCountryPanelOpcode) {
        const LONG phase = InterlockedCompareExchange(&g_countryPhase, 0, 0);
        if (phase == kWaitingInitial) {
            uint32_t mask = 0;
            if (!ParseCountryPanel(payload, payloadLength, mask)) return;
            InterlockedExchange(&g_countryPendingMask, static_cast<LONG>(mask));
            InterlockedExchange(
                &g_countryDeadline,
                static_cast<LONG>(GetTickCount() + kPendingSendTimeoutMs));
            InterlockedExchange(&g_countryResponsePending, 1);
        } else if (phase == kWaitingRefresh) {
            uint32_t ignoredMask = 0;
            if (!ParseCountryPanel(payload, payloadLength, ignoredMask)) return;
            const LONG remaining =
                InterlockedDecrement(&g_countryPendingRefreshes);
            if (remaining <= 0) {
                ClearCountryState();
            }
        }
        return;
    }

    if (packet == kGuardPanelOpcode) {
        const LONG phase = InterlockedCompareExchange(&g_guardPhase, 0, 0);
        if (phase == kWaitingInitial) {
            uint32_t mask = 0;
            if (!ParseGuardPanel(payload, payloadLength, mask)) return;
            InterlockedExchange(&g_guardPendingMask, static_cast<LONG>(mask));
            InterlockedExchange(
                &g_guardDeadline,
                static_cast<LONG>(GetTickCount() + kPendingSendTimeoutMs));
            InterlockedExchange(&g_guardResponsePending, 1);
        } else if (phase == kWaitingRefresh) {
            uint32_t ignoredMask = 0;
            if (!ParseGuardPanel(payload, payloadLength, ignoredMask)) return;
            const LONG remaining =
                InterlockedDecrement(&g_guardPendingRefreshes);
            if (remaining <= 0) {
                ClearGuardState();
            }
        }
    }
}

void Tick()
{
    if (g_mainBase == 0) {
        return;
    }
    DrainPendingLogs();
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return;

    const DWORD now = GetTickCount();
    const DWORD countryDeadline =
        static_cast<DWORD>(g_countryDeadline);
    if (InterlockedCompareExchange(&g_countryPhase, 0, 0) != kIdle &&
        TimeReached(now, countryDeadline)) {
        ClearCountryState();
    }
    const DWORD guardDeadline =
        static_cast<DWORD>(g_guardDeadline);
    if (InterlockedCompareExchange(&g_guardPhase, 0, 0) != kIdle &&
        TimeReached(now, guardDeadline)) {
        ClearGuardState();
    }

    ConsumePendingActions();

    const DWORD nextQuery =
        static_cast<DWORD>(g_nextQueryTick);
    if (nextQuery != 0 && !TimeReached(now, nextQuery)) {
        return;
    }

    if (InterlockedCompareExchange(&g_countryPhase, 0, 0) != kIdle ||
        InterlockedCompareExchange(&g_guardPhase, 0, 0) != kIdle) {
        return;
    }

    InterlockedExchange(
        &g_nextQueryTick,
        static_cast<LONG>(now + kQueryIntervalMs));
    InterlockedExchange(
        &g_countryDeadline,
        static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(
        &g_guardDeadline,
        static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(&g_countryPendingRefreshes, 0);
    InterlockedExchange(&g_guardPendingRefreshes, 0);
    InterlockedExchange(&g_countryResponsePending, 0);
    InterlockedExchange(&g_countryPendingMask, 0);
    InterlockedExchange(&g_guardResponsePending, 0);
    InterlockedExchange(&g_guardPendingMask, 0);
    InterlockedExchange(&g_countryPhase, kWaitingInitial);
    InterlockedExchange(&g_guardPhase, kWaitingInitial);
    SendPacket(kCountryQueryOpcode, nullptr, 0);
    SendPacket(kGuardQueryOpcode, nullptr, 0);
}

}

namespace ShenBingPu
{
void Tick();
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace TaskDispatchUi
{
constexpr UINT kCheckboxId = 0x0439;
constexpr UINT kBattleTokenCheckboxId = 0x7B05;
constexpr UINT kZhaoXianNaKeCheckboxId = 0x7B06;
constexpr UINT kTeamBattleRewardCheckboxId = 0x7B07;
constexpr UINT kDianFengZhuLuCheckboxId = 0x7B08;
constexpr UINT kHuanJingCheckboxId = 0x7B09;
constexpr UINT kCrossLeagueSignupCheckboxId = 0x7B0D;
constexpr UINT kCrossArenaSignupCheckboxId = 0x7B0E;
constexpr UINT kSupremeVoteCheckboxId = 0x7B0F;
constexpr UINT kCrossJiudingRewardCheckboxId = 0x7B10;
constexpr UINT kPrivateMessage = 0x8439;
constexpr UINT kTimerId = 0x843A;
const wchar_t kBattleTokenConfigSection[] = L"MAIN";
const wchar_t kTaskDispatchConfigKey[] = L"bTaskDispatch";
const wchar_t kBattleTokenConfigKey[] = L"bBattleToken";
const wchar_t kZhaoXianNaKeConfigKey[] = L"bZhaoXianNaKe";
const wchar_t kTeamBattleRewardConfigKey[] = L"bTeamBattleReward";
const wchar_t kDianFengZhuLuConfigKey[] = L"bDianFengZhuLu";
const wchar_t kHuanJingConfigKey[] = L"bHuanJing";
const wchar_t kCrossLeagueSignupConfigKey[] = L"bCrossLeagueSignup";
const wchar_t kCrossArenaSignupConfigKey[] = L"bCrossArenaSignup";
const wchar_t kSupremeVoteConfigKey[] = L"bSupremeVote";
const wchar_t kCrossJiudingRewardConfigKey[] = L"bCrossJiudingReward";
const wchar_t kCrossLeagueGroupText[] = L"\x8DE8\x670D";
const wchar_t kCrossLeagueSignupCheckboxText[] =
    L"\x806F\x76DF\x722D\x9738\x5831\x540D";
const wchar_t kCrossArenaSignupCheckboxText[] =
    L"\x722D\x9738\x8CFD\x5831\x540D";
const wchar_t kSupremeVoteCheckboxText[] =
    L"\x722D\x9738\x8CFD\x6295\x7968";
const wchar_t kCrossJiudingRewardCheckboxText[] =
    L"\x4E5D\x9F0E\x9818\x734E";
const wchar_t kCrossArenaAnchorText[] = L"\x7AF6\x6280\x5834";

volatile LONG g_started = 0;
volatile LONG g_switch = 0;
volatile LONG g_battleTokenSwitch = 1;
volatile LONG g_zhaoXianNaKeSwitch = 1;
volatile LONG g_teamBattleRewardSwitch = 1;
volatile LONG g_dianFengZhuLuSwitch = 1;
volatile LONG g_huanJingSwitch = 1;
volatile LONG g_crossLeagueSignupSwitch = 0;
volatile LONG g_crossArenaSignupSwitch = 0;
volatile LONG g_supremeVoteSwitch = 0;
volatile LONG g_crossJiudingRewardSwitch = 0;
volatile LONG g_lastValue = 0;
volatile LONG g_hitCount = 0;
volatile LONG g_status = 0;
volatile LONG g_taskDispatchKeyReady = 0;
volatile LONG g_battleTokenKeyReady = 0;
volatile LONG g_zhaoXianNaKeKeyReady = 0;
volatile LONG g_teamBattleRewardKeyReady = 0;
volatile LONG g_dianFengZhuLuKeyReady = 0;
volatile LONG g_huanJingKeyReady = 0;
volatile LONG g_crossLeagueSignupKeyReady = 0;
volatile LONG g_crossArenaSignupKeyReady = 0;
volatile LONG g_supremeVoteKeyReady = 0;
volatile LONG g_crossJiudingRewardKeyReady = 0;
volatile LONG g_taskDispatchDirty = 0;
volatile LONG g_battleTokenDirty = 0;
volatile LONG g_zhaoXianNaKeDirty = 0;
volatile LONG g_teamBattleRewardDirty = 0;
volatile LONG g_dianFengZhuLuDirty = 0;
volatile LONG g_huanJingDirty = 0;
volatile LONG g_crossLeagueSignupDirty = 0;
volatile LONG g_crossArenaSignupDirty = 0;
volatile LONG g_supremeVoteDirty = 0;
volatile LONG g_crossJiudingRewardDirty = 0;
HWND g_settingsHwnd = nullptr;
HWND g_parentHwnd = nullptr;
HWND g_checkboxHwnd = nullptr;
HWND g_battleTokenCheckboxHwnd = nullptr;
HWND g_zhaoXianNaKeCheckboxHwnd = nullptr;
HWND g_teamBattleRewardCheckboxHwnd = nullptr;
HWND g_dianFengZhuLuCheckboxHwnd = nullptr;
HWND g_huanJingCheckboxHwnd = nullptr;
HWND g_crossLeagueGroupHwnd = nullptr;
HWND g_crossLeagueSignupCheckboxHwnd = nullptr;
HWND g_crossArenaSignupCheckboxHwnd = nullptr;
HWND g_supremeVoteCheckboxHwnd = nullptr;
HWND g_crossJiudingRewardCheckboxHwnd = nullptr;
HWND g_crossLeagueParentHwnd = nullptr;
HWND g_weeklyHwnd = nullptr;
HWND g_dailyHwnd = nullptr;
HWND g_crossArenaAnchorHwnd = nullptr;
WNDPROC g_oldProc = nullptr;
WNDPROC g_settingsOldProc = nullptr;
WNDPROC g_crossLeagueOldProc = nullptr;
int g_x = 0;
int g_y = 0;
int g_w = 0;
int g_h = 0;
int g_crossLeagueGroupX = 0;
int g_crossLeagueGroupY = 0;
int g_crossLeagueGroupW = 0;
int g_crossLeagueGroupH = 0;

const wchar_t kSettingsTitle[] = L"\x8A2D\x7F6E";
const wchar_t kCheckboxText[] = L"\x4EFB\x52D9\x6D3E\x9063";
const wchar_t kBattleTokenCheckboxText[] = L"\x6230\x4EE4";
const wchar_t kZhaoXianNaKeCheckboxText[] = L"\x62DB\x52DF\x8CE2\x5BA2";
const wchar_t kTeamBattleRewardCheckboxText[] = L"\x7D44\x968A\x6230";
const wchar_t kDianFengZhuLuCheckboxText[] = L"\x5DD4\x5CF0\x9010\x9E7F";
const wchar_t kHuanJingCheckboxText[] = L"\x5E7B\x5883";
const wchar_t kActivityLoginCheckboxText[] = L"\x6D3B\x52D5\x767B\x5165";

void Start();
}

namespace LegionDungeon
{
constexpr DWORD kActionSwitchOffset = 0x2302C0;
constexpr DWORD kIdleIntervalMs = 0x0BB8;
constexpr DWORD kWaitTimeoutMs = 0x2710;
constexpr DWORD kBattleResultTimeoutMs = 0x7530;
constexpr DWORD kMaxClosedWaitSeconds = 7 * 24 * 60 * 60;
constexpr size_t kDungeonCount = 9;
constexpr size_t kMaxTeams = 10;
constexpr size_t kOrderMemberMaxBytes = 128;
constexpr LONG kOrderRetryMax = 3;
constexpr LONG kCreateTeamMissMax = 6;
constexpr LONG kConsolidateRefreshMax = 1;
constexpr DWORD kCreateGateLeaseMs = 8000;
constexpr DWORD kCreateGateMagic = 0x4C444731;
constexpr DWORD kSoloPanelQueryDelayMs = 3000;
constexpr DWORD kSoloPanelQueryIntervalMs = 3000;
constexpr DWORD kSoloResumeWindowMs = 120000;
constexpr DWORD kConsolidateDelayMs = 15000;
constexpr LONG kUnlimitQueryMaxAttempts = 2;
constexpr DWORD kCycleRestMs = 600000;

struct SharedCreateGate
{
    DWORD magic;
    DWORD ownerProcessId;
    DWORD dungeonId;
    DWORD expiresAt;
};

volatile LONG g_state = 0;
volatile LONG g_currentId = 0;
volatile LONG g_verifyId = 0;
volatile LONG g_verifyIndex = -1;
volatile LONG g_verifyMode = 0;
volatile LONG g_verifyFailedMask = 0;
volatile LONG g_waitBattleResult = 0;
volatile LONG g_armyBattleConfirmed = 0;
volatile LONG g_expectedWinValue = 0;
volatile LONG g_soloVerifyBlocked = 0;
volatile LONG g_maxSoloIndex = -1;
volatile LONG g_pendingId = 0;
volatile LONG g_teamId = 0;
volatile LONG g_logIndex = 0;
volatile LONG g_timeBlocked = 0;
volatile LONG g_timeWaitPassed = 0;
volatile LONG g_timeOpenLogged = 0;
volatile LONG g_activityState = 0;
volatile LONG g_leftTime = 0;
volatile LONG g_nextTick = 0;
volatile LONG g_waitTick = 0;
volatile LONG g_teamCount = 0;
volatile LONG g_peopleCount = 0;
volatile LONG g_teamOrderSent = 0;
volatile LONG g_teamOrderRetries = 0;
volatile LONG g_createTeamMissCount = 0;
volatile LONG g_createFinalCheck = 0;
volatile LONG g_createGateOwned = 0;
volatile LONG g_consolidateOwnTeamId = 0;
volatile LONG g_consolidateRefreshCount = 0;
volatile LONG g_restoredTeamId = 0;
volatile LONG g_unlimitPassedOnce = 0;
volatile LONG g_unlimitQueryCount = 0;
volatile LONG g_battleMode = 0;
volatile LONG g_soloBattleDungeonId = 0;
volatile LONG g_soloFastRetrySent = 0;
volatile LONG g_soloBattleStartTick = 0;
volatile LONG g_soloPanelNextTick = 0;
volatile LONG g_unlimitCount = 0;
uint32_t g_unlimitId = 0;
uint32_t g_teamIds[kMaxTeams]{};
uint16_t g_teamDungeonIds[kMaxTeams]{};
BYTE g_teamPeople[kMaxTeams]{};
HANDLE g_createGateMutex = nullptr;
HANDLE g_createGateMapping = nullptr;
SharedCreateGate* g_sharedCreateGate = nullptr;
uint32_t g_bufZero4 = 0;
BYTE g_bufId4[4]{};
BYTE g_bufId6[6]{};
BYTE g_bufTeam4[4]{};
BYTE g_bufOrder[256]{};
BYTE g_orderExpected[3][kOrderMemberMaxBytes]{};
uint32_t g_orderExpectedLens[3]{};
volatile LONG g_consolidateDone = 0;
volatile LONG g_consolidateDueTick = 0;

bool IsAutomationActive()
{
    // LegionDungeon::Handle1460 只在 state==5 時把 0x1460 當成軍團副本進場確認。
    return InterlockedCompareExchange(&g_state, 0, 0) == 5;
}

bool BuildTickCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace AlBattle
{
constexpr size_t kMaxHeroes = 32;

struct HeroEntry
{
    uint32_t uuid0 = 0;
    uint32_t uuid4 = 0;
    uint32_t ready = 0;
    uint32_t tick = 0;
};

volatile LONG g_heroCount = 0;
HeroEntry g_heroTable[kMaxHeroes]{};
volatile LONG g_leftCount = 0;
volatile LONG g_rightCount = 0;
volatile LONG g_location = 0;
volatile LONG g_rushRatio = 0;
volatile LONG g_lastCity = 0;
volatile LONG g_cityAttackers = 0;
volatile LONG g_cityDefenders = 0;
volatile LONG g_parseError = 0;
volatile LONG g_marchFree = -1;
volatile LONG g_marchFreeKnown = 0;
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool HasRushAdvantage();
}

namespace WorldCityBattle
{
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool IsFighting(uint32_t cityId, bool& known);
}

namespace BloodBattleStatus
{
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
bool IsActive();
}

namespace BloodBattleStatus
{

constexpr uint32_t kAutoHangupPanelInfoOpcode = 0x2E1F;
constexpr uint32_t kHangupStateOpcode = 0x2E20;
constexpr BYTE kAutoAssistHangupActive = 3;

volatile LONG g_bloodBattleActive = 0;
volatile LONG g_panelPackets = 0;
volatile LONG g_statePackets = 0;
volatile LONG g_panelClosedHits = 0;
volatile LONG g_stateActiveHits = 0;
volatile LONG g_stateClearHits = 0;
volatile LONG g_activationCount = 0;
volatile LONG g_clearCount = 0;

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t length) const
    {
        return cursor && end && cursor <= end &&
            length <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool ReadUtf(const BYTE*& text, uint16_t& length)
    {
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        text = cursor;
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        const BYTE* text = nullptr;
        uint16_t length = 0;
        return ReadUtf(text, length);
    }
};

void SetActive(bool active)
{
    const LONG next = active ? 1 : 0;
    const LONG previous = InterlockedExchange(&g_bloodBattleActive, next);
    if (active) {
        InterlockedIncrement(&g_activationCount);
    } else if (previous != 0) {
        InterlockedIncrement(&g_clearCount);
    }
}

bool TryReadBoolean(
    const BYTE* json,
    uint16_t length,
    const char* key,
    bool& value)
{
    const size_t keyLength = std::strlen(key);
    if (!json || keyLength == 0 || keyLength > length) {
        return false;
    }

    for (size_t i = 0; i + keyLength <= length; ++i) {
        if (std::memcmp(json + i, key, keyLength) != 0) {
            continue;
        }

        size_t cursor = i + keyLength;
        while (cursor < length &&
               (json[cursor] == ' ' || json[cursor] == '\t' ||
                json[cursor] == '\r' || json[cursor] == '\n')) {
            ++cursor;
        }
        if (cursor >= length || json[cursor] != ':') {
            continue;
        }
        ++cursor;
        while (cursor < length &&
               (json[cursor] == ' ' || json[cursor] == '\t' ||
                json[cursor] == '\r' || json[cursor] == '\n')) {
            ++cursor;
        }
        if (cursor + 5 <= length &&
            std::memcmp(json + cursor, "false", 5) == 0) {
            value = false;
            return true;
        }
        if (cursor + 4 <= length &&
            std::memcmp(json + cursor, "true", 4) == 0) {
            value = true;
            return true;
        }
    }
    return false;
}

void HandleAutoHangupPanelInfo(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedIncrement(&g_panelPackets);
    Reader reader{ payload, payload + payloadLength };
    uint32_t ignoredU32 = 0;
    uint16_t listCount = 0;
    BYTE ignoredByte = 0;
    if (!reader.ReadU32(ignoredU32) ||
        !reader.ReadByte(ignoredByte) ||
        !reader.ReadByte(ignoredByte) ||
        !reader.ReadU32(ignoredU32) ||
        !reader.ReadU16(listCount) ||
        listCount > 64) {
        return;
    }
    for (uint16_t i = 0; i < listCount; ++i) {
        if (!reader.ReadU32(ignoredU32)) {
            return;
        }
    }
    if (!reader.SkipUtf() ||
        !reader.ReadU32(ignoredU32) ||
        !reader.ReadByte(ignoredByte)) {
        return;
    }

    const BYTE* json = nullptr;
    uint16_t jsonLength = 0;
    if (!reader.ReadUtf(json, jsonLength)) {
        return;
    }

    bool isOpen = true;
    if (TryReadBoolean(json, jsonLength, "\"isOpen\"", isOpen) && !isOpen) {
        InterlockedIncrement(&g_panelClosedHits);
        SetActive(true);
    }
}

void HandleRecvPacket(
    uint32_t opcode,
    const BYTE* payload,
    uint32_t payloadLength)
{
    if (!payload || payloadLength == 0) {
        return;
    }

    const uint32_t normalized = opcode & 0xFFFF;
    if (normalized == kHangupStateOpcode) {
        InterlockedIncrement(&g_statePackets);
        if (payload[0] == kAutoAssistHangupActive) {
            InterlockedIncrement(&g_stateActiveHits);
            SetActive(true);
        } else {
            InterlockedIncrement(&g_stateClearHits);
            SetActive(false);
        }
        return;
    }

    if (normalized == kAutoHangupPanelInfoOpcode) {
        HandleAutoHangupPanelInfo(payload, payloadLength);
    }
}

bool IsActive()
{
    return InterlockedCompareExchange(&g_bloodBattleActive, 0, 0) != 0;
}

}

namespace AutoLureDash
{
constexpr bool kEnableDashDiagLog = false;
constexpr DWORD kPhaseGapMs = 100;
constexpr DWORD kFallbackCheckMs = 500;
constexpr DWORD kIdleScanMs = 1000;
constexpr DWORD kIndependentScanMs = 500;
constexpr UINT_PTR kIndependentTimerId = 0x87D5;
constexpr int32_t kMaxTargetNodes = 4096;
constexpr size_t kMaxGroups = 8;
constexpr size_t kMaxPayloadsPerGroup = 5;
constexpr size_t kGroupStride = 0x80;
constexpr size_t kEntryArrayOffset = 0x40;

volatile LONG g_phase = 0;
volatile LONG g_nextTick = 0;
volatile LONG g_scanNextTick = 0;
volatile LONG g_originalNextTick = 0;
volatile LONG g_groupCount = 0;
volatile LONG g_groupIndex = 0;
volatile LONG g_action = 1;
volatile LONG g_hasWaiting = 0;
volatile LONG g_hasMoveReady = 0;
volatile LONG g_waitingNoRush = 0;
volatile LONG g_stateFixTick = 0;
volatile LONG g_invalidTargetCount = 0;
volatile LONG g_targetReadFaults = 0;
volatile LONG g_dashTickRunning = 0;
volatile LONG g_dashTickSkipped = 0;
volatile LONG g_dashTickLastDurationMs = 0;
volatile LONG g_dashTickMaxDurationMs = 0;
volatile LONG g_stateFixWrite = 0;
volatile LONG g_stateFixLastIndex = 0;
volatile LONG g_stateFixLastEntry = 0;
volatile LONG g_diagLastReason = 0;
volatile LONG g_diagLastCurrent = 0;
volatile LONG g_diagLastTarget = 0;
volatile LONG g_diagLastTick = 0;
volatile LONG g_noMarchFreeLogShown = 0;
volatile LONG g_noRetreatMarchFreeLogShown = 0;
uint32_t g_targetTmp = 0;
BYTE g_groups[kMaxGroups * kGroupStride]{};
BYTE g_dashBuffer[256]{};
volatile LONG g_lureSwitch = 0;
volatile LONG g_fallbackSwitch = 0;
volatile LONG g_slowLureSwitch = 1;
volatile LONG g_showFlag = 0;
volatile LONG g_configReadHits = 0;
volatile LONG g_configLastStrike = 0;
volatile LONG g_configLastLure = 0;
volatile LONG g_configLastFallback = 0;
volatile LONG g_configLastSlowLure = 1;
HWND g_independentTimerHwnd = nullptr;

bool IsBattleViewControlActive()
{
    return InterlockedCompareExchange(&g_lureSwitch, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_fallbackSwitch, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_phase, 0, 0) != 0 ||
        (g_mainBase != 0 &&
         *reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x23040C) != 0);
}

const wchar_t kConfigSection[] = L"WorldWar";
const wchar_t kLureKey[] = L"bLure";
const wchar_t kFallbackKey[] = L"bFallback";
const wchar_t kSlowLureKey[] = L"bSlowLure";
const wchar_t kLogFormat[] = L"%s";
const wchar_t kLogLureOffFallbackOff[] = {
    0x51FA, 0x64CA, 0x8A98, 0x6575, 0x0020, 0x7A81, 0x9032, 0x003D,
    0x95DC, 0x0020, 0x64A4, 0x9000, 0x003D, 0x95DC, 0x0000
};
const wchar_t kLogLureOffFallbackOn[] = {
    0x51FA, 0x64CA, 0x8A98, 0x6575, 0x0020, 0x7A81, 0x9032, 0x003D,
    0x95DC, 0x0020, 0x64A4, 0x9000, 0x003D, 0x958B, 0x0000
};
const wchar_t kLogLureOnFallbackOff[] = {
    0x51FA, 0x64CA, 0x8A98, 0x6575, 0x0020, 0x7A81, 0x9032, 0x003D,
    0x958B, 0x0020, 0x64A4, 0x9000, 0x003D, 0x95DC, 0x0000
};
const wchar_t kLogLureOnFallbackOn[] = {
    0x51FA, 0x64CA, 0x8A98, 0x6575, 0x0020, 0x7A81, 0x9032, 0x003D,
    0x958B, 0x0020, 0x64A4, 0x9000, 0x003D, 0x958B, 0x0000
};

bool BuildMainCode(uintptr_t base, CodeBuffer& code);
bool BuildGuardCode(uintptr_t base, CodeBuffer& code);
bool BuildAutoWorldWarGuardCode(uintptr_t base, CodeBuffer& code);
bool BuildTimerDispatchCode(uintptr_t base, CodeBuffer& code);
bool BuildTimerCode(uintptr_t base, CodeBuffer& code);
bool BuildConfigCode(uintptr_t base, CodeBuffer& code);
bool BuildTotalOnCode(uintptr_t base, CodeBuffer& code);
bool BuildResumeCode(uintptr_t base, CodeBuffer& code);
}
// Dragon vein fix
const BYTE kDragonVeinPatchBytes[] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0xC7, 0x45,
    0xEC, 0x00, 0x00, 0x00, 0x2D, 0x66, 0xC7, 0x45,
    0xF0, 0x00, 0x02, 0xC7, 0x45, 0xF2, 0x00, 0x00,
    0x00, 0x0B, 0xC7, 0x45, 0xF6, 0x00, 0x00, 0x00,
    0x00, 0x8D, 0x45, 0xEC, 0x6A, 0x0E, 0x50, 0x68,
    0x04, 0x02, 0x00, 0x00, 0xE8, 0x1F, 0xF9, 0xFF,
    0xFF, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90
};

// Break egg fix
const BYTE kBreakEggPatchBytes[] = {
    0x6A, 0x01, 0x8D, 0x04, 0x24, 0x6A, 0x01, 0x50,
    0x68, 0xE9, 0x25, 0x00, 0x00, 0xE8, 0xEE, 0x37,
    0x01, 0x00, 0x83, 0xC4, 0x04
};

namespace LgfGuard
{
volatile LONG g_enabled = 1;
volatile LONG g_level = 0;
volatile LONG g_allowedRoom = 0;
volatile LONG g_maxRoom = 0;
volatile LONG g_blockRoom = 0;
volatile LONG g_blockSlot = 0;
volatile LONG g_fastRoom = 0;
volatile LONG g_fastSlot = 0;
volatile LONG g_fastSent = 0;
volatile LONG g_lastCurrent = -1;
volatile LONG g_lastMax = -1;
volatile LONG g_lastAllowed = -1;
volatile LONG g_shouldBlock = 0;

const wchar_t kLogFormat[] = {
    0x7DF4, 0x529F, 0x623F, 0x0020, 0x7B49, 0x7D1A, 0x0025, 0x0069,
    0x0020, 0x76EE, 0x524D, 0x0025, 0x0069, 0x0020, 0x6700, 0x9AD8,
    0x0025, 0x0069, 0x0020, 0x76EE, 0x6A19, 0x0025, 0x0069, 0x0020,
    0x0025, 0x0073, 0x0000
};
const wchar_t kLogFullFormat[] = {
    0x7DF4, 0x529F, 0x623F, 0x0020, 0x7B49, 0x7D1A, 0x0025, 0x0069,
    0x0020, 0x76EE, 0x524D, 0x0025, 0x0069, 0x0020, 0x6700, 0x9AD8,
    0x0025, 0x0069, 0x0020, 0x76EE, 0x6A19, 0x0025, 0x0069, 0x0020,
    0x623F, 0x9593, 0x0025, 0x0069, 0x5230, 0x0025, 0x0069, 0x5DF2,
    0x6EFF, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogAtMax[] = { 0x5DF2, 0x5728, 0x76EE, 0x6A19, 0x623F, 0x9593, 0x0000 };
const wchar_t kLogAtBest[] = { 0x5DF2, 0x5728, 0x6700, 0x9AD8, 0x623F, 0x0000 };
const wchar_t kLogGoMax[] = { 0x524D, 0x5F80, 0x76EE, 0x6A19, 0x623F, 0x9593, 0x0000 };
const wchar_t kLogFullGo[] = {
    0x6700, 0x9AD8, 0x623F, 0x5DF2, 0x6EFF, 0x0020, 0x524D, 0x5F80,
    0x76EE, 0x6A19, 0x623F, 0x9593, 0x0000
};
const wchar_t kLogActionFormat[] = {
    0x7DF4, 0x529F, 0x623F, 0x0020, 0x0025, 0x0069, 0x0020, 0x0025,
    0x0069, 0x0000
};
const wchar_t kLogClosed[] = { 0x7DF4, 0x529F, 0x623F, 0x0020, 0x672A, 0x958B, 0x653E, 0x0000 };
}

const BYTE kLgfRefreshIntervalBytes[] = { 0x00, 0x4C, 0x1D, 0x00 };
const BYTE kLgfSuppressActionLogBytes[] = {
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90
};
const BYTE kMainLoopSpeed1000MsBytes[] = { 0xE8, 0x03, 0x00, 0x00 };
const BYTE kNativeWashFixedTotalRuleBytes[] = {
    0x8D, 0x50, 0xFF, 0x83, 0xFA, 0x0A, 0x76, 0x05, 0x83, 0xF8, 0x0F, 0x75, 0x73
};
const BYTE kNativeWashCandidateOrderBytes[] = { 0xE9, 0x11, 0x00, 0x00, 0x00, 0x90, 0x90 };
const BYTE kNativeWashMissingOwnerBytes[] = { 0x0F, 0x84, 0xB9, 0xFF, 0xFF, 0xFF };

const MemoryPatch kPatches[] = {
    { "Dragon vein fix", 0x4AA10, kDragonVeinPatchBytes, sizeof(kDragonVeinPatchBytes) },
    { "Break egg fix", 0x36B60, kBreakEggPatchBytes, sizeof(kBreakEggPatchBytes) },
    { "LGF refresh interval", 0x3719C, kLgfRefreshIntervalBytes, sizeof(kLgfRefreshIntervalBytes) },
    { "LGF suppress action log", 0x37385, kLgfSuppressActionLogBytes, sizeof(kLgfSuppressActionLogBytes) },
    { "Main loop speed 3AC2F", 0x3AC2F, kMainLoopSpeed1000MsBytes, sizeof(kMainLoopSpeed1000MsBytes) },
    { "Main loop speed 403E5", 0x403E5, kMainLoopSpeed1000MsBytes, sizeof(kMainLoopSpeed1000MsBytes) },
    { "Native wash fixed total rule", 0x3C1B3, kNativeWashFixedTotalRuleBytes, sizeof(kNativeWashFixedTotalRuleBytes) },
    { "Native wash candidate order", 0x3C1C8, kNativeWashCandidateOrderBytes, sizeof(kNativeWashCandidateOrderBytes) },
    { "Native wash missing owner", 0x3C2C9, kNativeWashMissingOwnerBytes, sizeof(kNativeWashMissingOwnerBytes) },
};
constexpr size_t kPatchCount = sizeof(kPatches) / sizeof(kPatches[0]);

namespace FastDailyBattle
{
bool BuildSend37A4Code(uintptr_t base, CodeBuffer& code);
}

namespace DailySign
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace PrizePool
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace WeeklyReward
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace Jrnt
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
bool BuildBribeGateCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace Xyfp
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace PersonalTask
{
bool BuildSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace LegionDungeon
{
bool BuildTickCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

namespace ExpeditionGuard
{
bool BuildCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode);
}

namespace AutoHighestRole
{
bool BuildRoleListCode(uintptr_t base, CodeBuffer& code);
void OnMainCycle();
}

namespace SharedRecvRouter
{
volatile LONG g_clearStackArg = 0;
volatile LONG g_dispatchActive = 0;
bool BuildCode(uintptr_t base, CodeBuffer& code);
}

namespace LgfGuard
{
bool BuildMainCode(uintptr_t base, CodeBuffer& code);
bool Build396FSlotCode(uintptr_t base, CodeBuffer& code);
bool Build396DCode(uintptr_t base, CodeBuffer& code);
bool Build3970Code(uintptr_t base, CodeBuffer& code);
}

namespace LoginCredentialPrompt
{
bool BuildCode(uintptr_t base, CodeBuffer& code);
}

namespace NativeWash
{
bool BuildCycleCode(uintptr_t base, CodeBuffer& code);
bool BuildAfterSendCode(uintptr_t base, CodeBuffer& code);
void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength);
}

const JumpPatch kJumpPatches[] = {
    { "Native log limiter", 0x25B70, 5, 96, NativeLogHook::BuildCode },
    { "Login credential prompt", 0x40DEA, 7, 128, LoginCredentialPrompt::BuildCode },
    { "Fast Daily Battle", 0x4A785, 11, 128, FastDailyBattle::BuildSend37A4Code },
    { "Shared recv router", 0x42AD0, 5, 128, SharedRecvRouter::BuildCode },
    { "Auto highest role receiver", 0x43CB0, 5, 128, AutoHighestRole::BuildRoleListCode },
    { "Activity Login daily guard", 0x39F20, 6, 128, ActivityLogin::BuildDailyGuardCode },
    { "Daily Sign send tick", 0x38F90, 5, 128, DailySign::BuildSendCode },
    { "Prize Pool sender", 0x364C0, 5, 128, PrizePool::BuildSendCode },
    { "Weekly Reward sender", 0x35CE0, 5, 128, WeeklyReward::BuildSendCode },
    { "JRNT sender", 0x36A90, 11, 128, Jrnt::BuildSendCode },
    { "JRNT bribe task gate", 0x353B9, 5, 128, Jrnt::BuildBribeGateCode },
    { "XYFP sender", 0x36690, 6, 128, Xyfp::BuildSendCode },
    { "Personal Task sender", 0x3D000, 13, 128, PersonalTask::BuildSendCode },
    { "Legion Dungeon", 0x3B2E0, 5, 128, LegionDungeon::BuildTickCode },
    { "Expedition guard", 0x39D90, 11, 128, ExpeditionGuard::BuildCode },
    { "LGF status log", 0x37150, 7, 128, LgfGuard::BuildMainCode },
    { "LGF 396F fast slot", 0x48578, 9, 128, LgfGuard::Build396FSlotCode },
    { "LGF 396D guard", 0x4AC30, 6, 128, LgfGuard::Build396DCode },
    { "LGF 3970 guard", 0x4AC90, 6, 128, LgfGuard::Build3970Code },
    { "AutoLure dash main", 0x351F0, 6, 160, AutoLureDash::BuildMainCode },
    { "AutoLure dash guard", 0x3B7A0, 6, 128, AutoLureDash::BuildGuardCode },
    { "AutoWorldWar blood guard", 0x3AA60, 9, 96, AutoLureDash::BuildAutoWorldWarGuardCode },
    { "AutoLure dash timer dispatch", 0x40320, 5, 128, AutoLureDash::BuildTimerDispatchCode },
    { "AutoLure dash timer bootstrap", 0x403A3, 12, 128, AutoLureDash::BuildTimerCode },
    { "AutoLure dash config", 0x4B79B, 7, 160, AutoLureDash::BuildConfigCode },
    { "AutoLure dash total on", 0x401E0, 5, 64, AutoLureDash::BuildTotalOnCode },
    { "AutoLure dash resume", 0x412F0, 5, 64, AutoLureDash::BuildResumeCode },
    { "Native wash cycle gate", 0x3C0C0, 5, 128, NativeWash::BuildCycleCode },
    { "Native wash after send refresh", 0x3C2F2, 9, 128, NativeWash::BuildAfterSendCode },
};
constexpr size_t kJumpPatchCount = sizeof(kJumpPatches) / sizeof(kJumpPatches[0]);

bool PatchBytes(void* address, const void* patch, size_t size)
{
    DWORD oldProtect = 0;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }

    std::memcpy(address, patch, size);
    FlushInstructionCache(GetCurrentProcess(), address, size);

    DWORD unusedProtect = 0;
    return VirtualProtect(address, size, oldProtect, &unusedProtect) != FALSE;
}

bool CanWrite(CodeBuffer& code, size_t bytes)
{
    return code.size <= code.capacity && bytes <= code.capacity - code.size;
}

bool AppendByte(CodeBuffer& code, BYTE value)
{
    if (!CanWrite(code, 1)) {
        return false;
    }

    code.data[code.size++] = value;
    return true;
}

bool AppendU32(CodeBuffer& code, uint32_t value)
{
    if (!CanWrite(code, sizeof(value))) {
        return false;
    }

    std::memcpy(code.data + code.size, &value, sizeof(value));
    code.size += sizeof(value);
    return true;
}

bool GetRel32(uintptr_t sourceNext, uintptr_t destination, int32_t& displacement)
{
    const long long diff = static_cast<long long>(destination) - static_cast<long long>(sourceNext);
    if (diff < INT_MIN || diff > INT_MAX) {
        return false;
    }

    displacement = static_cast<int32_t>(diff);
    return true;
}

bool AppendPushImm32(CodeBuffer& code, uint32_t value)
{
    return AppendByte(code, 0x68) && AppendU32(code, value);
}

bool AppendCallPtr(CodeBuffer& code, uint32_t pointerAddress)
{
    return AppendByte(code, 0xFF) && AppendByte(code, 0x15) && AppendU32(code, pointerAddress);
}

bool AppendPushEdx(CodeBuffer& code)
{
    return AppendByte(code, 0x52);
}

bool AppendPushEax(CodeBuffer& code)
{
    return AppendByte(code, 0x50);
}

bool AppendPushEbx(CodeBuffer& code)
{
    return AppendByte(code, 0x53);
}

bool AppendPushEsi(CodeBuffer& code)
{
    return AppendByte(code, 0x56);
}

bool AppendPushDwordPtrEspOffset(CodeBuffer& code, BYTE offset)
{
    return AppendByte(code, 0xFF) &&
        AppendByte(code, 0x74) &&
        AppendByte(code, 0x24) &&
        AppendByte(code, offset);
}

bool AppendPushad(CodeBuffer& code)
{
    return AppendByte(code, 0x60);
}

bool AppendPopad(CodeBuffer& code)
{
    return AppendByte(code, 0x61);
}

bool AppendMovzxEaxCx(CodeBuffer& code)
{
    return AppendByte(code, 0x0F) && AppendByte(code, 0xB7) && AppendByte(code, 0xC1);
}

bool AppendMovEaxDwordPtrAbs(CodeBuffer& code, uint32_t address)
{
    return AppendByte(code, 0xA1) && AppendU32(code, address);
}

bool AppendMovDwordPtrAbsEax(CodeBuffer& code, uint32_t address)
{
    return AppendByte(code, 0xA3) && AppendU32(code, address);
}

bool AppendMovDwordPtrAbsEcx(CodeBuffer& code, uint32_t address)
{
    return AppendByte(code, 0x89) && AppendByte(code, 0x0D) && AppendU32(code, address);
}

bool AppendIncDwordPtrAbs(CodeBuffer& code, uint32_t address)
{
    return AppendByte(code, 0xFF) && AppendByte(code, 0x05) && AppendU32(code, address);
}

bool AppendMovDwordPtrEbxOffsetEax(CodeBuffer& code, BYTE offset)
{
    return AppendByte(code, 0x89) && AppendByte(code, 0x43) && AppendByte(code, offset);
}

bool AppendMovDwordPtrEspOffsetEax(CodeBuffer& code, BYTE offset)
{
    return AppendByte(code, 0x89) &&
        AppendByte(code, 0x44) &&
        AppendByte(code, 0x24) &&
        AppendByte(code, offset);
}

bool AppendPushEdi(CodeBuffer& code)
{
    return AppendByte(code, 0x57);
}

bool AppendPopEdi(CodeBuffer& code)
{
    return AppendByte(code, 0x5F);
}

bool AppendPopEsi(CodeBuffer& code)
{
    return AppendByte(code, 0x5E);
}

bool AppendMovEdiEcx(CodeBuffer& code)
{
    return AppendByte(code, 0x8B) && AppendByte(code, 0xF9);
}

bool AppendMovDwordAbsImm32(CodeBuffer& code, uint32_t address, uint32_t value)
{
    return AppendByte(code, 0xC7) &&
        AppendByte(code, 0x05) &&
        AppendU32(code, address) &&
        AppendU32(code, value);
}

bool AppendMovDwordPtrEspOffsetImm32(CodeBuffer& code, BYTE offset, uint32_t value)
{
    return AppendByte(code, 0xC7) &&
        AppendByte(code, 0x44) &&
        AppendByte(code, 0x24) &&
        AppendByte(code, offset) &&
        AppendU32(code, value);
}

bool AppendOriginalFunctionPrologue(CodeBuffer& code)
{
    return AppendByte(code, 0x55) &&
        AppendByte(code, 0x8B) && AppendByte(code, 0xEC) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0xFF);
}

bool AppendFunctionPrologueWithStack(CodeBuffer& code, BYTE stackSize)
{
    return AppendByte(code, 0x55) &&
        AppendByte(code, 0x8B) && AppendByte(code, 0xEC) &&
        AppendByte(code, 0x83) && AppendByte(code, 0xEC) && AppendByte(code, stackSize);
}

bool AppendCmpDwordAbsImm8(CodeBuffer& code, uint32_t address, BYTE value)
{
    return AppendByte(code, 0x83) &&
        AppendByte(code, 0x3D) &&
        AppendU32(code, address) &&
        AppendByte(code, value);
}

bool AppendJneShort(CodeBuffer& code, BYTE displacement)
{
    return AppendByte(code, 0x75) && AppendByte(code, displacement);
}

bool AppendJeShort(CodeBuffer& code, BYTE displacement)
{
    return AppendByte(code, 0x74) && AppendByte(code, displacement);
}

bool AppendRetImm16(CodeBuffer& code, uint16_t bytes)
{
    return AppendByte(code, 0xC2) &&
        AppendByte(code, static_cast<BYTE>(bytes & 0xFF)) &&
        AppendByte(code, static_cast<BYTE>((bytes >> 8) & 0xFF));
}

bool AppendRel32Instruction(CodeBuffer& code, BYTE opcode, uintptr_t destination)
{
    if (!CanWrite(code, 5)) {
        return false;
    }

    const uintptr_t sourceNext = code.address + code.size + 5;
    int32_t displacement = 0;
    if (!GetRel32(sourceNext, destination, displacement)) {
        return false;
    }

    return AppendByte(code, opcode) && AppendU32(code, static_cast<uint32_t>(displacement));
}

namespace NativeLogHook
{
const BYTE kExpectedHookBytes[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF };

bool BuildCode(uintptr_t base, CodeBuffer& code)
{
    if (std::memcmp(
            reinterpret_cast<const void*>(base + 0x25B70),
            kExpectedHookBytes,
            sizeof(kExpectedHookBytes)) != 0) {
        return false;
    }

    return AppendByte(code, 0x9C) &&                         // pushfd
        AppendPushad(code) &&
        AppendByte(code, 0x51) &&                           // push ecx (native log owner)
        AppendRel32Instruction(
            code,
            0xE8,
            reinterpret_cast<uintptr_t>(&NativeOptimization::BeforeNativeLog)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&                           // popfd
        AppendByte(code, 0x55) &&                           // push ebp
        AppendByte(code, 0x8B) && AppendByte(code, 0xEC) && // mov ebp,esp
        AppendByte(code, 0x6A) && AppendByte(code, 0xFF) && // push -1
        AppendRel32Instruction(code, 0xE9, base + 0x25B75);
}
}

bool WriteRel32Jump(void* source, void* destination, size_t overwriteSize)
{
    if (overwriteSize < 5) {
        return false;
    }

    int32_t displacement = 0;
    const uintptr_t sourceNext = reinterpret_cast<uintptr_t>(source) + 5;
    if (!GetRel32(sourceNext, reinterpret_cast<uintptr_t>(destination), displacement)) {
        return false;
    }

    BYTE jumpBytes[32]{};
    if (overwriteSize > sizeof(jumpBytes)) {
        return false;
    }

    jumpBytes[0] = 0xE9;
    std::memcpy(jumpBytes + 1, &displacement, sizeof(displacement));
    std::memset(jumpBytes + 5, 0x90, overwriteSize - 5);
    return PatchBytes(source, jumpBytes, overwriteSize);
}

PatchResult ApplyPatch(uintptr_t base, const MemoryPatch& patch)
{
    void* address = reinterpret_cast<void*>(base + patch.offset);
    return { &patch, address, PatchBytes(address, patch.bytes, patch.size) };
}

JumpPatchResult ApplyJumpPatch(uintptr_t base, const JumpPatch& patch)
{
    void* hookAddress = reinterpret_cast<void*>(base + patch.hookOffset);
    void* codeMemory = VirtualAlloc(nullptr, patch.codeCapacity, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!codeMemory) {
        return { &patch, hookAddress, nullptr, 0, false };
    }

    CodeBuffer code{
        static_cast<BYTE*>(codeMemory),
        patch.codeCapacity,
        0,
        reinterpret_cast<uintptr_t>(codeMemory),
    };

    if (!patch.buildCode(base, code)) {
        VirtualFree(codeMemory, 0, MEM_RELEASE);
        return { &patch, hookAddress, nullptr, 0, false };
    }

    FlushInstructionCache(GetCurrentProcess(), codeMemory, code.size);
    const bool patched = WriteRel32Jump(hookAddress, codeMemory, patch.overwriteSize);
    if (!patched) {
        VirtualFree(codeMemory, 0, MEM_RELEASE);
        return { &patch, hookAddress, nullptr, code.size, false };
    }

    return { &patch, hookAddress, codeMemory, code.size, true };
}

uint32_t ReadU32Unaligned(const BYTE* address)
{
    uint32_t value = 0;
    std::memcpy(&value, address, sizeof(value));
    return value;
}

uint16_t ReadBe16Unaligned(const BYTE* address)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(address[0]) << 8) | address[1]);
}

uint32_t ReadBe32Unaligned(const BYTE* address)
{
    return (static_cast<uint32_t>(address[0]) << 24) |
        (static_cast<uint32_t>(address[1]) << 16) |
        (static_cast<uint32_t>(address[2]) << 8) |
        address[3];
}

uint32_t ReadGameU32(uintptr_t address)
{
    return *reinterpret_cast<volatile uint32_t*>(address);
}

uint16_t ReadGameU16(uintptr_t address)
{
    return *reinterpret_cast<volatile uint16_t*>(address);
}

DWORD GetGameTick()
{
    using GetTickFn = DWORD(__stdcall*)();
    GetTickFn tick = *reinterpret_cast<GetTickFn*>(g_mainBase + 0x1C43DC);
    return tick ? tick() : 0;
}
namespace GameLog
{
volatile LONG g_refreshing = 0;

const wchar_t* CurrentText()
{
    return *reinterpret_cast<const wchar_t* volatile*>(g_mainBase + 0x230504);
}

void RefreshExpected(const wchar_t* expectedText)
{
    if (g_mainBase == 0) {
        return;
    }

    if (!expectedText || !*expectedText) {
        return;
    }

    const wchar_t* currentText = CurrentText();
    if (!currentText || std::wcscmp(currentText, expectedText) != 0) {
        return;
    }

    if (InterlockedCompareExchange(&g_refreshing, 1, 0) != 0) {
        return;
    }

    using RefreshLogFn = void(__stdcall*)(uint32_t, uint32_t, uint32_t, uint32_t);
    RefreshLogFn refreshLog = *reinterpret_cast<RefreshLogFn*>(g_mainBase + 0x1C46B0);
    if (refreshLog) {
        refreshLog(ReadGameU32(g_mainBase + 0x2300A4), ReadGameU32(g_mainBase + 0x2304D8), 0, 0);
    }

    InterlockedExchange(&g_refreshing, 0);
}

void RefreshCurrent()
{
    // Bare refreshes can re-emit the game's previous shared log text.
}

template <typename... Args>
void Write(const wchar_t* format, Args... args)
{
    using PrintLogFn = void(__cdecl*)(uintptr_t, const wchar_t*, ...);
    PrintLogFn printLog = reinterpret_cast<PrintLogFn>(g_mainBase + 0x2EF0);
    printLog(g_mainBase + 0x230504, format, args...);

    wchar_t snapshot[512]{};
    const wchar_t* text = CurrentText();
    if (text) {
        std::wcsncpy(snapshot, text, _countof(snapshot) - 1);
        snapshot[_countof(snapshot) - 1] = 0;
    }

    RefreshExpected(snapshot);
}

}

namespace LoginCredentialPrompt
{
constexpr uintptr_t kAccountOffset = 0x23027C;
const BYTE kExpectedHookBytes[] = { 0x51, 0x8D, 0x45, 0xE0, 0x8B, 0xCC, 0x50 };
const wchar_t kTitle[] = L"Online 登入資料";
const wchar_t kFormat[] = L"%s\n%s";
volatile LONG g_promptStarted = 0;
volatile LONG g_accountCaptured = 0;
wchar_t g_message[2048]{};
wchar_t g_account[512]{};
wchar_t g_password[512]{};
using PredictBase64Fn = int(__cdecl*)(const char*, char*, int);
SRWLOCK g_predictLock = SRWLOCK_INIT;
HMODULE g_predictModule = nullptr;
PredictBase64Fn g_predictBase64 = nullptr;
const wchar_t kServerEnvironment[] = L"NINESPLAY_SERVER";
const wchar_t kServerUrlPrefix[] = L"https://san.9splay.com/Game/Server/";
const wchar_t kLogoutPath[] = L"/home/logout";
constexpr DWORD kRedirectPollIntervalMs = 500;
constexpr DWORD kRedirectTimeoutMs = 120000;
volatile LONG g_redirectStarted = 0;
wchar_t g_redirectServer[32]{};
wchar_t g_accountElementId[128]{};
wchar_t g_passwordElementId[128]{};

bool RefillLoginFormIfNeeded(IHTMLDocument2* document);

BOOL CALLBACK FindBrowserServerProc(HWND hwnd, LPARAM lParam)
{
    wchar_t className[64]{};
    if (GetClassNameW(hwnd, className, static_cast<int>(_countof(className))) != 0 &&
        _wcsicmp(className, L"Internet Explorer_Server") == 0) {
        *reinterpret_cast<HWND*>(lParam) = hwnd;
        return FALSE;
    }
    return TRUE;
}

HWND FindBrowserServer()
{
    if (g_mainBase == 0) {
        return nullptr;
    }
    HWND mainHwnd = *reinterpret_cast<HWND volatile*>(g_mainBase + 0x2300A4);
    if (!mainHwnd || !IsWindow(mainHwnd)) {
        return nullptr;
    }

    HWND serverHwnd = nullptr;
    EnumChildWindows(mainHwnd, FindBrowserServerProc,
        reinterpret_cast<LPARAM>(&serverHwnd));
    return serverHwnd;
}

IHTMLDocument2* GetCurrentBrowserDocument()
{
    HWND serverHwnd = FindBrowserServer();
    if (!serverHwnd) {
        return nullptr;
    }

    const UINT message = RegisterWindowMessageW(L"WM_HTML_GETOBJECT");
    DWORD_PTR result = 0;
    if (message == 0 ||
        SendMessageTimeoutW(serverHwnd, message, 0, 0,
            SMTO_ABORTIFHUNG, 1000, &result) == 0 || result == 0) {
        return nullptr;
    }

    IHTMLDocument2* document = nullptr;
    if (FAILED(ObjectFromLresult(static_cast<LRESULT>(result),
            __uuidof(IHTMLDocument2), 0,
            reinterpret_cast<void**>(&document)))) {
        return nullptr;
    }
    return document;
}

bool IsLogoutHref(const wchar_t* href)
{
    if (!href || href[0] == L'\0') {
        return false;
    }

    const size_t pathLength = wcslen(kLogoutPath);
    for (const wchar_t* current = href; *current != L'\0'; ++current) {
        if (_wcsnicmp(current, kLogoutPath, pathLength) != 0) {
            continue;
        }
        const wchar_t trailing = current[pathLength];
        if (trailing == L'\0' || trailing == L'/' ||
            trailing == L'?' || trailing == L'#') {
            return true;
        }
    }
    return _wcsicmp(href, L"home/logout") == 0;
}

bool HasLogoutElement(IHTMLDocument2* document)
{
    if (!document) {
        return false;
    }

    IHTMLDocument3* document3 = nullptr;
    if (FAILED(document->QueryInterface(__uuidof(IHTMLDocument3),
            reinterpret_cast<void**>(&document3))) || !document3) {
        return false;
    }

    BSTR tagName = SysAllocString(L"a");
    IHTMLElementCollection* anchors = nullptr;
    const HRESULT collectionResult = tagName
        ? document3->getElementsByTagName(tagName, &anchors)
        : E_OUTOFMEMORY;
    if (tagName) {
        SysFreeString(tagName);
    }
    document3->Release();
    if (FAILED(collectionResult) || !anchors) {
        return false;
    }

    long length = 0;
    anchors->get_length(&length);
    bool found = false;
    for (long i = 0; i < length && !found; ++i) {
        VARIANT name;
        VARIANT index;
        VariantInit(&name);
        VariantInit(&index);
        name.vt = VT_I4;
        name.lVal = i;

        IDispatch* dispatch = nullptr;
        if (SUCCEEDED(anchors->item(name, index, &dispatch)) && dispatch) {
            IHTMLAnchorElement* anchor = nullptr;
            if (SUCCEEDED(dispatch->QueryInterface(__uuidof(IHTMLAnchorElement),
                    reinterpret_cast<void**>(&anchor))) && anchor) {
                BSTR href = nullptr;
                if (SUCCEEDED(anchor->get_href(&href)) && href) {
                    found = IsLogoutHref(href);
                    SysFreeString(href);
                }
                anchor->Release();
            }
            dispatch->Release();
        }
        VariantClear(&name);
        VariantClear(&index);
    }
    anchors->Release();
    return found;
}

bool ReadRedirectServer()
{
    const DWORD length = GetEnvironmentVariableW(
        kServerEnvironment, g_redirectServer,
        static_cast<DWORD>(_countof(g_redirectServer)));
    if (length == 0 || length >= _countof(g_redirectServer)) {
        g_redirectServer[0] = L'\0';
        return false;
    }
    for (DWORD i = 0; i < length; ++i) {
        if (g_redirectServer[i] < L'0' || g_redirectServer[i] > L'9') {
            g_redirectServer[0] = L'\0';
            return false;
        }
    }
    return true;
}

bool NavigateToConfiguredServer(IHTMLDocument2* document)
{
    if (!document || g_redirectServer[0] == L'\0') {
        return false;
    }

    IHTMLWindow2* window = nullptr;
    if (FAILED(document->get_parentWindow(&window)) || !window) {
        return false;
    }

    IHTMLLocation* location = nullptr;
    const HRESULT locationResult = window->get_location(&location);
    window->Release();
    if (FAILED(locationResult) || !location) {
        return false;
    }

    wchar_t targetUrl[256]{};
    _snwprintf_s(targetUrl, _countof(targetUrl), _TRUNCATE,
        L"%s%s", kServerUrlPrefix, g_redirectServer);
    BSTR target = SysAllocString(targetUrl);
    const bool navigated = target && SUCCEEDED(location->put_href(target));
    if (target) {
        SysFreeString(target);
    }
    location->Release();
    return navigated;
}

DWORD WINAPI RedirectThread(LPVOID)
{
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninitialize = SUCCEEDED(comResult);
    const ULONGLONG deadline = GetTickCount64() + kRedirectTimeoutMs;

    while (GetTickCount64() < deadline) {
        IHTMLDocument2* document = GetCurrentBrowserDocument();
        if (document) {
            BSTR url = nullptr;
            if (SUCCEEDED(document->get_URL(&url)) && url) {
                if (_wcsnicmp(url, kServerUrlPrefix,
                        wcslen(kServerUrlPrefix)) == 0) {
                    SysFreeString(url);
                    document->Release();
                    break;
                }
                SysFreeString(url);
            }
            if (HasLogoutElement(document)) {
                const bool navigated = NavigateToConfiguredServer(document);
                document->Release();
                if (navigated) {
                    break;
                }
                Sleep(kRedirectPollIntervalMs);
                continue;
            }
            if (RefillLoginFormIfNeeded(document)) {
                document->Release();
                Sleep(kRedirectPollIntervalMs);
                continue;
            }
            document->Release();
        }
        Sleep(kRedirectPollIntervalMs);
    }

    if (shouldUninitialize) {
        CoUninitialize();
    }
    InterlockedExchange(&g_redirectStarted, 0);
    return 0;
}

void ArmServerRedirect()
{
    if (InterlockedCompareExchange(&g_redirectStarted, 1, 0) != 0) {
        return;
    }
    if (!ReadRedirectServer()) {
        InterlockedExchange(&g_redirectStarted, 0);
        return;
    }

    HANDLE thread = CreateThread(nullptr, 0, RedirectThread, nullptr, 0, nullptr);
    if (!thread) {
        InterlockedExchange(&g_redirectStarted, 0);
        return;
    }
    CloseHandle(thread);
}

bool EnsurePredictorLoaded()
{
    AcquireSRWLockExclusive(&g_predictLock);
    if (!g_predictBase64) {
        wchar_t dllPath[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(
            g_selfModule, dllPath, static_cast<DWORD>(_countof(dllPath)));
        if (length != 0 && length < _countof(dllPath)) {
            wchar_t* slash = wcsrchr(dllPath, L'\\');
            if (slash) {
                slash[1] = L'\0';
                if (wcscat_s(dllPath, L"login.dll") == 0) {
                    HMODULE module = LoadLibraryExW(
                        dllPath, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
                    if (module) {
                        PredictBase64Fn predict =
                            reinterpret_cast<PredictBase64Fn>(
                                GetProcAddress(module, "PredictBase64"));
                        if (predict) {
                            g_predictModule = module;
                            g_predictBase64 = predict;
                        }
                        else {
                            FreeLibrary(module);
                        }
                    }
                }
            }
        }
    }
    const bool loaded = g_predictBase64 != nullptr;
    ReleaseSRWLockExclusive(&g_predictLock);
    return loaded;
}

bool PredictVerifyCode(const std::wstring& base64, std::wstring& prediction)
{
    if (base64.empty() || !EnsurePredictorLoaded()) {
        return false;
    }

    std::string encoded;
    encoded.reserve(base64.size());
    for (wchar_t character : base64) {
        if (character > 0x7F) {
            return false;
        }
        encoded.push_back(static_cast<char>(character));
    }
    char answer[5]{};
    if (g_predictBase64(encoded.c_str(), answer,
            static_cast<int>(sizeof(answer))) != 0 ||
        answer[0] == '\0') {
        return false;
    }

    prediction.assign(answer, answer + strnlen_s(answer, sizeof(answer)));
    return !prediction.empty();
}

bool ExtractOriginalImageBase64(IHTMLElement* imageElement, std::wstring& base64)
{
    if (!imageElement) {
        return false;
    }

    IDispatch* ownerDocument = nullptr;
    if (FAILED(imageElement->get_document(&ownerDocument)) || !ownerDocument) {
        return false;
    }

    IHTMLDocument2* document = nullptr;
    ownerDocument->QueryInterface(__uuidof(IHTMLDocument2),
        reinterpret_cast<void**>(&document));
    ownerDocument->Release();
    if (!document) {
        return false;
    }

    IHTMLWindow2* window = nullptr;
    const HRESULT windowResult = document->get_parentWindow(&window);
    document->Release();
    if (FAILED(windowResult) || !window) {
        return false;
    }

    const wchar_t scriptText[] =
        L"(function(){"
        L"var img=document.getElementById('verifyCodeImg');"
        L"if(!img){return;}"
        L"try{img.removeAttribute('mypatchBase64');}catch(e){}"
        L"try{"
        L"if(!img.complete||!img.naturalWidth||!img.naturalHeight){return;}"
        L"var canvas=document.createElement('canvas');"
        L"if(!canvas||!canvas.getContext){return;}"
        L"canvas.width=img.naturalWidth;"
        L"canvas.height=img.naturalHeight;"
        L"canvas.getContext('2d').drawImage(img,0,0,img.naturalWidth,img.naturalHeight);"
        L"var data=canvas.toDataURL('image/png');"
        L"var comma=data.indexOf(',');"
        L"if(comma>=0){img.setAttribute('mypatchBase64',data.substring(comma+1));}"
        L"}catch(e){}"
        L"})();";

    BSTR script = SysAllocString(scriptText);
    BSTR language = SysAllocString(L"JavaScript");
    VARIANT result;
    VariantInit(&result);
    HRESULT executeResult = E_OUTOFMEMORY;
    if (script && language) {
        executeResult = window->execScript(script, language, &result);
    }
    VariantClear(&result);
    if (language) {
        SysFreeString(language);
    }
    if (script) {
        SysFreeString(script);
    }
    window->Release();
    if (FAILED(executeResult)) {
        return false;
    }

    BSTR attributeName = SysAllocString(L"mypatchBase64");
    if (!attributeName) {
        return false;
    }
    VARIANT attributeValue;
    VariantInit(&attributeValue);
    const HRESULT attributeResult =
        imageElement->getAttribute(attributeName, 0, &attributeValue);
    SysFreeString(attributeName);

    bool success = false;
    if (SUCCEEDED(attributeResult) && attributeValue.vt == VT_BSTR &&
        attributeValue.bstrVal && SysStringLen(attributeValue.bstrVal) != 0) {
        base64.assign(attributeValue.bstrVal,
            static_cast<size_t>(SysStringLen(attributeValue.bstrVal)));
        success = true;
    }
    VariantClear(&attributeValue);
    return success;
}

IHTMLElement* FindElement(IHTMLElementCollection* elements, const wchar_t* id)
{
    if (!elements || !id) {
        return nullptr;
    }

    VARIANT name;
    VARIANT index;
    VariantInit(&name);
    VariantInit(&index);
    name.vt = VT_BSTR;
    name.bstrVal = SysAllocString(id);
    if (!name.bstrVal) {
        return nullptr;
    }

    IDispatch* dispatch = nullptr;
    const HRESULT itemResult = elements->item(name, index, &dispatch);
    VariantClear(&name);
    if (FAILED(itemResult) || !dispatch) {
        return nullptr;
    }

    IHTMLElement* element = nullptr;
    dispatch->QueryInterface(__uuidof(IHTMLElement),
        reinterpret_cast<void**>(&element));
    dispatch->Release();
    return element;
}

bool FillInput(IUnknown* rawElement, const wchar_t* text)
{
    if (!rawElement || !text || text[0] == L'\0') {
        return false;
    }

    IHTMLInputElement* input = nullptr;
    if (FAILED(rawElement->QueryInterface(__uuidof(IHTMLInputElement),
            reinterpret_cast<void**>(&input))) || !input) {
        return false;
    }

    BSTR value = SysAllocString(text);
    const bool filled = value && SUCCEEDED(input->put_value(value));
    if (value) {
        SysFreeString(value);
    }
    input->Release();
    return filled;
}

bool QueueLoginClick(IHTMLElement* loginElement)
{
    if (!loginElement) {
        return false;
    }

    IDispatch* ownerDocument = nullptr;
    if (FAILED(loginElement->get_document(&ownerDocument)) || !ownerDocument) {
        return false;
    }

    IHTMLDocument2* document = nullptr;
    ownerDocument->QueryInterface(__uuidof(IHTMLDocument2),
        reinterpret_cast<void**>(&document));
    ownerDocument->Release();
    if (!document) {
        return false;
    }

    IHTMLWindow2* window = nullptr;
    const HRESULT windowResult = document->get_parentWindow(&window);
    document->Release();
    if (FAILED(windowResult) || !window) {
        return false;
    }

    const wchar_t scriptText[] =
        L"window.setTimeout(function(){"
        L"if(typeof dosubmit==='function'){"
        L"try{dosubmit();return;}catch(e){}"
        L"}"
        L"var button=document.getElementById('btn-wrap');"
        L"if(!button){return;}"
        L"try{button.click();}catch(ignore){}"
        L"},0);";
    BSTR script = SysAllocString(scriptText);
    BSTR language = SysAllocString(L"JavaScript");
    VARIANT result;
    VariantInit(&result);
    HRESULT executeResult = E_OUTOFMEMORY;
    if (script && language) {
        executeResult = window->execScript(script, language, &result);
    }
    VariantClear(&result);
    if (language) {
        SysFreeString(language);
    }
    if (script) {
        SysFreeString(script);
    }
    window->Release();
    return SUCCEEDED(executeResult);
}

bool CaptureElementId(IUnknown* rawElement, wchar_t* destination, size_t capacity)
{
    if (!rawElement || !destination || capacity == 0) {
        return false;
    }

    IHTMLElement* element = nullptr;
    if (FAILED(rawElement->QueryInterface(__uuidof(IHTMLElement),
            reinterpret_cast<void**>(&element))) || !element) {
        return false;
    }

    BSTR id = nullptr;
    const HRESULT result = element->get_id(&id);
    element->Release();
    if (FAILED(result) || !id || id[0] == L'\0') {
        if (id) {
            SysFreeString(id);
        }
        return false;
    }

    wcsncpy_s(destination, capacity, id, _TRUNCATE);
    SysFreeString(id);
    return destination[0] != L'\0';
}

bool ReadInputEmpty(IUnknown* rawElement, bool& empty)
{
    empty = false;
    if (!rawElement) {
        return false;
    }

    IHTMLInputElement* input = nullptr;
    if (FAILED(rawElement->QueryInterface(__uuidof(IHTMLInputElement),
            reinterpret_cast<void**>(&input))) || !input) {
        return false;
    }

    BSTR value = nullptr;
    const HRESULT result = input->get_value(&value);
    input->Release();
    if (FAILED(result)) {
        if (value) {
            SysFreeString(value);
        }
        return false;
    }

    empty = !value || value[0] == L'\0';
    if (value) {
        SysFreeString(value);
    }
    return true;
}

bool FillAndQueueLogin(
    IHTMLElementCollection* elements,
    IUnknown* accountElement,
    IUnknown* passwordElement,
    const wchar_t* currentPassword,
    bool& readyToSubmit)
{
    readyToSubmit = false;
    if (!elements) {
        return false;
    }

    IHTMLElement* imageElement = FindElement(elements, L"verifyCodeImg");
    IHTMLElement* inputElement = FindElement(elements, L"CheckText");
    IHTMLElement* loginElement = FindElement(elements, L"btn-wrap");

    IHTMLInputElement* input = nullptr;
    if (inputElement) {
        inputElement->QueryInterface(__uuidof(IHTMLInputElement),
            reinterpret_cast<void**>(&input));
    }

    const wchar_t* account = g_account;
    if (g_mainBase != 0) {
        const wchar_t* const currentAccount =
            *reinterpret_cast<const wchar_t* volatile*>(g_mainBase + kAccountOffset);
        if (currentAccount && currentAccount[0] != L'\0') {
            account = currentAccount;
        }
    }
    const wchar_t* password = currentPassword;
    if (!password || password[0] == L'\0') {
        password = g_password;
    }

    const bool accountFilled = FillInput(accountElement, account);
    const bool passwordFilled = FillInput(passwordElement, password);
    bool verifyCodeFilled = false;
    if (imageElement && input) {
        std::wstring base64;
        if (ExtractOriginalImageBase64(imageElement, base64)) {
            std::wstring prediction;
            if (PredictVerifyCode(base64, prediction)) {
                BSTR value = SysAllocStringLen(prediction.data(),
                    static_cast<UINT>(prediction.size()));
                if (value) {
                    verifyCodeFilled = SUCCEEDED(input->put_value(value));
                    SysFreeString(value);
                }
            }
        }
    }

    readyToSubmit =
        accountFilled && passwordFilled && verifyCodeFilled && loginElement;
    const bool clickQueued = readyToSubmit && QueueLoginClick(loginElement);

    if (input) {
        input->Release();
    }
    if (inputElement) {
        inputElement->Release();
    }
    if (loginElement) {
        loginElement->Release();
    }
    if (imageElement) {
        imageElement->Release();
    }
    return clickQueued;
}

bool RefillLoginFormIfNeeded(IHTMLDocument2* document)
{
    if (!document || g_accountElementId[0] == L'\0' ||
        g_passwordElementId[0] == L'\0') {
        return false;
    }

    IHTMLElementCollection* elements = nullptr;
    if (FAILED(document->get_all(&elements)) || !elements) {
        return false;
    }

    IHTMLElement* accountElement = FindElement(elements, g_accountElementId);
    IHTMLElement* passwordElement = FindElement(elements, g_passwordElementId);
    IHTMLElement* verifyCodeElement = FindElement(elements, L"CheckText");
    bool accountEmpty = false;
    bool passwordEmpty = false;
    bool verifyCodeEmpty = false;
    const bool valuesReadable =
        ReadInputEmpty(accountElement, accountEmpty) &&
        ReadInputEmpty(passwordElement, passwordEmpty) &&
        ReadInputEmpty(verifyCodeElement, verifyCodeEmpty);

    bool clickQueued = false;
    if (valuesReadable && (accountEmpty || passwordEmpty || verifyCodeEmpty)) {
        bool readyToSubmit = false;
        clickQueued = FillAndQueueLogin(
            elements, accountElement, passwordElement, g_password, readyToSubmit);
    }

    if (verifyCodeElement) {
        verifyCodeElement->Release();
    }
    if (passwordElement) {
        passwordElement->Release();
    }
    if (accountElement) {
        accountElement->Release();
    }
    elements->Release();
    return clickQueued;
}

__declspec(noinline) void __stdcall FillAndSubmitLoginForm(
    IUnknown* rawElements,
    IUnknown* accountElement,
    IUnknown* passwordElement,
    const wchar_t* currentPassword,
    IUnknown** clickElementSlot)
{
    if (!rawElements) {
        return;
    }

    IHTMLElementCollection* elements = nullptr;
    if (FAILED(rawElements->QueryInterface(__uuidof(IHTMLElementCollection),
            reinterpret_cast<void**>(&elements))) || !elements) {
        return;
    }

    CaptureElementId(accountElement, g_accountElementId, _countof(g_accountElementId));
    CaptureElementId(passwordElement, g_passwordElementId, _countof(g_passwordElementId));

    bool readyToSubmit = false;
    const bool clickQueued = FillAndQueueLogin(
        elements, accountElement, passwordElement, currentPassword, readyToSubmit);
    if (clickQueued) {
        ArmServerRedirect();
    }

    // The queued JavaScript runs after the current native login function returns,
    // so Online.exe can finish its own password assignment before btn-wrap clicks.
    // If queueing fails, preserve the native click as a final fallback.
    if ((!readyToSubmit || clickQueued) && clickElementSlot && *clickElementSlot) {
        (*clickElementSlot)->Release();
        *clickElementSlot = nullptr;
    }

    elements->Release();
}

DWORD WINAPI PromptThread(LPVOID)
{
    // MessageBoxW(nullptr, g_message, kTitle, MB_OK | MB_ICONINFORMATION);
    return 0;
}

__declspec(noinline) void __stdcall Show(const wchar_t* password)
{
    if (g_mainBase == 0) {
        return;
    }

    if (InterlockedCompareExchange(&g_promptStarted, 1, 0) != 0) {
        return;
    }

    const wchar_t* account = *reinterpret_cast<const wchar_t* volatile*>(g_mainBase + kAccountOffset);
    if (!account) {
        account = L"";
    }
    if (!password) {
        password = L"";
    }

    wcsncpy_s(g_account, _countof(g_account), account, _TRUNCATE);
    wcsncpy_s(g_password, _countof(g_password), password, _TRUNCATE);
    InterlockedExchange(&g_accountCaptured, 1);
    _snwprintf_s(g_message, _countof(g_message), _TRUNCATE, kFormat, account, password);

    // Keep the Online UI thread and its original DOM assignment/click flow
    // completely non-blocking. The copied text remains valid in DLL storage.
    HANDLE promptThread = CreateThread(nullptr, 0, PromptThread, nullptr, 0, nullptr);
    if (!promptThread) {
        InterlockedExchange(&g_promptStarted, 0);
        return;
    }
    CloseHandle(promptThread);
}

bool BuildCode(uintptr_t base, CodeBuffer& code)
{
    if (std::memcmp(reinterpret_cast<const void*>(base + 0x40DEA),
            kExpectedHookBytes,
            sizeof(kExpectedHookBytes)) != 0) {
        return false;
    }

    // Hook context: sub_440C30 has just returned from sub_402380.
    // [EBP-18] is the account input, [EBP-1C] is the password input,
    // [EBP-14] is the current IHTMLElementCollection, [EBP-10] is the
    // original click element, and [EBP-20] is the decoded password CString.
    return AppendByte(code, 0x9C) &&                         // pushfd
        AppendPushad(code) &&
        AppendByte(code, 0xFF) && AppendByte(code, 0x75) && AppendByte(code, 0xE0) && // password
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&Show)) &&
        AppendByte(code, 0x8D) && AppendByte(code, 0x45) && AppendByte(code, 0xF0) && // lea eax,[ebp-10]
        AppendByte(code, 0x50) &&                         // click element slot
        AppendByte(code, 0xFF) && AppendByte(code, 0x75) && AppendByte(code, 0xE0) && // password
        AppendByte(code, 0xFF) && AppendByte(code, 0x75) && AppendByte(code, 0xE4) && // password input
        AppendByte(code, 0xFF) && AppendByte(code, 0x75) && AppendByte(code, 0xE8) && // account input
        AppendByte(code, 0xFF) && AppendByte(code, 0x75) && AppendByte(code, 0xEC) && // element collection
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&FillAndSubmitLoginForm)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&                         // popfd
        AppendByte(code, 0x51) &&                         // push ecx
        AppendByte(code, 0x8D) && AppendByte(code, 0x45) && AppendByte(code, 0xE0) && // lea eax,[ebp-20]
        AppendByte(code, 0x8B) && AppendByte(code, 0xCC) && // mov ecx,esp
        AppendByte(code, 0x50) &&                         // push eax
        AppendRel32Instruction(code, 0xE9, base + 0x40DF1);
}

bool GetAccountSnapshot(std::wstring& account)
{
    if (InterlockedCompareExchange(&g_accountCaptured, 0, 0) != 1) {
        return false;
    }
    account.assign(g_account);
    return !account.empty();
}
}

namespace AutoBattleOff
{
constexpr DWORD kSendIntervalMs = 10000;
constexpr DWORD kTimerIntervalMs = 10000;
constexpr UINT_PTR kTimerId = 0x87D6;

volatile LONG g_enabled = 0;
volatile LONG g_lastSendTick = 0;
volatile LONG g_timerArmed = 0;
volatile LONG g_logShown = 0;
HWND g_timerHwnd = nullptr;
BYTE g_payload = 0;

const wchar_t kConfigKey[] = L"bCloseAuto";
const wchar_t kLogFormat[] = L"%s";
const wchar_t kLogText[] = {
    0x81EA, 0x52D5, 0x6230, 0x8853, 0x0020, 0x95DC, 0x9589, 0x0000
};

void ResetSchedule()
{
    InterlockedExchange(&g_lastSendTick, 0);
    InterlockedExchange(&g_logShown, 0);
}

void StartTimer()
{
    if (LauncherGate::GetRushPermission() != 2) {
        return;
    }
    if (g_enabled == 0 || g_timerArmed != 0 || !g_timerHwnd || !IsWindow(g_timerHwnd)) {
        return;
    }

    if (SetTimer(g_timerHwnd, kTimerId, kTimerIntervalMs, nullptr) != 0) {
        InterlockedExchange(&g_timerArmed, 1);
    }
}

void StopTimer()
{
    if (g_timerHwnd && IsWindow(g_timerHwnd) && g_timerArmed != 0) {
        KillTimer(g_timerHwnd, kTimerId);
    }
    InterlockedExchange(&g_timerArmed, 0);
    ResetSchedule();
}

__declspec(noinline) void __stdcall EnsureTimer(void* owner)
{
    if (!owner) {
        return;
    }

    HWND hwnd = *reinterpret_cast<HWND*>(reinterpret_cast<uintptr_t>(owner) + 0x20);
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    if (g_timerHwnd == hwnd) {
        StartTimer();
        return;
    }

    if (g_timerHwnd && IsWindow(g_timerHwnd) && g_timerArmed != 0) {
        KillTimer(g_timerHwnd, kTimerId);
    }

    InterlockedExchange(&g_timerArmed, 0);
    g_timerHwnd = hwnd;
    StartTimer();
}

__declspec(noinline) void __stdcall Tick()
{
    if (LauncherGate::GetRushPermission() != 2) {
        ResetSchedule();
        return;
    }
    if (g_enabled == 0) {
        ResetSchedule();
        return;
    }

    const DWORD now = GetGameTick();
    const DWORD lastSendTick = static_cast<DWORD>(g_lastSendTick);
    if (lastSendTick != 0 && now - lastSendTick < kSendIntervalMs) {
        return;
    }

    InterlockedExchange(&g_lastSendTick, static_cast<LONG>(now));
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(0x147D, &g_payload, sizeof(g_payload));
    if (InterlockedCompareExchange(&g_logShown, 1, 0) == 0) {
        GameLog::Write(kLogFormat, kLogText);
    }
}

__declspec(noinline) void __stdcall TimerTick(void* owner)
{
    if (!owner) {
        return;
    }

    HWND hwnd = *reinterpret_cast<HWND*>(reinterpret_cast<uintptr_t>(owner) + 0x20);
    if (!hwnd || !IsWindow(hwnd)) {
        InterlockedExchange(&g_timerArmed, 0);
        g_timerHwnd = nullptr;
        return;
    }

    KillTimer(hwnd, kTimerId);
    InterlockedExchange(&g_timerArmed, 0);
    Tick();
    g_timerHwnd = hwnd;
    StartTimer();
}

}

namespace NativeWash
{
constexpr uint32_t kBagUpdateV2Opcode = 0x0BCB;
constexpr uint32_t kBagUpdateOpcode = 0x0B8F;
constexpr uint32_t kRequestBagInfoOpcode = 0x0B8A;
constexpr uint32_t kWashFreeOpcode = 0x0BAB;
constexpr uint32_t kWashStateRequestOpcode = 0x0BAD;
constexpr uint32_t kWashUpdateOpcode = 0x0BAE;
constexpr uint32_t kWaitingHeroListOpcode = 0x079C;
constexpr uint16_t kStorageBagId = 1;
constexpr uint16_t kHeroBagId = 2;
constexpr uint32_t kV2HeaderSize = 0x14;
constexpr uint32_t kLegacyHeaderSize = 0x0C;
constexpr uint32_t kSkippedPagingBytes = kV2HeaderSize - kLegacyHeaderSize;
constexpr uint32_t kMinV2PayloadSize = 0x16;
constexpr size_t kMaxWaitingHeroes = 32;
constexpr DWORD kBackupResponseTimeoutMs = 5000;
constexpr DWORD kBackupRescanDelayMs = 300000;

volatile LONG g_refreshCounter = 0;
volatile LONG g_bagDataReady = 0;
volatile LONG g_v2ParserBusy = 0;
BYTE g_legacyBagBuffer[65536]{};
BYTE g_bagRequestPayload[10] = { 0x00, 0x01 };

struct WaitingHero
{
    uint32_t uuid0;
    uint32_t uuid4;
    uint32_t heroId;
};

struct BackupCandidate
{
    uint16_t itemIndex = 0;
    uint16_t total = 0;
    wchar_t itemName[64]{};
};

enum BackupPendingState : LONG
{
    kBackupIdle = 0,
    kBackupAwaitBag = 1,
    kBackupAwaitCount = 2,
};

WaitingHero g_waitingHeroes[kMaxWaitingHeroes]{};
volatile LONG g_waitingHeroCount = 0;
volatile LONG g_backupCursor = 0;
volatile LONG g_backupPending = kBackupIdle;
volatile LONG g_backupLastActionTick = 0;
volatile LONG g_backupCountBeforeWash = 0;
volatile LONG g_backupTurn = 0;
volatile LONG g_backupCooldownUntil = 0;
volatile LONG g_backupWaitForFree = 0;
volatile LONG g_backupPendingHeroId = 0;
volatile LONG g_backupPendingItemIndex = 0;
volatile LONG g_backupPendingItemTotal = 0;
wchar_t g_backupPendingItemName[64]{};

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadBe16(uint16_t& value)
    {
        if (!CanRead(2)) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU8(uint8_t& value)
    {
        if (!CanRead(1)) {
            return false;
        }
        value = *cursor++;
        return true;
    }

    bool ReadBe32(uint32_t& value)
    {
        if (!CanRead(4)) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) {
            return false;
        }
        cursor += bytes;
        return true;
    }

    bool SkipString()
    {
        uint16_t length = 0;
        return ReadBe16(length) && Skip(length);
    }

    bool ReadString(wchar_t* output, size_t capacity)
    {
        uint16_t length = 0;
        if (!output || capacity == 0 || !ReadBe16(length) || !CanRead(length)) {
            return false;
        }
        output[0] = 0;
        if (length != 0) {
            const int written = MultiByteToWideChar(
                CP_UTF8,
                0,
                reinterpret_cast<const char*>(cursor),
                length,
                output,
                static_cast<int>(capacity - 1));
            if (written > 0) {
                output[written] = 0;
            }
        }
        cursor += length;
        return true;
    }
};

bool IsWashableTotal(uint16_t total)
{
    return (total >= 1 && total <= 11) || total == 15;
}

bool LoadWaitingHero(LONG index, WaitingHero& hero)
{
    const LONG count = InterlockedCompareExchange(&g_waitingHeroCount, 0, 0);
    if (index < 0 || index >= count || index >= static_cast<LONG>(kMaxWaitingHeroes)) {
        return false;
    }
    hero = g_waitingHeroes[index];
    return true;
}

bool IsWaitingHeroUuid(const BYTE* uuid)
{
    if (!uuid) {
        return false;
    }
    const LONG count = InterlockedCompareExchange(&g_waitingHeroCount, 0, 0);
    for (LONG i = 0; i < count && i < static_cast<LONG>(kMaxWaitingHeroes); ++i) {
        if (std::memcmp(uuid, &g_waitingHeroes[i].uuid0, 4) == 0 &&
            std::memcmp(uuid + 4, &g_waitingHeroes[i].uuid4, 4) == 0) {
            return true;
        }
    }
    return false;
}

void AdvanceBackupCursor(DWORD now)
{
    LONG cursor = InterlockedIncrement(&g_backupCursor);
    const LONG count = InterlockedCompareExchange(&g_waitingHeroCount, 0, 0);
    if (count <= 0 || cursor < 0 || cursor >= count) {
        InterlockedExchange(&g_backupCursor, 0);
        InterlockedExchange(&g_backupCooldownUntil, static_cast<LONG>(now + kBackupRescanDelayMs));
    }
}

bool ParseWaitingHeroList(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 2) {
        return false;
    }

    const uint16_t count = ReadBe16Unaligned(payload);
    if (count > kMaxWaitingHeroes) {
        return false;
    }

    WaitingHero parsed[kMaxWaitingHeroes]{};
    Reader reader{ payload + 2, payload + payloadLength };
    for (uint16_t i = 0; i < count; ++i) {
        if (!reader.CanRead(8)) {
            return false;
        }
        std::memcpy(&parsed[i].uuid0, reader.cursor, 4);
        std::memcpy(&parsed[i].uuid4, reader.cursor + 4, 4);
        reader.cursor += 8;

        if (!reader.ReadBe32(parsed[i].heroId) ||
            !reader.SkipString() ||
            !reader.Skip(2 + 4 + 4 + 2 + 1 + 4) ||
            !reader.SkipString() ||
            !reader.SkipString()) {
            return false;
        }

        uint16_t tacticCount = 0;
        if (!reader.ReadBe16(tacticCount)) {
            return false;
        }
        for (uint16_t tactic = 0; tactic < tacticCount; ++tactic) {
            if (!reader.Skip(4 + 4) ||
                !reader.SkipString() ||
                !reader.SkipString() ||
                !reader.SkipString()) {
                return false;
            }
        }

        if (!reader.Skip(10 * 4) ||
            !reader.SkipString() ||
            !reader.Skip(4 + 2 + 4 + 1 + 4 + 4)) {
            return false;
        }
        for (int text = 0; text < 5; ++text) {
            if (!reader.SkipString()) {
                return false;
            }
        }
    }

    InterlockedExchange(&g_backupPending, kBackupIdle);
    InterlockedExchange(&g_backupCursor, 0);
    InterlockedExchange(&g_backupTurn, 0);
    InterlockedExchange(&g_backupCooldownUntil, 0);
    InterlockedExchange(&g_backupWaitForFree, 0);
    InterlockedExchange(&g_waitingHeroCount, 0);
    std::memcpy(g_waitingHeroes, parsed, sizeof(WaitingHero) * count);
    MemoryBarrier();
    InterlockedExchange(&g_waitingHeroCount, count);
    return true;
}

bool FindBackupWashCandidate(
    const BYTE* payload,
    uint32_t payloadLength,
    const WaitingHero& hero,
    BackupCandidate& candidate)
{
    if (!payload || payloadLength < 14 ||
        std::memcmp(payload, &hero.uuid0, 4) != 0 ||
        std::memcmp(payload + 4, &hero.uuid4, 4) != 0) {
        return false;
    }

    Reader reader{ payload + 8, payload + payloadLength };
    uint16_t bagId = 0;
    uint16_t capacity = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadBe16(bagId) ||
        !reader.ReadBe16(capacity) ||
        !reader.ReadBe16(itemCount) ||
        bagId != kHeroBagId ||
        capacity > 32 ||
        itemCount > 32) {
        return false;
    }

    for (uint16_t i = 0; i < itemCount; ++i) {
        uint16_t itemBagId = 0;
        uint16_t index = 0;
        uint16_t currency = 0;
        uint32_t price = 0;
        uint8_t canUse = 0;
        uint8_t canEnhance = 0;
        uint8_t canSell = 0;
        wchar_t itemName[64]{};
        if (!reader.ReadBe16(itemBagId) ||
            !reader.ReadBe16(index) ||
            !reader.ReadBe16(currency) ||
            !reader.ReadBe32(price) ||
            !reader.ReadU8(canUse) ||
            !reader.ReadU8(canEnhance) ||
            !reader.ReadU8(canSell) ||
            !reader.Skip(8) ||
            !reader.SkipString() ||
            !reader.ReadString(itemName, _countof(itemName)) ||
            !reader.SkipString() ||
            !reader.SkipString()) {
            return false;
        }

        uint32_t templateId = 0;
        uint16_t count = 0;
        uint16_t rarity = 0;
        uint16_t templateBagId = 0;
        uint32_t expire = 0;
        uint16_t position = 0;
        uint16_t level = 0;
        uint16_t catalogue = 0;
        uint16_t itemType = 0;
        if (!reader.ReadBe32(templateId) ||
            !reader.ReadBe16(count) ||
            !reader.ReadBe16(rarity) ||
            !reader.ReadBe16(templateBagId) ||
            !reader.ReadBe32(expire) ||
            !reader.ReadBe16(position) ||
            !reader.ReadBe16(level) ||
            !reader.ReadBe16(catalogue) ||
            !reader.ReadBe16(itemType)) {
            return false;
        }

        UNREFERENCED_PARAMETER(canUse);
        UNREFERENCED_PARAMETER(canSell);
        uint16_t baseCount = 0;
        if (!reader.ReadBe16(baseCount)) {
            return false;
        }
        for (uint16_t j = 0; j < baseCount; ++j) {
            if (!reader.Skip(2) || !reader.SkipString() || !reader.SkipString()) {
                return false;
            }
        }

        uint16_t specCount = 0;
        uint16_t total = 0;
        if (!reader.ReadBe16(specCount)) {
            return false;
        }
        for (uint16_t j = 0; j < specCount; ++j) {
            uint16_t specLevel = 0;
            if (!reader.SkipString() ||
                !reader.ReadBe16(specLevel) ||
                !reader.SkipString() ||
                !reader.SkipString()) {
                return false;
            }
            total = static_cast<uint16_t>(total + specLevel);
        }
        if (!reader.SkipString()) {
            return false;
        }

        if (itemBagId == kHeroBagId &&
            canEnhance != 0 &&
            position >= 1 && position <= 6 &&
            IsWashableTotal(total)) {
            candidate.itemIndex = index;
            candidate.total = total;
            std::wcsncpy(
                candidate.itemName,
                itemName,
                _countof(candidate.itemName) - 1);
            candidate.itemName[_countof(candidate.itemName) - 1] = 0;
            return true;
        }
    }

    return false;
}

void SendPacketWithEcx(uint32_t ecxValue, uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push opcode
        call sendAddress
    }
}

void RequestBag1()
{
    if (g_mainBase == 0 || ReadGameU32(g_mainBase + 0x230648) == 0) {
        return;
    }

    const uintptr_t heroList = static_cast<uintptr_t>(ReadGameU32(g_mainBase + 0x230644));
    if (heroList == 0) {
        return;
    }

    const uintptr_t firstHero = static_cast<uintptr_t>(ReadGameU32(heroList));
    if (firstHero == 0) {
        return;
    }

    std::memcpy(g_bagRequestPayload + 2, reinterpret_cast<const void*>(firstHero), 8);
    SendPacketWithEcx(
        static_cast<uint32_t>(firstHero),
        kRequestBagInfoOpcode,
        g_bagRequestPayload,
        sizeof(g_bagRequestPayload));
}

bool RequestBackupBag(LONG index)
{
    if (g_mainBase == 0 || ReadGameU16(g_mainBase + 0x230778) == 0) {
        return false;
    }

    WaitingHero hero{};
    if (!LoadWaitingHero(index, hero)) {
        return false;
    }

    BYTE payload[10] = { 0x00, static_cast<BYTE>(kHeroBagId) };
    std::memcpy(payload + 2, &hero.uuid0, 4);
    std::memcpy(payload + 6, &hero.uuid4, 4);
    InterlockedExchange(&g_backupLastActionTick, static_cast<LONG>(GetTickCount()));
    InterlockedExchange(&g_backupPending, kBackupAwaitBag);
    SendPacketWithEcx(hero.uuid0, kRequestBagInfoOpcode, payload, sizeof(payload));
    return true;
}

void RequestWashCount()
{
    SendPacketWithEcx(0, kWashStateRequestOpcode, g_bagRequestPayload, 0);
}

void SendBackupWash(const WaitingHero& hero, const BackupCandidate& candidate)
{
    BYTE payload[12]{};
    payload[1] = static_cast<BYTE>(kHeroBagId);
    std::memcpy(payload + 2, &hero.uuid0, 4);
    std::memcpy(payload + 6, &hero.uuid4, 4);
    payload[10] = static_cast<BYTE>((candidate.itemIndex >> 8) & 0xFF);
    payload[11] = static_cast<BYTE>(candidate.itemIndex & 0xFF);

    InterlockedExchange(
        &g_backupCountBeforeWash,
        static_cast<LONG>(ReadGameU16(g_mainBase + 0x230778)));
    InterlockedExchange(&g_backupPendingHeroId, static_cast<LONG>(hero.heroId));
    InterlockedExchange(&g_backupPendingItemIndex, candidate.itemIndex);
    InterlockedExchange(&g_backupPendingItemTotal, candidate.total);
    std::wcsncpy(
        g_backupPendingItemName,
        candidate.itemName,
        _countof(g_backupPendingItemName) - 1);
    g_backupPendingItemName[_countof(g_backupPendingItemName) - 1] = 0;
    InterlockedExchange(&g_backupLastActionTick, static_cast<LONG>(GetTickCount()));
    InterlockedExchange(&g_backupPending, kBackupAwaitCount);
    SendPacketWithEcx(hero.uuid0, kWashFreeOpcode, payload, sizeof(payload));
    RequestWashCount();
}

void HandleWaitingHeroList(const BYTE* payload, uint32_t payloadLength)
{
    ParseWaitingHeroList(payload, payloadLength);
}

void HandleBackupBagUpdate(const BYTE* payload, uint32_t payloadLength)
{
    if (InterlockedCompareExchange(&g_backupPending, 0, 0) != kBackupAwaitBag ||
        !payload || payloadLength < 14) {
        return;
    }

    WaitingHero hero{};
    const LONG cursor = InterlockedCompareExchange(&g_backupCursor, 0, 0);
    if (!LoadWaitingHero(cursor, hero) ||
        std::memcmp(payload, &hero.uuid0, 4) != 0 ||
        std::memcmp(payload + 4, &hero.uuid4, 4) != 0) {
        return;
    }

    BackupCandidate candidate{};
    const DWORD now = GetTickCount();
    if (FindBackupWashCandidate(payload, payloadLength, hero, candidate)) {
        SendBackupWash(hero, candidate);
        return;
    }

    InterlockedExchange(&g_backupPending, kBackupIdle);
    InterlockedExchange(&g_backupLastActionTick, static_cast<LONG>(now));
    AdvanceBackupCursor(now);
}

void HandleWashUpdate(const BYTE* payload, uint32_t payloadLength)
{
    if (InterlockedCompareExchange(&g_backupPending, 0, 0) != kBackupAwaitCount ||
        !payload || payloadLength < 2) {
        return;
    }

    const uint16_t newCount = ReadBe16Unaligned(payload);
    const uint16_t oldCount = static_cast<uint16_t>(
        InterlockedCompareExchange(&g_backupCountBeforeWash, 0, 0));
    const DWORD now = GetTickCount();
    InterlockedExchange(&g_backupPending, kBackupIdle);
    InterlockedExchange(&g_backupLastActionTick, static_cast<LONG>(now));

    if (newCount < oldCount) {
        InterlockedExchange(&g_backupWaitForFree, newCount == 0 ? 1 : 0);
        GameLog::Write(
            L"洗鍊：備用武將 %s  HeroId=%u  欄位=%u  總和=%u  剩餘=%u",
            g_backupPendingItemName,
            static_cast<uint32_t>(InterlockedCompareExchange(&g_backupPendingHeroId, 0, 0)),
            static_cast<uint32_t>(InterlockedCompareExchange(&g_backupPendingItemIndex, 0, 0)) + 1,
            static_cast<uint32_t>(InterlockedCompareExchange(&g_backupPendingItemTotal, 0, 0)),
            static_cast<uint32_t>(newCount));
        return;
    }

    InterlockedExchange(&g_backupWaitForFree, newCount == 0 ? 1 : 0);
    AdvanceBackupCursor(now);
}

bool PumpBackupWash()
{
    const DWORD now = GetTickCount();
    const LONG pending = InterlockedCompareExchange(&g_backupPending, 0, 0);
    if (pending != kBackupIdle) {
        const DWORD last = static_cast<DWORD>(
            InterlockedCompareExchange(&g_backupLastActionTick, 0, 0));
        if (now - last <= kBackupResponseTimeoutMs) {
            return true;
        }

        InterlockedExchange(&g_backupPending, kBackupIdle);
        InterlockedExchange(&g_backupLastActionTick, static_cast<LONG>(now));
        AdvanceBackupCursor(now);
        return false;
    }

    if (InterlockedCompareExchange(&g_waitingHeroCount, 0, 0) <= 0) {
        return false;
    }

    if (ReadGameU16(g_mainBase + 0x230778) == 0) {
        InterlockedExchange(&g_backupWaitForFree, 1);
        return false;
    }

    if (InterlockedCompareExchange(&g_backupWaitForFree, 0, 0) != 0) {
        InterlockedExchange(&g_backupWaitForFree, 0);
    }

    if (static_cast<LONG>(now) < InterlockedCompareExchange(&g_backupCooldownUntil, 0, 0)) {
        return false;
    }

    if ((InterlockedIncrement(&g_backupTurn) & 1) == 0) {
        return false;
    }

    const LONG cursor = InterlockedCompareExchange(&g_backupCursor, 0, 0);
    if (RequestBackupBag(cursor)) {
        return true;
    }

    AdvanceBackupCursor(now);
    return false;
}

__declspec(noinline) LONG __stdcall BeforeCycle()
{
    if (*reinterpret_cast<volatile BYTE*>(g_mainBase + 0x230438) == 0) {
        return 0;
    }

    if (InterlockedCompareExchange(&g_bagDataReady, 0, 0) == 0) {
        RequestBag1();
        return 1;
    }

    const LONG counter = InterlockedCompareExchange(&g_refreshCounter, 0, 0);
    if (counter == 0) {
        InterlockedExchange(&g_refreshCounter, 4);
        InterlockedExchange(&g_bagDataReady, 0);
        RequestBag1();
        return 1;
    }

    InterlockedDecrement(&g_refreshCounter);
    if (PumpBackupWash()) {
        return 1;
    }
    return 0;
}

__declspec(noinline) void __stdcall AfterSend()
{
    InterlockedExchange(&g_bagDataReady, 0);
    InterlockedExchange(&g_refreshCounter, 4);
    RequestBag1();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (opcode == kWaitingHeroListOpcode) {
        HandleWaitingHeroList(payload, payloadLength);
        return;
    }
    if (opcode == kBagUpdateOpcode) {
        HandleBackupBagUpdate(payload, payloadLength);
        return;
    }
    if (opcode == kWashUpdateOpcode) {
        HandleWashUpdate(payload, payloadLength);
        return;
    }
    if (opcode != kBagUpdateV2Opcode || !payload || payloadLength < kMinV2PayloadSize ||
        payloadLength > sizeof(g_legacyBagBuffer) + kSkippedPagingBytes) {
        return;
    }
    if (ReadBe16Unaligned(payload + 8) != kStorageBagId) {
        return;
    }
    if (InterlockedCompareExchange(&g_v2ParserBusy, 1, 0) != 0) {
        return;
    }

    const bool finalPage = ReadU32Unaligned(payload + 0x0C) == ReadU32Unaligned(payload + 0x10);
    std::memcpy(g_legacyBagBuffer, payload, kLegacyHeaderSize);
    std::memcpy(
        g_legacyBagBuffer + kLegacyHeaderSize,
        payload + kV2HeaderSize,
        payloadLength - kV2HeaderSize);

    const uint32_t legacyPayloadLength = payloadLength - kSkippedPagingBytes;
    using ParseLegacyBagFn = int(__fastcall*)(const BYTE*, int);
    ParseLegacyBagFn parseLegacyBag = reinterpret_cast<ParseLegacyBagFn>(g_mainBase + 0x457C0);
    parseLegacyBag(g_legacyBagBuffer, static_cast<int>(legacyPayloadLength));

    if (finalPage) {
        InterlockedExchange(&g_bagDataReady, 1);
    }
    InterlockedExchange(&g_v2ParserBusy, 0);
}

bool BuildCycleCode(uintptr_t base, CodeBuffer& code)
{
    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&BeforeCycle)) &&
        AppendByte(code, 0x85) && AppendByte(code, 0xC0) &&
        AppendJeShort(code, 0x03) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0xC3) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendOriginalFunctionPrologue(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x3C0C5);
}

bool BuildAfterSendCode(uintptr_t base, CodeBuffer& code)
{
    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&AfterSend)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendPushImm32(code, 0x0BAD) &&
        AppendRel32Instruction(code, 0xE9, base + 0x3C2FB);
}

}

namespace AutoExpBook
{
constexpr uint32_t kHeroListOpcode = 0x076E;
constexpr uint32_t kHeroAddOpcode = 0x077E;
constexpr uint32_t kWaitingHeroAddOpcode = 0x079B;
constexpr uint32_t kWaitingHeroListOpcode = 0x079C;
constexpr uint32_t kHeroUpdateOpcode = 0x07A0;
constexpr uint32_t kUseItemTimesOpcode = 0x0BBC;
constexpr uintptr_t kHeroArrayOffset = 0x230644;
constexpr uintptr_t kHeroCountOffset = 0x230648;
constexpr uintptr_t kItemArrayOffset = 0x230664;
constexpr uintptr_t kItemCountOffset = 0x230668;
constexpr UINT kToolReadButtonId = 1228;
constexpr UINT kToolUseButtonId = 1230;
constexpr UINT kHeroComboId = 1227;
constexpr UINT kCheckboxId = 0x7B0A;
constexpr UINT kPrivateMessage = 0x87B7;
constexpr UINT kTimerId = 0x87B8;
constexpr size_t kMaxDeployedHeroes = 8;
constexpr size_t kMaxWaitingHeroes = 32;
constexpr size_t kMaxItemStacks = 128;
constexpr uint32_t kWaitingItemDataMagic = 0x4A000000;
constexpr uint32_t kExpPerBook = 1000;

const wchar_t kSettingsTitle[] = L"\x8A2D\x7F6E";
const wchar_t kCheckboxText[] =
    L"\x81EA\x52D5\x4F7F\x7528\x7D93\x9A57\x5377";
const wchar_t kExpBookName[] = L"\x7D93\x9A57\x66F8";
const wchar_t kWaitingSuffix[] = L"\xFF08\x5099\x6230\xFF09";
const wchar_t kConfigSection[] = L"MAIN";
const wchar_t kConfigKey[] = L"bAutoUseExpBook";
const wchar_t kConsumeLogFormat[] =
    L"%s \x6D88\x8017%u\x7D93\x9A57\x5377";
const wchar_t kStopNoItemLog[] =
    L"\x505C\x6B62\x4F7F\x7528\x7D93\x9A57\x5377: "
    L"\x7121\x53EF\x7528\x7D93\x9A57\x5377";
const wchar_t kStopExpMaxLog[] =
    L"\x505C\x6B62\x4F7F\x7528\x7D93\x9A57\x5377: "
    L"\x6B66\x5C07\x7D93\x9A57\x5DF2\x9054\x4E0A\x9650";

struct HeroRecord
{
    uint32_t uuid0 = 0;
    uint32_t uuid4 = 0;
    uint32_t heroId = 0;
    uint16_t level = 0;
    int32_t currentExp = 0;
    int32_t expMax = 0;
    uint32_t heroState = 0;
    wchar_t name[64]{};
};

struct ItemStack
{
    uint32_t key = 0;
    uint16_t count = 0;
};

SRWLOCK g_rosterLock = SRWLOCK_INIT;
HeroRecord g_deployedHeroes[kMaxDeployedHeroes]{};
HeroRecord g_waitingHeroes[kMaxWaitingHeroes]{};
LONG g_deployedCount = 0;
LONG g_waitingCount = 0;

volatile LONG g_started = 0;
volatile LONG g_enabled = 0;
volatile LONG g_keyReady = 0;
volatile LONG g_terminalStop = 0;
volatile LONG g_state = 0;
volatile LONG g_targetLocked = 0;
volatile LONG g_pendingBatch = 0;
volatile LONG g_itemCountBefore = 0;
volatile LONG g_expBefore = 0;
volatile LONG g_estimatedExp = 0;
volatile LONG g_mainCycleSeen = 0;
volatile LONG g_randomCounter = 0;
HWND g_settingsHwnd = nullptr;
HWND g_parentHwnd = nullptr;
HWND g_checkboxHwnd = nullptr;
HWND g_comboHwnd = nullptr;
HWND g_autoReadParent = nullptr;
HWND g_layoutParent = nullptr;
WNDPROC g_oldProc = nullptr;
HeroRecord g_targetHero{};
HeroRecord g_stoppedHero{};

class PacketReader
{
public:
    PacketReader(const BYTE* data, uint32_t length)
        : cursor_(data), end_(data ? data + length : nullptr)
    {
    }

    bool Read(BYTE* output, size_t length)
    {
        if (!CanRead(length)) {
            return false;
        }
        std::memcpy(output, cursor_, length);
        cursor_ += length;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!CanRead(length)) {
            return false;
        }
        cursor_ += length;
        return true;
    }

    bool ReadU8(uint8_t& value)
    {
        if (!CanRead(1)) {
            return false;
        }
        value = *cursor_++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) {
            return false;
        }
        value = ReadBe16Unaligned(cursor_);
        cursor_ += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) {
            return false;
        }
        value = ReadBe32Unaligned(cursor_);
        cursor_ += 4;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool ReadUtf(wchar_t* output, size_t capacity)
    {
        uint16_t length = 0;
        if (!output || capacity == 0 || !ReadU16(length) || !CanRead(length)) {
            return false;
        }
        output[0] = 0;
        if (length != 0) {
            const int converted = MultiByteToWideChar(
                CP_UTF8,
                0,
                reinterpret_cast<const char*>(cursor_),
                length,
                output,
                static_cast<int>(capacity - 1));
            if (converted > 0) {
                output[converted] = 0;
            }
        }
        cursor_ += length;
        return true;
    }

private:
    bool CanRead(size_t length) const
    {
        return cursor_ && end_ && cursor_ <= end_ &&
            length <= static_cast<size_t>(end_ - cursor_);
    }

    const BYTE* cursor_ = nullptr;
    const BYTE* end_ = nullptr;
};

bool ParseHero(PacketReader& reader, HeroRecord& hero)
{
    if (!reader.Read(reinterpret_cast<BYTE*>(&hero.uuid0), 4) ||
        !reader.Read(reinterpret_cast<BYTE*>(&hero.uuid4), 4) ||
        !reader.ReadU32(hero.heroId) ||
        !reader.ReadUtf(hero.name, _countof(hero.name)) ||
        !reader.ReadU16(hero.level) ||
        !reader.Skip(4 + 4 + 2 + 1 + 4) ||
        !reader.SkipUtf() ||
        !reader.SkipUtf()) {
        return false;
    }

    uint16_t tacticCount = 0;
    if (!reader.ReadU16(tacticCount) || tacticCount > 64) {
        return false;
    }
    for (uint16_t i = 0; i < tacticCount; ++i) {
        if (!reader.Skip(4 + 4) ||
            !reader.SkipUtf() ||
            !reader.SkipUtf() ||
            !reader.SkipUtf()) {
            return false;
        }
    }

    uint32_t ignored = 0;
    uint32_t expMax = 0;
    uint32_t currentExp = 0;
    if (!reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(expMax) ||
        !reader.ReadU32(currentExp) ||
        !reader.ReadU32(ignored) ||
        !reader.SkipUtf() ||
        !reader.Skip(4 + 2) ||
        !reader.ReadU32(hero.heroState) ||
        !reader.Skip(1 + 4 + 4) ||
        !reader.SkipUtf() ||
        !reader.SkipUtf() ||
        !reader.SkipUtf() ||
        !reader.SkipUtf() ||
        !reader.SkipUtf()) {
        return false;
    }
    hero.expMax = static_cast<int32_t>(expMax);
    hero.currentExp = static_cast<int32_t>(currentExp);
    return true;
}

bool ParseHeroList(const BYTE* payload, uint32_t payloadLength, bool waiting)
{
    if (!payload || payloadLength < 2) {
        return false;
    }

    PacketReader reader(payload, payloadLength);
    uint16_t count = 0;
    if (!reader.ReadU16(count) || count > kMaxWaitingHeroes) {
        return false;
    }

    HeroRecord parsed[kMaxWaitingHeroes]{};
    for (uint16_t i = 0; i < count; ++i) {
        if (!ParseHero(reader, parsed[i])) {
            return false;
        }
    }

    AcquireSRWLockExclusive(&g_rosterLock);
    if (waiting) {
        std::memset(g_waitingHeroes, 0, sizeof(g_waitingHeroes));
        std::memcpy(g_waitingHeroes, parsed, sizeof(HeroRecord) * count);
        g_waitingCount = count;
    } else {
        std::memset(g_deployedHeroes, 0, sizeof(g_deployedHeroes));
        const size_t stored = count < kMaxDeployedHeroes ? count : kMaxDeployedHeroes;
        std::memcpy(g_deployedHeroes, parsed, sizeof(HeroRecord) * stored);
        g_deployedCount = static_cast<LONG>(stored);
    }
    ReleaseSRWLockExclusive(&g_rosterLock);
    return true;
}

void AddOrUpdateHero(const BYTE* payload, uint32_t payloadLength, bool waiting)
{
    if (!payload || payloadLength < 2) {
        return;
    }
    PacketReader reader(payload, payloadLength);
    HeroRecord hero{};
    if (!ParseHero(reader, hero)) {
        return;
    }

    AcquireSRWLockExclusive(&g_rosterLock);
    HeroRecord* list = waiting ? g_waitingHeroes : g_deployedHeroes;
    LONG& count = waiting ? g_waitingCount : g_deployedCount;
    const size_t capacity = waiting ? kMaxWaitingHeroes : kMaxDeployedHeroes;
    for (LONG i = 0; i < count; ++i) {
        if (list[i].uuid0 == hero.uuid0 && list[i].uuid4 == hero.uuid4) {
            list[i] = hero;
            ReleaseSRWLockExclusive(&g_rosterLock);
            return;
        }
    }
    if (count >= 0 && static_cast<size_t>(count) < capacity) {
        list[count++] = hero;
    }
    ReleaseSRWLockExclusive(&g_rosterLock);
}

void UpdateHero(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 2) {
        return;
    }
    PacketReader reader(payload, payloadLength);
    HeroRecord hero{};
    if (!ParseHero(reader, hero)) {
        return;
    }

    AcquireSRWLockExclusive(&g_rosterLock);
    HeroRecord* lists[] = { g_deployedHeroes, g_waitingHeroes };
    LONG* counts[] = { &g_deployedCount, &g_waitingCount };
    for (size_t listIndex = 0; listIndex < 2; ++listIndex) {
        for (LONG i = 0; i < *counts[listIndex]; ++i) {
            if (lists[listIndex][i].uuid0 == hero.uuid0 &&
                lists[listIndex][i].uuid4 == hero.uuid4) {
                lists[listIndex][i] = hero;
            }
        }
    }
    ReleaseSRWLockExclusive(&g_rosterLock);
}

bool FindHeroByUuid(uint32_t uuid0, uint32_t uuid4, HeroRecord& output)
{
    AcquireSRWLockShared(&g_rosterLock);
    for (LONG i = 0; i < g_deployedCount; ++i) {
        if (g_deployedHeroes[i].uuid0 == uuid0 && g_deployedHeroes[i].uuid4 == uuid4) {
            output = g_deployedHeroes[i];
            ReleaseSRWLockShared(&g_rosterLock);
            return true;
        }
    }
    for (LONG i = 0; i < g_waitingCount; ++i) {
        if (g_waitingHeroes[i].uuid0 == uuid0 && g_waitingHeroes[i].uuid4 == uuid4) {
            output = g_waitingHeroes[i];
            ReleaseSRWLockShared(&g_rosterLock);
            return true;
        }
    }
    ReleaseSRWLockShared(&g_rosterLock);
    return false;
}

bool ReadGameCString(uint32_t address, wchar_t* output, size_t capacity)
{
    if (!address || !output || capacity == 0) {
        return false;
    }
    __try {
        const wchar_t* text = reinterpret_cast<const wchar_t*>(
            static_cast<uintptr_t>(address));
        const uint32_t length = *(reinterpret_cast<const uint32_t*>(text) - 3);
        if (length >= capacity || text[length] != L'\0') {
            return false;
        }
        std::memcpy(output, text, static_cast<size_t>(length + 1) * sizeof(wchar_t));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ResolveNativeHero(uint32_t key, HeroRecord& output)
{
    if (g_mainBase == 0) {
        return false;
    }
    __try {
        const uint32_t rawCount = ReadGameU32(g_mainBase + kHeroCountOffset);
        const uintptr_t list = ReadGameU32(g_mainBase + kHeroArrayOffset);
        if (list == 0 || rawCount == 0 || rawCount > 64) {
            return false;
        }
        for (uint32_t i = 0; i < rawCount; ++i) {
            const uintptr_t entry = ReadGameU32(list + i * sizeof(uint32_t));
            if (entry == 0 || ReadGameU32(entry + 8) != key) {
                continue;
            }
            HeroRecord native{};
            std::memcpy(&native.uuid0, reinterpret_cast<const void*>(entry), 4);
            std::memcpy(&native.uuid4, reinterpret_cast<const void*>(entry + 4), 4);
            ReadGameCString(
                ReadGameU32(entry + 0x0C),
                native.name,
                _countof(native.name));
            if (FindHeroByUuid(native.uuid0, native.uuid4, output)) {
                return true;
            }
            output = native;
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return false;
}

bool ResolveWaitingHero(uint32_t waitingIndex, HeroRecord& output)
{
    AcquireSRWLockShared(&g_rosterLock);
    if (waitingIndex >= static_cast<uint32_t>(g_waitingCount) ||
        waitingIndex >= kMaxWaitingHeroes) {
        ReleaseSRWLockShared(&g_rosterLock);
        return false;
    }
    output = g_waitingHeroes[waitingIndex];
    ReleaseSRWLockShared(&g_rosterLock);
    return output.expMax > 0;
}

bool ResolveSelectedHero(HWND combo, HeroRecord& output, bool& waiting)
{
    if (!combo || !IsWindow(combo)) {
        return false;
    }
    const LRESULT selected = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (selected < 0) {
        return false;
    }
    const LRESULT itemData = SendMessageW(combo, CB_GETITEMDATA, selected, 0);
    if (itemData == CB_ERR) {
        return false;
    }
    const uint32_t data = static_cast<uint32_t>(itemData);
    if ((data & 0xFF000000u) == kWaitingItemDataMagic) {
        const uint32_t index = (data & 0x00FFFFFFu) - 1;
        waiting = true;
        return ResolveWaitingHero(index, output);
    }
    waiting = false;
    return ResolveNativeHero(data, output);
}

bool FindHeroByUuidFromSelection(const HeroRecord& selected, HeroRecord& output)
{
    return FindHeroByUuid(selected.uuid0, selected.uuid4, output);
}

bool SelectLowestLevelHero(HeroRecord& output)
{
    HeroRecord candidates[kMaxDeployedHeroes + kMaxWaitingHeroes]{};
    size_t candidateCount = 0;
    uint16_t lowestLevel = 0xFFFF;

    AcquireSRWLockShared(&g_rosterLock);
    const HeroRecord* lists[] = { g_deployedHeroes, g_waitingHeroes };
    const LONG counts[] = { g_deployedCount, g_waitingCount };
    const size_t capacities[] = { kMaxDeployedHeroes, kMaxWaitingHeroes };
    for (size_t listIndex = 0; listIndex < 2; ++listIndex) {
        LONG count = counts[listIndex];
        if (count < 0) {
            count = 0;
        }
        if (static_cast<size_t>(count) > capacities[listIndex]) {
            count = static_cast<LONG>(capacities[listIndex]);
        }
        for (LONG i = 0; i < count; ++i) {
            const HeroRecord& hero = lists[listIndex][i];
            if (hero.level == 0 || hero.expMax <= 0 || !hero.name[0]) {
                continue;
            }
            if (hero.level < lowestLevel) {
                lowestLevel = hero.level;
                candidateCount = 0;
            }
            if (hero.level == lowestLevel && candidateCount < _countof(candidates)) {
                candidates[candidateCount++] = hero;
            }
        }
    }
    ReleaseSRWLockShared(&g_rosterLock);

    if (candidateCount == 0) {
        return false;
    }
    LARGE_INTEGER performanceCounter{};
    QueryPerformanceCounter(&performanceCounter);
    const uint32_t randomValue =
        static_cast<uint32_t>(performanceCounter.LowPart) ^
        static_cast<uint32_t>(performanceCounter.HighPart) ^
        GetTickCount() ^
        static_cast<uint32_t>(InterlockedIncrement(&g_randomCounter));
    output = candidates[randomValue % candidateCount];
    return true;
}

void SelectHeroInCombo(const HeroRecord& hero)
{
    if (!g_comboHwnd || !IsWindow(g_comboHwnd)) {
        return;
    }
    const LRESULT count = SendMessageW(g_comboHwnd, CB_GETCOUNT, 0, 0);
    for (LRESULT i = 0; i < count; ++i) {
        const LRESULT itemData = SendMessageW(g_comboHwnd, CB_GETITEMDATA, i, 0);
        if (itemData == CB_ERR) {
            continue;
        }
        HeroRecord candidate{};
        const uint32_t data = static_cast<uint32_t>(itemData);
        if ((data & 0xFF000000u) == kWaitingItemDataMagic) {
            const uint32_t index = (data & 0x00FFFFFFu) - 1;
            if (!ResolveWaitingHero(index, candidate)) {
                continue;
            }
        } else if (!ResolveNativeHero(data, candidate)) {
            continue;
        }
        if (candidate.uuid0 == hero.uuid0 && candidate.uuid4 == hero.uuid4) {
            SendMessageW(g_comboHwnd, CB_SETCURSEL, i, 0);
            return;
        }
    }
}

bool ReadExpBookStacks(
    ItemStack* stacks,
    size_t capacity,
    size_t& stackCount,
    uint64_t& totalCount)
{
    stackCount = 0;
    totalCount = 0;
    if (!stacks || capacity == 0 || g_mainBase == 0) {
        return false;
    }

    __try {
        const uintptr_t itemArray = ReadGameU32(g_mainBase + kItemArrayOffset);
        const uint32_t itemArrayCount = ReadGameU32(g_mainBase + kItemCountOffset);
        if (itemArray == 0 || itemArrayCount == 0 || itemArrayCount > 256) {
            return false;
        }
        for (uint32_t i = 0; i < itemArrayCount && stackCount < capacity; ++i) {
            const uintptr_t item = ReadGameU32(itemArray + i * sizeof(uint32_t));
            if (item == 0) {
                continue;
            }
            wchar_t name[64]{};
            if (!ReadGameCString(ReadGameU32(item + 0x14), name, _countof(name)) ||
                std::wcscmp(name, kExpBookName) != 0) {
                continue;
            }
            const uint16_t count = ReadGameU16(item + 0x18);
            if (count == 0) {
                continue;
            }
            stacks[stackCount].key = ReadGameU32(item);
            stacks[stackCount].count = count;
            totalCount += count;
            ++stackCount;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void SendPacket(uint32_t ecxValue, const void* payload, uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push kUseItemTimesOpcode
        call sendAddress
    }
}

bool SendExpBookBatch(const HeroRecord& hero, uint32_t limit, uint32_t& sent)
{
    sent = 0;
    ItemStack stacks[kMaxItemStacks]{};
    size_t stackCount = 0;
    uint64_t total = 0;
    if (!ReadExpBookStacks(stacks, _countof(stacks), stackCount, total) || total == 0) {
        return false;
    }

    uint32_t remaining = limit;
    for (size_t i = 0; i < stackCount && remaining > 0; ++i) {
        uint16_t stackRemaining = stacks[i].count;
        while (stackRemaining > 0 && remaining > 0) {
            uint16_t chunk = stackRemaining;
            if (chunk > 10) {
                chunk = 10;
            }
            if (chunk > remaining) {
                chunk = static_cast<uint16_t>(remaining);
            }

            BYTE payload[16]{};
            payload[0] = static_cast<BYTE>((stacks[i].key >> 24) & 0xFF);
            payload[1] = static_cast<BYTE>((stacks[i].key >> 16) & 0xFF);
            payload[2] = static_cast<BYTE>((stacks[i].key >> 8) & 0xFF);
            payload[3] = static_cast<BYTE>(stacks[i].key & 0xFF);
            std::memcpy(payload + 4, &hero.uuid0, 4);
            std::memcpy(payload + 8, &hero.uuid4, 4);
            payload[15] = static_cast<BYTE>(chunk);
            SendPacket(hero.uuid0, payload, sizeof(payload));

            sent += chunk;
            remaining -= chunk;
            stackRemaining = static_cast<uint16_t>(stackRemaining - chunk);
        }
    }
    return sent != 0;
}

void StopTerminal(const wchar_t* message)
{
    g_stoppedHero = g_targetHero;
    InterlockedExchange(&g_terminalStop, 1);
    InterlockedExchange(&g_state, 0);
    GameLog::Write(message);
}

void Tick()
{
    InterlockedExchange(&g_mainCycleSeen, 1);
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        return;
    }

    if (InterlockedCompareExchange(&g_terminalStop, 0, 0) != 0) {
        HeroRecord current{};
        bool waiting = false;
        if (!ResolveSelectedHero(g_comboHwnd, current, waiting)) {
            return;
        }
        if (current.uuid0 == g_stoppedHero.uuid0 &&
            current.uuid4 == g_stoppedHero.uuid4) {
            return;
        }
        InterlockedExchange(&g_terminalStop, 0);
        InterlockedExchange(&g_targetLocked, 0);
        InterlockedExchange(&g_estimatedExp, 0);
        InterlockedExchange(&g_pendingBatch, 0);
        InterlockedExchange(&g_state, 0);
    }

    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        return;
    }

    LONG state = InterlockedCompareExchange(&g_state, 0, 0);
    if (state == 1) {
        HeroRecord updated{};
        const bool haveUpdated = FindHeroByUuidFromSelection(g_targetHero, updated);
        ItemStack stacks[kMaxItemStacks]{};
        size_t stackCount = 0;
        uint64_t itemTotal = 0;
        const bool haveItems = ReadExpBookStacks(
            stacks,
            _countof(stacks),
            stackCount,
            itemTotal);
        const LONG pendingBatch = InterlockedCompareExchange(&g_pendingBatch, 0, 0);
        const int64_t expGain = haveUpdated
            ? static_cast<int64_t>(updated.currentExp) -
                InterlockedCompareExchange(&g_expBefore, 0, 0)
            : 0;
        const uint64_t itemCountBefore = static_cast<uint32_t>(
            InterlockedCompareExchange(&g_itemCountBefore, 0, 0));
        const uint64_t consumedByItems = haveItems && itemTotal < itemCountBefore
            ? itemCountBefore - itemTotal
            : 0;
        const bool expChanged = expGain >=
            static_cast<int64_t>(pendingBatch) * kExpPerBook;
        const bool itemsChanged = pendingBatch > 0 &&
            consumedByItems >= static_cast<uint64_t>(pendingBatch);
        const bool expMaxReached = haveUpdated &&
            updated.expMax > 0 &&
            updated.currentExp >= updated.expMax;

        if (expChanged || itemsChanged || expMaxReached) {
            const LONG consumed = InterlockedExchange(&g_pendingBatch, 0);
            const LONG consumedByChange = static_cast<LONG>(
                consumedByItems < static_cast<uint64_t>(consumed)
                    ? consumedByItems
                    : static_cast<uint64_t>(consumed));
            const LONG appliedCount = consumedByChange > 0 ? consumedByChange : consumed;
            LONG estimatedExp = InterlockedCompareExchange(&g_estimatedExp, 0, 0);
            const int64_t nextExp =
                static_cast<int64_t>(estimatedExp) +
                static_cast<int64_t>(appliedCount) * kExpPerBook;
            if (haveUpdated && updated.expMax > 0 && nextExp > updated.expMax) {
                estimatedExp = updated.expMax;
            } else if (nextExp > estimatedExp) {
                estimatedExp = static_cast<LONG>(nextExp);
            }
            InterlockedExchange(&g_estimatedExp, estimatedExp);
            InterlockedExchange(&g_state, 0);
            GameLog::Write(kConsumeLogFormat, g_targetHero.name, consumed);
            const int32_t effectiveExpMax = haveUpdated && updated.expMax > 0
                ? updated.expMax
                : g_targetHero.expMax;
            if (expMaxReached ||
                (effectiveExpMax > 0 && estimatedExp >= effectiveExpMax)) {
                StopTerminal(kStopExpMaxLog);
                return;
            }
            if (haveItems && itemTotal == 0) {
                StopTerminal(kStopNoItemLog);
                return;
            }
            return;
        }

        return;
    }

    HeroRecord selected{};
    if (InterlockedCompareExchange(&g_targetLocked, 0, 0) != 0) {
        if (!FindHeroByUuidFromSelection(g_targetHero, selected)) {
            return;
        }
        const LONG estimatedExp = InterlockedCompareExchange(&g_estimatedExp, 0, 0);
        if (selected.currentExp < estimatedExp) {
            selected.currentExp = estimatedExp;
        } else if (selected.currentExp > estimatedExp) {
            InterlockedExchange(&g_estimatedExp, selected.currentExp);
        }
    } else {
        if (!SelectLowestLevelHero(selected)) {
            return;
        }
        g_targetHero = selected;
        SelectHeroInCombo(selected);
        InterlockedExchange(&g_estimatedExp, selected.currentExp);
        InterlockedExchange(&g_targetLocked, 1);
    }
    if (selected.currentExp >= selected.expMax) {
        StopTerminal(kStopExpMaxLog);
        return;
    }

    ItemStack stacks[kMaxItemStacks]{};
    size_t stackCount = 0;
    uint64_t itemTotal = 0;
    if (!ReadExpBookStacks(stacks, _countof(stacks), stackCount, itemTotal)) {
        return;
    }
    if (itemTotal == 0) {
        StopTerminal(kStopNoItemLog);
        return;
    }

    const uint32_t batchTarget = static_cast<uint32_t>(
        itemTotal < 1000 ? itemTotal : 1000);
    const int64_t remainingExp =
        static_cast<int64_t>(selected.expMax) - selected.currentExp;
    const uint64_t expLimitedUses = remainingExp > 0
        ? (static_cast<uint64_t>(remainingExp) + kExpPerBook - 1) / kExpPerBook
        : 0;
    if (expLimitedUses == 0) {
        StopTerminal(kStopExpMaxLog);
        return;
    }
    const uint32_t sendLimit = static_cast<uint32_t>(
        expLimitedUses < batchTarget ? expLimitedUses : batchTarget);

    g_targetHero = selected;
    InterlockedExchange(&g_itemCountBefore, static_cast<LONG>(itemTotal));
    InterlockedExchange(&g_expBefore, selected.currentExp);
    uint32_t sent = 0;
    if (!SendExpBookBatch(g_targetHero, sendLimit, sent) || sent == 0) {
        StopTerminal(kStopNoItemLog);
        return;
    }
    InterlockedExchange(&g_pendingBatch, static_cast<LONG>(sent));
    InterlockedExchange(&g_state, 1);
}

bool TryGetConfigPath(const wchar_t** pathOut)
{
    if (g_mainBase == 0 || !pathOut) {
        return false;
    }
    const uint32_t pathAddress = ReadGameU32(g_mainBase + 0x230280);
    if (pathAddress == 0) {
        return false;
    }
    const wchar_t* path = reinterpret_cast<const wchar_t*>(
        static_cast<uintptr_t>(pathAddress));
    __try {
        const uint32_t pathLength = *(reinterpret_cast<const uint32_t*>(path) - 3);
        if (pathLength == 0 || pathLength >= 1024 || path[pathLength] != L'\0') {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    *pathOut = path;
    return true;
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }
    __try {
        if (!WritePrivateProfileStringW(
                kConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_keyReady, 1);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        const LONG enabled = missing
            ? 0
            : (GetPrivateProfileIntW(kConfigSection, kConfigKey, 0, path) != 0 ? 1 : 0);
        InterlockedExchange(&g_enabled, enabled);
        InterlockedExchange(&g_keyReady, 1);
        if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
            SendMessageW(
                g_checkboxHwnd,
                BM_SETCHECK,
                enabled != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
        if (missing) {
            PersistSwitch(0);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_enabled, enabled != 0 ? 1 : 0);
    if (enabled == 0) {
        InterlockedExchange(&g_state, 0);
        InterlockedExchange(&g_targetLocked, 0);
        InterlockedExchange(&g_estimatedExp, 0);
        InterlockedExchange(&g_pendingBatch, 0);
    }
    PersistSwitch(enabled);
}

void SyncSwitchFromButton()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }
    const LONG value = SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    if (value != InterlockedCompareExchange(&g_enabled, 0, 0)) {
        OnEnabledChanged(value);
    }
}

void AppendWaitingHeroes()
{
    if (!g_comboHwnd || !IsWindow(g_comboHwnd)) {
        return;
    }

    HeroRecord waitingHeroes[kMaxWaitingHeroes]{};
    LONG count = 0;
    AcquireSRWLockShared(&g_rosterLock);
    count = g_waitingCount;
    if (count > static_cast<LONG>(kMaxWaitingHeroes)) {
        count = static_cast<LONG>(kMaxWaitingHeroes);
    }
    std::memcpy(waitingHeroes, g_waitingHeroes, sizeof(HeroRecord) * count);
    ReleaseSRWLockShared(&g_rosterLock);

    for (LONG i = 0; i < count; ++i) {
        if (!waitingHeroes[i].name[0]) {
            continue;
        }
        wchar_t label[96]{};
        _snwprintf_s(
            label,
            _countof(label),
            _TRUNCATE,
            L"%s Lv.%u%s",
            waitingHeroes[i].name,
            static_cast<unsigned int>(waitingHeroes[i].level),
            kWaitingSuffix);
        const LRESULT index = SendMessageW(
            g_comboHwnd,
            CB_ADDSTRING,
            0,
            reinterpret_cast<LPARAM>(label));
        if (index == CB_ERR || index == CB_ERRSPACE) {
            continue;
        }
        SendMessageW(
            g_comboHwnd,
            CB_SETITEMDATA,
            index,
            static_cast<LPARAM>(kWaitingItemDataMagic | (static_cast<uint32_t>(i) + 1)));
    }
}

void RefreshHeroLabels()
{
    if (!g_comboHwnd || !IsWindow(g_comboHwnd)) {
        return;
    }
    const LRESULT count = SendMessageW(g_comboHwnd, CB_GETCOUNT, 0, 0);
    const LRESULT selected = SendMessageW(g_comboHwnd, CB_GETCURSEL, 0, 0);
    for (LRESULT i = 0; i < count; ++i) {
        const LRESULT itemData = SendMessageW(g_comboHwnd, CB_GETITEMDATA, i, 0);
        if (itemData == CB_ERR) {
            continue;
        }
        const uint32_t data = static_cast<uint32_t>(itemData);
        const bool waiting = (data & 0xFF000000u) == kWaitingItemDataMagic;
        HeroRecord hero{};
        if (waiting) {
            const uint32_t index = (data & 0x00FFFFFFu) - 1;
            if (!ResolveWaitingHero(index, hero)) {
                continue;
            }
        } else if (!ResolveNativeHero(data, hero)) {
            continue;
        }

        wchar_t label[96]{};
        _snwprintf_s(
            label,
            _countof(label),
            _TRUNCATE,
            waiting ? L"%s Lv.%u%s" : L"%s Lv.%u",
            hero.name,
            static_cast<unsigned int>(hero.level),
            kWaitingSuffix);
        SendMessageW(g_comboHwnd, CB_DELETESTRING, i, 0);
        const LRESULT inserted = SendMessageW(
            g_comboHwnd,
            CB_INSERTSTRING,
            i,
            reinterpret_cast<LPARAM>(label));
        if (inserted != CB_ERR && inserted != CB_ERRSPACE) {
            SendMessageW(g_comboHwnd, CB_SETITEMDATA, inserted, itemData);
        }
    }
    if (selected >= 0 && selected < count) {
        SendMessageW(g_comboHwnd, CB_SETCURSEL, selected, 0);
    }
}

bool UseWaitingHeroIfSelected()
{
    if (!g_comboHwnd || !IsWindow(g_comboHwnd)) {
        return false;
    }
    const LRESULT selected = SendMessageW(g_comboHwnd, CB_GETCURSEL, 0, 0);
    if (selected < 0) {
        return false;
    }
    const LRESULT data = SendMessageW(g_comboHwnd, CB_GETITEMDATA, selected, 0);
    if (data == CB_ERR ||
        (static_cast<uint32_t>(data) & 0xFF000000u) != kWaitingItemDataMagic) {
        return false;
    }

    HeroRecord hero{};
    const uint32_t index = (static_cast<uint32_t>(data) & 0x00FFFFFFu) - 1;
    if (!ResolveWaitingHero(index, hero)) {
        return true;
    }
    ItemStack stacks[kMaxItemStacks]{};
    size_t stackCount = 0;
    uint64_t total = 0;
    if (!ReadExpBookStacks(stacks, _countof(stacks), stackCount, total)) {
        return true;
    }
    const uint32_t limit = static_cast<uint32_t>(total < 1000 ? total : 1000);
    uint32_t sent = 0;
    SendExpBookBatch(hero, limit, sent);
    return true;
}

struct FindControlState
{
    int controlId = 0;
    HWND result = nullptr;
};

BOOL CALLBACK FindControlProc(HWND hwnd, LPARAM lParam)
{
    FindControlState* state = reinterpret_cast<FindControlState*>(lParam);
    if (GetDlgCtrlID(hwnd) != state->controlId) {
        return TRUE;
    }
    state->result = hwnd;
    return FALSE;
}

HWND FindChildControl(HWND parent, int controlId)
{
    if (!parent || !IsWindow(parent)) {
        return nullptr;
    }
    FindControlState state{};
    state.controlId = controlId;
    EnumChildWindows(parent, FindControlProc, reinterpret_cast<LPARAM>(&state));
    return state.result;
}

bool GetControlRectInParent(HWND control, HWND parent, RECT& rect)
{
    if (!control || !parent || !GetWindowRect(control, &rect)) {
        return false;
    }
    POINT points[2]{
        { rect.left, rect.top },
        { rect.right, rect.bottom }
    };
    SetLastError(ERROR_SUCCESS);
    if (MapWindowPoints(HWND_DESKTOP, parent, points, 2) == 0 && GetLastError() != 0) {
        return false;
    }
    rect.left = points[0].x;
    rect.top = points[0].y;
    rect.right = points[1].x;
    rect.bottom = points[1].y;
    return true;
}

struct FindGroupBoxState
{
    HWND parent = nullptr;
    POINT target{};
    HWND result = nullptr;
};

BOOL CALLBACK FindGroupBoxProc(HWND hwnd, LPARAM lParam)
{
    FindGroupBoxState* state = reinterpret_cast<FindGroupBoxState*>(lParam);
    if (!state || GetParent(hwnd) != state->parent) {
        return TRUE;
    }
    wchar_t className[16]{};
    if (GetClassNameW(hwnd, className, _countof(className)) == 0 ||
        _wcsicmp(className, L"Button") != 0 ||
        (GetWindowLongPtrW(hwnd, GWL_STYLE) & BS_TYPEMASK) != BS_GROUPBOX) {
        return TRUE;
    }
    RECT rect{};
    if (!GetControlRectInParent(hwnd, state->parent, rect) ||
        state->target.x < rect.left || state->target.x >= rect.right ||
        state->target.y < rect.top || state->target.y >= rect.bottom) {
        return TRUE;
    }
    state->result = hwnd;
    return FALSE;
}

HWND FindContainingGroupBox(HWND parent, const RECT& controlRect)
{
    FindGroupBoxState state{};
    state.parent = parent;
    state.target.x = (controlRect.left + controlRect.right) / 2;
    state.target.y = (controlRect.top + controlRect.bottom) / 2;
    EnumChildWindows(parent, FindGroupBoxProc, reinterpret_cast<LPARAM>(&state));
    return state.result;
}

void AdjustToolRowLayout(HWND parent, HWND combo, HWND readButton, HWND useButton)
{
    if (!parent || !combo || !readButton || !useButton || g_layoutParent == parent) {
        return;
    }

    RECT comboRect{};
    RECT readRect{};
    RECT useRect{};
    if (!GetControlRectInParent(combo, parent, comboRect) ||
        !GetControlRectInParent(readButton, parent, readRect) ||
        !GetControlRectInParent(useButton, parent, useRect)) {
        return;
    }

    constexpr int kGap = 4;
    const int originalComboWidth = comboRect.right - comboRect.left;
    const int comboWidth = originalComboWidth * 2;
    const int comboHeight = comboRect.bottom - comboRect.top;
    const int readWidth = readRect.right - readRect.left;
    const int readHeight = readRect.bottom - readRect.top;
    const int useWidth = useRect.right - useRect.left;
    const int useHeight = useRect.bottom - useRect.top;
    const int readX = comboRect.left + comboWidth + kGap;
    const int useX = readX + readWidth + kGap;
    if (originalComboWidth <= 0 || readWidth <= 0 || useWidth <= 0) {
        return;
    }

    HWND groupBox = FindContainingGroupBox(parent, comboRect);
    RECT groupRect{};
    if (groupBox && GetControlRectInParent(groupBox, parent, groupRect)) {
        SetWindowPos(
            groupBox,
            nullptr,
            groupRect.left,
            groupRect.top,
            (groupRect.right - groupRect.left) + originalComboWidth,
            groupRect.bottom - groupRect.top,
            SWP_NOZORDER | SWP_NOACTIVATE);
    }

    SetWindowPos(
        useButton,
        nullptr,
        useX,
        useRect.top,
        useWidth,
        useHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        readButton,
        nullptr,
        readX,
        readRect.top,
        readWidth,
        readHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        combo,
        nullptr,
        comboRect.left,
        comboRect.top,
        comboWidth,
        comboHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(parent, nullptr, TRUE);
    g_layoutParent = parent;
}

void CreateCheckbox()
{
    if (!g_parentHwnd || !IsWindow(g_parentHwnd)) {
        return;
    }
    if (!InterlockedCompareExchange(&g_keyReady, 1, 1)) {
        LoadSwitch();
    }

    HWND useButton = FindChildControl(g_parentHwnd, kToolUseButtonId);
    if (!useButton || !IsWindow(useButton)) {
        return;
    }
    RECT buttonRect{};
    if (!GetWindowRect(useButton, &buttonRect)) {
        return;
    }
    POINT buttonOrigin{ buttonRect.left, buttonRect.top };
    ScreenToClient(g_parentHwnd, &buttonOrigin);
    const int width = max(160, buttonRect.right - buttonRect.left);
    const int height = max(18, buttonRect.bottom - buttonRect.top);
    POINT origin{ buttonOrigin.x + width + 8, buttonOrigin.y };
    RECT clientRect{};
    GetClientRect(g_parentHwnd, &clientRect);
    if (origin.x + width > clientRect.right) {
        origin.x = buttonOrigin.x;
        origin.y = buttonOrigin.y + height + 6;
    }
    if (origin.y + height > clientRect.bottom) {
        origin.y = max(clientRect.top, clientRect.bottom - height);
    }

    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        g_checkboxHwnd = CreateWindowExW(
            0,
            L"Button",
            kCheckboxText,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
            origin.x,
            origin.y,
            width,
            height,
            g_parentHwnd,
            reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
            nullptr,
            nullptr);
    }
    if (g_checkboxHwnd) {
        HWND readButton = FindChildControl(g_parentHwnd, kToolReadButtonId);
        HFONT font = reinterpret_cast<HFONT>(
            SendMessageW(readButton, WM_GETFONT, 0, 0));
        if (font) {
            SendMessageW(g_checkboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        }
        SendMessageW(
            g_checkboxHwnd,
            BM_SETCHECK,
            InterlockedCompareExchange(&g_enabled, 0, 0) != 0
                ? BST_CHECKED
                : BST_UNCHECKED,
            0);
        EnableWindow(g_checkboxHwnd, TRUE);
        ShowWindow(g_checkboxHwnd, SW_SHOW);
    }
    SetTimer(g_parentHwnd, kTimerId, 1000, nullptr);
}

LRESULT CallOldWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    return g_oldProc
        ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
        : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CALLBACK ParentWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_COMMAND) {
        const UINT id = LOWORD(wParam);
        const UINT notification = HIWORD(wParam);
        if (id == kCheckboxId) {
            SyncSwitchFromButton();
            return 1;
        }
        if (id == kToolReadButtonId && notification == BN_CLICKED) {
            const LRESULT result = CallOldWindowProc(hwnd, message, wParam, lParam);
            AppendWaitingHeroes();
            RefreshHeroLabels();
            return result;
        }
        if (id == kToolUseButtonId && notification == BN_CLICKED &&
            UseWaitingHeroIfSelected()) {
            return 1;
        }
    }

    if (message == WM_TIMER && wParam == kTimerId) {
        if (!InterlockedCompareExchange(&g_keyReady, 1, 1)) {
            LoadSwitch();
        }
        SyncSwitchFromButton();
        return 0;
    }

    if (message == kPrivateMessage && wParam == 1) {
        CreateCheckbox();
        return 0;
    }
    if (message == kPrivateMessage && wParam == 2) {
        RefreshHeroLabels();
        return 0;
    }

    if (message == WM_SHOWWINDOW && wParam == FALSE) {
        PersistSwitch(InterlockedCompareExchange(&g_enabled, 0, 0));
    }

    if (message == WM_DESTROY) {
        PersistSwitch(InterlockedCompareExchange(&g_enabled, 0, 0));
        KillTimer(hwnd, kTimerId);
        WNDPROC oldProc = g_oldProc;
        g_checkboxHwnd = nullptr;
        g_parentHwnd = nullptr;
        g_autoReadParent = nullptr;
        g_layoutParent = nullptr;
        g_oldProc = nullptr;
        return oldProc
            ? CallWindowProcW(oldProc, hwnd, message, wParam, lParam)
            : DefWindowProcW(hwnd, message, wParam, lParam);
    }

    return CallOldWindowProc(hwnd, message, wParam, lParam);
}

struct FindSettingsState
{
    DWORD processId = 0;
    HWND result = nullptr;
};

BOOL CALLBACK FindSettingsProc(HWND hwnd, LPARAM lParam)
{
    FindSettingsState* state = reinterpret_cast<FindSettingsState*>(lParam);
    DWORD processId = 0;
    GetWindowThreadProcessId(hwnd, &processId);
    if (processId != state->processId) {
        return TRUE;
    }
    wchar_t caption[64]{};
    if (GetWindowTextW(hwnd, caption, _countof(caption)) == 0 ||
        std::wcscmp(caption, kSettingsTitle) != 0) {
        return TRUE;
    }
    state->result = hwnd;
    return FALSE;
}

bool FindAndInstall()
{
    FindSettingsState state{};
    state.processId = GetCurrentProcessId();
    EnumWindows(FindSettingsProc, reinterpret_cast<LPARAM>(&state));
    if (!state.result) {
        return false;
    }

    HWND readButton = FindChildControl(state.result, kToolReadButtonId);
    if (!readButton) {
        return false;
    }
    HWND parent = GetParent(readButton);
    HWND useButton = FindChildControl(parent, kToolUseButtonId);
    HWND combo = FindChildControl(parent, kHeroComboId);
    if (!parent || !useButton || !combo) {
        return false;
    }

    g_settingsHwnd = state.result;
    g_comboHwnd = combo;
    if (g_parentHwnd != parent || g_oldProc == nullptr) {
        g_parentHwnd = parent;
        g_oldProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            parent,
            GWLP_WNDPROC,
            reinterpret_cast<LONG_PTR>(ParentWndProc)));
        if (!g_oldProc) {
            g_parentHwnd = nullptr;
            return false;
        }
    }
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        SendMessageW(parent, kPrivateMessage, 1, 0);
    }
    AdjustToolRowLayout(parent, combo, readButton, useButton);
    if (InterlockedCompareExchange(&g_mainCycleSeen, 0, 0) != 0 &&
        g_autoReadParent != parent) {
        g_autoReadParent = parent;
        SendMessageW(readButton, BM_CLICK, 0, 0);
    }
    return true;
}

DWORD WINAPI MonitorThread(LPVOID)
{
    for (;;) {
        FindAndInstall();
        Sleep(1000);
    }
    return 0;
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    switch (opcode) {
    case kHeroListOpcode:
        ParseHeroList(payload, payloadLength, false);
        break;
    case kWaitingHeroListOpcode:
        ParseHeroList(payload, payloadLength, true);
        break;
    case kHeroAddOpcode:
        AddOrUpdateHero(payload, payloadLength, false);
        break;
    case kWaitingHeroAddOpcode:
        AddOrUpdateHero(payload, payloadLength, true);
        break;
    case kHeroUpdateOpcode:
        UpdateHero(payload, payloadLength);
        if (g_parentHwnd && IsWindow(g_parentHwnd)) {
            PostMessageW(g_parentHwnd, kPrivateMessage, 2, 0);
        }
        break;
    default:
        break;
    }
}

void Start()
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, MonitorThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
}
}

namespace ExpeditionGuard
{
constexpr DWORD kPendingTimeoutMs = 15000;
constexpr DWORD kRefreshIntervalMs = 0x124F80;
constexpr uintptr_t kSwitchOffset = 0x2302F0;
constexpr uintptr_t kNodeArrayOffset = 0x2307C0;
constexpr uintptr_t kNodeCountOffset = 0x2307C4;
constexpr uintptr_t kChallengeCountOffset = 0x2307B4;
constexpr uintptr_t kChallengeQueryFlagOffset = 0x2307B8;
constexpr uintptr_t kRefreshTickOffset = 0x230FD4;

volatile LONG g_pending = 0;
volatile LONG g_pendingType = 0;
volatile LONG g_pendingId = 0;
volatile LONG g_pendingTick = 0;
volatile LONG g_allowChallengeQuery = 0;
volatile LONG g_pendingSetCount = 0;
volatile LONG g_pendingClearCount = 0;
volatile LONG g_skipCount = 0;

void ClearPending()
{
    InterlockedExchange(&g_pending, 0);
    InterlockedExchange(&g_pendingType, 0);
    InterlockedExchange(&g_pendingId, 0);
    InterlockedExchange(&g_pendingTick, 0);
    InterlockedExchange(&g_allowChallengeQuery, 0);
}

void SetPending(uint32_t type, uint32_t id, bool allowChallengeQuery)
{
    InterlockedExchange(&g_pendingType, static_cast<LONG>(type));
    InterlockedExchange(&g_pendingId, static_cast<LONG>(id));
    InterlockedExchange(&g_pendingTick, static_cast<LONG>(GetTickCount()));
    InterlockedExchange(&g_allowChallengeQuery, allowChallengeQuery ? 1 : 0);
    InterlockedExchange(&g_pending, 1);
    InterlockedIncrement(&g_pendingSetCount);
}

bool FindActionNode(uint32_t& id, uint32_t& type)
{
    const uint32_t count = ReadGameU32(g_mainBase + kNodeCountOffset);
    const uint32_t nodeArray = ReadGameU32(g_mainBase + kNodeArrayOffset);
    if (count == 0 || count > 256 || nodeArray == 0) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t node = ReadGameU32(nodeArray + i * sizeof(uint32_t));
        if (node == 0) {
            continue;
        }

        if (ReadGameU32(node + 8) != 1) {
            continue;
        }

        id = ReadGameU32(node);
        type = ReadGameU32(node + 4);
        return true;
    }

    return false;
}

__declspec(noinline) uint32_t __stdcall ShouldSkip()
{
    if (g_mainBase == 0 || ReadGameU32(g_mainBase + kSwitchOffset) == 0) {
        ClearPending();
        return 0;
    }

    const DWORD now = GetTickCount();
    if (g_pending != 0) {
        const DWORD pendingTick = static_cast<DWORD>(g_pendingTick);
        if (now - pendingTick >= kPendingTimeoutMs) {
            ClearPending();
        } else if (g_pendingType == 0 && g_allowChallengeQuery != 0) {
            InterlockedExchange(&g_allowChallengeQuery, 0);
            return 0;
        } else {
            InterlockedIncrement(&g_skipCount);
            return 1;
        }
    }

    if (ReadGameU32(g_mainBase + kNodeCountOffset) == 0) {
        return 0;
    }

    const DWORD refreshTick = ReadGameU32(g_mainBase + kRefreshTickOffset);
    if (now - refreshTick > kRefreshIntervalMs) {
        return 0;
    }

    uint32_t id = 0;
    uint32_t type = 0;
    if (!FindActionNode(id, type)) {
        return 0;
    }

    if (type == 1) {
        SetPending(type, id, false);
    } else if (type == 0 &&
        ReadGameU32(g_mainBase + kChallengeCountOffset) > 0 &&
        ReadGameU32(g_mainBase + kChallengeQueryFlagOffset) == 0) {
        SetPending(type, id, true);
    }

    return 0;
}

void HandleRecvPacket(uint32_t opcode)
{
    if ((opcode & 0xFFFF) == 0x2BA3) {
        ClearPending();
        InterlockedIncrement(&g_pendingClearCount);
    }
}

bool BuildCode(uintptr_t base, CodeBuffer& code)
{
    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&ShouldSkip)) &&
        AppendByte(code, 0x85) && AppendByte(code, 0xC0) &&
        AppendJeShort(code, 0x03) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0xC3) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0x55) &&
        AppendByte(code, 0x8B) && AppendByte(code, 0xEC) &&
        AppendByte(code, 0x51) &&
        AppendByte(code, 0x83) && AppendByte(code, 0x3D) &&
        AppendU32(code, static_cast<uint32_t>(base + kSwitchOffset)) &&
        AppendByte(code, 0x00) &&
        AppendRel32Instruction(code, 0xE9, base + 0x39D9B);
}

}

namespace SupremeWash
{

constexpr UINT kCheckboxId = 0x7B11;
constexpr wchar_t kConfigSection[] = L"MAIN";
constexpr wchar_t kConfigKey[] = L"bSupremeWash";
constexpr wchar_t kCheckboxText[] = L"\u81F3\u5C0A\u6D17\u934A";
constexpr wchar_t kStatusMessageName[] = L"NINESPLAY_WASH_STATUS";
constexpr wchar_t kLauncherHwndEnvironment[] = L"NINESPLAY_LAUNCHER_HWND";
constexpr uint32_t kRequestBagInfoOpcode = 0x0B8A;
constexpr uint32_t kLegacyBagUpdateOpcode = 0x0B8F;
constexpr uint32_t kWashUpdateOpcode = 0x0BAE;
constexpr uint32_t kWashStateRequestOpcode = 0x0BAD;
constexpr uint32_t kBagUpdateV2Opcode = 0x0BCB;
constexpr uint32_t kRequestConsumeOpcode = 0x0204;
constexpr uint32_t kConfirmConsumeOpcode = 0x0205;
constexpr uint32_t kConsumeCostOpcode = 0x0206;
constexpr uint16_t kSupremeWashConsumeType = 9;
constexpr uint32_t kMinimumTokens = 600;
constexpr uint32_t kCostTimeoutMs = 5000;
constexpr uint32_t kResultTimeoutMs = 15000;
constexpr uint32_t kScanIntervalMs = 60000;
constexpr uint32_t kScanAfterActionMs = 5000;
constexpr uint32_t kWashInfoFreshMs = 120000;
constexpr uint32_t kFailureCooldownMs = 30000;
constexpr uint32_t kWashInfoIntervalMs = 60000;
constexpr uint32_t kBag1FreshMs = 30000;
constexpr size_t kMaxHeroes = 40;
constexpr size_t kRequestsPerTick = kMaxHeroes + 1;
constexpr uint32_t kStatusCannotWash = 1;
constexpr uint32_t kStatusBagFull = 2;
constexpr uint32_t kStatusKnown = 4;
const uint8_t kMaxWashAttrs[] = { 0, 0, 0, 0, 1, 2, 3 };

enum PendingPhase : LONG
{
    kPendingIdle = 0,
    kPendingAwaitCost = 1,
    kPendingSendConfirm = 2,
    kPendingAwaitResult = 3,
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end &&
            bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadU8(uint8_t& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) return false;
        cursor += bytes;
        return true;
    }

    bool SkipString()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool ReadString(wchar_t* output, size_t capacity)
    {
        uint16_t length = 0;
        if (!output || capacity == 0 || !ReadU16(length) || !CanRead(length)) {
            return false;
        }
        output[0] = 0;
        if (length != 0) {
            const int written = MultiByteToWideChar(
                CP_UTF8,
                0,
                reinterpret_cast<const char*>(cursor),
                length,
                output,
                static_cast<int>(capacity - 1));
            if (written > 0) {
                output[written] = 0;
            }
        }
        cursor += length;
        return true;
    }
};

struct BagSnapshot
{
    uint32_t uuid0 = 0;
    uint32_t uuid4 = 0;
    uint32_t heroId = 0;
    uint16_t capacity = 0;
    uint32_t occupied = 0;
    uint32_t pagesSeenMask = 0;
    uint32_t maxPage = 0;
    bool active = false;
    bool complete = false;
    bool freeCandidate = false;
    bool supremeCandidate = false;
    bool allAttributes16Candidate = false;
    uint16_t supremeIndex = 0;
    uint16_t supremeTotal = 0;
    wchar_t heroName[64]{};
    wchar_t supremeName[64]{};
};

struct RosterEntry
{
    uint32_t uuid0 = 0;
    uint32_t uuid4 = 0;
    uint32_t heroId = 0;
    wchar_t heroName[64]{};
};

SRWLOCK g_snapshotLock = SRWLOCK_INIT;
BagSnapshot g_bag1{};
BagSnapshot g_heroBags[kMaxHeroes]{};
volatile LONG g_heroSlotCount = 0;
volatile LONG g_scanActive = 0;
volatile LONG g_scanResultReady = 0;
volatile LONG g_lastKnownStatusFlags = 0;
volatile LONG g_nextScanTick = 0;
volatile LONG g_washInfoValid = 0;
volatile LONG g_lastWashInfoResponseTick = 0;
volatile LONG g_freeCount = 0;
volatile LONG g_tokenCount = 0;
volatile LONG g_reservedTokens = 0;
volatile LONG g_lastWashInfoRequestTick = 0;
volatile LONG g_pendingPhase = kPendingIdle;
volatile LONG g_pendingDeadline = 0;
volatile LONG g_pendingBagId = 0;
volatile LONG g_pendingIndex = 0;
volatile LONG g_pendingHeroId = 0;
volatile LONG g_pendingTotal = 0;
volatile LONG g_pendingTokensBefore = 0;
volatile LONG g_pendingLog = 0;
volatile LONG g_cooldownUntil = 0;
wchar_t g_pendingHeroName[64]{};
wchar_t g_pendingName[64]{};
volatile LONG g_uiSwitch = 0;
volatile LONG g_uiSwitchKeyReady = 0;
volatile LONG g_uiSwitchDirty = 0;
volatile LONG g_enabled = 0;
volatile LONG g_bag1CompleteTick = 0;
HWND g_checkboxHwnd = nullptr;
void RefreshPersistentSwitch();
HWND g_launcherHwnd = nullptr;
bool g_launcherHwndResolved = false;
UINT g_statusMessage = 0;
uint32_t g_rosterHash = 0;
uint32_t g_requestCursor = 0;
bool g_bag1Requested = false;
volatile LONG g_trackingPaused = 0;

constexpr uintptr_t kMainAutomationSwitchOffset = 0x230284;

bool IsMainAutomationActive()
{
    return g_mainBase != 0 &&
        ReadGameU32(g_mainBase + kMainAutomationSwitchOffset) != 0;
}

LONG EffectiveTokenCount()
{
    const LONG reported = InterlockedCompareExchange(&g_tokenCount, 0, 0);
    const LONG reserved = InterlockedCompareExchange(&g_reservedTokens, 0, 0);
    return reported > reserved ? reported - reserved : 0;
}

bool TryReserveWashToken()
{
    const LONG reported = InterlockedCompareExchange(&g_tokenCount, 0, 0);
    for (;;) {
        const LONG current = InterlockedCompareExchange(&g_reservedTokens, 0, 0);
        if (reported - current < static_cast<LONG>(kMinimumTokens)) {
            return false;
        }
        if (InterlockedCompareExchange(&g_reservedTokens, current + 1, current) == current) {
            return true;
        }
    }
}

void ReleaseReservedWashToken(LONG count)
{
    for (;;) {
        const LONG current = InterlockedCompareExchange(&g_reservedTokens, 0, 0);
        const LONG next = current > count ? current - count : 0;
        if (InterlockedCompareExchange(&g_reservedTokens, next, current) == current) {
            return;
        }
    }
}

bool CanFinishReservedWash()
{
    const LONG reserved = InterlockedCompareExchange(&g_reservedTokens, 0, 0);
    return reserved > 0 &&
        EffectiveTokenCount() + 1 >= static_cast<LONG>(kMinimumTokens);
}

void PauseBackgroundTracking()
{
    InterlockedExchange(&g_pendingPhase, kPendingIdle);
    InterlockedExchange(&g_pendingDeadline, 0);
    InterlockedExchange(&g_scanActive, 0);
    InterlockedExchange(&g_scanResultReady, 0);
    InterlockedExchange(&g_lastKnownStatusFlags, 0);
    InterlockedExchange(&g_nextScanTick, 0);
    InterlockedExchange(&g_washInfoValid, 0);
    InterlockedExchange(&g_lastWashInfoResponseTick, 0);
    InterlockedExchange(&g_lastWashInfoRequestTick, 0);
    InterlockedExchange(&g_cooldownUntil, 0);
    InterlockedExchange(&g_bag1CompleteTick, 0);
    g_requestCursor = 0;
    g_bag1Requested = false;
    g_rosterHash = 0;
}

bool IsWashShape(uint8_t canEnhance, uint16_t rarity, uint16_t specCount)
{
    return canEnhance != 0 &&
        rarity < _countof(kMaxWashAttrs) &&
        specCount > 0 &&
        specCount <= kMaxWashAttrs[rarity];
}

bool IsFreeTotal(uint16_t total)
{
    return (total >= 1 && total <= 11) || total == 15;
}

bool IsSupremeTotal(uint16_t total)
{
    return total >= 12 && total <= 14;
}

bool ParseItems(
    PacketReader& reader,
    uint16_t expectedBagId,
    uint16_t itemCount,
    BagSnapshot& snapshot)
{
    if (itemCount > 2048) return false;
    for (uint16_t item = 0; item < itemCount; ++item) {
        uint16_t bagId = 0;
        uint16_t index = 0;
        uint16_t ignored16 = 0;
        uint16_t itemCountValue = 0;
        uint16_t rarity = 0;
        uint16_t templateBagId = 0;
        uint16_t position = 0;
        uint32_t ignored32 = 0;
        uint8_t ignored8 = 0;
        uint8_t canEnhance = 0;
        wchar_t itemName[64]{};
        if (!reader.ReadU16(bagId) ||
            !reader.ReadU16(index) ||
            !reader.ReadU16(ignored16) ||
            !reader.ReadU32(ignored32) ||
            !reader.ReadU8(ignored8) ||
            !reader.ReadU8(canEnhance) ||
            !reader.ReadU8(ignored8) ||
            !reader.Skip(8) ||
            !reader.SkipString() ||
            !reader.ReadString(itemName, _countof(itemName)) ||
            !reader.SkipString() ||
            !reader.SkipString() ||
            !reader.ReadU32(ignored32) ||
            !reader.ReadU16(itemCountValue) ||
            !reader.ReadU16(rarity) ||
            !reader.ReadU16(templateBagId)) {
            return false;
        }
        if (!reader.ReadU32(ignored32) ||
            !reader.ReadU16(position) ||
            !reader.ReadU16(ignored16) ||
            !reader.ReadU16(ignored16) ||
            !reader.ReadU16(ignored16)) {
            return false;
        }
        (void)itemCountValue;
        (void)templateBagId;

        uint16_t baseCount = 0;
        if (!reader.ReadU16(baseCount) || baseCount > 256) return false;
        for (uint16_t base = 0; base < baseCount; ++base) {
            if (!reader.Skip(2) || !reader.SkipString() || !reader.SkipString()) {
                return false;
            }
        }

        uint16_t specCount = 0;
        uint16_t total = 0;
        bool allAttributes16 = false;
        if (!reader.ReadU16(specCount) || specCount > 64) return false;
        allAttributes16 = specCount > 0;
        for (uint16_t spec = 0; spec < specCount; ++spec) {
            uint16_t level = 0;
            if (!reader.SkipString() ||
                !reader.ReadU16(level) ||
                !reader.SkipString() ||
                !reader.SkipString()) {
                return false;
            }
            total = static_cast<uint16_t>(total + level);
            if (level != 16) allAttributes16 = false;
        }
        if (!reader.SkipString()) return false;

        const bool equipped = position >= 1 && position <= 6;
        if (bagId == expectedBagId &&
            allAttributes16 &&
            (expectedBagId == 1 || equipped)) {
            snapshot.allAttributes16Candidate = true;
        }
        if (bagId != expectedBagId ||
            !IsWashShape(canEnhance, rarity, specCount)) {
            continue;
        }
        if (IsFreeTotal(total) && (expectedBagId == 1 || equipped)) {
            snapshot.freeCandidate = true;
        }
        if ((expectedBagId == 1 || equipped) &&
            IsSupremeTotal(total) &&
            !snapshot.supremeCandidate) {
            snapshot.supremeCandidate = true;
            snapshot.supremeIndex = index;
            snapshot.supremeTotal = total;
            std::wcsncpy(
                snapshot.supremeName,
                itemName,
                _countof(snapshot.supremeName) - 1);
            snapshot.supremeName[_countof(snapshot.supremeName) - 1] = 0;
        }
    }
    return true;
}

BagSnapshot* FindHeroSnapshotLocked(uint32_t uuid0, uint32_t uuid4)
{
    const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
    for (LONG index = 0; index < count && index < static_cast<LONG>(kMaxHeroes); ++index) {
        if (g_heroBags[index].active &&
            g_heroBags[index].uuid0 == uuid0 &&
            g_heroBags[index].uuid4 == uuid4) {
            return &g_heroBags[index];
        }
    }
    return nullptr;
}

void HandleBagUpdateV2(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 0x16) return;
    const uint32_t uuid0 = ReadU32Unaligned(payload);
    const uint32_t uuid4 = ReadU32Unaligned(payload + 4);
    PacketReader reader{ payload + 8, payload + payloadLength };
    uint16_t bagId = 0;
    uint16_t capacity = 0;
    uint32_t page = 0;
    uint32_t maxPage = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadU16(bagId) ||
        !reader.ReadU16(capacity) ||
        !reader.ReadU32(page) ||
        !reader.ReadU32(maxPage) ||
        !reader.ReadU16(itemCount) ||
        page == 0 ||
        maxPage == 0 ||
        maxPage > 32 ||
        page > maxPage) {
        return;
    }

    AcquireSRWLockExclusive(&g_snapshotLock);
    BagSnapshot* snapshot = nullptr;
    if (bagId == 1) {
        snapshot = &g_bag1;
    } else if (bagId == 2) {
        snapshot = FindHeroSnapshotLocked(uuid0, uuid4);
    }
    if (!snapshot) {
        ReleaseSRWLockExclusive(&g_snapshotLock);
        return;
    }

    if (page == 1) {
        const bool active = snapshot->active;
        const uint32_t heroId = snapshot->heroId;
        wchar_t heroName[64]{};
        std::wcsncpy(heroName, snapshot->heroName, _countof(heroName) - 1);
        std::memset(snapshot, 0, sizeof(*snapshot));
        snapshot->active = active || snapshot == &g_bag1;
        snapshot->uuid0 = uuid0;
        snapshot->uuid4 = uuid4;
        snapshot->heroId = heroId;
        std::wcsncpy(snapshot->heroName, heroName, _countof(snapshot->heroName) - 1);
        snapshot->maxPage = maxPage;
    }
    snapshot->capacity = capacity;
    snapshot->maxPage = maxPage;
    const uint32_t pageBit = 1u << (page - 1);
    if ((snapshot->pagesSeenMask & pageBit) == 0) {
        snapshot->pagesSeenMask |= pageBit;
        snapshot->occupied += itemCount;
        ParseItems(reader, bagId, itemCount, *snapshot);
    }
    uint32_t seen = 0;
    for (uint32_t bit = 0; bit < maxPage; ++bit) {
        if ((snapshot->pagesSeenMask & (1u << bit)) != 0) ++seen;
    }
    snapshot->complete = seen == maxPage;
    if (snapshot == &g_bag1) {
        InterlockedExchange(
            &g_bag1CompleteTick,
            snapshot->complete
                ? static_cast<LONG>(GetGameTick())
                : 0);
    }
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

void HandleLegacyBagUpdate(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 14) return;
    const uint32_t uuid0 = ReadU32Unaligned(payload);
    const uint32_t uuid4 = ReadU32Unaligned(payload + 4);
    PacketReader reader{ payload + 8, payload + payloadLength };
    uint16_t bagId = 0;
    uint16_t capacity = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadU16(bagId) ||
        !reader.ReadU16(capacity) ||
        !reader.ReadU16(itemCount)) {
        return;
    }

    AcquireSRWLockExclusive(&g_snapshotLock);
    BagSnapshot* snapshot = bagId == 1
        ? &g_bag1
        : (bagId == 2 ? FindHeroSnapshotLocked(uuid0, uuid4) : nullptr);
    if (snapshot) {
        const bool active = snapshot->active;
        const uint32_t heroId = snapshot->heroId;
        wchar_t heroName[64]{};
        std::wcsncpy(heroName, snapshot->heroName, _countof(heroName) - 1);
        std::memset(snapshot, 0, sizeof(*snapshot));
        snapshot->active = active || snapshot == &g_bag1;
        snapshot->uuid0 = uuid0;
        snapshot->uuid4 = uuid4;
        snapshot->heroId = heroId;
        std::wcsncpy(snapshot->heroName, heroName, _countof(snapshot->heroName) - 1);
        snapshot->capacity = capacity;
        snapshot->occupied = itemCount;
        snapshot->maxPage = 1;
        snapshot->pagesSeenMask = 1;
        snapshot->complete = ParseItems(reader, bagId, itemCount, *snapshot);
        if (snapshot == &g_bag1) {
            InterlockedExchange(
                &g_bag1CompleteTick,
                snapshot->complete
                    ? static_cast<LONG>(GetGameTick())
                    : 0);
        }
    }
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

bool ParseTokenCount(const char* json, size_t length, uint32_t& count)
{
    static const char key[] = "\"goldWashItemNum\"";
    const size_t keyLength = sizeof(key) - 1;
    if (!json || length < keyLength) return false;
    for (size_t position = 0; position + keyLength <= length; ++position) {
        if (std::memcmp(json + position, key, keyLength) != 0) continue;
        size_t cursor = position + keyLength;
        while (cursor < length && (json[cursor] == ' ' || json[cursor] == '\t')) ++cursor;
        if (cursor >= length || json[cursor] != ':') return false;
        ++cursor;
        while (cursor < length && (json[cursor] == ' ' || json[cursor] == '\t')) ++cursor;
        uint64_t value = 0;
        bool digit = false;
        while (cursor < length && json[cursor] >= '0' && json[cursor] <= '9') {
            digit = true;
            value = value * 10 + static_cast<unsigned>(json[cursor] - '0');
            if (value > 0xFFFFFFFFull) return false;
            ++cursor;
        }
        if (!digit) return false;
        count = static_cast<uint32_t>(value);
        return true;
    }
    return false;
}

void HandleWashUpdate(const BYTE* payload, uint32_t payloadLength)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t freeCount = 0;
    uint16_t totalFree = 0;
    uint32_t timeFree = 0;
    uint32_t goldNum = 0;
    uint16_t jsonLength = 0;
    if (!payload ||
        !reader.ReadU16(freeCount) ||
        !reader.ReadU16(totalFree) ||
        !reader.ReadU32(timeFree) ||
        !reader.ReadU32(goldNum) ||
        !reader.ReadU16(jsonLength) ||
        !reader.CanRead(jsonLength)) {
        return;
    }
    (void)totalFree;
    (void)timeFree;
    (void)goldNum;
    uint32_t tokenCount = 0;
    if (!ParseTokenCount(
            reinterpret_cast<const char*>(reader.cursor),
            jsonLength,
            tokenCount)) {
        return;
    }

    const LONG previousTokenCount = InterlockedCompareExchange(&g_tokenCount, 0, 0);
    if (tokenCount < static_cast<uint32_t>(previousTokenCount)) {
        ReleaseReservedWashToken(previousTokenCount - static_cast<LONG>(tokenCount));
    }
    InterlockedExchange(
        &g_tokenCount,
        static_cast<LONG>(tokenCount));
    InterlockedExchange(&g_freeCount, static_cast<LONG>(freeCount));
    InterlockedExchange(&g_washInfoValid, 1);
    InterlockedExchange(&g_lastWashInfoResponseTick, static_cast<LONG>(GetTickCount()));

    const LONG phase = InterlockedCompareExchange(&g_pendingPhase, 0, 0);
    const DWORD now = GetTickCount();
    if (phase == kPendingAwaitCost) {
        const LONG before = InterlockedCompareExchange(&g_pendingTokensBefore, 0, 0);
        if (tokenCount < static_cast<uint32_t>(before)) {
            if (InterlockedCompareExchange(&g_pendingPhase, kPendingIdle, kPendingAwaitCost) ==
                kPendingAwaitCost) {
                // With the fourth consume parameter fixed to zero, the authoritative
                // 0BAE decrease is the server's completion signal for the 516 request.
                InterlockedExchange(&g_pendingLog, 1);
                InterlockedExchange(&g_cooldownUntil, 0);
                InterlockedExchange(&g_lastKnownStatusFlags, 0);
                InterlockedExchange(&g_scanActive, 0);
                InterlockedExchange(&g_scanResultReady, 0);
                InterlockedExchange(
                    &g_nextScanTick,
                    static_cast<LONG>(now + kScanAfterActionMs));
            }
        } else if (tokenCount < kMinimumTokens) {
            InterlockedExchange(&g_pendingPhase, kPendingIdle);
            InterlockedExchange(&g_scanResultReady, 0);
            InterlockedExchange(
                &g_cooldownUntil,
                static_cast<LONG>(now + kFailureCooldownMs));
        }
    } else if (phase == kPendingAwaitResult) {
        const LONG before = InterlockedCompareExchange(&g_pendingTokensBefore, 0, 0);
        if (InterlockedCompareExchange(&g_pendingPhase, kPendingIdle, kPendingAwaitResult) ==
            kPendingAwaitResult) {
            if (tokenCount < static_cast<uint32_t>(before)) {
                InterlockedExchange(&g_pendingLog, 1);
                InterlockedExchange(&g_cooldownUntil, 0);
                InterlockedExchange(&g_lastKnownStatusFlags, 0);
            } else {
                InterlockedExchange(
                    &g_cooldownUntil,
                    static_cast<LONG>(now + kFailureCooldownMs));
            }
            InterlockedExchange(&g_scanActive, 0);
            InterlockedExchange(&g_scanResultReady, 0);
            InterlockedExchange(
                &g_nextScanTick,
                static_cast<LONG>(now + kScanAfterActionMs));
        }
    }
}

void HandleConsumeCost(const BYTE* payload, uint32_t payloadLength)
{
    if (InterlockedCompareExchange(&g_pendingPhase, 0, 0) != kPendingAwaitCost) {
        return;
    }
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t consumeType = 0;
    uint16_t parameterCount = 0;
    uint32_t bagId = 0;
    uint32_t index = 0;
    uint32_t heroId = 0;
    uint32_t useGold = 0;
    uint32_t cost = 0;
    if (!payload ||
        !reader.ReadU32(consumeType) ||
        !reader.ReadU16(parameterCount) ||
        parameterCount != 4 ||
        !reader.ReadU32(bagId) ||
        !reader.ReadU32(index) ||
        !reader.ReadU32(heroId) ||
        !reader.ReadU32(useGold) ||
        !reader.ReadU32(cost) ||
        !reader.SkipString()) {
        return;
    }
    if (consumeType != kSupremeWashConsumeType ||
        useGold != 0 ||
        static_cast<LONG>(bagId) != InterlockedCompareExchange(&g_pendingBagId, 0, 0) ||
        static_cast<LONG>(index) != InterlockedCompareExchange(&g_pendingIndex, 0, 0) ||
        static_cast<LONG>(heroId) != InterlockedCompareExchange(&g_pendingHeroId, 0, 0)) {
        return;
    }
    if (cost == 0 && CanFinishReservedWash()) {
        InterlockedExchange(&g_pendingPhase, kPendingSendConfirm);
    } else {
        InterlockedExchange(&g_pendingPhase, kPendingIdle);
        InterlockedExchange(&g_scanResultReady, 0);
        ReleaseReservedWashToken(1);
        InterlockedExchange(
            &g_cooldownUntil,
            static_cast<LONG>(GetTickCount() + kFailureCooldownMs));
        InterlockedExchange(&g_lastWashInfoRequestTick, 0);
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!IsMainAutomationActive()) {
        if (InterlockedCompareExchange(&g_trackingPaused, 1, 0) == 0) {
            PauseBackgroundTracking();
        }
        return;
    }
    if (InterlockedCompareExchange(&g_trackingPaused, 0, 0) != 0) {
        return;
    }
    switch (opcode & 0xFFFF) {
        case kBagUpdateV2Opcode:
            HandleBagUpdateV2(payload, payloadLength);
            break;
        case kLegacyBagUpdateOpcode:
            HandleLegacyBagUpdate(payload, payloadLength);
            break;
        case kWashUpdateOpcode:
            HandleWashUpdate(payload, payloadLength);
            break;
        case kConsumeCostOpcode:
            HandleConsumeCost(payload, payloadLength);
            break;
        default:
            break;
    }
}

void SendPacketWithEcx(
    uint32_t ecxValue,
    uint32_t opcode,
    const void* payload,
    uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push opcode
        call sendAddress
    }
}

void RequestWashInfo()
{
    InterlockedExchange(&g_lastWashInfoRequestTick, static_cast<LONG>(GetTickCount()));
    SendPacketWithEcx(0, kWashStateRequestOpcode, nullptr, 0);
}

void SendBagRequest(const RosterEntry& hero, bool storage)
{
    BYTE payload[10]{};
    payload[1] = storage ? 1 : 2;
    std::memcpy(payload + 2, &hero.uuid0, 4);
    std::memcpy(payload + 6, &hero.uuid4, 4);
    SendPacketWithEcx(hero.uuid0, kRequestBagInfoOpcode, payload, sizeof(payload));
}

void SendConsume(uint32_t opcode, uint32_t bagId, uint32_t index, uint32_t heroId)
{
    BYTE payload[22]{};
    payload[0] = 0;
    payload[1] = 0;
    payload[2] = 0;
    payload[3] = kSupremeWashConsumeType;
    payload[4] = 0;
    payload[5] = 4;
    const uint32_t values[] = { bagId, index, heroId, 0 };
    for (uint32_t valueIndex = 0; valueIndex < 4; ++valueIndex) {
        const uint32_t value = values[valueIndex];
        const uint32_t offset = 6 + valueIndex * 4;
        payload[offset] = static_cast<BYTE>((value >> 24) & 0xFF);
        payload[offset + 1] = static_cast<BYTE>((value >> 16) & 0xFF);
        payload[offset + 2] = static_cast<BYTE>((value >> 8) & 0xFF);
        payload[offset + 3] = static_cast<BYTE>(value & 0xFF);
    }
    SendPacketWithEcx(0, opcode, payload, sizeof(payload));
}

bool CopyRoster(RosterEntry* output, size_t capacity, size_t& count, uint32_t& hash)
{
    count = 0;
    hash = 2166136261u;
    if (!output || capacity == 0) return false;
    AcquireSRWLockShared(&AutoExpBook::g_rosterLock);
    const LONG deployed = static_cast<LONG>(AutoExpBook::g_deployedCount);
    const LONG waiting = static_cast<LONG>(AutoExpBook::g_waitingCount);
    for (LONG group = 0; group < 2; ++group) {
        const LONG available = group == 0 ? deployed : waiting;
        const AutoExpBook::HeroRecord* source =
            group == 0 ? AutoExpBook::g_deployedHeroes : AutoExpBook::g_waitingHeroes;
        const LONG limit = group == 0 ? 8 : 32;
        for (LONG index = 0; index < available && index < limit; ++index) {
            const AutoExpBook::HeroRecord& hero = source[index];
            if (hero.heroId == 0 || (hero.uuid0 == 0 && hero.uuid4 == 0) ||
                count >= capacity) {
                continue;
            }
            bool duplicate = false;
            for (size_t existing = 0; existing < count; ++existing) {
                if (output[existing].uuid0 == hero.uuid0 &&
                    output[existing].uuid4 == hero.uuid4) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) continue;
            output[count].uuid0 = hero.uuid0;
            output[count].uuid4 = hero.uuid4;
            output[count].heroId = hero.heroId;
            std::wcsncpy(output[count].heroName, hero.name, _countof(output[count].heroName) - 1);
            output[count].heroName[_countof(output[count].heroName) - 1] = 0;
            hash ^= hero.uuid0;
            hash *= 16777619u;
            hash ^= hero.uuid4;
            hash *= 16777619u;
            hash ^= hero.heroId;
            hash *= 16777619u;
            ++count;
        }
    }
    ReleaseSRWLockShared(&AutoExpBook::g_rosterLock);
    return count != 0;
}

void StartScan(const RosterEntry* roster, size_t count)
{
    InterlockedExchange(&g_bag1CompleteTick, 0);
    AcquireSRWLockExclusive(&g_snapshotLock);
    std::memset(&g_bag1, 0, sizeof(g_bag1));
    g_bag1.active = true;
    if (count != 0) {
        g_bag1.heroId = roster[0].heroId;
        std::wcsncpy(g_bag1.heroName, roster[0].heroName, _countof(g_bag1.heroName) - 1);
    }
    std::memset(g_heroBags, 0, sizeof(g_heroBags));
    const size_t stored = count < kMaxHeroes ? count : kMaxHeroes;
    for (size_t index = 0; index < stored; ++index) {
        g_heroBags[index].active = true;
        g_heroBags[index].uuid0 = roster[index].uuid0;
        g_heroBags[index].uuid4 = roster[index].uuid4;
        g_heroBags[index].heroId = roster[index].heroId;
        std::wcsncpy(
            g_heroBags[index].heroName,
            roster[index].heroName,
            _countof(g_heroBags[index].heroName) - 1);
        g_heroBags[index].heroName[_countof(g_heroBags[index].heroName) - 1] = 0;
    }
    InterlockedExchange(&g_heroSlotCount, static_cast<LONG>(stored));
    ReleaseSRWLockExclusive(&g_snapshotLock);
    g_requestCursor = 0;
    g_bag1Requested = false;
    InterlockedExchange(&g_scanResultReady, 0);
    InterlockedExchange(&g_scanActive, 1);
}

bool SnapshotHasFreeLocked()
{
    if (g_bag1.complete && g_bag1.freeCandidate) return true;
    const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
    for (LONG index = 0; index < count; ++index) {
        if (g_heroBags[index].complete && g_heroBags[index].freeCandidate) return true;
    }
    return false;
}

bool SnapshotHasSupremeLocked()
{
    if (g_bag1.complete && g_bag1.supremeCandidate) return true;
    const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
    for (LONG index = 0; index < count; ++index) {
        if (g_heroBags[index].complete && g_heroBags[index].supremeCandidate) return true;
    }
    return false;
}

bool SnapshotHasAllAttributes16Locked()
{
    if (g_bag1.complete && g_bag1.allAttributes16Candidate) return true;
    const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
    for (LONG index = 0; index < count; ++index) {
        if (g_heroBags[index].complete &&
            g_heroBags[index].allAttributes16Candidate) {
            return true;
        }
    }
    return false;
}

bool SnapshotCompleteLocked()
{
    if (!g_bag1.complete) return false;
    const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
    for (LONG index = 0; index < count; ++index) {
        if (!g_heroBags[index].complete) return false;
    }
    return true;
}

bool TakeSupremeCandidate(
    uint32_t& bagId,
    uint32_t& index,
    uint32_t& heroId,
    uint16_t& total,
    wchar_t* itemOutput,
    size_t itemOutputCapacity,
    wchar_t* heroOutput,
    size_t heroOutputCapacity)
{
    AcquireSRWLockShared(&g_snapshotLock);
    const BagSnapshot* candidate = nullptr;
    uint32_t candidateBagId = 0;
    if (g_bag1.complete && g_bag1.supremeCandidate) {
        candidate = &g_bag1;
        candidateBagId = 1;
    } else {
        const LONG count = InterlockedCompareExchange(&g_heroSlotCount, 0, 0);
        for (LONG slot = 0; slot < count; ++slot) {
            if (g_heroBags[slot].complete && g_heroBags[slot].supremeCandidate) {
                candidate = &g_heroBags[slot];
                candidateBagId = 2;
                break;
            }
        }
    }
    bool taken = false;
    if (candidate && candidate->heroId != 0) {
        bagId = candidateBagId;
        index = candidate->supremeIndex;
        heroId = candidate->heroId;
        total = candidate->supremeTotal;
        if (itemOutput && itemOutputCapacity != 0) {
            std::wcsncpy(itemOutput, candidate->supremeName, itemOutputCapacity - 1);
            itemOutput[itemOutputCapacity - 1] = 0;
        }
        if (heroOutput && heroOutputCapacity != 0) {
            std::wcsncpy(heroOutput, candidate->heroName, heroOutputCapacity - 1);
            heroOutput[heroOutputCapacity - 1] = 0;
        }
        taken = true;
    }
    ReleaseSRWLockShared(&g_snapshotLock);
    return taken;
}

void ResolveLauncherHwnd()
{
    if (g_launcherHwndResolved) return;
    g_launcherHwndResolved = true;
    wchar_t value[32]{};
    if (GetEnvironmentVariableW(
            kLauncherHwndEnvironment,
            value,
            _countof(value)) == 0 ||
        value[0] == 0) {
        return;
    }
    uintptr_t parsed = 0;
    for (const wchar_t* cursor = value; *cursor; ++cursor) {
        if (*cursor < L'0' || *cursor > L'9') return;
        parsed = parsed * 10 + static_cast<unsigned>(*cursor - L'0');
        if (parsed > 0xFFFFFFFFull) return;
    }
    if (parsed != 0) g_launcherHwnd = reinterpret_cast<HWND>(parsed);
    g_statusMessage = RegisterWindowMessageW(kStatusMessageName);
}

void ReportStatus(uint32_t flags)
{
    if (!g_launcherHwnd || !IsWindow(g_launcherHwnd)) return;
    if (g_statusMessage == 0) g_statusMessage = RegisterWindowMessageW(kStatusMessageName);
    if (g_statusMessage != 0) {
        PostMessageW(
            g_launcherHwnd,
            g_statusMessage,
            static_cast<WPARAM>(GetCurrentProcessId()),
            static_cast<LPARAM>(flags));
    }
}

uint32_t CurrentStatusFlags()
{
    if (!g_mainBase ||
        InterlockedCompareExchange(&g_pendingPhase, 0, 0) != kPendingIdle ||
        InterlockedCompareExchange(&g_scanResultReady, 0, 0) == 0) {
        return 0;
    }
    AcquireSRWLockShared(&g_snapshotLock);
    const bool complete = SnapshotCompleteLocked();
    const bool freeCandidate = SnapshotHasFreeLocked();
    const bool supremeCandidate = SnapshotHasSupremeLocked();
    const bool allAttributes16 = SnapshotHasAllAttributes16Locked();
    const bool bagFull = g_bag1.complete &&
        g_bag1.capacity != 0 &&
        g_bag1.occupied >= g_bag1.capacity;
    ReleaseSRWLockShared(&g_snapshotLock);
    if (!complete) return 0;

    const bool hasWashableEquipment = freeCandidate || supremeCandidate;
    uint32_t flags = kStatusKnown;
    if (bagFull) flags |= kStatusBagFull;
    if (!hasWashableEquipment && allAttributes16) {
        flags |= kStatusCannotWash;
    }
    return flags;
}

bool IsMainBagSafeToOpen()
{
    if (!IsMainAutomationActive()) {
        return false;
    }
    const DWORD completed = static_cast<DWORD>(
        InterlockedCompareExchange(&g_bag1CompleteTick, 0, 0));
    if (completed == 0 || GetGameTick() - completed > kBag1FreshMs) {
        return false;
    }

    AcquireSRWLockShared(&g_snapshotLock);
    const bool knownAndNotFull =
        g_bag1.active &&
        g_bag1.complete &&
        g_bag1.capacity != 0 &&
        g_bag1.occupied < g_bag1.capacity;
    ReleaseSRWLockShared(&g_snapshotLock);
    return knownAndNotFull;
}

void InvalidateMainBagAfterOpen()
{
    AcquireSRWLockExclusive(&g_snapshotLock);
    g_bag1.complete = false;
    ReleaseSRWLockExclusive(&g_snapshotLock);
    InterlockedExchange(&g_bag1CompleteTick, 0);
    InterlockedExchange(&g_nextScanTick, 0);
    InterlockedExchange(&g_scanResultReady, 0);
    InterlockedExchange(&g_scanActive, 0);
    g_requestCursor = 0;
    g_bag1Requested = false;
}

void DrainPendingLog()
{
    if (InterlockedExchange(&g_pendingLog, 0) == 0) return;
    wchar_t name[64]{};
    wchar_t heroName[64]{};
    AcquireSRWLockShared(&g_snapshotLock);
    std::wcsncpy(name, g_pendingName, _countof(name) - 1);
    std::wcsncpy(heroName, g_pendingHeroName, _countof(heroName) - 1);
    ReleaseSRWLockShared(&g_snapshotLock);
    const DWORD bagId = static_cast<DWORD>(
        InterlockedCompareExchange(&g_pendingBagId, 0, 0));
    const DWORD total = static_cast<DWORD>(
        InterlockedCompareExchange(&g_pendingTotal, 0, 0));
    const DWORD tokens = static_cast<DWORD>(
        EffectiveTokenCount());
    if (bagId == 1) {
        GameLog::Write(
            L"\u81F3\u5C0A\u6D17\u934A\uFF1A\u4E3B\u80CC\u5305 %s  \u8A5E\u689D\u7E3D\u548C=%u  \u81F3\u5C0A\u6D17\u934A\u4EE4\u5269\u9918=%u",
            name,
            total,
            tokens);
    } else {
        GameLog::Write(
            L"\u81F3\u5C0A\u6D17\u934A\uFF1A%s(%u) %s  \u8A5E\u689D\u7E3D\u548C=%u  \u81F3\u5C0A\u6D17\u934A\u4EE4\u5269\u9918=%u",
            heroName,
            static_cast<DWORD>(InterlockedCompareExchange(&g_pendingHeroId, 0, 0)),
            name,
            total,
            tokens);
    }
}

void Tick()
{
    RefreshPersistentSwitch();
    ResolveLauncherHwnd();
    DrainPendingLog();
    if (!g_mainBase) return;
    if (!IsMainAutomationActive()) {
        if (InterlockedCompareExchange(&g_trackingPaused, 1, 0) == 0) {
            PauseBackgroundTracking();
        }
        ReportStatus(0);
        return;
    }
    InterlockedExchange(&g_trackingPaused, 0);
    const DWORD now = GetTickCount();

    const LONG phase = InterlockedCompareExchange(&g_pendingPhase, 0, 0);
    const DWORD deadline = static_cast<DWORD>(InterlockedCompareExchange(&g_pendingDeadline, 0, 0));
    if ((phase == kPendingAwaitCost || phase == kPendingAwaitResult) &&
        static_cast<LONG>(now - deadline) >= 0) {
        InterlockedExchange(&g_pendingPhase, kPendingIdle);
        InterlockedExchange(&g_scanResultReady, 0);
        InterlockedExchange(&g_lastKnownStatusFlags, 0);
        InterlockedExchange(&g_cooldownUntil, static_cast<LONG>(now + kFailureCooldownMs));
        InterlockedExchange(&g_scanActive, 0);
        InterlockedExchange(&g_nextScanTick, static_cast<LONG>(now + kScanAfterActionMs));
    }
    if (InterlockedCompareExchange(&g_pendingPhase, 0, 0) == kPendingSendConfirm) {
        if (!CanFinishReservedWash()) {
            InterlockedExchange(&g_pendingPhase, kPendingIdle);
            InterlockedExchange(&g_scanResultReady, 0);
            InterlockedExchange(&g_lastKnownStatusFlags, 0);
            InterlockedExchange(&g_cooldownUntil, static_cast<LONG>(now + kFailureCooldownMs));
            InterlockedExchange(&g_scanActive, 0);
            InterlockedExchange(&g_nextScanTick, static_cast<LONG>(now + kScanAfterActionMs));
            ReleaseReservedWashToken(1);
            ReportStatus(0);
            return;
        }
        InterlockedExchange(&g_pendingPhase, kPendingAwaitResult);
        InterlockedExchange(&g_pendingDeadline, static_cast<LONG>(now + kResultTimeoutMs));
        SendConsume(
            kConfirmConsumeOpcode,
            static_cast<uint32_t>(InterlockedCompareExchange(&g_pendingBagId, 0, 0)),
            static_cast<uint32_t>(InterlockedCompareExchange(&g_pendingIndex, 0, 0)),
            static_cast<uint32_t>(InterlockedCompareExchange(&g_pendingHeroId, 0, 0)));
        RequestWashInfo();
    }

    const DWORD lastInfo = static_cast<DWORD>(
        InterlockedCompareExchange(&g_lastWashInfoRequestTick, 0, 0));
    if (lastInfo == 0 || now - lastInfo >= kWashInfoIntervalMs) {
        RequestWashInfo();
    }

    RosterEntry roster[kMaxHeroes]{};
    size_t rosterCount = 0;
    uint32_t rosterHash = 0;
    if (CopyRoster(roster, kMaxHeroes, rosterCount, rosterHash)) {
        if (g_rosterHash != 0 && g_rosterHash != rosterHash) {
            InterlockedExchange(&g_scanActive, 0);
            InterlockedExchange(&g_scanResultReady, 0);
            InterlockedExchange(&g_lastKnownStatusFlags, 0);
            InterlockedExchange(&g_nextScanTick, static_cast<LONG>(now));
            if (InterlockedCompareExchange(&g_pendingPhase, 0, 0) == kPendingAwaitCost) {
                InterlockedExchange(&g_pendingPhase, kPendingIdle);
            }
        }
        g_rosterHash = rosterHash;
    }

    if (InterlockedCompareExchange(&g_scanActive, 0, 0) == 0) {
        const DWORD nextScan = static_cast<DWORD>(InterlockedCompareExchange(&g_nextScanTick, 0, 0));
        if (rosterCount != 0 && (nextScan == 0 || static_cast<LONG>(now - nextScan) >= 0)) {
            StartScan(roster, rosterCount);
        }
    }
    if (InterlockedCompareExchange(&g_scanActive, 0, 0) != 0) {
        size_t requests = 0;
        if (!g_bag1Requested && rosterCount != 0) {
            SendBagRequest(roster[0], true);
            g_bag1Requested = true;
            ++requests;
        }
        while (requests < kRequestsPerTick && g_requestCursor < rosterCount) {
            SendBagRequest(roster[g_requestCursor], false);
            ++g_requestCursor;
            ++requests;
        }
    }

    if (InterlockedCompareExchange(&g_pendingPhase, 0, 0) == kPendingIdle &&
        InterlockedCompareExchange(&g_enabled, 0, 0) != 0 &&
        EffectiveTokenCount() >= static_cast<LONG>(kMinimumTokens) &&
        static_cast<LONG>(now - static_cast<DWORD>(InterlockedCompareExchange(&g_cooldownUntil, 0, 0))) >= 0) {
        uint32_t bagId = 0;
        uint32_t index = 0;
        uint32_t heroId = 0;
        uint16_t total = 0;
        wchar_t name[64]{};
        wchar_t heroName[64]{};
        if (TakeSupremeCandidate(
                bagId,
                index,
                heroId,
                total,
                name,
                _countof(name),
                heroName,
                _countof(heroName)) &&
            TryReserveWashToken()) {
            AcquireSRWLockExclusive(&g_snapshotLock);
            std::wcsncpy(g_pendingName, name, _countof(g_pendingName) - 1);
            g_pendingName[_countof(g_pendingName) - 1] = 0;
            std::wcsncpy(g_pendingHeroName, heroName, _countof(g_pendingHeroName) - 1);
            g_pendingHeroName[_countof(g_pendingHeroName) - 1] = 0;
            ReleaseSRWLockExclusive(&g_snapshotLock);
            InterlockedExchange(&g_pendingBagId, static_cast<LONG>(bagId));
            InterlockedExchange(&g_pendingIndex, static_cast<LONG>(index));
            InterlockedExchange(&g_pendingHeroId, static_cast<LONG>(heroId));
            InterlockedExchange(&g_pendingTotal, static_cast<LONG>(total));
            InterlockedExchange(
                &g_pendingTokensBefore,
                InterlockedCompareExchange(&g_tokenCount, 0, 0));
            InterlockedExchange(&g_pendingDeadline, static_cast<LONG>(now + kCostTimeoutMs));
            InterlockedExchange(&g_pendingPhase, kPendingAwaitCost);
            SendConsume(kRequestConsumeOpcode, bagId, index, heroId);
        }
    }

    if (InterlockedCompareExchange(&g_pendingPhase, 0, 0) == kPendingIdle &&
        InterlockedCompareExchange(&g_scanActive, 0, 0) != 0) {
        bool scanComplete = false;
        AcquireSRWLockShared(&g_snapshotLock);
        scanComplete = SnapshotCompleteLocked();
        ReleaseSRWLockShared(&g_snapshotLock);
        if (scanComplete) {
            InterlockedExchange(&g_scanResultReady, 1);
            InterlockedExchange(&g_scanActive, 0);
            InterlockedExchange(&g_nextScanTick, static_cast<LONG>(now + kScanIntervalMs));
        }
    }
    uint32_t status = CurrentStatusFlags();
    if ((status & kStatusKnown) != 0) {
        InterlockedExchange(&g_lastKnownStatusFlags, static_cast<LONG>(status));
    } else if (status == 0 &&
        InterlockedCompareExchange(&g_pendingPhase, 0, 0) == kPendingIdle &&
        InterlockedCompareExchange(&g_scanActive, 0, 0) != 0) {
        // A periodic refresh replaces the snapshots but does not make the
        // previously observed state unknown. Keep it until the new pages arrive.
        status = static_cast<uint32_t>(
            InterlockedCompareExchange(&g_lastKnownStatusFlags, 0, 0));
    }
    ReportStatus(status);
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(
                kConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_uiSwitchKeyReady, 1);
    InterlockedExchange(&g_uiSwitchDirty, 0);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_uiSwitch, 0);
            InterlockedExchange(&g_enabled, 0);
            return PersistSwitch(0);
        }
        const LONG enabled = GetPrivateProfileIntW(
            kConfigSection,
            kConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_uiSwitch, enabled);
        InterlockedExchange(&g_enabled, enabled);
        InterlockedExchange(&g_uiSwitchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RefreshPersistentSwitch()
{
    if (InterlockedCompareExchange(&g_uiSwitchKeyReady, 0, 0) != 0) return;
    const bool ready = InterlockedCompareExchange(&g_uiSwitchDirty, 0, 0) != 0
        ? PersistSwitch(g_uiSwitch)
        : LoadSwitch();
    if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        SendMessageW(
            g_checkboxHwnd,
            BM_SETCHECK,
            g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
    }
}

void SyncUiSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) return;
    const LONG value =
        SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_uiSwitch, value);
    InterlockedExchange(&g_enabled, value);
    InterlockedExchange(&g_uiSwitchDirty, 1);
    PersistSwitch(value);
}

bool HandleUiCommand(WPARAM wParam)
{
    if (LOWORD(wParam) != kCheckboxId) return false;
    SyncUiSwitch();
    return true;
}

void EnsureCheckbox(HWND parent, int x, int y, int width, int height)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) return;
    g_checkboxHwnd = CreateWindowExW(
        0,
        L"Button",
        kCheckboxText,
        0x50018003,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
        nullptr,
        nullptr);
}

void SetCheckboxFont(HFONT font)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd) && font) {
        SendMessageW(
            g_checkboxHwnd,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(font),
            TRUE);
    }
}

void ShowCheckbox()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) return;
    SendMessageW(
        g_checkboxHwnd,
        BM_SETCHECK,
        g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
        0);
    ShowWindow(g_checkboxHwnd, SW_SHOW);
}

void DestroyCheckbox()
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        DestroyWindow(g_checkboxHwnd);
    }
    g_checkboxHwnd = nullptr;
}

}

namespace AlBattle
{

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadU16(uint32_t& value)
    {
        if (!CanRead(2)) {
            InterlockedExchange(&g_parseError, 1);
            value = 0;
            cursor = end;
            return false;
        }

        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) {
            InterlockedExchange(&g_parseError, 1);
            value = 0;
            cursor = end;
            return false;
        }

        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) {
            InterlockedExchange(&g_parseError, 1);
            cursor = end;
            return false;
        }

        cursor += bytes;
        return true;
    }

    bool SkipString()
    {
        uint32_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

void StoreHero(uint32_t uuid0, uint32_t uuid4)
{
    LONG index = g_heroCount;
    if (index < 0 || index >= static_cast<LONG>(kMaxHeroes)) {
        return;
    }

    HeroEntry& hero = g_heroTable[index];
    hero.uuid0 = uuid0;
    hero.uuid4 = uuid4;
    hero.ready = 1;
    hero.tick = GetTickCount();
    InterlockedExchange(&g_heroCount, index + 1);
}

size_t CopyReadyHeroUuids(BYTE* output, size_t capacity)
{
    if (!output || capacity == 0) {
        return 0;
    }
    size_t written = 0;
    __try {
        const uintptr_t list = static_cast<uintptr_t>(
            ReadGameU32(g_mainBase + 0x230644));
        const uint32_t rawCount = ReadGameU32(g_mainBase + 0x230648);
        const size_t count = rawCount < capacity ? rawCount : capacity;
        if (list != 0 && count <= 32) {
            for (size_t index = 0; index < count; ++index) {
                const uintptr_t entry = static_cast<uintptr_t>(
                    ReadGameU32(list + index * sizeof(uint32_t)));
                if (entry == 0) {
                    continue;
                }
                std::memcpy(output + written * 8,
                    reinterpret_cast<const void*>(entry), 8);
                ++written;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        written = 0;
    }
    if (written != 0) {
        return written;
    }

    const LONG available = g_heroCount;
    const size_t availableCount = available > 0 ? static_cast<size_t>(available) : 0;
    const size_t count = availableCount < capacity ? availableCount : capacity;
    for (size_t index = 0; index < count; ++index) {
        const HeroEntry& hero = g_heroTable[index];
        if (hero.ready == 0) {
            continue;
        }
        std::memcpy(output + written * 8, &hero.uuid0, 4);
        std::memcpy(output + written * 8 + 4, &hero.uuid4, 4);
        ++written;
    }
    return written;
}

bool ParseOneHero(Reader& reader, uint32_t index)
{
    if (!reader.CanRead(8)) {
        InterlockedExchange(&g_parseError, 1);
        return false;
    }

    const uint32_t uuid0 = ReadU32Unaligned(reader.cursor);
    const uint32_t uuid4 = ReadU32Unaligned(reader.cursor + 4);
    reader.cursor += 8;

    if (!reader.SkipString() || !reader.SkipString() || !reader.Skip(0x1A) || !reader.CanRead(4)) {
        return false;
    }

    const BYTE state = *reader.cursor++;
    uint32_t roleType = 0;
    if (!reader.ReadU16(roleType) || !reader.Skip(1)) {
        return false;
    }

    if (index < 5 && state == 1 && roleType != 4) {
        StoreHero(uuid0, uuid4);
    }

    if (!reader.SkipString() || !reader.Skip(4)) {
        return false;
    }

    uint32_t unusedTacticCount = 0;
    if (!reader.ReadU16(unusedTacticCount)) {
        return false;
    }

    for (uint32_t i = 0; i < index; ++i) {
        if (!reader.Skip(4) || !reader.SkipString()) {
            return false;
        }
    }

    return reader.SkipString();
}

bool ParseHeroList(Reader& reader)
{
    uint32_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        if (!ParseOneHero(reader, i)) {
            return false;
        }
    }

    return true;
}

bool ParseCityTroops(Reader& reader, volatile LONG& output)
{
    uint32_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    uint32_t total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t unused = 0;
        uint32_t troops = 0;
        if (!reader.ReadU16(unused) || !reader.ReadU32(troops) || !reader.SkipString()) {
            return false;
        }
        total += troops;
    }

    InterlockedExchange(&output, static_cast<LONG>(total));
    return true;
}

void Handle1460(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedExchange(&g_parseError, 0);
    InterlockedExchange(&g_heroCount, 0);
    std::memset(g_heroTable, 0, sizeof(g_heroTable));
    if (!payload || payloadLength < 0x10) {
        return;
    }

    Reader reader{ payload + 0x10, payload + payloadLength };
    ParseHeroList(reader);
    if (g_parseError == 0) {
        ParseHeroList(reader);
    }
}

void Handle146F(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 7) {
        return;
    }

    InterlockedExchange(&g_location, payload[0]);
    InterlockedExchange(&g_rushRatio, 2);

    static constexpr char kMarchFreeKey[] = "\"march_free\":";
    const size_t keyLength = sizeof(kMarchFreeKey) - 1;
    for (uint32_t i = 0; i + keyLength <= payloadLength; ++i) {
        if (std::memcmp(payload + i, kMarchFreeKey, keyLength) != 0) {
            continue;
        }

        uint32_t cursor = i + static_cast<uint32_t>(keyLength);
        LONG value = 0;
        bool hasDigit = false;
        while (cursor < payloadLength && payload[cursor] >= '0' && payload[cursor] <= '9') {
            hasDigit = true;
            const LONG digit = static_cast<LONG>(payload[cursor] - '0');
            if (value > 1000000) {
                return;
            }
            value = value * 10 + digit;
            ++cursor;
        }

        if (hasDigit) {
            InterlockedExchange(&g_marchFree, value);
            InterlockedExchange(&g_marchFreeKnown, 1);
        }
        return;
    }
}

void Handle147C(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 3) {
        return;
    }

    const LONG count = static_cast<LONG>(ReadBe16Unaligned(payload + 1));
    if (payload[0] == 0) {
        InterlockedExchange(&g_leftCount, count);
    } else {
        InterlockedExchange(&g_rightCount, count);
    }
}

void Handle1B3E(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) {
        return;
    }

    InterlockedExchange(&g_parseError, 0);
    InterlockedExchange(&g_cityAttackers, 0);
    InterlockedExchange(&g_cityDefenders, 0);
    Reader reader{ payload, payload + payloadLength };
    uint32_t city = 0;
    uint32_t unused = 0;
    if (!reader.ReadU16(city) || !reader.ReadU32(unused)) {
        return;
    }

    InterlockedExchange(&g_lastCity, static_cast<LONG>(city));
    ParseCityTroops(reader, g_cityAttackers);
    if (g_parseError == 0) {
        ParseCityTroops(reader, g_cityDefenders);
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    switch (opcode & 0xFFFF) {
    case 0x1460:
        Handle1460(payload, payloadLength);
        break;
    case 0x146F:
        Handle146F(payload, payloadLength);
        break;
    case 0x147C:
        Handle147C(payload, payloadLength);
        break;
    case 0x1B3E:
        Handle1B3E(payload, payloadLength);
        break;
    default:
        break;
    }
}

bool HasRushAdvantage()
{
    const LONG left = g_leftCount;
    const LONG right = g_rightCount;
    const LONG location = g_location;
    if (left == 0) {
        return right > 0;
    }
    if (right <= 0) {
        return true;
    }
    if (location == 0) {
        return left >= right * 2;
    }

    return right >= left * 2;
}

void ResetForWorldChange()
{
    InterlockedExchange(&g_leftCount, 0);
    InterlockedExchange(&g_rightCount, 0);
    InterlockedExchange(&g_location, 0);
    InterlockedExchange(&g_rushRatio, 0);
    InterlockedExchange(&g_lastCity, 0);
    InterlockedExchange(&g_cityAttackers, 0);
    InterlockedExchange(&g_cityDefenders, 0);
    InterlockedExchange(&g_parseError, 0);
}

}

namespace WorldCityBattle
{
constexpr size_t kCityStateCount = 0x10000;
constexpr DWORD kCityStateFreshMs = 3000;
constexpr BYTE kCityUnknown = 0;
constexpr BYTE kCityIdle = 1;
constexpr BYTE kCityFighting = 2;

volatile BYTE g_cityStates[kCityStateCount]{};
volatile LONG g_cityUpdateTicks[kCityStateCount]{};
volatile LONG g_fullPacketCount = 0;
volatile LONG g_fullParseFailures = 0;
volatile LONG g_singlePacketCount = 0;
volatile LONG g_lastUpdateCity = 0;
volatile LONG g_lastUpdateFighting = 0;

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadU16(uint32_t& value)
    {
        if (!CanRead(2)) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) {
            return false;
        }
        cursor += bytes;
        return true;
    }

    bool SkipString()
    {
        uint32_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

bool SkipBuff(Reader& reader)
{
    return reader.Skip(4) &&
        reader.SkipString() &&
        reader.Skip(4) &&
        reader.SkipString() &&
        reader.Skip(4) &&
        reader.Skip(1) &&
        reader.SkipString();
}

bool ParseCityList(Reader& reader, bool store, DWORD updateTick)
{
    uint32_t cityCount = 0;
    if (!reader.ReadU16(cityCount)) {
        return false;
    }

    for (uint32_t i = 0; i < cityCount; ++i) {
        uint32_t cityId = 0;
        if (!reader.ReadU16(cityId) || !reader.CanRead(4)) {
            return false;
        }

        const BYTE fighting = reader.cursor[3];
        reader.cursor += 4;

        uint32_t buffCount = 0;
        if (!reader.ReadU16(buffCount)) {
            return false;
        }
        for (uint32_t j = 0; j < buffCount; ++j) {
            if (!SkipBuff(reader)) {
                return false;
            }
        }
        if (!reader.SkipString()) {
            return false;
        }

        if (store) {
            g_cityStates[cityId] = fighting != 0 ? kCityFighting : kCityIdle;
            g_cityUpdateTicks[cityId] = static_cast<LONG>(updateTick);
        }
    }
    return true;
}

void HandleFullCityInfo(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedIncrement(&g_fullPacketCount);
    if (!payload || payloadLength < 2) {
        InterlockedIncrement(&g_fullParseFailures);
        return;
    }

    Reader validate{ payload, payload + payloadLength };
    if (!ParseCityList(validate, false, 0)) {
        InterlockedIncrement(&g_fullParseFailures);
        return;
    }

    std::memset(const_cast<BYTE*>(g_cityStates), kCityUnknown, sizeof(g_cityStates));
    std::memset(const_cast<LONG*>(g_cityUpdateTicks), 0, sizeof(g_cityUpdateTicks));
    Reader store{ payload, payload + payloadLength };
    ParseCityList(store, true, GetTickCount());
}

void HandleSingleCityUpdate(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 6) {
        return;
    }

    const uint32_t cityId = ReadBe16Unaligned(payload);
    const BYTE fighting = payload[5];
    g_cityStates[cityId] = fighting != 0 ? kCityFighting : kCityIdle;
    g_cityUpdateTicks[cityId] = static_cast<LONG>(GetTickCount());
    InterlockedIncrement(&g_singlePacketCount);
    InterlockedExchange(&g_lastUpdateCity, static_cast<LONG>(cityId));
    InterlockedExchange(&g_lastUpdateFighting, static_cast<LONG>(fighting));
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    switch (opcode & 0xFFFF) {
    case 0x1B33:
        HandleFullCityInfo(payload, payloadLength);
        break;
    case 0x1B36:
        HandleSingleCityUpdate(payload, payloadLength);
        break;
    default:
        break;
    }
}

bool IsFighting(uint32_t cityId, bool& known)
{
    known = false;
    if (cityId >= kCityStateCount) {
        return false;
    }

    const DWORD updateTick = static_cast<DWORD>(g_cityUpdateTicks[cityId]);
    if (updateTick == 0 || GetTickCount() - updateTick > kCityStateFreshMs) {
        return false;
    }

    const BYTE state = g_cityStates[cityId];
    known = state != kCityUnknown;
    return state == kCityFighting;
}

void ResetForWorldChange()
{
    std::memset(const_cast<BYTE*>(g_cityStates), kCityUnknown, sizeof(g_cityStates));
    std::memset(const_cast<LONG*>(g_cityUpdateTicks), 0, sizeof(g_cityUpdateTicks));
}

}

namespace BarbarianBorrow
{

constexpr UINT kCheckboxId = 0x7B13;
const wchar_t kConfigKey[] = L"bBarbarianBorrow";
constexpr uint32_t kCharacterDetailOpcode = 0x062D;
constexpr uint32_t kPropertyChangedNumberOpcode = 0x0610;
constexpr uint32_t kEnterBattlefieldOpcode = 0x1460;
constexpr uint32_t kBattleFinishRewardOpcode = 0x1464;
constexpr uint32_t kRoleListOpcode = 0x04B7;
constexpr uint32_t kWeekTaskQueryOpcode = 0x4BAF;
constexpr uint32_t kWeekTaskPanelOpcode = 0x4BB0;
constexpr uint32_t kBagUpdateV2Opcode = 0x0BCB;
constexpr uint32_t kItemUpdateOpcode = 0x0B87;
constexpr uint32_t kRequestBagInfoOpcode = 0x0B8A;
constexpr uint32_t kEnterBattlefieldRequestOpcode = 0x145B;
constexpr uint32_t kSingleBorrowOpcode = 0x147F;
constexpr uint32_t kFiveBorrowOpcode = 0x1484;
constexpr uint32_t kPropertyCityId = 419;
constexpr uint32_t kPropertyHeroState = 433;
constexpr uint32_t kPropertyHeroBattleType = 441;
constexpr uint32_t kPropertyFreeBorrowCount = 442;
constexpr uint16_t kMainBagId = 1;
constexpr size_t kMaxHeroes = 64;
constexpr size_t kMaxParticipants = 64;
constexpr size_t kMaxBagEntries = 512;
constexpr uint16_t kMaxBagPages = 32;
constexpr DWORD kSendIntervalMs = 500;
constexpr DWORD kConfirmTimeoutMs = 5000;
constexpr DWORD kEnterBattlefieldTimeoutMs = 8000;
constexpr DWORD kEnterBattlefieldRetryMs = 60000;
constexpr DWORD kWeekFreshMs = 300000;
constexpr DWORD kWeekQueryIntervalMs = 20000;
constexpr uintptr_t kMainAutomationSwitchOffset = 0x230284;

static_assert(kMaxBagPages <= 32, "Bag page mask requires at most 32 pages");

enum ResourceKind : LONG
{
    kResourceNone = 0,
    kResourceFree = 1,
    kResourceToken = 2
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end &&
            bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool ReadUuid(uint32_t& first, uint32_t& second)
    {
        return ReadU32(first) && ReadU32(second);
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) return false;
        cursor += bytes;
        return true;
    }

    bool ReadUtf(const BYTE*& text, uint16_t& length)
    {
        text = nullptr;
        length = 0;
        if (!ReadU16(length) || !CanRead(length)) return false;
        text = cursor;
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        const BYTE* text = nullptr;
        uint16_t length = 0;
        return ReadUtf(text, length);
    }
};

struct HeroSnapshot
{
    uint32_t uuidFirst = 0;
    uint32_t uuidSecond = 0;
    uint32_t cityId = 0;
    uint32_t heroState = 0;
    uint32_t battleType = 0;
    bool used = false;
    bool cityKnown = false;
    bool stateKnown = false;
    bool typeKnown = false;
};

struct BattleSnapshot
{
    bool active = false;
    uint32_t battleType = 0;
    uint32_t mapId = 0;
    uint32_t ownerFirst = 0;
    uint32_t ownerSecond = 0;
    uint32_t participants[kMaxParticipants * 2]{};
    size_t participantCount = 0;
    uint32_t freeItemId = 0;
    uint32_t battleGeneration = 0;
    bool crossBattle = false;
};

struct WeekSnapshot
{
    bool valid = false;
    uint32_t taskId = 0;
    uint32_t taskType = 0;
    uint32_t taskState = 0;
    uint32_t nowStage = 0;
    uint32_t allStage = 0;
    DWORD recvTick = 0;
};

struct CountEntry
{
    uint32_t templateId = 0;
    uint32_t count = 0;
};

struct PendingBorrow
{
    bool active = false;
    bool retired = false;
    LONG kind = kResourceNone;
    LONG amount = 0;
    LONG beforeCount = -1;
    DWORD sendTick = 0;
    DWORD deadlineTick = 0;
};

struct EnterAttempt
{
    bool active = false;
    uint32_t uuidFirst = 0;
    uint32_t uuidSecond = 0;
    DWORD deadlineTick = 0;
};

struct EnterFailure
{
    uint32_t uuidFirst = 0;
    uint32_t uuidSecond = 0;
    DWORD retryTick = 0;
};

SRWLOCK g_lock = SRWLOCK_INIT;
volatile LONG g_faulted = 0;
volatile LONG g_switchLoaded = 0;
volatile LONG g_enabled = 0;
volatile LONG g_settingsLogged = 0;
LONG g_country = -1;
LONG g_freeCount = -1;
HeroSnapshot g_heroes[kMaxHeroes]{};
BattleSnapshot g_battle{};
static_assert(
    sizeof(g_battle.participants) == kMaxParticipants * 2 * sizeof(uint32_t),
    "Battle participant storage must hold UUID pairs");
WeekSnapshot g_week{};
DWORD g_lastWeekQueryTick = 0;
bool g_bagValid = false;
DWORD g_bagTick = 0;
CountEntry g_bagCounts[kMaxBagEntries]{};
size_t g_bagCount = 0;
CountEntry g_buildCounts[kMaxBagEntries]{};
size_t g_buildCount = 0;
uint32_t g_buildPageMask = 0;
uint16_t g_buildMaxPage = 0;
PendingBorrow g_pending{};
EnterAttempt g_enterAttempt{};
EnterFailure g_enterFailures[8]{};
bool g_running = false;
uint32_t g_runGeneration = 0;
uint32_t g_localNowStage = 0;
uint32_t g_targetAllStage = 0;
DWORD g_nextSendTick = 0;
volatile LONG g_automationTrackingState = 0;

void ResetCharacterLocked(bool keepPendingForLateLog);

bool IsMainAutomationActive()
{
    return g_mainBase != 0 &&
        ReadGameU32(g_mainBase + kMainAutomationSwitchOffset) != 0;
}

void CancelForStoppedAutomationLocked()
{
    ResetCharacterLocked(false);
}

bool SyncMainAutomationState()
{
    constexpr LONG kActive = 0;
    constexpr LONG kResetting = 1;
    constexpr LONG kStopped = 2;

    if (IsMainAutomationActive()) {
        if (InterlockedCompareExchange(
                &g_automationTrackingState, 0, 0) == kResetting) {
            AcquireSRWLockShared(&g_lock);
            ReleaseSRWLockShared(&g_lock);
        }
        InterlockedExchange(&g_automationTrackingState, kActive);
        return true;
    }

    if (InterlockedCompareExchange(
            &g_automationTrackingState, kResetting, kActive) == kActive) {
        AcquireSRWLockExclusive(&g_lock);
        CancelForStoppedAutomationLocked();
        InterlockedExchange(&g_automationTrackingState, kStopped);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return false;
}

void WriteLogText(const wchar_t* text)
{
    if (text && *text) {
        GameLog::Write(L"%s", text);
    }
}

void WriteBorrowLog(LONG amount)
{
    if (amount >= 5) {
        WriteLogText(L"\u883B\u5340\u501F\u5175 x 5");
    } else if (amount > 0) {
        WriteLogText(L"\u883B\u5340\u501F\u5175");
    }
}

void WriteSettingsLog(LONG country, uint32_t remaining)
{
    const wchar_t* name = country == 1 ? L"\u9B4F" :
        (country == 2 ? L"\u8700" :
            (country == 3 ? L"\u5433" : L"?"));
    wchar_t text[128]{};
    _snwprintf_s(
        text,
        _countof(text),
        _TRUNCATE,
        L"\u883B\u5340\u501F\u5175\u8A2D\u5B9A: %s \u5269\u9918\u6B21\u6578: %u",
        name,
        static_cast<unsigned>(remaining));
    WriteLogText(text);
}

void SendNativePacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    if (g_mainBase == 0) return;
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(
        opcode, payload, payloadLength);
}

void SendBagRequestWithEcx(
    uint32_t ecxValue,
    const void* payload,
    uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push 0B8Ah
        call sendAddress
    }
}

HeroSnapshot* FindHeroLocked(uint32_t first, uint32_t second, bool create)
{
    for (size_t i = 0; i < kMaxHeroes; ++i) {
        if (g_heroes[i].used &&
            g_heroes[i].uuidFirst == first &&
            g_heroes[i].uuidSecond == second) {
            return &g_heroes[i];
        }
    }
    if (!create) return nullptr;
    for (size_t i = 0; i < kMaxHeroes; ++i) {
        if (!g_heroes[i].used) {
            g_heroes[i] = HeroSnapshot{};
            g_heroes[i].used = true;
            g_heroes[i].uuidFirst = first;
            g_heroes[i].uuidSecond = second;
            return &g_heroes[i];
        }
    }
    return nullptr;
}

bool IsParticipantLocked(uint32_t first, uint32_t second)
{
    if (g_battle.participantCount > kMaxParticipants) {
        return false;
    }
    for (size_t i = 0; i < g_battle.participantCount; ++i) {
        if (g_battle.participants[i * 2] == first &&
            g_battle.participants[i * 2 + 1] == second) {
            return true;
        }
    }
    return false;
}

void StoreBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

bool IsCountryNameSupported(LONG country)
{
    return country >= 1 && country <= 3;
}

bool IsTargetCity(LONG country, uint32_t cityId)
{
    if (country == 1) {
        return cityId == 162 || cityId == 164 || cityId == 165;
    }
    if (country == 2) {
        return cityId == 24 || cityId == 23 || cityId == 62;
    }
    if (country == 3) {
        return cityId == 212 || cityId == 246 || cityId == 209;
    }
    return false;
}

bool IsTargetBattleType(uint32_t battleType)
{
    // AS BattleUI 在 CountryOrTribeOrCrossOrCountry 顯示借兵入口。
    // 本模組只接普通世界進場，因此排除 cross 的 10，保留其餘普通國戰／部族類型。
    return battleType == 3 || battleType == 7 || battleType == 16 ||
        battleType == 17 || battleType == 26;
}

bool IsWorldEligibleHeroLocked(const HeroSnapshot& hero)
{
    return hero.used && hero.cityKnown && hero.stateKnown && hero.typeKnown &&
        IsTargetCity(g_country, hero.cityId) &&
        (hero.heroState & 2u) != 0 &&
        IsTargetBattleType(hero.battleType);
}

void MarkEnterFailureLocked(uint32_t first, uint32_t second, DWORD now)
{
    EnterFailure* target = nullptr;
    for (size_t i = 0; i < _countof(g_enterFailures); ++i) {
        if (g_enterFailures[i].uuidFirst == first &&
            g_enterFailures[i].uuidSecond == second) {
            target = &g_enterFailures[i];
            break;
        }
    }
    if (!target) {
        for (size_t i = 0; i < _countof(g_enterFailures); ++i) {
            if (g_enterFailures[i].uuidFirst == 0 &&
                g_enterFailures[i].uuidSecond == 0) {
                target = &g_enterFailures[i];
                break;
            }
        }
    }
    if (!target) {
        target = &g_enterFailures[0];
        for (size_t i = 1; i < _countof(g_enterFailures); ++i) {
            if (static_cast<LONG>(g_enterFailures[i].retryTick - now) <
                static_cast<LONG>(target->retryTick - now)) {
                target = &g_enterFailures[i];
            }
        }
    }
    target->uuidFirst = first;
    target->uuidSecond = second;
    target->retryTick = now + kEnterBattlefieldRetryMs;
}

bool EnterRecentlyFailedLocked(uint32_t first, uint32_t second, DWORD now)
{
    for (size_t i = 0; i < _countof(g_enterFailures); ++i) {
        EnterFailure& failure = g_enterFailures[i];
        if (failure.uuidFirst != first || failure.uuidSecond != second) continue;
        if (failure.retryTick == 0 ||
            static_cast<LONG>(failure.retryTick - now) <= 0) {
            failure = EnterFailure{};
            return false;
        }
        return true;
    }
    return false;
}

bool ChooseEnterCandidateLocked(
    DWORD now,
    uint32_t& first,
    uint32_t& second)
{
    for (size_t i = 0; i < kMaxHeroes; ++i) {
        const HeroSnapshot& hero = g_heroes[i];
        if (!IsWorldEligibleHeroLocked(hero) ||
            (g_battle.active &&
             IsParticipantLocked(hero.uuidFirst, hero.uuidSecond)) ||
            EnterRecentlyFailedLocked(
                hero.uuidFirst, hero.uuidSecond, now)) {
            continue;
        }
        first = hero.uuidFirst;
        second = hero.uuidSecond;
        return true;
    }
    return false;
}

bool OtherBattleViewControlActive()
{
    // 0x1460 是共用回包。逐鹿、練功房與 DLL 自動國戰正在控制戰場時，
    // 不可由蠻區借兵插入查看請求，避免被它們誤認成自己的戰鬥。
    return InterlockedCompareExchange(
               &DianFengZhuLu::g_battleActive, 0, 0) != 0 ||
        LegionDungeon::IsAutomationActive() ||
        AutoLureDash::IsBattleViewControlActive();
}

bool GateValidLocked()
{
    if (!IsCountryNameSupported(g_country) || !g_battle.active ||
        g_battle.crossBattle || !IsTargetBattleType(g_battle.battleType) ||
        g_battle.participantCount > kMaxParticipants) {
        return false;
    }
    for (size_t i = 0; i < kMaxHeroes; ++i) {
        const HeroSnapshot& hero = g_heroes[i];
        if (!hero.used || !hero.cityKnown || !hero.stateKnown || !hero.typeKnown) {
            continue;
        }
        if (!IsTargetCity(g_country, hero.cityId) ||
            (hero.heroState & 2u) == 0 ||
            !IsTargetBattleType(hero.battleType) ||
            !IsParticipantLocked(hero.uuidFirst, hero.uuidSecond)) {
            continue;
        }
        return true;
    }
    return false;
}

bool WeekFreshLocked(DWORD now)
{
    return g_week.valid && now - g_week.recvTick <= kWeekFreshMs;
}

uint32_t RemainingStageLocked()
{
    const uint32_t used = g_running ?
        g_localNowStage :
        (g_week.valid ? g_week.nowStage : 0);
    const uint32_t limit = g_running ? g_targetAllStage : g_week.allStage;
    return used < limit ? limit - used : 0;
}

void CancelRunLocked(bool keepPendingForLateLog)
{
    g_running = false;
    ++g_runGeneration;
    g_nextSendTick = 0;
    if (g_pending.active) {
        if (keepPendingForLateLog) {
            g_pending.retired = true;
        } else {
            g_pending = PendingBorrow{};
        }
    }
}

void ResetCharacterLocked(bool keepPendingForLateLog)
{
    CancelRunLocked(keepPendingForLateLog);
    g_enterAttempt = EnterAttempt{};
    std::memset(g_enterFailures, 0, sizeof(g_enterFailures));
    std::memset(g_heroes, 0, sizeof(g_heroes));
    g_country = -1;
    g_freeCount = -1;
    g_battle = BattleSnapshot{};
    g_week = WeekSnapshot{};
    g_lastWeekQueryTick = 0;
    g_bagValid = false;
    g_bagTick = 0;
    g_bagCount = 0;
    std::memset(g_bagCounts, 0, sizeof(g_bagCounts));
    g_buildCount = 0;
    std::memset(g_buildCounts, 0, sizeof(g_buildCounts));
    g_buildPageMask = 0;
    g_buildMaxPage = 0;
}

void ClearBattleLocked()
{
    CancelRunLocked(true);
    g_battle.active = false;
    g_battle.participants[0] = 0;
    g_battle.participantCount = 0;
    g_battle.freeItemId = 0;
    g_battle.battleType = 0;
    g_battle.mapId = 0;
}

LONG ConfirmPendingLocked(LONG kind, LONG newCount)
{
    if (!g_pending.active || g_pending.kind != kind ||
        g_pending.amount <= 0 || g_pending.beforeCount < g_pending.amount ||
        newCount != g_pending.beforeCount - g_pending.amount) {
        return 0;
    }

    const LONG amount = g_pending.amount;
    const bool retired = g_pending.retired;
    const DWORD sendTick = g_pending.sendTick;
    g_pending = PendingBorrow{};
    if (!retired && g_running) {
        if (g_targetAllStage > g_localNowStage) {
            const uint32_t add = static_cast<uint32_t>(amount);
            const uint32_t remaining = g_targetAllStage - g_localNowStage;
            g_localNowStage += add < remaining ? add : remaining;
        }
        if (g_localNowStage >= g_targetAllStage) {
            g_running = false;
            ++g_runGeneration;
            g_nextSendTick = 0;
        } else {
            g_nextSendTick = sendTick + kSendIntervalMs;
        }
    }
    return amount;
}

void SetEnabled(LONG enabled);

bool ReadConfiguredSwitch(LONG& value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path) || !path) return false;
    __try {
        value = GetPrivateProfileIntW(
            L"WorldWar", kConfigKey, 0, path) != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void RefreshPersistentSwitch()
{
    if (InterlockedCompareExchange(&g_switchLoaded, 0, 0) != 0) return;
    LONG value = 0;
    if (!ReadConfiguredSwitch(value)) return;
    InterlockedExchange(&g_switchLoaded, 1);
    SetEnabled(value);
}

void SetEnabled(LONG enabled)
{
    const LONG next = enabled != 0 && g_faulted == 0 ? 1 : 0;
    const LONG previous = InterlockedExchange(&g_enabled, next);
    InterlockedExchange(&g_switchLoaded, 1);
    if (g_faulted != 0) return;
    if (previous == next) return;

    AcquireSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_settingsLogged, 0);
    if (next == 0) {
        CancelRunLocked(true);
        g_enterAttempt = EnterAttempt{};
        std::memset(g_enterFailures, 0, sizeof(g_enterFailures));
    } else {
        g_week.valid = false;
        g_lastWeekQueryTick = 0;
        g_enterAttempt = EnterAttempt{};
        std::memset(g_enterFailures, 0, sizeof(g_enterFailures));
    }
    ReleaseSRWLockExclusive(&g_lock);
}

bool ParseCountry(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& first,
    uint32_t& second,
    LONG& country)
{
    if (!payload) return false;
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t level = 0;
    uint32_t ignored = 0;
    uint16_t rawCountry = 0;
    if (!reader.ReadU32(first) || !reader.ReadU32(second) ||
        !reader.SkipUtf() || !reader.ReadU16(level) ||
        !reader.ReadU32(ignored) || !reader.ReadU32(ignored) ||
        !reader.ReadU16(rawCountry)) {
        return false;
    }
    country = static_cast<LONG>(rawCountry);
    return true;
}

void HandleCharacterDetail(const BYTE* payload, uint32_t payloadLength)
{
    uint32_t first = 0;
    uint32_t second = 0;
    LONG country = -1;
    if (!ParseCountry(payload, payloadLength, first, second, country)) return;
    AcquireSRWLockExclusive(&g_lock);
    ResetCharacterLocked(true);
    g_country = country;
    ReleaseSRWLockExclusive(&g_lock);
}

void HandlePropertyChanged(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) return;
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t category = 0;
    uint16_t count = 0;
    uint32_t first = 0;
    uint32_t second = 0;
    if (!reader.ReadU16(category) || !reader.ReadUuid(first, second) ||
        !reader.ReadU16(count) || count > 128) {
        return;
    }

    uint32_t cityId = 0;
    uint32_t heroState = 0;
    uint32_t battleType = 0;
    bool hasCity = false;
    bool hasState = false;
    bool hasType = false;
    LONG freeCount = -1;
    bool hasFree = false;
    for (uint16_t i = 0; i < count; ++i) {
        uint32_t key = 0;
        uint32_t value = 0;
        if (!reader.ReadU32(key) || !reader.ReadU32(value) || !reader.SkipUtf()) {
            return;
        }
        if (key == kPropertyCityId) {
            cityId = value;
            hasCity = true;
        } else if (key == kPropertyHeroState) {
            heroState = value;
            hasState = true;
        } else if (key == kPropertyHeroBattleType) {
            battleType = value;
            hasType = true;
        } else if (key == kPropertyFreeBorrowCount) {
            freeCount = static_cast<LONG>(value);
            hasFree = true;
        }
    }

    LONG logAmount = 0;
    AcquireSRWLockExclusive(&g_lock);
    if (category == 2 && (hasCity || hasState || hasType)) {
        HeroSnapshot* hero = FindHeroLocked(first, second, true);
        if (hero) {
            if (hasCity) {
                hero->cityId = cityId;
                hero->cityKnown = true;
            }
            if (hasState) {
                hero->heroState = heroState;
                hero->stateKnown = true;
            }
            if (hasType) {
                hero->battleType = battleType;
                hero->typeKnown = true;
            }
        }
    }
    if (hasFree) {
        g_freeCount = freeCount;
        logAmount = ConfirmPendingLocked(kResourceFree, freeCount);
    }
    if (g_running && !GateValidLocked()) {
        CancelRunLocked(true);
    }
    ReleaseSRWLockExclusive(&g_lock);
    WriteBorrowLog(logAmount);
}

bool ParseFreeItemId(
    const BYTE* json,
    uint16_t length,
    uint32_t& value)
{
    static const char key[] = "\"freeItemId\"";
    const size_t keyLength = sizeof(key) - 1;
    if (!json || length < keyLength) return false;
    for (size_t i = 0; i + keyLength <= length; ++i) {
        if (std::memcmp(json + i, key, keyLength) != 0) continue;
        size_t cursor = i + keyLength;
        while (cursor < length && (json[cursor] == ' ' || json[cursor] == '\t')) ++cursor;
        if (cursor >= length || json[cursor] != ':') continue;
        ++cursor;
        while (cursor < length && (json[cursor] == ' ' || json[cursor] == '\t')) ++cursor;
        if (cursor < length && json[cursor] == '"') ++cursor;
        uint64_t parsed = 0;
        bool digit = false;
        while (cursor < length && json[cursor] >= '0' && json[cursor] <= '9') {
            digit = true;
            parsed = parsed * 10 + static_cast<unsigned>(json[cursor++] - '0');
            if (parsed > 0xFFFFFFFFull) return false;
        }
        if (!digit) continue;
        value = static_cast<uint32_t>(parsed);
        return true;
    }
    return false;
}

bool JsonHasTrue(const BYTE* json, uint16_t length, const char* keyName)
{
    if (!json || !keyName || !*keyName) return false;
    char pattern[64]{};
    _snprintf_s(pattern, _countof(pattern), _TRUNCATE, "\"%s\":true", keyName);
    const size_t patternLength = std::strlen(pattern);
    if (patternLength == 0 || patternLength > length) return false;
    for (size_t i = 0; i + patternLength <= length; ++i) {
        if (std::memcmp(json + i, pattern, patternLength) == 0) return true;
    }
    return false;
}

bool ReadBattleHero(PacketReader& reader, uint32_t& first, uint32_t& second)
{
    uint32_t ignored32 = 0;
    uint16_t ignored16 = 0;
    BYTE ignored8 = 0;
    if (!reader.ReadUuid(first, second) ||
        !reader.SkipUtf() || !reader.SkipUtf() ||
        !reader.Skip(20) || !reader.ReadU16(ignored16) ||
        !reader.ReadU16(ignored16) || !reader.ReadByte(ignored8) ||
        !reader.ReadByte(ignored8) || !reader.ReadByte(ignored8) ||
        !reader.ReadU16(ignored16) || !reader.ReadByte(ignored8) ||
        !reader.SkipUtf() || !reader.ReadU32(ignored32)) {
        return false;
    }
    uint16_t tacticCount = 0;
    if (!reader.ReadU16(tacticCount) || tacticCount > 128) return false;
    for (uint16_t i = 0; i < tacticCount; ++i) {
        if (!reader.ReadU32(ignored32) || !reader.SkipUtf() || !reader.SkipUtf()) {
            return false;
        }
    }
    return reader.SkipUtf();
}

void HandleEnterBattlefield(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) return;
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t battleType = 0;
    uint32_t mapId = 0;
    uint32_t ownerFirst = 0;
    uint32_t ownerSecond = 0;
    uint16_t attackerCount = 0;
    uint16_t defenderCount = 0;
    uint32_t participants[kMaxParticipants * 2]{};
    size_t participantCount = 0;
    if (!reader.ReadU32(battleType) || !reader.ReadU32(mapId) ||
        !reader.ReadUuid(ownerFirst, ownerSecond) ||
        !reader.ReadU16(attackerCount) || attackerCount > 128) {
        return;
    }
    for (uint16_t i = 0; i < attackerCount; ++i) {
        uint32_t first = 0;
        uint32_t second = 0;
        if (!ReadBattleHero(reader, first, second)) return;
        if (participantCount < kMaxParticipants) {
            participants[participantCount * 2] = first;
            participants[participantCount * 2 + 1] = second;
            ++participantCount;
        }
    }
    if (!reader.ReadU16(defenderCount) || defenderCount > 128) return;
    for (uint16_t i = 0; i < defenderCount; ++i) {
        uint32_t first = 0;
        uint32_t second = 0;
        if (!ReadBattleHero(reader, first, second)) return;
        if (participantCount < kMaxParticipants) {
            participants[participantCount * 2] = first;
            participants[participantCount * 2 + 1] = second;
            ++participantCount;
        }
    }
    uint32_t ignored32 = 0;
    const BYTE* extraJson = nullptr;
    uint16_t extraLength = 0;
    if (!reader.SkipUtf() || !reader.ReadU32(ignored32) ||
        !reader.SkipUtf() || !reader.ReadUtf(extraJson, extraLength)) {
        return;
    }
    uint32_t freeItemId = 0;
    const bool hasFreeItem = ParseFreeItemId(extraJson, extraLength, freeItemId) &&
        freeItemId != 0;

    AcquireSRWLockExclusive(&g_lock);
    CancelRunLocked(true);
    g_battle = BattleSnapshot{};
    g_battle.active = true;
    g_battle.battleType = battleType;
    g_battle.mapId = mapId;
    g_battle.ownerFirst = ownerFirst;
    g_battle.ownerSecond = ownerSecond;
    g_battle.participantCount = participantCount;
    std::memcpy(
        g_battle.participants,
        participants,
        sizeof(g_battle.participants));
    g_battle.freeItemId = hasFreeItem ? freeItemId : 0;
    g_battle.crossBattle = JsonHasTrue(extraJson, extraLength, "cross");
    ++g_battle.battleGeneration;
    if (g_enterAttempt.active) {
        bool matched = false;
        for (size_t i = 0; i < participantCount; ++i) {
            if (participants[i * 2] == g_enterAttempt.uuidFirst &&
                participants[i * 2 + 1] == g_enterAttempt.uuidSecond) {
                matched = true;
                break;
            }
        }
        if (!matched) {
            MarkEnterFailureLocked(
                g_enterAttempt.uuidFirst,
                g_enterAttempt.uuidSecond,
                GetGameTick());
        }
        g_enterAttempt = EnterAttempt{};
    }
    ReleaseSRWLockExclusive(&g_lock);
}

bool UtfContainsBorrow(const BYTE* text, uint16_t length)
{
    if (!text || length == 0) return false;
    wchar_t name[256]{};
    const int converted = MultiByteToWideChar(
        CP_UTF8, 0, reinterpret_cast<const char*>(text), length,
        name, static_cast<int>(_countof(name) - 1));
    if (converted <= 0) return false;
    name[converted] = L'\0';
    return std::wcsstr(name, L"\u501F\u5175") != nullptr;
}

bool SkipBonusList(PacketReader& reader)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count) || count > 128) return false;
    for (uint16_t i = 0; i < count; ++i) {
        uint16_t type = 0;
        uint32_t value = 0;
        if (!reader.ReadU16(type) || !reader.ReadU32(value) || !reader.SkipUtf()) {
            return false;
        }
    }
    return true;
}

void HandleWeekPanel(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) return;
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t ignored32 = 0;
    BYTE ignored8 = 0;
    uint16_t scoreCount = 0;
    if (!reader.ReadU32(ignored32) || !reader.ReadU32(ignored32) ||
        !reader.ReadByte(ignored8) || !reader.ReadU16(scoreCount) ||
        scoreCount > 128) {
        return;
    }
    for (uint16_t i = 0; i < scoreCount; ++i) {
        if (!reader.ReadU32(ignored32) || !reader.SkipUtf() ||
            !SkipBonusList(reader) || !reader.ReadU32(ignored32) ||
            !reader.ReadU32(ignored32) || !reader.SkipUtf()) {
            return;
        }
    }

    uint16_t taskCount = 0;
    if (!reader.ReadU16(taskCount) || taskCount > 128) return;
    bool found = false;
    uint32_t selectedTaskId = 0;
    uint32_t selectedTaskType = 0;
    uint32_t selectedTaskState = 0;
    uint32_t selectedNowStage = 0;
    uint32_t selectedAllStage = 0;
    for (uint16_t i = 0; i < taskCount; ++i) {
        const BYTE* name = nullptr;
        uint16_t nameLength = 0;
        uint32_t taskId = 0;
        uint32_t taskType = 0;
        uint32_t taskState = 0;
        uint32_t nowStage = 0;
        uint32_t allStage = 0;
        if (!reader.ReadU32(taskId) || !reader.ReadUtf(name, nameLength) ||
            !reader.SkipUtf() || !reader.ReadU32(taskType) ||
            !reader.SkipUtf() || !reader.SkipUtf() ||
            !reader.ReadU32(taskState) || !SkipBonusList(reader) ||
            !reader.ReadU32(ignored32) || !reader.ReadU32(nowStage) ||
            !reader.ReadU32(allStage) || !reader.SkipUtf()) {
            return;
        }
        if (!found && allStage > 0 && UtfContainsBorrow(name, nameLength)) {
            found = true;
            selectedTaskId = taskId;
            selectedTaskType = taskType;
            selectedTaskState = taskState;
            selectedNowStage = nowStage;
            selectedAllStage = allStage;
        }
    }
    if (!reader.SkipUtf()) return;

    LONG logAmount = 0;
    AcquireSRWLockExclusive(&g_lock);
    g_week = WeekSnapshot{};
    g_week.valid = found;
    if (found) {
        g_week.taskId = selectedTaskId;
        g_week.taskType = selectedTaskType;
        g_week.taskState = selectedTaskState;
        g_week.nowStage = selectedNowStage;
        g_week.allStage = selectedAllStage;
        g_week.recvTick = GetGameTick();
        if (g_running) {
            if (selectedNowStage > g_localNowStage) {
                g_localNowStage = selectedNowStage < selectedAllStage ?
                    selectedNowStage : selectedAllStage;
            }
            g_targetAllStage = selectedAllStage;
            if (g_localNowStage >= g_targetAllStage) {
                CancelRunLocked(true);
            }
        }
    } else if (g_running) {
        CancelRunLocked(true);
    }
    ReleaseSRWLockExclusive(&g_lock);
    WriteBorrowLog(logAmount);
}

bool ReadCommonItem(
    PacketReader& reader,
    uint16_t& bagId,
    uint32_t& templateId,
    uint16_t& count)
{
    uint16_t ignored16 = 0;
    uint32_t ignored32 = 0;
    BYTE ignored8 = 0;
    uint16_t baseCount = 0;
    uint16_t specCount = 0;
    if (!reader.ReadU16(bagId) || !reader.ReadU16(ignored16) ||
        !reader.ReadU16(ignored16) || !reader.ReadU32(ignored32) ||
        !reader.ReadByte(ignored8) || !reader.ReadByte(ignored8) ||
        !reader.ReadByte(ignored8) || !reader.Skip(8) ||
        !reader.SkipUtf() || !reader.SkipUtf() || !reader.SkipUtf() ||
        !reader.SkipUtf() || !reader.ReadU32(templateId) ||
        !reader.ReadU16(count) || !reader.ReadU16(ignored16) ||
        !reader.ReadU16(ignored16) || !reader.ReadU32(ignored32) ||
        !reader.ReadU16(ignored16) || !reader.ReadU16(ignored16) ||
        !reader.ReadU16(ignored16) || !reader.ReadU16(ignored16) ||
        !reader.ReadU16(baseCount) || baseCount > 256) {
        return false;
    }
    for (uint16_t i = 0; i < baseCount; ++i) {
        if (!reader.ReadU16(ignored16) || !reader.SkipUtf() || !reader.SkipUtf()) {
            return false;
        }
    }
    if (!reader.ReadU16(specCount) || specCount > 64) return false;
    for (uint16_t i = 0; i < specCount; ++i) {
        if (!reader.SkipUtf() || !reader.ReadU16(ignored16) ||
            !reader.SkipUtf() || !reader.SkipUtf()) {
            return false;
        }
    }
    return reader.SkipUtf();
}

void AddCount(CountEntry* entries, size_t& count, uint32_t templateId, uint32_t value)
{
    if (templateId == 0 || value == 0) return;
    for (size_t i = 0; i < count; ++i) {
        if (entries[i].templateId == templateId) {
            entries[i].count += value;
            return;
        }
    }
    if (count < kMaxBagEntries) {
        entries[count].templateId = templateId;
        entries[count].count = value;
        ++count;
    }
}

uint32_t CountForTemplateLocked(uint32_t templateId)
{
    for (size_t i = 0; i < g_bagCount; ++i) {
        if (g_bagCounts[i].templateId == templateId) return g_bagCounts[i].count;
    }
    return 0;
}

void SetTemplateCountLocked(uint32_t templateId, uint32_t count)
{
    for (size_t i = 0; i < g_bagCount; ++i) {
        if (g_bagCounts[i].templateId == templateId) {
            g_bagCounts[i].count = count;
            return;
        }
    }
    if (count != 0 && g_bagCount < kMaxBagEntries) {
        g_bagCounts[g_bagCount].templateId = templateId;
        g_bagCounts[g_bagCount].count = count;
        ++g_bagCount;
    }
}

void HandleBagUpdateV2(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 0x16) return;
    PacketReader reader{ payload + 8, payload + payloadLength };
    uint16_t bagId = 0;
    uint16_t capacity = 0;
    uint32_t page = 0;
    uint32_t maxPage = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadU16(bagId) || !reader.ReadU16(capacity) ||
        !reader.ReadU32(page) || !reader.ReadU32(maxPage) ||
        !reader.ReadU16(itemCount) || page == 0 || maxPage == 0 ||
        maxPage > kMaxBagPages || page > maxPage || itemCount > 2048) {
        return;
    }
    if (bagId != kMainBagId) return;

    CountEntry pageCounts[kMaxBagEntries]{};
    size_t pageCount = 0;
    for (uint16_t i = 0; i < itemCount; ++i) {
        uint16_t itemBagId = 0;
        uint32_t templateId = 0;
        uint16_t count = 0;
        if (!ReadCommonItem(reader, itemBagId, templateId, count)) return;
        if (itemBagId == kMainBagId) {
            AddCount(pageCounts, pageCount, templateId, count);
        }
    }
    if (!reader.SkipUtf()) return;

    LONG logAmount = 0;
    AcquireSRWLockExclusive(&g_lock);
    const uint32_t bit = 1u << (page - 1);
    if (page == 1) {
        g_buildCount = 0;
        std::memset(g_buildCounts, 0, sizeof(g_buildCounts));
        g_buildPageMask = 0;
        g_buildMaxPage = static_cast<uint16_t>(maxPage);
    } else if (g_buildMaxPage != maxPage || g_buildPageMask == 0) {
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    if ((g_buildPageMask & bit) == 0) {
        g_buildPageMask |= bit;
        for (size_t i = 0; i < pageCount; ++i) {
            AddCount(
                g_buildCounts,
                g_buildCount,
                pageCounts[i].templateId,
                pageCounts[i].count);
        }
    }
    uint32_t seen = 0;
    for (uint16_t i = 0; i < g_buildMaxPage; ++i) {
        if ((g_buildPageMask & (1u << i)) != 0) ++seen;
    }
    if (seen == g_buildMaxPage) {
        std::memcpy(g_bagCounts, g_buildCounts, sizeof(g_bagCounts));
        g_bagCount = g_buildCount;
        g_bagValid = true;
        g_bagTick = GetGameTick();
        if (g_battle.active && g_battle.freeItemId != 0) {
            const LONG tokenCount = static_cast<LONG>(
                CountForTemplateLocked(g_battle.freeItemId));
            logAmount = ConfirmPendingLocked(kResourceToken, tokenCount);
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    WriteBorrowLog(logAmount);
    (void)capacity;
}

void HandleItemUpdate(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) return;
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t bagId = 0;
    uint32_t templateId = 0;
    uint16_t count = 0;
    if (!ReadCommonItem(reader, bagId, templateId, count)) return;
    if (bagId != kMainBagId || templateId == 0) return;

    LONG logAmount = 0;
    AcquireSRWLockExclusive(&g_lock);
    if (g_bagValid) {
        SetTemplateCountLocked(templateId, count);
        if (g_battle.active && templateId == g_battle.freeItemId) {
            logAmount = ConfirmPendingLocked(kResourceToken, count);
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    WriteBorrowLog(logAmount);
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (g_mainBase == 0 || g_faulted != 0) return;
    if (!SyncMainAutomationState()) return;
    const uint32_t packet = opcode & 0xFFFF;
    __try {
        switch (packet) {
        case kRoleListOpcode: {
            AcquireSRWLockExclusive(&g_lock);
            ResetCharacterLocked(true);
            ReleaseSRWLockExclusive(&g_lock);
            break;
        }
        case kCharacterDetailOpcode:
            HandleCharacterDetail(payload, payloadLength);
            break;
        case kPropertyChangedNumberOpcode:
            HandlePropertyChanged(payload, payloadLength);
            break;
        case kEnterBattlefieldOpcode:
            HandleEnterBattlefield(payload, payloadLength);
            break;
        case kBattleFinishRewardOpcode:
            AcquireSRWLockExclusive(&g_lock);
            ClearBattleLocked();
            ReleaseSRWLockExclusive(&g_lock);
            break;
        case kWeekTaskPanelOpcode:
            HandleWeekPanel(payload, payloadLength);
            break;
        case kBagUpdateV2Opcode:
            HandleBagUpdateV2(payload, payloadLength);
            break;
        case kItemUpdateOpcode:
            HandleItemUpdate(payload, payloadLength);
            break;
        default:
            break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // 例外可能發生在持有 g_lock 的區段。不可在同一執行緒重拿非遞迴 SRW lock；
        // fail-closed 停用本模組，保留鎖給被中止的堆疊，其他功能不受影響。
        InterlockedExchange(&g_faulted, 1);
        InterlockedExchange(&g_enabled, 0);
    }
}

void RequestMainBag()
{
    if (g_mainBase == 0 || ReadGameU32(g_mainBase + 0x230648) == 0) return;
    const uintptr_t heroList = static_cast<uintptr_t>(
        ReadGameU32(g_mainBase + 0x230644));
    if (heroList == 0) return;
    const uintptr_t firstHero = static_cast<uintptr_t>(ReadGameU32(heroList));
    if (firstHero == 0) return;
    BYTE payload[10] = { 0, 1 };
    std::memcpy(payload + 2, reinterpret_cast<const void*>(firstHero), 8);
    SendBagRequestWithEcx(static_cast<uint32_t>(firstHero), payload, sizeof(payload));
}

void PumpImpl(DWORD now)
{
    if (!SyncMainAutomationState()) return;

    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        AcquireSRWLockExclusive(&g_lock);
        if (g_pending.active && now - g_pending.deadlineTick < 0x80000000u) {
            g_pending = PendingBorrow{};
        }
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }

    bool send = false;
    bool five = false;
    uint32_t generation = 0;
    AcquireSRWLockExclusive(&g_lock);
    if (g_pending.active &&
        static_cast<LONG>(now - g_pending.deadlineTick) >= 0) {
        const bool wasActive = !g_pending.retired;
        g_pending = PendingBorrow{};
        if (wasActive && g_running) {
            CancelRunLocked(false);
        }
    }
    if (g_running && !GateValidLocked()) {
        CancelRunLocked(true);
    }
    if (g_running && !g_pending.active &&
        static_cast<LONG>(now - g_nextSendTick) >= 0) {
        const uint32_t remaining = g_targetAllStage > g_localNowStage ?
            g_targetAllStage - g_localNowStage : 0;
        if (remaining == 0) {
            CancelRunLocked(false);
        } else if (g_freeCount > 0) {
            const LONG amount =
                (g_freeCount >= 5 && remaining >= 5) ? 5 : 1;
            g_pending.active = true;
            g_pending.retired = false;
            g_pending.kind = kResourceFree;
            g_pending.amount = amount;
            g_pending.beforeCount = g_freeCount;
            g_pending.sendTick = now;
            g_pending.deadlineTick = now + kConfirmTimeoutMs;
            generation = g_runGeneration;
            send = true;
            five = amount == 5;
        } else if (g_freeCount == 0) {
            if (!g_bagValid) {
                // 主循環會補送主背包查詢；資料未到前不送借兵封包。
            } else if (g_battle.freeItemId == 0) {
                CancelRunLocked(false);
            } else {
                const LONG tokenCount = static_cast<LONG>(
                    CountForTemplateLocked(g_battle.freeItemId));
                if (tokenCount <= 0) {
                    CancelRunLocked(false);
                } else {
                    const LONG amount =
                        (tokenCount >= 5 && remaining >= 5) ? 5 : 1;
                    g_pending.active = true;
                    g_pending.retired = false;
                    g_pending.kind = kResourceToken;
                    g_pending.amount = amount;
                    g_pending.beforeCount = tokenCount;
                    g_pending.sendTick = now;
                    g_pending.deadlineTick = now + kConfirmTimeoutMs;
                    generation = g_runGeneration;
                    send = true;
                    five = amount == 5;
                }
            }
        }
    }
    ReleaseSRWLockExclusive(&g_lock);

    if (send && generation != 0) {
        BYTE payload[9]{};
        SendNativePacket(
            five ? kFiveBorrowOpcode : kSingleBorrowOpcode,
            payload,
            five ? sizeof(payload) : 8);
    }
}

void Pump()
{
    if (g_mainBase == 0 || g_faulted != 0) return;
    __try {
        PumpImpl(GetGameTick());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_faulted, 1);
        InterlockedExchange(&g_enabled, 0);
    }
}

void TickImpl()
{
    RefreshPersistentSwitch();
    if (!SyncMainAutomationState()) return;
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return;

    const DWORD now = GetGameTick();
    bool queryWeek = false;
    bool queryBag = false;
    LONG country = -1;
    uint32_t remaining = 0;
    bool readyToLog = false;
    bool requestEnter = false;
    uint32_t enterFirst = 0;
    uint32_t enterSecond = 0;
    AcquireSRWLockExclusive(&g_lock);
    if (g_enterAttempt.active &&
        static_cast<LONG>(now - g_enterAttempt.deadlineTick) >= 0) {
        MarkEnterFailureLocked(
            g_enterAttempt.uuidFirst,
            g_enterAttempt.uuidSecond,
            now);
        g_enterAttempt = EnterAttempt{};
    }
    if (!g_week.valid || !WeekFreshLocked(now)) {
        if (g_running) {
            // 執行階段以已確認的本輪進度計帳，不因查詢新鮮度到期中斷。
        } else if (g_lastWeekQueryTick == 0 ||
            now - g_lastWeekQueryTick >= kWeekQueryIntervalMs) {
            g_lastWeekQueryTick = now;
            queryWeek = true;
        }
    }
    if (g_week.valid && !g_running) {
        remaining = RemainingStageLocked();
        country = g_country;
        readyToLog = IsCountryNameSupported(country) &&
            InterlockedCompareExchange(&g_settingsLogged, 0, 0) == 0;
    }
    if (!g_running && g_battle.active && GateValidLocked() &&
        g_freeCount == 0 && g_battle.freeItemId != 0 && !g_bagValid) {
        queryBag = true;
    }
    if (!g_running && !queryWeek && WeekFreshLocked(now) &&
        g_week.nowStage < g_week.allStage && !g_pending.active &&
        !g_enterAttempt.active) {
        if (g_battle.active && GateValidLocked()) {
            g_running = true;
            ++g_runGeneration;
            g_localNowStage = g_week.nowStage;
            g_targetAllStage = g_week.allStage;
            g_nextSendTick = now;
        } else if (g_freeCount >= 0 && !OtherBattleViewControlActive() &&
            ChooseEnterCandidateLocked(now, enterFirst, enterSecond)) {
            g_enterAttempt.active = true;
            g_enterAttempt.uuidFirst = enterFirst;
            g_enterAttempt.uuidSecond = enterSecond;
            g_enterAttempt.deadlineTick = now + kEnterBattlefieldTimeoutMs;
            requestEnter = true;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);

    if (queryWeek) {
        SendNativePacket(kWeekTaskQueryOpcode, nullptr, 0);
    }
    if (readyToLog &&
        InterlockedCompareExchange(&g_settingsLogged, 1, 0) == 0) {
        WriteSettingsLog(country, remaining);
    }
    if (queryBag) {
        RequestMainBag();
    }
    if (requestEnter) {
        BYTE payload[8]{};
        StoreBe32(payload, enterFirst);
        StoreBe32(payload + 4, enterSecond);
        SendNativePacket(kEnterBattlefieldRequestOpcode, payload, sizeof(payload));
    }
}

void Tick()
{
    if (g_mainBase == 0 || g_faulted != 0) return;
    __try {
        TickImpl();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_faulted, 1);
        InterlockedExchange(&g_enabled, 0);
    }
}

}

namespace AutoLureDash
{

BYTE* GroupPtr(size_t index)
{
    return g_groups + index * kGroupStride;
}

bool RushPermissionAllowed()
{
    return LauncherGate::GetRushPermission() == 2;
}

void ResetDashState()
{
    InterlockedExchange(&g_phase, 0);
    InterlockedExchange(&g_groupCount, 0);
    InterlockedExchange(&g_groupIndex, 0);
    InterlockedExchange(&g_scanNextTick, 0);
}

void ResetForWorldChange()
{
    ResetDashState();
    InterlockedExchange(&g_nextTick, 0);
    InterlockedExchange(&g_originalNextTick, 0);
    InterlockedExchange(&g_hasWaiting, 0);
    InterlockedExchange(&g_hasMoveReady, 0);
    InterlockedExchange(&g_waitingNoRush, 0);
    InterlockedExchange(&g_action, 1);
    std::memset(g_groups, 0, sizeof(g_groups));
}

uint32_t ReadGroupU32(BYTE* group, size_t offset)
{
    return ReadU32Unaligned(group + offset);
}

void WriteGroupU32(BYTE* group, size_t offset, uint32_t value)
{
    std::memcpy(group + offset, &value, sizeof(value));
}

void SendPacketWithEcx(uint32_t ecxValue, uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push opcode
        call sendAddress
    }
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteDashLog(const wchar_t* text)
{
    GameLog::Write(kLogFormat, text);
}

bool IsMarchFreeExhausted()
{
    return AlBattle::g_marchFreeKnown == 0 || AlBattle::g_marchFree <= 0;
}

void WriteNoMarchFreeLogOnce()
{
    if (InterlockedCompareExchange(&g_noMarchFreeLogShown, 1, 0) == 0) {
        if (AlBattle::g_marchFreeKnown == 0) {
            static const wchar_t unknownMessage[] = {
                0x884C, 0x8ECD, 0x6B21, 0x6578, 0x672A, 0x77E5, 0x0000
            };
            WriteDashLog(unknownMessage);
            return;
        }
        static const wchar_t message[] = {
            0x6C92, 0x6709, 0x5269, 0x9918, 0x7A81, 0x9032, 0x6B21, 0x6578, 0x0000
        };
        WriteDashLog(message);
    }
}

void RefreshMarchFreeLogState()
{
    if (AlBattle::g_marchFreeKnown != 0 && AlBattle::g_marchFree > 0) {
        InterlockedExchange(&g_noMarchFreeLogShown, 0);
        InterlockedExchange(&g_noRetreatMarchFreeLogShown, 0);
    }
}

void WriteNoRetreatMarchFreeLogOnce()
{
    if (InterlockedCompareExchange(&g_noRetreatMarchFreeLogShown, 1, 0) == 0) {
        if (AlBattle::g_marchFreeKnown == 0) {
            static const wchar_t unknownMessage[] = {
                0x884C, 0x8ECD, 0x6B21, 0x6578, 0x672A, 0x77E5, 0x0000
            };
            WriteDashLog(unknownMessage);
            return;
        }
        static const wchar_t message[] = {
            0x6C92, 0x6709, 0x5269, 0x9918, 0x64A4, 0x9000, 0x6B21, 0x6578, 0x0000
        };
        WriteDashLog(message);
    }
}

void WriteMarchFreeBeforeDash()
{
    static const wchar_t format[] = {
        0x7A81, 0x9032, 0x5269, 0x9918, 0x6B21, 0x6578, 0xFF1A,
        0x0025, 0x006C, 0x0064, 0x0000
    };
    wchar_t message[64]{};
    std::swprintf(
        message,
        _countof(message),
        format,
        AlBattle::g_marchFree);
    WriteDashLog(message);
}

enum DashDiagReason : LONG
{
    kDiagTargetMissing = 1,
    kDiagWrongCity = 2,
    kDiagCountNoRush = 3,
    kDiagGroupCreated = 4,
    kDiagAllowOriginalWaiting = 5,
    kDiagAllowOriginalMove = 6,
    kDiagBlockOriginal = 7,
    kDiagSend1467 = 8,
    kDiagSend31E6 = 9,
    kDiagSend1483 = 10,
    kDiagSend1482 = 11,
    kDiagSkip1482 = 12,
    kDiagTargetFightingOrUnknown = 13,
};

const wchar_t* DashDiagReasonText(LONG reason)
{
    switch (reason) {
    case kDiagTargetMissing:
        return L"target_missing";
    case kDiagWrongCity:
        return L"wrong_city";
    case kDiagCountNoRush:
        return L"count_no_rush";
    case kDiagGroupCreated:
        return L"group_created";
    case kDiagAllowOriginalWaiting:
        return L"allow_original_waiting";
    case kDiagAllowOriginalMove:
        return L"allow_original_move";
    case kDiagBlockOriginal:
        return L"block_original";
    case kDiagSend1467:
        return L"send_1467";
    case kDiagSend31E6:
        return L"send_31E6";
    case kDiagSend1483:
        return L"send_1483";
    case kDiagSend1482:
        return L"send_1482";
    case kDiagSkip1482:
        return L"skip_1482";
    case kDiagTargetFightingOrUnknown:
        return L"target_fighting_or_unknown";
    default:
        return L"unknown";
    }
}

void WriteDashDiag(LONG reason, uint32_t current, uint32_t target)
{
    if (!kEnableDashDiagLog) {
        return;
    }

    const DWORD now = GetTickCount();
    const LONG lastTick = g_diagLastTick;
    if (g_diagLastReason == reason &&
        g_diagLastCurrent == static_cast<LONG>(current) &&
        g_diagLastTarget == static_cast<LONG>(target) &&
        now - static_cast<DWORD>(lastTick) < 3000) {
        return;
    }

    InterlockedExchange(&g_diagLastReason, reason);
    InterlockedExchange(&g_diagLastCurrent, static_cast<LONG>(current));
    InterlockedExchange(&g_diagLastTarget, static_cast<LONG>(target));
    InterlockedExchange(&g_diagLastTick, static_cast<LONG>(now));

    wchar_t message[192]{};
    std::swprintf(
        message,
        _countof(message),
        L"DashDiag %s cur=%u target=%u last=%ld L=%ld R=%ld loc=%ld",
        DashDiagReasonText(reason),
        current,
        target,
        AlBattle::g_lastCity,
        AlBattle::g_leftCount,
        AlBattle::g_rightCount,
        AlBattle::g_location);
    WriteDashLog(message);
}

void ShowOptions()
{
    using ShowOptionsFn = void(__stdcall*)();
    ShowOptionsFn showOptions = reinterpret_cast<ShowOptionsFn>(g_mainBase + 0x4D810);
    showOptions();

    InterlockedExchange(&g_showFlag, 1);
    if (g_lureSwitch != 0) {
        WriteDashLog(g_fallbackSwitch != 0 ? kLogLureOnFallbackOn : kLogLureOnFallbackOff);
        return;
    }

    WriteDashLog(g_fallbackSwitch != 0 ? kLogLureOffFallbackOn : kLogLureOffFallbackOff);
}

bool GetTargetImpl(uintptr_t entry, uint32_t& current, uint32_t& target)
{
    current = ReadGameU16(entry + 0x30);

    const uint32_t activeIndex = ReadGameU32(g_mainBase + 0x2303EC);
    const uint32_t activeCount = ReadGameU32(g_mainBase + 0x2306C4);
    if (activeIndex >= activeCount) {
        return false;
    }

    uintptr_t containerList = ReadGameU32(g_mainBase + 0x2306C0);
    if (containerList == 0) {
        return false;
    }

    uintptr_t container = ReadGameU32(containerList + static_cast<uintptr_t>(activeIndex) * sizeof(uint32_t));
    if (container == 0) {
        return false;
    }

    const int32_t count = static_cast<int32_t>(ReadGameU32(container + 0x0C));
    if (count <= 0 || count > kMaxTargetNodes) {
        if (count > kMaxTargetNodes) {
            InterlockedIncrement(&g_invalidTargetCount);
        }
        return false;
    }

    uintptr_t entries = ReadGameU32(container + 0x08);
    if (entries == 0) {
        return false;
    }

    for (int32_t i = 0; i < count; ++i) {
        uintptr_t node = ReadGameU32(entries + static_cast<uintptr_t>(i) * sizeof(uint32_t));
        if (node == 0 || ReadGameU16(node) != static_cast<uint16_t>(current)) {
            continue;
        }

        ++i;
        if (i >= count) {
            return false;
        }

        node = ReadGameU32(entries + static_cast<uintptr_t>(i) * sizeof(uint32_t));
        if (node == 0) {
            return false;
        }

        target = ReadGameU16(node);
        g_targetTmp = target;
        return true;
    }

    return false;
}

bool GetTarget(uintptr_t entry, uint32_t& current, uint32_t& target)
{
    __try {
        return GetTargetImpl(entry, current, target);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedIncrement(&g_targetReadFaults);
        current = 0;
        target = 0;
        return false;
    }
}

BYTE* FindGroup(uint32_t current)
{
    const LONG count = g_groupCount;
    for (LONG i = 0; i < count; ++i) {
        BYTE* group = GroupPtr(static_cast<size_t>(i));
        if (ReadGroupU32(group, 0x00) == current) {
            return group;
        }
    }

    return nullptr;
}

BYTE* CreateGroup(uintptr_t entry, uint32_t current, uint32_t target)
{
    LONG count = g_groupCount;
    if (count >= static_cast<LONG>(kMaxGroups)) {
        return nullptr;
    }

    BYTE* group = GroupPtr(static_cast<size_t>(count));
    WriteGroupU32(group, 0x00, current);
    WriteGroupU32(group, 0x04, target);
    WriteGroupU32(group, 0x08, 0);
    WriteGroupU32(group, 0x0C, static_cast<uint32_t>(entry));
    InterlockedExchange(&g_groupCount, count + 1);
    return group;
}

bool CanDashFromCurrent(uint32_t current)
{
    return AlBattle::HasRushAdvantage();
}

void AddPayload(BYTE* group, uintptr_t entry)
{
    uint32_t count = ReadGroupU32(group, 0x08);
    if (count >= kMaxPayloadsPerGroup) {
        return;
    }

    BYTE* payload = group + 0x10 + count * 8;
    const uint32_t first = ReadGameU32(entry);
    const uint32_t second = ReadGameU32(entry + 0x04);
    std::memcpy(payload, &first, sizeof(first));
    std::memcpy(payload + 4, &second, sizeof(second));
    WriteGroupU32(group, kEntryArrayOffset + count * sizeof(uint32_t), static_cast<uint32_t>(entry));
    ++count;
    WriteGroupU32(group, 0x08, count);
}

void StateFix()
{
    InterlockedIncrement(&g_stateFixTick);
    if (ReadGameU32(g_mainBase + 0x2303E8) == 0) {
        return;
    }

    uintptr_t list = ReadGameU32(g_mainBase + 0x230644);
    if (list == 0) {
        return;
    }

    int32_t count = static_cast<int32_t>(ReadGameU32(g_mainBase + 0x230648));
    if (count <= 0) {
        return;
    }
    if (count > 5) {
        count = 5;
    }

    for (int32_t i = 0; i < count; ++i) {
        uintptr_t entry = ReadGameU32(list + static_cast<uintptr_t>(i) * sizeof(uint32_t));
        if (entry == 0 || ReadGameU32(entry + 0x1C) != 1 || ReadGameU32(entry + 0x44) != 0) {
            continue;
        }

        InterlockedIncrement(&g_stateFixWrite);
        InterlockedExchange(&g_stateFixLastIndex, i);
        InterlockedExchange(&g_stateFixLastEntry, static_cast<LONG>(entry));
        *reinterpret_cast<volatile uint32_t*>(entry + 0x1C) = 4;
    }
}

void BuildGroups()
{
    InterlockedExchange(&g_groupCount, 0);
    InterlockedExchange(&g_groupIndex, 0);
    InterlockedExchange(&g_waitingNoRush, 0);
    InterlockedExchange(&g_hasWaiting, 0);
    InterlockedExchange(&g_hasMoveReady, 0);
    std::memset(g_groups, 0, sizeof(g_groups));

    RefreshMarchFreeLogState();
    if (IsMarchFreeExhausted()) {
        WriteNoMarchFreeLogOnce();
        InterlockedExchange(&g_waitingNoRush, 1);
        return;
    }

    uintptr_t list = ReadGameU32(g_mainBase + 0x230644);
    if (list == 0) {
        return;
    }

    int32_t count = static_cast<int32_t>(ReadGameU32(g_mainBase + 0x230648));
    if (count <= 0) {
        return;
    }
    if (count > 20) {
        count = 20;
    }

    for (int32_t i = 0; i < count; ++i) {
        uintptr_t entry = ReadGameU32(list + static_cast<uintptr_t>(i) * sizeof(uint32_t));
        if (entry == 0) {
            continue;
        }

        const uint32_t state = ReadGameU32(entry + 0x1C);
        const uint32_t subState = ReadGameU32(entry + 0x20);
        const uint32_t flag44 = ReadGameU32(entry + 0x44);
        if (state == 4 ||
            state == 1 ||
            (state == 8 && subState == 5 && flag44 == 0)) {
            InterlockedExchange(&g_hasMoveReady, 1);
        }

        if (state != 2 || subState != 3) {
            continue;
        }
        InterlockedExchange(&g_hasWaiting, 1);

        uint32_t current = 0;
        uint32_t target = 0;
        if (!GetTarget(entry, current, target)) {
            WriteDashDiag(kDiagTargetMissing, current, target);
            continue;
        }

        if (g_slowLureSwitch != 0) {
            bool targetStateKnown = false;
            const bool targetIsFighting = WorldCityBattle::IsFighting(target, targetStateKnown);
            if (!targetStateKnown || targetIsFighting) {
                WriteDashDiag(kDiagTargetFightingOrUnknown, current, target);
                continue;
            }
        }

        const LONG lastCity = AlBattle::g_lastCity;
        if (lastCity != 0 && static_cast<uint32_t>(lastCity) != current) {
            WriteDashDiag(kDiagWrongCity, current, target);
        }

        if (!AlBattle::HasRushAdvantage()) {
            WriteDashDiag(kDiagCountNoRush, current, target);
            InterlockedExchange(&g_waitingNoRush, 1);
            continue;
        }

        BYTE* group = FindGroup(current);
        if (!group) {
            group = CreateGroup(entry, current, target);
        }
        if (group) {
            AddPayload(group, entry);
            WriteDashDiag(kDiagGroupCreated, current, target);
        }
    }

    if (g_groupCount != 0) {
        InterlockedExchange(&g_phase, 1);
        InterlockedExchange(&g_nextTick, 0);
    }
}

void SetNextPhase(LONG phase)
{
    InterlockedExchange(&g_nextTick, static_cast<LONG>(GetTickCount() + kPhaseGapMs));
    InterlockedExchange(&g_phase, phase);
}

void FinishAll()
{
    ResetDashState();
    InterlockedExchange(&g_scanNextTick, static_cast<LONG>(GetTickCount() + kIdleScanMs));
    *reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x230FE0) = 0;
    InterlockedExchange(&g_originalNextTick, 0);
    InterlockedExchange(&g_action, 1);
}

void AllowOriginalThrottled()
{
    const DWORD now = GetTickCount();
    if (now < static_cast<DWORD>(g_originalNextTick)) {
        InterlockedExchange(&g_action, 0);
        return;
    }

    InterlockedExchange(&g_originalNextTick, static_cast<LONG>(now + kIdleScanMs));
    InterlockedExchange(&g_action, 1);
}

void ScheduleNextIdleScan()
{
    InterlockedExchange(
        &g_scanNextTick,
        static_cast<LONG>(GetTickCount() + kIndependentScanMs));
}

void AdvanceToNextGroup()
{
    const LONG nextIndex = g_groupIndex + 1;
    InterlockedExchange(&g_groupIndex, nextIndex);
    if (nextIndex >= g_groupCount) {
        FinishAll();
        return;
    }
    SetNextPhase(5);
}

void Send1483(BYTE* group)
{
    RefreshMarchFreeLogState();
    if (IsMarchFreeExhausted()) {
        WriteNoMarchFreeLogOnce();
        FinishAll();
        return;
    }

    const uint32_t current = ReadGroupU32(group, 0x00);
    const uint32_t target = ReadGroupU32(group, 0x04);
    if (g_slowLureSwitch != 0) {
        bool targetStateKnown = false;
        const bool targetIsFighting = WorldCityBattle::IsFighting(target, targetStateKnown);
        if (!targetStateKnown || targetIsFighting) {
            WriteDashDiag(kDiagTargetFightingOrUnknown, current, target);
            AdvanceToNextGroup();
            return;
        }
    }

    std::memset(g_dashBuffer, 0, sizeof(g_dashBuffer));
    g_dashBuffer[3] = static_cast<BYTE>(ReadGroupU32(group, 0x00));
    g_dashBuffer[4] = 0;

    uint32_t count = ReadGroupU32(group, 0x08);
    if (count > kMaxPayloadsPerGroup) {
        count = static_cast<uint32_t>(kMaxPayloadsPerGroup);
    }
    g_dashBuffer[5] = static_cast<BYTE>(count);

    const BYTE* source = group + 0x10;
    BYTE* destination = g_dashBuffer + 0x06;
    for (uint32_t i = 0; i < count; ++i) {
        std::memcpy(destination, source, 8);
        source += 8;
        destination += 8;
    }

    uint32_t targetBlock = 0;
    std::memcpy(destination, &targetBlock, sizeof(targetBlock));
    destination[3] = static_cast<BYTE>(ReadGroupU32(group, 0x04));

    const uint32_t payloadLength = count * 8 + 10;
    if (AlBattle::g_marchFreeKnown != 0) {
        WriteMarchFreeBeforeDash();
    }
    WriteDashDiag(kDiagSend1483, ReadGroupU32(group, 0x00), ReadGroupU32(group, 0x04));
    SendPacketWithEcx(ReadGroupU32(group, 0x0C), 0x1483, g_dashBuffer, payloadLength);
    if (AlBattle::g_marchFreeKnown != 0 && AlBattle::g_marchFree > 0) {
        InterlockedDecrement(&AlBattle::g_marchFree);
    }

    InterlockedExchange(&g_nextTick, static_cast<LONG>(GetTickCount() + kFallbackCheckMs));
    InterlockedExchange(&g_phase, 6);
}

void Check1482(BYTE* group)
{
    uint32_t count = ReadGroupU32(group, 0x08);
    if (count > kMaxPayloadsPerGroup) {
        count = static_cast<uint32_t>(kMaxPayloadsPerGroup);
    }

    if (g_fallbackSwitch != 0 && count != 0) {
        const uint32_t current = ReadGroupU32(group, 0x00);
        bool allEntriesStillCurrent = true;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t entry = ReadGroupU32(group, kEntryArrayOffset + i * sizeof(uint32_t));
            if (entry == 0 || ReadGameU16(entry + 0x30) != static_cast<uint16_t>(current)) {
                allEntriesStillCurrent = false;
                break;
            }
        }

        const uint32_t ecxValue = ReadGroupU32(group, 0x0C);
        if (allEntriesStillCurrent && ecxValue != 0) {
            RefreshMarchFreeLogState();
            if (IsMarchFreeExhausted()) {
                WriteNoRetreatMarchFreeLogOnce();
                WriteDashDiag(kDiagSkip1482, current, ReadGroupU32(group, 0x04));
            } else {
                WriteDashDiag(kDiagSend1482, current, ReadGroupU32(group, 0x04));
                SendPacketWithEcx(ecxValue, 0x1482, g_dashBuffer, count * 8 + 10);
                if (AlBattle::g_marchFreeKnown != 0 && AlBattle::g_marchFree > 0) {
                    InterlockedDecrement(&AlBattle::g_marchFree);
                }
            }
        } else {
            WriteDashDiag(kDiagSkip1482, current, ReadGroupU32(group, 0x04));
        }
    }

    AdvanceToNextGroup();
}

void SendCurrentPhase()
{
    const DWORD now = GetTickCount();
    if (now < static_cast<DWORD>(g_nextTick)) {
        return;
    }

    const LONG groupIndex = g_groupIndex;
    if (groupIndex >= g_groupCount) {
        FinishAll();
        return;
    }

    BYTE* group = GroupPtr(static_cast<size_t>(groupIndex));
    const uint32_t ecxValue = ReadGroupU32(group, 0x0C);
    switch (g_phase) {
    case 1:
        WriteDashDiag(kDiagSend1467, ReadGroupU32(group, 0x00), ReadGroupU32(group, 0x04));
        SendPacketWithEcx(ecxValue, 0x1467, nullptr, 0);
        SetNextPhase(3);
        break;
    case 3:
        WriteDashDiag(kDiagSend31E6, ReadGroupU32(group, 0x00), ReadGroupU32(group, 0x04));
        SendPacketWithEcx(ecxValue, 0x31E6, nullptr, 0);
        SetNextPhase(4);
        break;
    case 4:
        Send1483(group);
        break;
    case 5:
        InterlockedExchange(&g_phase, 1);
        break;
    case 6:
        Check1482(group);
        break;
    default:
        InterlockedExchange(&g_phase, 0);
        InterlockedExchange(&g_action, 1);
        break;
    }
}

void DashTickImpl()
{
    if (BloodBattleStatus::IsActive()) {
        ResetDashState();
        InterlockedExchange(&g_originalNextTick, 0);
        InterlockedExchange(&g_action, 0);
        return;
    }

    StateFix();
    InterlockedExchange(&g_action, 0);
    if (!RushPermissionAllowed()) {
        InterlockedExchange(&g_lureSwitch, 0);
        InterlockedExchange(&g_showFlag, 0);
        ResetDashState();
        InterlockedExchange(&g_originalNextTick, 0);
        InterlockedExchange(&g_action, 1);
        return;
    }

    if (ReadGameU32(g_mainBase + 0x230284) == 0) {
        InterlockedExchange(&g_showFlag, 0);
        ResetDashState();
        InterlockedExchange(&g_originalNextTick, 0);
        InterlockedExchange(&g_action, 1);
        return;
    }

    if (g_showFlag == 0) {
        ShowOptions();
    }

    if (ReadGameU32(g_mainBase + 0x23040C) == 0 || g_lureSwitch == 0) {
        ResetDashState();
        InterlockedExchange(&g_originalNextTick, 0);
        InterlockedExchange(&g_action, 1);
        return;
    }

    if (g_phase == 0) {
        const DWORD now = GetTickCount();
        if (now < static_cast<DWORD>(g_scanNextTick)) {
            AllowOriginalThrottled();
            return;
        }

        BuildGroups();
        if (g_groupCount == 0) {
            ScheduleNextIdleScan();
            if (g_waitingNoRush == 1 || g_hasWaiting == 1) {
                WriteDashDiag(kDiagAllowOriginalWaiting, 0, 0);
                ResetDashState();
                ScheduleNextIdleScan();
                InterlockedExchange(&g_action, 1);
                return;
            }
            if (g_hasMoveReady == 1) {
                WriteDashDiag(kDiagAllowOriginalMove, 0, 0);
                AllowOriginalThrottled();
                return;
            }
            if (ReadGameU32(g_mainBase + 0x2303E8) != 0) {
                WriteDashDiag(kDiagAllowOriginalMove, 0, 0);
                AllowOriginalThrottled();
                return;
            }
            WriteDashDiag(kDiagBlockOriginal, 0, 0);
            InterlockedExchange(&g_action, 0);
            return;
        }
    }

    SendCurrentPhase();
}

void RecordDashTickDuration(DWORD elapsed)
{
    InterlockedExchange(&g_dashTickLastDurationMs, static_cast<LONG>(elapsed));
    LONG observed = g_dashTickMaxDurationMs;
    while (elapsed > static_cast<DWORD>(observed)) {
        const LONG previous = InterlockedCompareExchange(
            &g_dashTickMaxDurationMs,
            static_cast<LONG>(elapsed),
            observed);
        if (previous == observed) {
            break;
        }
        observed = previous;
    }
}

__declspec(noinline) void __stdcall DashTick()
{
    if (InterlockedCompareExchange(&g_dashTickRunning, 1, 0) != 0) {
        InterlockedIncrement(&g_dashTickSkipped);
        return;
    }

    const DWORD started = GetTickCount();
    __try {
        DashTickImpl();
    }
    __finally {
        RecordDashTickDuration(GetTickCount() - started);
        InterlockedExchange(&g_dashTickRunning, 0);
    }
}

DWORD IndependentTimerInterval()
{
    return g_phase != 0 ? kPhaseGapMs : kIndependentScanMs;
}

__declspec(noinline) void __stdcall EnsureIndependentTimer(void* owner)
{
    if (!owner) {
        return;
    }

    HWND hwnd = *reinterpret_cast<HWND*>(reinterpret_cast<uintptr_t>(owner) + 0x20);
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    if (g_independentTimerHwnd == hwnd) {
        return;
    }

    if (g_independentTimerHwnd && IsWindow(g_independentTimerHwnd)) {
        KillTimer(g_independentTimerHwnd, kIndependentTimerId);
    }

    g_independentTimerHwnd = nullptr;
    if (SetTimer(hwnd, kIndependentTimerId, kIndependentScanMs, nullptr) != 0) {
        g_independentTimerHwnd = hwnd;
    }
}

__declspec(noinline) void __stdcall IndependentTimerTick(void* owner)
{
    if (!owner) {
        return;
    }

    HWND hwnd = *reinterpret_cast<HWND*>(reinterpret_cast<uintptr_t>(owner) + 0x20);
    if (!hwnd || !IsWindow(hwnd)) {
        g_independentTimerHwnd = nullptr;
        return;
    }

    KillTimer(hwnd, kIndependentTimerId);
    DashTick();
    BattleToken::Tick();
    ZhaoXianNaKe::Tick();
    ActivityLogin::Tick();
    TeamBattleReward::Tick();
    DianFengZhuLu::Tick();
    HuanJing::Tick();
    AutoOpenBox::ConfirmTick();
    NativeOptimization::Tick(g_mainBase);
    BarbarianBorrow::Pump();

    if (SetTimer(hwnd, kIndependentTimerId, IndependentTimerInterval(), nullptr) != 0) {
        g_independentTimerHwnd = hwnd;
    } else {
        g_independentTimerHwnd = nullptr;
    }
}

__declspec(noinline) void __stdcall IndependentTimerDispatch(void* owner, UINT_PTR timerId)
{
    if (timerId == kIndependentTimerId) {
        IndependentTimerTick(owner);
    } else if (timerId == AutoBattleOff::kTimerId) {
        AutoBattleOff::TimerTick(owner);
    }
}

bool BuildMainCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t action = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_action));
    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&TaskDispatch::SendTick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&BattleToken::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&ZhaoXianNaKe::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&ActivityLogin::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&TeamBattleReward::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&CrossJiudingReward::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&DianFengZhuLu::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&HuanJing::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&CrossLeagueSignup::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&CrossArenaSignup::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SupremeVote::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&AutoExpBook::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&AutoOpenBox::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&CountryDonate::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SupremeWash::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&CountryTransport::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SecretTreasure::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&AutoHighestRole::OnMainCycle)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&BarbarianBorrow::Tick)) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&DashTick)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendCmpDwordAbsImm8(code, action, 1) &&
        AppendJeShort(code, 0x0A) &&
        AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, base + 0x39280) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0xC3) &&
        AppendByte(code, 0x56) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&ShenBingPu::Tick)) &&
        AppendRel32Instruction(code, 0xE9, base + 0x351F6);
}

bool BuildGuardCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t action = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_action));
    return AppendCmpDwordAbsImm8(code, action, 1) &&
        AppendJeShort(code, 0x01) &&
        AppendByte(code, 0xC3) &&
        AppendFunctionPrologueWithStack(code, 0x0C) &&
        AppendRel32Instruction(code, 0xE9, base + 0x3B7A6);
}

bool BuildAutoWorldWarGuardCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t active = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(&BloodBattleStatus::g_bloodBattleActive));
    return AppendCmpDwordAbsImm8(code, active, 0) &&
        AppendJeShort(code, 6) &&
        AppendByte(code, 0xB8) &&
        AppendU32(code, 7000) &&
        AppendByte(code, 0xC3) &&
        AppendByte(code, 0x55) &&
        AppendByte(code, 0x8B) && AppendByte(code, 0xEC) &&
        AppendByte(code, 0x81) && AppendByte(code, 0xEC) &&
        AppendByte(code, 0x44) && AppendByte(code, 0x08) &&
        AppendByte(code, 0x00) && AppendByte(code, 0x00) &&
        AppendRel32Instruction(code, 0xE9, base + 0x3AA69);
}

bool BuildTimerDispatchCode(uintptr_t base, CodeBuffer& code)
{
    return AppendByte(code, 0x81) && AppendByte(code, 0x7C) && AppendByte(code, 0x24) && AppendByte(code, 0x04) &&
        AppendU32(code, static_cast<uint32_t>(kIndependentTimerId)) &&
        AppendJeShort(code, 0x0A) &&
        AppendByte(code, 0x81) && AppendByte(code, 0x7C) && AppendByte(code, 0x24) && AppendByte(code, 0x04) &&
        AppendU32(code, static_cast<uint32_t>(AutoBattleOff::kTimerId)) &&
        AppendJneShort(code, 0x13) &&
        AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendByte(code, 0xFF) && AppendByte(code, 0x74) && AppendByte(code, 0x24) && AppendByte(code, 0x28) &&
        AppendByte(code, 0x51) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&IndependentTimerDispatch)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0x33) && AppendByte(code, 0xC0) &&
        AppendRetImm16(code, 0x04) &&
        AppendOriginalFunctionPrologue(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x40325);
}

bool BuildTimerCode(uintptr_t base, CodeBuffer& code)
{
    return AppendRel32Instruction(code, 0xE8, base + 0x351F0) &&
        AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendPushEdi(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&EnsureIndependentTimer)) &&
        AppendPushEdi(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&AutoBattleOff::EnsureTimer)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendPushImm32(code, 0x4E20) &&
        AppendRel32Instruction(code, 0xE9, base + 0x403AF);
}

bool BuildConfigCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t readHits = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_configReadHits));
    const uint32_t lastStrike = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_configLastStrike));
    const uint32_t lureSwitch = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_lureSwitch));
    const uint32_t lastLure = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_configLastLure));
    const uint32_t fallbackSwitch = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_fallbackSwitch));
    const uint32_t lastFallback = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_configLastFallback));
    const uint32_t slowLureSwitch = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_slowLureSwitch));
    const uint32_t lastSlowLure = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_configLastSlowLure));

    return AppendByte(code, 0xFF) && AppendByte(code, 0xD6) &&
        AppendIncDwordPtrAbs(code, readHits) &&
        AppendMovDwordPtrAbsEax(code, lastStrike) &&
        AppendMovDwordPtrEbxOffsetEax(code, 0x24) &&
        AppendPushEdi(code) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kLureKey))) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kConfigSection))) &&
        AppendByte(code, 0xFF) && AppendByte(code, 0xD6) &&
        AppendMovDwordPtrAbsEax(code, lureSwitch) &&
        AppendMovDwordPtrAbsEax(code, lastLure) &&
        AppendPushEdi(code) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kFallbackKey))) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kConfigSection))) &&
        AppendByte(code, 0xFF) && AppendByte(code, 0xD6) &&
        AppendMovDwordPtrAbsEax(code, fallbackSwitch) &&
        AppendMovDwordPtrAbsEax(code, lastFallback) &&
        AppendPushEdi(code) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x01) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kSlowLureKey))) &&
        AppendPushImm32(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(kConfigSection))) &&
        AppendByte(code, 0xFF) && AppendByte(code, 0xD6) &&
        AppendMovDwordPtrAbsEax(code, slowLureSwitch) &&
        AppendMovDwordPtrAbsEax(code, lastSlowLure) &&
        AppendMovEaxDwordPtrAbs(code, lastStrike) &&
        AppendPopEdi(code) &&
        AppendPopEsi(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x4B7A2);
}

bool BuildTotalOnCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t showFlag = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_showFlag));
    return AppendMovDwordAbsImm32(code, showFlag, 0) &&
        AppendPushEdi(code) &&
        AppendMovEdiEcx(code) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendRel32Instruction(code, 0xE9, base + 0x401E5);
}

bool BuildResumeCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t showFlag = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_showFlag));
    return AppendMovDwordAbsImm32(code, showFlag, 0) &&
        AppendPushEdi(code) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x04) &&
        AppendMovEdiEcx(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x412F5);
}

}

namespace WorldTransition
{
enum WorldKind : LONG
{
    kUnknown = 0,
    kNormal = 1,
    kCross = 2,
    kDynasty = 3,
    kJiuDing = 4,
};

volatile LONG g_worldKind = kUnknown;

WorldKind ClassifyPacket(uint32_t packet)
{
    switch (packet) {
    case 0x1B33:
    case 0x1B36:
        return kNormal;
    case 0x2818:
    case 0x281B:
    case 0x3EF0:
    case 0x4545:
        return kCross;
    case 0x3B20:
    case 0x3B21:
        return kDynasty;
    case 0x4ECB:
    case 0x4ECD:
    case 0x4ECF:
    case 0x4ED0:
    case 0x4ED1:
    case 0x4ED2:
    case 0x4ED4:
    case 0x4ED5:
    case 0x4ED7:
    case 0x4ED9:
    case 0x4EDC:
    case 0x4EDE:
    case 0x4EE1:
    case 0x4EE4:
    case 0x4EE7:
        return kJiuDing;
    default:
        return kUnknown;
    }
}

void HandleRecvPacket(uint32_t opcode)
{
    const WorldKind nextKind = ClassifyPacket(opcode & 0xFFFF);
    if (nextKind == kUnknown) {
        return;
    }

    const LONG previousKind = InterlockedExchange(
        &g_worldKind,
        static_cast<LONG>(nextKind));
    if (previousKind == static_cast<LONG>(nextKind)) {
        return;
    }

    AlBattle::ResetForWorldChange();
    WorldCityBattle::ResetForWorldChange();
    AutoLureDash::ResetForWorldChange();
}

}

namespace LureSwitchUi
{
constexpr UINT kRushCheckboxId = 0x7B01;
constexpr UINT kRetreatCheckboxId = 0x7B02;
constexpr UINT kSlowLureCheckboxId = 0x7B03;
constexpr UINT kCloseAutoCheckboxId = 0x7B04;
constexpr UINT kBarbarianBorrowCheckboxId = 0x7B13;
constexpr UINT kPrivateMessage = 0x87B1;
constexpr UINT kTimerId = 0x87B3;

volatile LONG g_started = 0;
volatile LONG g_writeHits = 0;
volatile LONG g_writeFailures = 0;
volatile LONG g_defaultCreateHits = 0;
volatile LONG g_slowLureKeyReady = 0;
volatile LONG g_closeAutoKeyReady = 0;
volatile LONG g_barbarianBorrowKeyReady = 0;
HWND g_settingsHwnd = nullptr;
HWND g_parentHwnd = nullptr;
HWND g_lureAnchorHwnd = nullptr;
HWND g_killBoxAnchorHwnd = nullptr;
HWND g_rushCheckboxHwnd = nullptr;
HWND g_retreatCheckboxHwnd = nullptr;
HWND g_slowLureCheckboxHwnd = nullptr;
HWND g_closeAutoCheckboxHwnd = nullptr;
HWND g_barbarianBorrowCheckboxHwnd = nullptr;
WNDPROC g_oldProc = nullptr;
int g_rushX = 0;
int g_y = 0;
int g_killBoxY = 0;
int g_w = 0;
int g_h = 0;

const wchar_t kSettingsTitle[] = L"\x8A2D\x7F6E";
const wchar_t kLureAnchorText[] = L"\x51FA\x64CA\x8A98\x6575";
const wchar_t kKillBoxAnchorText[] = L"\x64CA\x6BBA\x5BF6\x7BB1";
const wchar_t kRushText[] = L"\x7A81\x9032";
const wchar_t kRetreatText[] = L"\x64A4\x9000";
const wchar_t kSlowLureText[] = L"\x6162\x7A81\x9032";
const wchar_t kCloseAutoText[] = L"\x95DC\x81EA\x52D5";
const wchar_t kBarbarianBorrowText[] = L"\u883B\u5340\u501F\u5175";

bool TryGetConfigPath(const wchar_t** pathOut)
{
    if (g_mainBase == 0 || !pathOut) {
        return false;
    }

    const uint32_t pathAddress = ReadGameU32(g_mainBase + 0x230280);
    if (pathAddress == 0) {
        return false;
    }

    const wchar_t* path = reinterpret_cast<const wchar_t*>(static_cast<uintptr_t>(pathAddress));
    __try {
        const uint32_t pathLength = *(reinterpret_cast<const uint32_t*>(path) - 3);
        if (pathLength == 0 || pathLength >= 1024 || path[pathLength] != L'\0') {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    *pathOut = path;
    return true;
}

bool PersistSwitch(const wchar_t* key, LONG value)
{
    const wchar_t* path = nullptr;
    if (!key || !TryGetConfigPath(&path)) {
        InterlockedIncrement(&g_writeFailures);
        return false;
    }

    __try {
        const wchar_t* text = value != 0 ? L"1" : L"0";
        if (!WritePrivateProfileStringW(AutoLureDash::kConfigSection, key, text, path)) {
            InterlockedIncrement(&g_writeFailures);
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedIncrement(&g_writeFailures);
        return false;
    }

    InterlockedIncrement(&g_writeHits);
    return true;
}

bool EnsureSwitchKey(const wchar_t* key, LONG defaultValue)
{
    const wchar_t* path = nullptr;
    if (!key || !TryGetConfigPath(&path)) {
        InterlockedIncrement(&g_writeFailures);
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            AutoLureDash::kConfigSection,
            key,
            missingMarker,
            value,
            static_cast<DWORD>(sizeof(value) / sizeof(value[0])),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (!missing) {
            return true;
        }

        const wchar_t* defaultText = defaultValue != 0 ? L"1" : L"0";
        if (!WritePrivateProfileStringW(AutoLureDash::kConfigSection, key, defaultText, path)) {
            InterlockedIncrement(&g_writeFailures);
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedIncrement(&g_writeFailures);
        return false;
    }

    InterlockedIncrement(&g_writeHits);
    InterlockedIncrement(&g_defaultCreateHits);
    return true;
}

void EnsureSlowLureKeyReady()
{
    if (g_slowLureKeyReady != 0) {
        return;
    }

    if (EnsureSwitchKey(AutoLureDash::kSlowLureKey, 1)) {
        InterlockedExchange(&g_slowLureKeyReady, 1);
    }
}

void EnsureCloseAutoKeyReady()
{
    if (g_closeAutoKeyReady != 0) {
        return;
    }

    if (!EnsureSwitchKey(AutoBattleOff::kConfigKey, 0)) {
        return;
    }

    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return;
    }

    const LONG value = GetPrivateProfileIntW(
        AutoLureDash::kConfigSection,
        AutoBattleOff::kConfigKey,
        0,
        path) != 0 ? 1 : 0;
    InterlockedExchange(&AutoBattleOff::g_enabled, value);
    AutoBattleOff::ResetSchedule();
    if (value != 0) {
        AutoBattleOff::StartTimer();
    } else {
        AutoBattleOff::StopTimer();
    }
    InterlockedExchange(&g_closeAutoKeyReady, 1);
}

void EnsureBarbarianBorrowKeyReady()
{
    if (g_barbarianBorrowKeyReady != 0) {
        return;
    }
    if (!EnsureSwitchKey(BarbarianBorrow::kConfigKey, 0)) {
        return;
    }
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return;
    }
    const LONG value = GetPrivateProfileIntW(
        AutoLureDash::kConfigSection,
        BarbarianBorrow::kConfigKey,
        0,
        path) != 0 ? 1 : 0;
    BarbarianBorrow::SetEnabled(value);
    InterlockedExchange(&g_barbarianBorrowKeyReady, 1);
}

void ApplyButtonStates()
{
    EnsureSlowLureKeyReady();
    EnsureCloseAutoKeyReady();
    EnsureBarbarianBorrowKeyReady();

    const bool rushAllowed = LauncherGate::GetRushPermission() == 2;
    if (!rushAllowed) {
        InterlockedExchange(&AutoLureDash::g_fallbackSwitch, 0);
        InterlockedExchange(&AutoLureDash::g_slowLureSwitch, 0);
        InterlockedExchange(&AutoBattleOff::g_enabled, 0);
        AutoBattleOff::StopTimer();
    }
    if (g_rushCheckboxHwnd && IsWindow(g_rushCheckboxHwnd)) {
        if (!rushAllowed) {
            InterlockedExchange(&AutoLureDash::g_lureSwitch, 0);
        }
        SendMessageW(
            g_rushCheckboxHwnd,
            BM_SETCHECK,
            AutoLureDash::g_lureSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
        EnableWindow(g_rushCheckboxHwnd, rushAllowed);
    }
    if (g_retreatCheckboxHwnd && IsWindow(g_retreatCheckboxHwnd)) {
        if (!rushAllowed) {
            InterlockedExchange(&AutoLureDash::g_fallbackSwitch, 0);
        }
        SendMessageW(
            g_retreatCheckboxHwnd,
            BM_SETCHECK,
            AutoLureDash::g_fallbackSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
        EnableWindow(g_retreatCheckboxHwnd, rushAllowed);
    }
    if (g_slowLureCheckboxHwnd && IsWindow(g_slowLureCheckboxHwnd)) {
        SendMessageW(
            g_slowLureCheckboxHwnd,
            BM_SETCHECK,
            AutoLureDash::g_slowLureSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
        EnableWindow(g_slowLureCheckboxHwnd, rushAllowed);
    }
    if (g_closeAutoCheckboxHwnd && IsWindow(g_closeAutoCheckboxHwnd)) {
        SendMessageW(
            g_closeAutoCheckboxHwnd,
            BM_SETCHECK,
            AutoBattleOff::g_enabled != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
        EnableWindow(g_closeAutoCheckboxHwnd, rushAllowed);
    }
    if (g_barbarianBorrowCheckboxHwnd && IsWindow(g_barbarianBorrowCheckboxHwnd)) {
        SendMessageW(
            g_barbarianBorrowCheckboxHwnd,
            BM_SETCHECK,
            BarbarianBorrow::g_enabled != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
        EnableWindow(g_barbarianBorrowCheckboxHwnd, TRUE);
    }
}

void SyncSwitchFromButton(UINT controlId)
{
    if (controlId == kRushCheckboxId && g_rushCheckboxHwnd && IsWindow(g_rushCheckboxHwnd)) {
        if (LauncherGate::GetRushPermission() != 2) {
            InterlockedExchange(&AutoLureDash::g_lureSwitch, 0);
            SendMessageW(g_rushCheckboxHwnd, BM_SETCHECK, BST_UNCHECKED, 0);
            EnableWindow(g_rushCheckboxHwnd, FALSE);
            return;
        }
        const LONG value = SendMessageW(g_rushCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
        InterlockedExchange(&AutoLureDash::g_lureSwitch, value);
        InterlockedExchange(&AutoLureDash::g_configLastLure, value);
        InterlockedExchange(&AutoLureDash::g_showFlag, 0);
        PersistSwitch(AutoLureDash::kLureKey, value);
    } else if (controlId == kRetreatCheckboxId && g_retreatCheckboxHwnd && IsWindow(g_retreatCheckboxHwnd)) {
        if (LauncherGate::GetRushPermission() != 2) {
            InterlockedExchange(&AutoLureDash::g_fallbackSwitch, 0);
            SendMessageW(g_retreatCheckboxHwnd, BM_SETCHECK, BST_UNCHECKED, 0);
            EnableWindow(g_retreatCheckboxHwnd, FALSE);
            return;
        }
        const LONG value = SendMessageW(g_retreatCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
        InterlockedExchange(&AutoLureDash::g_fallbackSwitch, value);
        InterlockedExchange(&AutoLureDash::g_configLastFallback, value);
        InterlockedExchange(&AutoLureDash::g_showFlag, 0);
        PersistSwitch(AutoLureDash::kFallbackKey, value);
    } else if (controlId == kSlowLureCheckboxId && g_slowLureCheckboxHwnd && IsWindow(g_slowLureCheckboxHwnd)) {
        if (LauncherGate::GetRushPermission() != 2) {
            InterlockedExchange(&AutoLureDash::g_slowLureSwitch, 0);
            SendMessageW(g_slowLureCheckboxHwnd, BM_SETCHECK, BST_UNCHECKED, 0);
            EnableWindow(g_slowLureCheckboxHwnd, FALSE);
            return;
        }
        const LONG value = SendMessageW(g_slowLureCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
        InterlockedExchange(&AutoLureDash::g_slowLureSwitch, value);
        InterlockedExchange(&AutoLureDash::g_configLastSlowLure, value);
        if (PersistSwitch(AutoLureDash::kSlowLureKey, value)) {
            InterlockedExchange(&g_slowLureKeyReady, 1);
        }
    } else if (controlId == kCloseAutoCheckboxId && g_closeAutoCheckboxHwnd && IsWindow(g_closeAutoCheckboxHwnd)) {
        if (LauncherGate::GetRushPermission() != 2) {
            InterlockedExchange(&AutoBattleOff::g_enabled, 0);
            AutoBattleOff::StopTimer();
            SendMessageW(g_closeAutoCheckboxHwnd, BM_SETCHECK, BST_UNCHECKED, 0);
            EnableWindow(g_closeAutoCheckboxHwnd, FALSE);
            return;
        }
        const LONG value = SendMessageW(g_closeAutoCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
        InterlockedExchange(&AutoBattleOff::g_enabled, value);
        if (value != 0) {
            AutoBattleOff::ResetSchedule();
            AutoBattleOff::StartTimer();
        } else {
            AutoBattleOff::StopTimer();
        }
        if (PersistSwitch(AutoBattleOff::kConfigKey, value)) {
            InterlockedExchange(&g_closeAutoKeyReady, 1);
        }
    } else if (controlId == kBarbarianBorrowCheckboxId &&
               g_barbarianBorrowCheckboxHwnd &&
               IsWindow(g_barbarianBorrowCheckboxHwnd)) {
        const LONG value = SendMessageW(
            g_barbarianBorrowCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
        BarbarianBorrow::SetEnabled(value);
        if (PersistSwitch(BarbarianBorrow::kConfigKey, value)) {
            InterlockedExchange(&g_barbarianBorrowKeyReady, 1);
        }
    }
}

LRESULT CALLBACK ParentWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_COMMAND) {
        const UINT controlId = LOWORD(wParam);
        if ((controlId == kRushCheckboxId || controlId == kRetreatCheckboxId ||
             controlId == kSlowLureCheckboxId || controlId == kCloseAutoCheckboxId ||
             controlId == kBarbarianBorrowCheckboxId) &&
            HIWORD(wParam) == BN_CLICKED) {
            SyncSwitchFromButton(controlId);
        }
    }

    if (message == WM_TIMER && wParam == kTimerId) {
        ApplyButtonStates();
        return 1;
    }

    if (message == kPrivateMessage && wParam == 1) {
        EnsureSwitchKey(AutoLureDash::kLureKey, 0);
        EnsureSwitchKey(AutoLureDash::kFallbackKey, 0);
        EnsureSlowLureKeyReady();
        EnsureCloseAutoKeyReady();
        EnsureBarbarianBorrowKeyReady();
        if (!g_rushCheckboxHwnd) {
            g_rushCheckboxHwnd = CreateWindowExW(
                0,
                L"Button",
                kRushText,
                0x50018003,
                g_rushX,
                g_y,
                g_w,
                g_h,
                g_parentHwnd,
                reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kRushCheckboxId)),
                nullptr,
                nullptr);
        }
        if (!g_retreatCheckboxHwnd) {
            g_retreatCheckboxHwnd = CreateWindowExW(
                0,
                L"Button",
                kRetreatText,
                0x50018003,
                g_rushX + g_w + 6,
                g_y,
                g_w,
                g_h,
                g_parentHwnd,
                reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kRetreatCheckboxId)),
                nullptr,
                nullptr);
        }
        if (!g_slowLureCheckboxHwnd) {
            g_slowLureCheckboxHwnd = CreateWindowExW(
                0,
                L"Button",
                kSlowLureText,
                0x50018003,
                g_rushX + (g_w + 6) * 2,
                g_y,
                g_w,
                g_h,
                g_parentHwnd,
                reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kSlowLureCheckboxId)),
                nullptr,
                nullptr);
        }
        if (!g_closeAutoCheckboxHwnd) {
            g_closeAutoCheckboxHwnd = CreateWindowExW(
                0,
                L"Button",
                kCloseAutoText,
                0x50018003,
                g_rushX + g_w + 6,
                g_killBoxY,
                g_w,
                g_h,
                g_parentHwnd,
                reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCloseAutoCheckboxId)),
                nullptr,
                nullptr);
        }
        if (!g_barbarianBorrowCheckboxHwnd) {
            g_barbarianBorrowCheckboxHwnd = CreateWindowExW(
                0,
                L"Button",
                kBarbarianBorrowText,
                0x50018003,
                g_rushX + (g_w + 6) * 2,
                g_killBoxY,
                g_w,
                g_h,
                g_parentHwnd,
                reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kBarbarianBorrowCheckboxId)),
                nullptr,
                nullptr);
        }

        HFONT font = reinterpret_cast<HFONT>(SendMessageW(g_lureAnchorHwnd, WM_GETFONT, 0, 0));
        if (font) {
            if (g_rushCheckboxHwnd) {
                SendMessageW(g_rushCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            if (g_retreatCheckboxHwnd) {
                SendMessageW(g_retreatCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            if (g_slowLureCheckboxHwnd) {
                SendMessageW(g_slowLureCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            if (g_closeAutoCheckboxHwnd) {
                SendMessageW(g_closeAutoCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            if (g_barbarianBorrowCheckboxHwnd) {
                SendMessageW(
                    g_barbarianBorrowCheckboxHwnd,
                    WM_SETFONT,
                    reinterpret_cast<WPARAM>(font),
                    TRUE);
            }
        }

        ApplyButtonStates();
        if (g_rushCheckboxHwnd) {
            ShowWindow(g_rushCheckboxHwnd, SW_SHOW);
        }
        if (g_retreatCheckboxHwnd) {
            ShowWindow(g_retreatCheckboxHwnd, SW_SHOW);
        }
        if (g_slowLureCheckboxHwnd) {
            ShowWindow(g_slowLureCheckboxHwnd, SW_SHOW);
        }
        if (g_closeAutoCheckboxHwnd) {
            ShowWindow(g_closeAutoCheckboxHwnd, SW_SHOW);
        }
        if (g_barbarianBorrowCheckboxHwnd) {
            ShowWindow(g_barbarianBorrowCheckboxHwnd, SW_SHOW);
        }
        SetTimer(g_parentHwnd, kTimerId, 1000, nullptr);
        return 1;
    }

    return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                     : DefWindowProcW(hwnd, message, wParam, lParam);
}

BOOL CALLBACK EnumChildProc(HWND hwnd, LPARAM)
{
    wchar_t text[64]{};
    GetWindowTextW(hwnd, text, static_cast<int>(sizeof(text) / sizeof(text[0])));
    if (std::wcscmp(text, kLureAnchorText) == 0) {
        g_lureAnchorHwnd = hwnd;
    } else if (std::wcscmp(text, kKillBoxAnchorText) == 0) {
        g_killBoxAnchorHwnd = hwnd;
    }
    return TRUE;
}

bool FindAndInstall()
{
    g_settingsHwnd = FindWindowW(nullptr, kSettingsTitle);
    if (!g_settingsHwnd) {
        return false;
    }

    g_lureAnchorHwnd = nullptr;
    g_killBoxAnchorHwnd = nullptr;
    EnumChildWindows(g_settingsHwnd, EnumChildProc, 0);
    if (!g_lureAnchorHwnd) {
        return false;
    }

    g_parentHwnd = GetParent(g_lureAnchorHwnd);
    if (!g_parentHwnd) {
        return false;
    }

    RECT lureRect{};
    if (!GetWindowRect(g_lureAnchorHwnd, &lureRect)) {
        return false;
    }
    POINT lurePoint{ lureRect.left, lureRect.top };
    ScreenToClient(g_parentHwnd, &lurePoint);
    g_y = lurePoint.y;
    g_w = lureRect.right - lureRect.left;
    g_h = lureRect.bottom - lureRect.top;
    g_rushX = lurePoint.x + g_w + 6;
    g_killBoxY = g_y + g_h + 6;

    if (g_killBoxAnchorHwnd) {
        RECT killBoxRect{};
        if (GetWindowRect(g_killBoxAnchorHwnd, &killBoxRect)) {
            POINT killBoxPoint{ killBoxRect.left, killBoxRect.top };
            ScreenToClient(g_parentHwnd, &killBoxPoint);
            g_rushX = killBoxPoint.x;
            g_killBoxY = killBoxPoint.y;
        }
    }

    g_oldProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_parentHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ParentWndProc)));
    if (!g_oldProc) {
        return false;
    }

    SendMessageW(g_parentHwnd, kPrivateMessage, 1, 0);
    return g_rushCheckboxHwnd && g_retreatCheckboxHwnd;
}

DWORD WINAPI SetupThread(LPVOID)
{
    for (int i = 0; i < 50; ++i) {
        if (FindAndInstall()) {
            return 0;
        }
        Sleep(100);
    }
    return 0;
}

void Start()
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, SetupThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
}

}

namespace LgfGuard
{

uintptr_t FindRoomPtr(uint32_t room)
{
    uintptr_t list = ReadGameU32(g_mainBase + 0x23097C);
    int32_t count = static_cast<int32_t>(ReadGameU32(g_mainBase + 0x230980));
    if (list == 0 || count <= 0) {
        return 0;
    }

    for (int32_t i = 0; i < count; ++i) {
        uintptr_t entry = ReadGameU32(list + static_cast<uintptr_t>(i) * sizeof(uint32_t));
        if (entry != 0 && ReadGameU32(entry + 0x04) == room) {
            return entry;
        }
    }

    return 0;
}

void CalcAvailableRoom()
{
    LONG room = g_allowedRoom;
    g_maxRoom = room;
    if (room <= 0) {
        return;
    }

    while (room > 0) {
        uintptr_t roomPtr = FindRoomPtr(static_cast<uint32_t>(room));
        if (roomPtr != 0) {
            const uint32_t capacity = ReadGameU32(roomPtr + 0x0C);
            if (capacity == 0 || ReadGameU32(roomPtr + 0x08) < capacity) {
                g_maxRoom = room;
                return;
            }
        }
        --room;
    }

    g_maxRoom = 0;
}

void CalcLevelMax()
{
    g_level = 0;
    g_allowedRoom = 0;
    g_maxRoom = 0;

    uintptr_t list = ReadGameU32(g_mainBase + 0x230520);
    int32_t count = static_cast<int32_t>(ReadGameU32(g_mainBase + 0x230524));
    if (list != 0 && count > 0) {
        for (int32_t i = 0; i < count; ++i) {
            uintptr_t prop = ReadGameU32(list + static_cast<uintptr_t>(i) * sizeof(uint32_t));
            if (prop != 0 && ReadGameU32(prop) == 0x194) {
                g_level = static_cast<LONG>(ReadGameU32(prop + 0x04));
                break;
            }
        }
    }

    const LONG level = g_level;
    if (level >= 160) {
        g_allowedRoom = 6;
    } else if (level >= 150) {
        g_allowedRoom = 5;
    } else if (level >= 140) {
        g_allowedRoom = 4;
    } else if (level >= 130) {
        g_allowedRoom = 3;
    } else if (level >= 110) {
        g_allowedRoom = 2;
    } else if (level >= 90) {
        g_allowedRoom = 1;
    }

    CalcAvailableRoom();
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteStatusLog()
{
    const LONG current = static_cast<LONG>(ReadGameU32(g_mainBase + 0x230970));
    const LONG allowed = g_allowedRoom;
    const LONG maxRoom = g_maxRoom;
    if (allowed != maxRoom) {
        const LONG nextRoom = maxRoom + 1;
        const wchar_t* message = kLogFullGo;
        if (current >= maxRoom) {
            message = kLogAtBest;
        }
        GameLog::Write(kLogFullFormat, g_level, current, allowed, maxRoom, nextRoom, allowed, message);
    } else {
        const wchar_t* message = current < maxRoom ? kLogGoMax : kLogAtMax;
        GameLog::Write(kLogFormat, g_level, current, allowed, maxRoom, message);
    }
}

void WriteActionLog()
{
    GameLog::Write(kLogActionFormat, g_blockRoom, g_blockSlot);
}

__declspec(noinline) void __stdcall MainHook()
{
    if (g_enabled == 0 || ReadGameU32(g_mainBase + 0x23033C) == 0) {
        return;
    }

    CalcLevelMax();
    if (g_fastSent != 0) {
        const LONG currentRoom = static_cast<LONG>(ReadGameU32(g_mainBase + 0x230970));
        if (currentRoom >= g_fastRoom) {
            InterlockedExchange(&g_fastSent, 0);
            InterlockedExchange(&g_fastRoom, 0);
            InterlockedExchange(&g_fastSlot, 0);
        }
    }

    const LONG current = static_cast<LONG>(ReadGameU32(g_mainBase + 0x230970));
    const LONG maxRoom = g_maxRoom;
    const LONG allowed = g_allowedRoom;
    if (current == g_lastCurrent && maxRoom == g_lastMax && allowed == g_lastAllowed) {
        return;
    }

    g_lastCurrent = current;
    g_lastMax = maxRoom;
    g_lastAllowed = allowed;
    WriteStatusLog();
}

void Send3970(uint32_t room, uint32_t slot)
{
    using Send3970Fn = void(__stdcall*)(uint32_t, uint32_t);
    Send3970Fn send3970 = reinterpret_cast<Send3970Fn>(g_mainBase + 0x4AC90);
    send3970(room, slot);
}

__declspec(noinline) void __stdcall Slot396FHook(uint32_t slot, uintptr_t roomEntry, const BYTE* payload)
{
    if (!payload || roomEntry == 0 || payload[4] != 1) {
        return;
    }

    *reinterpret_cast<volatile uint32_t*>(roomEntry + 0x18) = slot;
    const uint32_t room = ReadGameU32(roomEntry + 0x04);
    InterlockedExchange(&g_fastSlot, static_cast<LONG>(slot));
    InterlockedExchange(&g_fastRoom, static_cast<LONG>(room));

    if (g_enabled == 0 || ReadGameU32(g_mainBase + 0x23033C) == 0) {
        return;
    }

    if (g_fastSent == 0) {
        CalcLevelMax();
        if (static_cast<LONG>(room) <= g_maxRoom) {
            InterlockedExchange(&g_fastSent, 1);
            Send3970(room, slot);
        }
    }

    if (g_fastSent != 0) {
        *reinterpret_cast<volatile uint32_t*>(roomEntry + 0x18) = 0;
        *reinterpret_cast<volatile uint32_t*>(roomEntry) = 1;
    }
}

__declspec(noinline) void __stdcall Guard396DHook(uint32_t room)
{
    g_blockRoom = static_cast<LONG>(room);
    g_shouldBlock = 0;
    if (g_enabled == 0) {
        return;
    }

    CalcLevelMax();
    if (static_cast<LONG>(room) > g_maxRoom) {
        g_shouldBlock = 1;
    }
}

__declspec(noinline) void __stdcall Guard3970Hook(uint32_t room, uint32_t slot)
{
    g_blockRoom = static_cast<LONG>(room);
    g_blockSlot = static_cast<LONG>(slot);
    g_shouldBlock = 0;
    if (g_enabled == 0) {
        return;
    }

    CalcLevelMax();
    if (static_cast<LONG>(room) > g_maxRoom) {
        g_shouldBlock = 1;
        return;
    }

    WriteActionLog();
}

bool BuildMainCode(uintptr_t base, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&MainHook)) &&
        AppendPopad(code) &&
        AppendCmpDwordAbsImm8(code, static_cast<uint32_t>(base + 0x23033C), 0) &&
        AppendRel32Instruction(code, 0xE9, base + 0x37157);
}

bool Build396FSlotCode(uintptr_t base, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendPushEsi(code) &&
        AppendPushEbx(code) &&
        AppendPushEax(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&Slot396FHook)) &&
        AppendPopad(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x48581);
}

bool Build396DCode(uintptr_t base, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendPushDwordPtrEspOffset(code, 0x24) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&Guard396DHook)) &&
        AppendPopad(code) &&
        AppendCmpDwordAbsImm8(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shouldBlock)), 0) &&
        AppendJneShort(code, 0x0B) &&
        AppendFunctionPrologueWithStack(code, 0x0C) &&
        AppendRel32Instruction(code, 0xE9, base + 0x4AC36) &&
        AppendRetImm16(code, 0x08);
}

bool Build3970Code(uintptr_t base, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendPushDwordPtrEspOffset(code, 0x28) &&
        AppendPushDwordPtrEspOffset(code, 0x28) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&Guard3970Hook)) &&
        AppendPopad(code) &&
        AppendCmpDwordAbsImm8(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shouldBlock)), 0) &&
        AppendJneShort(code, 0x0B) &&
        AppendFunctionPrologueWithStack(code, 0x10) &&
        AppendRel32Instruction(code, 0xE9, base + 0x4AC96) &&
        AppendRetImm16(code, 0x08);
}

}

namespace DailySign
{

void SendDailySignPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void WriteDailySignLog(const wchar_t* text)
{
    GameLog::Write(kDailySignLogFormat, text);
}

uint32_t BuildDailySignBonusPayload(uint32_t index)
{
    using BonusPayloadFn = uint32_t(__stdcall*)(uint32_t);
    BonusPayloadFn buildPayload = *reinterpret_cast<BonusPayloadFn*>(g_mainBase + 0x1C4930);
    return buildPayload ? buildPayload(index) : 0;
}

void SendDailySignQuery(bool updateTick)
{
    if (updateTick) {
        InterlockedExchange(&g_dailySignLastQuery, static_cast<LONG>(GetGameTick()));
    }
    SendDailySignPacket(0x4EFF, nullptr, 0);
}

void SendDailySignNow()
{
    SendDailySignPacket(0x4F03, nullptr, 0);
    WriteDailySignLog(kDailySignLogDaily);
}

void SendDailySignBonus(uint32_t index)
{
    g_dailySignBonusPayload = BuildDailySignBonusPayload(index);
    SendDailySignPacket(0x4F02, &g_dailySignBonusPayload, sizeof(g_dailySignBonusPayload));
    WriteDailySignLog(kDailySignLogBonus);
}

bool ParseDailySignPayload(const BYTE* payload, uint32_t payloadLength)
{
    constexpr size_t kMinimumPayloadLength = 0x13;
    constexpr size_t kMaximumScanOffsets = 0x900;
    constexpr size_t kPatternLength = 12;

    if (!payload || payloadLength < kMinimumPayloadLength) {
        return false;
    }

    if (payload[0x12] == 1) {
        InterlockedExchange(&g_dailySignNeedSign, 1);
    }

    LONG bonusBits = 0;
    const uint32_t thresholds[] = {
        0x02000000,
        0x05000000,
        0x08000000,
        0x0C000000,
        0x10000000,
        0x14000000,
        0x1A000000,
    };

    size_t scanOffsets = static_cast<size_t>(payloadLength) - (kPatternLength - 1);
    if (scanOffsets > kMaximumScanOffsets) {
        scanOffsets = kMaximumScanOffsets;
    }

    for (uint32_t day = 1; day <= 7; ++day) {
        const uint32_t dayValue = day << 24;
        for (size_t offset = 0; offset < scanOffsets; ++offset) {
            const BYTE* cursor = payload + offset;
            if (ReadU32Unaligned(cursor) == dayValue &&
                ReadU32Unaligned(cursor + 4) == thresholds[day - 1] &&
                ReadU32Unaligned(cursor + 8) == 0x02000000) {
                bonusBits |= 1 << (day - 1);
                break;
            }
        }
    }

    InterlockedExchange(&g_dailySignBonusBits, bonusBits);
    return true;
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) != 0x4F05) {
        return;
    }

    if (ParseDailySignPayload(payload, payloadLength)) {
        InterlockedExchange(&g_dailySignLastQuery, static_cast<LONG>(GetGameTick()));
    }
}

__declspec(noinline) void __stdcall DailySignSendHook()
{
    if (ReadGameU32(g_mainBase + 0x230314) == 0) {
        return;
    }

    const DWORD now = GetGameTick();
    const DWORD lastQuery = static_cast<DWORD>(g_dailySignLastQuery);
    if (lastQuery == 0 || now - lastQuery > 0x00200B20) {
        InterlockedExchange(&g_dailySignLastQuery, static_cast<LONG>(now));
        SendDailySignQuery(false);
    }

    if (g_dailySignNeedSign == 1) {
        SendDailySignNow();
        InterlockedExchange(&g_dailySignNeedSign, 0);
    }

    LONG bits = g_dailySignBonusBits;
    for (uint32_t day = 1; day <= 7; ++day) {
        const LONG mask = 1 << (day - 1);
        if ((bits & mask) == 0) {
            continue;
        }

        SendDailySignBonus(day);
        LONG current = 0;
        do {
            current = g_dailySignBonusBits;
        } while (InterlockedCompareExchange(&g_dailySignBonusBits, current & ~mask, current) != current);
        bits &= ~mask;
    }
}

}

namespace PrizePool
{

uint32_t BuildPayload(uint32_t value)
{
    using BuildPayloadFn = uint32_t(__stdcall*)(uint32_t);
    BuildPayloadFn buildPayload = *reinterpret_cast<BuildPayloadFn*>(g_mainBase + 0x1C4930);
    return buildPayload ? buildPayload(value) : 0;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void WriteLog(const wchar_t* text)
{
    GameLog::Write(kLogFormat, text);
}

void SendAction(BYTE action)
{
    g_payload[0] = BuildPayload(static_cast<uint32_t>(g_id));
    g_payload[1] = 0;
    reinterpret_cast<BYTE*>(g_payload)[4] = action;
    SendPacket(0x3EA5, g_payload, 5);
}

void SendQuery()
{
    SendPacket(0x25EE, kQueryPayload, sizeof(kQueryPayload));
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    constexpr uint32_t kMinimumPayloadLength = 0x21B;
    if ((opcode & 0xFFFF) != 0x3EA4 || !payload ||
        payloadLength < kMinimumPayloadLength) {
        return;
    }

    InterlockedIncrement(&g_router3Ea4Hits);
    InterlockedExchange(&g_id, static_cast<LONG>(BuildPayload(ReadU32Unaligned(payload))));
    InterlockedExchange(&g_count, static_cast<LONG>(payload[0x215]));
    InterlockedExchange(&g_state, static_cast<LONG>(payload[0x21A]));
    const LONG switchValue = static_cast<LONG>(ReadGameU32(g_mainBase + 0x230388));
    InterlockedExchange(&g_routerSwitchSeen, switchValue);
    if (switchValue != 0) {
        InterlockedExchange(&g_pending, 1);
        InterlockedIncrement(&g_routerPendingSets);
    }
    InterlockedExchange(&SharedRecvRouter::g_clearStackArg, 1);
}

__declspec(noinline) void __stdcall SendHook()
{
    if (ReadGameU32(g_mainBase + 0x230388) == 0) {
        InterlockedExchange(&g_pending, 0);
        return;
    }

    const DWORD now = GetGameTick();
    g_now = now;

    const DWORD lastQuery = static_cast<DWORD>(g_lastQuery);
    if (lastQuery == 0 || now - lastQuery > 0x00200B20) {
        InterlockedExchange(&g_lastQuery, static_cast<LONG>(now));
        SendQuery();
        return;
    }

    if (g_id == 0) {
        return;
    }

    if (g_pending == 0) {
        return;
    }

    if ((static_cast<BYTE>(g_state) == 0xFF)) {
        if (g_count == 0) {
            return;
        }

        SendAction(1);
        SendAction(2);
        InterlockedExchange(&g_count, 0);
        InterlockedExchange(&g_pending, 0);
        WriteLog(kLogCase);
        return;
    }

    SendAction(2);
    InterlockedExchange(&g_pending, 0);
    WriteLog(kLogCase);
}

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

}

namespace WeeklyReward
{

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteRecvLog()
{
    GameLog::Write(kRecvLogFormat, static_cast<uint32_t>(g_activity));
}

void WriteRewardLog()
{
    GameLog::Write(kRewardLogFormat, static_cast<uint32_t>(g_rewardNextIndex));
}

void FindNextPattern(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedExchange(&g_nextData, -1);
    if (!payload || payloadLength < 8) {
        return;
    }

    for (uint32_t offset = 0; offset <= payloadLength - 8; ++offset) {
        if (ReadU32Unaligned(payload + offset) == 0x09007D7B) {
            InterlockedExchange(&g_nextData, static_cast<LONG>(ReadU32Unaligned(payload + offset + 4)));
            return;
        }
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) != 0x4BB0 || !payload) {
        return;
    }

    InterlockedExchange(&g_recvLen, static_cast<LONG>(payloadLength));
    std::memset(g_packetDump, 0, sizeof(g_packetDump));

    const uint32_t packetLength = payloadLength + 4;
    g_packetDump[0] = static_cast<BYTE>((packetLength >> 8) & 0xFF);
    g_packetDump[1] = static_cast<BYTE>(packetLength & 0xFF);
    g_packetDump[2] = 0x4B;
    g_packetDump[3] = 0xB0;

    const uint32_t copyLength = payloadLength < 0x7FC ? payloadLength : 0x7FC;
    if (copyLength != 0) {
        std::memcpy(g_packetDump + 4, payload, copyLength);
    }

    if (payloadLength >= 4) {
        const uint32_t activity = (static_cast<uint32_t>(payload[2]) << 8) + payload[3];
        InterlockedExchange(&g_activity, static_cast<LONG>(activity));
        WriteRecvLog();
    }

    FindNextPattern(payload, payloadLength);
    if (g_nextData == -1 || g_nextData == g_lastSentData) {
        return;
    }

    InterlockedExchange(&g_pendingNext, 1);
    InterlockedExchange(&g_cmdSendNext, 1);
}

void ResetRewardScanState()
{
    InterlockedExchange(&g_rewardCmdSend, 0);
    InterlockedExchange(&g_rewardCount, 0);
    InterlockedExchange(&g_rewardCandidateCount, 0);
    for (size_t i = 0; i < sizeof(g_rewardStates) / sizeof(g_rewardStates[0]); ++i) {
        InterlockedExchange(&g_rewardStates[i], 0);
    }
}

void ScanRewards()
{
    ResetRewardScanState();
    if (g_packetDump[2] != 0x4B || g_packetDump[3] != 0xB0) {
        return;
    }

    const uint32_t recvLen = static_cast<uint32_t>(g_recvLen);
    if (recvLen < 5) {
        return;
    }

    uint32_t scanLength = recvLen - 4;
    if (scanLength > 0x7FC) {
        scanLength = 0x7FC;
    }
    BYTE* cursor = g_packetDump + 4;
    for (uint32_t remaining = scanLength; remaining != 0; --remaining, ++cursor) {
        if (ReadU32Unaligned(cursor) != 0x0000007D) {
            continue;
        }

        const uint32_t state = cursor[4];
        if (state < 1 || state > 3 || g_rewardCount >= 7) {
            continue;
        }

        const LONG rewardIndex = g_rewardCount;
        InterlockedExchange(&g_rewardStates[rewardIndex], static_cast<LONG>(state));
        if (state == 2 && g_rewardCmdSend != 1) {
            const LONG oneBasedIndex = rewardIndex + 1;
            // CE [weekly_packet_dump+12] uses hex notation: +0x12.
            const LONG rewardId = static_cast<LONG>(g_packetDump[0x12]) + rewardIndex;
            InterlockedExchange(&g_rewardNextIndex, oneBasedIndex);
            if (rewardId != g_rewardLastSentId) {
                InterlockedExchange(&g_rewardNextId, rewardId);
                InterlockedExchange(&g_rewardCmdSend, 1);
            }
        }

        InterlockedIncrement(&g_rewardCount);
        InterlockedIncrement(&g_rewardCandidateCount);
    }
}

void SendQuery()
{
    InterlockedExchange(&g_lastQueryTick, static_cast<LONG>(GetGameTick()));
    InterlockedExchange(&g_cmdSendNext, 0);
    InterlockedExchange(&g_pendingNext, 0);
    InterlockedExchange(&g_lastSentData, -1);
    InterlockedExchange(&g_rewardLastSentId, -1);
    SendPacket(0x4BAF, nullptr, 0);
}

void SendNext()
{
    InterlockedExchange(&g_cmdSendNext, 0);
    InterlockedExchange(&g_pendingNext, 0);
    g_nextPayload = static_cast<uint32_t>(g_nextData);
    SendPacket(0x4BB1, &g_nextPayload, sizeof(g_nextPayload));
    InterlockedExchange(&g_lastSentData, static_cast<LONG>(g_nextPayload));
}

void SendReward()
{
    InterlockedExchange(&g_rewardCmdSend, 0);
    g_rewardPayload = 0;
    reinterpret_cast<BYTE*>(&g_rewardPayload)[3] = static_cast<BYTE>(g_rewardNextId);
    SendPacket(0x4BB2, &g_rewardPayload, sizeof(g_rewardPayload));
    g_packetDump[2] = 0;
    g_packetDump[3] = 0;
    InterlockedExchange(&g_rewardLastSentId, g_rewardNextId);
    WriteRewardLog();
}

__declspec(noinline) void __stdcall SendHook()
{
    if (ReadGameU32(g_mainBase + 0x2303B0) == 0) {
        InterlockedExchange(&g_lastQueryTick, 0);
        InterlockedExchange(&g_cmdSendNext, 0);
        InterlockedExchange(&g_pendingNext, 0);
        InterlockedExchange(&g_rewardCmdSend, 0);
        return;
    }

    ScanRewards();
    if (g_rewardCmdSend == 1) {
        SendReward();
        return;
    }

    if (g_cmdSendNext == 1) {
        SendNext();
        return;
    }

    const DWORD now = GetGameTick();
    const DWORD lastQuery = static_cast<DWORD>(g_lastQueryTick);
    if (lastQuery == 0 || now - lastQuery >= kQueryInterval) {
        SendQuery();
    }
}

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

}

namespace Jrnt
{

void SendPacketWithEcx(uint32_t ecxValue, uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    const uintptr_t sendAddress = g_mainBase + 0x4A360;
    __asm {
        mov ecx, ecxValue
        push payloadLength
        push payload
        push opcode
        call sendAddress
    }
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteLog(const wchar_t* text)
{
    GameLog::Write(reinterpret_cast<const wchar_t*>(g_mainBase + 0x1FE56C), text);
}

void ResetState()
{
    InterlockedExchange(&g_pendingOpen, 0);
    InterlockedExchange(&g_bribeTaskActive, 0);
    InterlockedExchange(&g_bribeTaskTarget, 0);
    InterlockedExchange(&g_bribeTaskSchedule, 0);
    for (size_t i = 0; i < 3; ++i) {
        g_ids[i] = 0xFFFFFFFF;
        g_claimPending[i] = 0;
    }
}

void SendQuery()
{
    SendPacketWithEcx(static_cast<uint32_t>(g_this), 0x4F34, &g_payloadZero, 0);
}

void SendOpen()
{
    SendPacketWithEcx(static_cast<uint32_t>(g_this), 0x4F37, &g_payload4F37, 1);
}

void SendClaim(uint32_t id)
{
    g_payload4F36 = 0;
    BYTE* const payload = reinterpret_cast<BYTE*>(&g_payload4F36);
    payload[0] = static_cast<BYTE>((id >> 24) & 0xFF);
    payload[1] = static_cast<BYTE>((id >> 16) & 0xFF);
    payload[2] = static_cast<BYTE>((id >> 8) & 0xFF);
    payload[3] = static_cast<BYTE>(id & 0xFF);
    SendPacketWithEcx(static_cast<uint32_t>(g_this), 0x4F36, &g_payload4F36, sizeof(g_payload4F36));
}

void Tick()
{
    InterlockedExchange(&g_didWork, 0);

    if (g_pendingOpen == 1) {
        WriteLog(kLogOpen);
        SendOpen();
        InterlockedExchange(&g_pendingOpen, 0);
        InterlockedExchange(&g_didWork, 1);
        return;
    }

    for (size_t i = 0; i < 3; ++i) {
        if (g_claimPending[i] != 1) {
            continue;
        }

        WriteLog(kLogClaim);
        SendClaim(g_ids[i]);
        g_claimPending[i] = 0;
        InterlockedExchange(&g_didWork, 1);
        return;
    }
}

uint16_t ReadBe16(const BYTE* data)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(data[0]) << 8) | data[1]);
}

uint32_t ReadBe32(const BYTE* data)
{
    return (static_cast<uint32_t>(data[0]) << 24) |
        (static_cast<uint32_t>(data[1]) << 16) |
        (static_cast<uint32_t>(data[2]) << 8) |
        static_cast<uint32_t>(data[3]);
}

bool SkipUtf(const BYTE*& cursor, const BYTE* end)
{
    if (cursor + 2 > end) {
        return false;
    }
    const uint16_t length = ReadBe16(cursor);
    cursor += 2;
    if (cursor + length > end) {
        return false;
    }
    cursor += length;
    return true;
}

bool ReadUtfView(const BYTE*& cursor, const BYTE* end, const BYTE*& text, uint16_t& length)
{
    if (cursor + 2 > end) {
        return false;
    }

    length = ReadBe16(cursor);
    cursor += 2;
    if (cursor + length > end) {
        return false;
    }

    text = cursor;
    cursor += length;
    return true;
}

bool BytesEqual(const BYTE* text, uint16_t length, const BYTE* expected, size_t expectedLength)
{
    return text && length == expectedLength && std::memcmp(text, expected, expectedLength) == 0;
}

bool BytesContain(const BYTE* text, uint16_t length, const BYTE* needle, size_t needleLength)
{
    if (!text || !needle || needleLength == 0 || length < needleLength) {
        return false;
    }

    const size_t lastOffset = static_cast<size_t>(length) - needleLength;
    for (size_t offset = 0; offset <= lastOffset; ++offset) {
        if (std::memcmp(text + offset, needle, needleLength) == 0) {
            return true;
        }
    }
    return false;
}

bool ParseAsciiUInt(const BYTE* text, uint16_t length, uint32_t& value)
{
    if (!text || length == 0) {
        return false;
    }

    uint32_t parsed = 0;
    for (uint16_t i = 0; i < length; ++i) {
        const BYTE ch = text[i];
        if (ch < '0' || ch > '9') {
            return false;
        }

        const uint32_t digit = static_cast<uint32_t>(ch - '0');
        if (parsed > (0x7FFFFFFFu - digit) / 10u) {
            return false;
        }
        parsed = parsed * 10u + digit;
    }

    value = parsed;
    return true;
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) != 0x4F35 || !payload || payloadLength < 4) {
        return;
    }

    InterlockedExchange(&g_pendingOpen, 0);
    InterlockedExchange(&g_bribeTaskActive, 0);
    InterlockedExchange(&g_bribeTaskTarget, 0);
    InterlockedExchange(&g_bribeTaskSchedule, 0);
    for (size_t i = 0; i < 3; ++i) {
        g_ids[i] = 0xFFFFFFFF;
        g_claimPending[i] = 0;
    }

    const BYTE* cursor = payload;
    const BYTE* const end = payload + payloadLength;
    const uint32_t boxCount = ReadBe32(cursor);
    cursor += 4;
    if (boxCount != 0) {
        InterlockedExchange(&g_pendingOpen, 1);
    }

    if (cursor + 2 > end) {
        return;
    }
    const uint16_t taskCount = ReadBe16(cursor);
    cursor += 2;

    size_t pendingIndex = 0;
    bool bribeTaskActive = false;
    uint32_t bribeTaskTarget = 0;
    uint32_t bribeTaskSchedule = 0;
    for (uint16_t task = 0; task < taskCount; ++task) {
        if (cursor + 4 > end) {
            return;
        }
        const uint32_t taskId = ReadBe32(cursor);
        cursor += 4;

        const BYTE* taskName = nullptr;
        const BYTE* taskDescription = nullptr;
        const BYTE* taskTargetText = nullptr;
        const BYTE* taskScheduleText = nullptr;
        uint16_t taskNameLength = 0;
        uint16_t taskDescriptionLength = 0;
        uint16_t taskTargetLength = 0;
        uint16_t taskScheduleLength = 0;
        if (!ReadUtfView(cursor, end, taskName, taskNameLength) ||
            !ReadUtfView(cursor, end, taskDescription, taskDescriptionLength) ||
            !ReadUtfView(cursor, end, taskTargetText, taskTargetLength) ||
            !ReadUtfView(cursor, end, taskScheduleText, taskScheduleLength) ||
            cursor + 8 > end) {
            return;
        }

        cursor += 4; // rewardBox
        const uint32_t taskState = ReadBe32(cursor);
        cursor += 4;
        if (!SkipUtf(cursor, end)) {
            return;
        }

        const bool isBribeTask =
            BytesEqual(taskName, taskNameLength, kBribeTaskName, sizeof(kBribeTaskName)) ||
            BytesContain(taskDescription,
                taskDescriptionLength,
                kBribeTaskDescription,
                sizeof(kBribeTaskDescription));
        uint32_t parsedTarget = 0;
        uint32_t parsedSchedule = 0;
        if (isBribeTask &&
            ParseAsciiUInt(taskTargetText, taskTargetLength, parsedTarget) &&
            ParseAsciiUInt(taskScheduleText, taskScheduleLength, parsedSchedule)) {
            const bool thisTaskActive = parsedTarget > 0 && parsedSchedule < parsedTarget;
            if (thisTaskActive || !bribeTaskActive) {
                bribeTaskTarget = parsedTarget;
                bribeTaskSchedule = parsedSchedule;
            }
            bribeTaskActive = bribeTaskActive || thisTaskActive;
        }

        if (taskState == 1 && pendingIndex < 3) {
            g_ids[pendingIndex] = taskId;
            g_claimPending[pendingIndex] = 1;
            ++pendingIndex;
        }
    }

    if (!SkipUtf(cursor, end) || cursor != end) {
        return;
    }

    InterlockedExchange(&g_bribeTaskTarget, static_cast<LONG>(bribeTaskTarget));
    InterlockedExchange(&g_bribeTaskSchedule, static_cast<LONG>(bribeTaskSchedule));
    InterlockedIncrement(&g_bribeSnapshotGeneration);
    InterlockedExchange(&g_bribeTaskActive, bribeTaskActive ? 1 : 0);
}

bool ConsumeBribePermission()
{
    if (g_mainBase == 0 || ReadGameU32(g_mainBase + 0x230358) == 0) {
        return false;
    }
    if (InterlockedCompareExchange(&g_bribeTaskActive, 0, 0) != 1) {
        return false;
    }

    const LONG target = InterlockedCompareExchange(&g_bribeTaskTarget, 0, 0);
    const LONG schedule = InterlockedCompareExchange(&g_bribeTaskSchedule, 0, 0);
    if (target <= 0 || schedule < 0 || schedule >= target) {
        return false;
    }

    const LONG generation = InterlockedCompareExchange(&g_bribeSnapshotGeneration, 0, 0);
    const LONG consumed = InterlockedCompareExchange(&g_bribeConsumedGeneration, 0, 0);
    if (generation == 0 || consumed == generation) {
        return false;
    }

    return InterlockedCompareExchange(&g_bribeConsumedGeneration, generation, consumed) == consumed;
}

__declspec(noinline) void __stdcall RunNativeBribeIfAllowed()
{
    if (!ConsumeBribePermission()) {
        return;
    }

    using NativeBribeFn = void(__cdecl*)();
    NativeBribeFn nativeBribe = reinterpret_cast<NativeBribeFn>(g_mainBase + 0x39640);
    nativeBribe();
}

__declspec(noinline) void __stdcall SendHook()
{
    if (ReadGameU32(g_mainBase + 0x230358) == 0) {
        ResetState();
        return;
    }

    Tick();
    if (g_didWork == 1) {
        return;
    }

    SendQuery();
}

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendMovDwordPtrAbsEcx(code, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_this))) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

__declspec(noinline) bool BuildBribeGateCode(uintptr_t base, CodeBuffer& code)
{
    VMP_VIRT("Bribe.BuildGateCode");
    const BYTE expectedCall[] = { 0xE8, 0x82, 0x42, 0x00, 0x00 };
    const bool built =
        std::memcmp(reinterpret_cast<const void*>(base + 0x353B9),
            expectedCall,
            sizeof(expectedCall)) == 0 &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&RunNativeBribeIfAllowed)) &&
        AppendPopad(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x353BE);
    VMP_END();
    return built;
}

}

namespace Xyfp
{

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteBattleLog()
{
    GameLog::Write(kLogBattleFormat, static_cast<uint32_t>(g_candidateStage));
}

void WriteSweepLog()
{
    GameLog::Write(kLogSweepFormat, 1);
}

void WriteClaimLog(uint32_t layerId, uint32_t stageIndex)
{
    GameLog::Write(kLogClaimFormat, layerId, stageIndex);
}

void SendClaim(uint32_t layerId, uint32_t stageId, uint32_t stageIndex)
{
    BYTE payload[8]{};
    payload[0] = static_cast<BYTE>((layerId >> 24) & 0xFF);
    payload[1] = static_cast<BYTE>((layerId >> 16) & 0xFF);
    payload[2] = static_cast<BYTE>((layerId >> 8) & 0xFF);
    payload[3] = static_cast<BYTE>(layerId & 0xFF);
    payload[4] = static_cast<BYTE>((stageId >> 24) & 0xFF);
    payload[5] = static_cast<BYTE>((stageId >> 16) & 0xFF);
    payload[6] = static_cast<BYTE>((stageId >> 8) & 0xFF);
    payload[7] = static_cast<BYTE>(stageId & 0xFF);
    WriteClaimLog(layerId, stageIndex);
    SendPacket(0x4C85, payload, sizeof(payload));
}

void SendSweep()
{
    g_payload4C87[3] = static_cast<BYTE>(g_day);
    g_payload4C87[7] = 5;
    g_payload4C87[0x0B] = 1;
    WriteSweepLog();
    SendPacket(0x4C87, g_payload4C87, sizeof(g_payload4C87));
}

void SendBattle()
{
    g_payload4C86[3] = static_cast<BYTE>(g_day);
    g_payload4C86[7] = static_cast<BYTE>(g_candidateStage);
    g_payload145A[2] = static_cast<BYTE>(g_day);
    g_payload145A[3] = static_cast<BYTE>(g_candidateStage);
    std::memcpy(g_payload145A + 7, g_payload8s, sizeof(g_payload8s));
    WriteBattleLog();
    SendPacket(0x4C86, g_payload4C86, sizeof(g_payload4C86));
    SendPacket(0x145A, g_payload145A, sizeof(g_payload145A));
}

struct PanelState
{
    uint32_t layerId = 0;
    uint32_t openFlag = 0;
    uint32_t stamina = 0;
    uint32_t stageCount = 0;
    uint32_t stageIds[kMaxPatterns]{};
    uint32_t stageStates[kMaxPatterns]{};
    uint32_t stageRewardStates[kMaxPatterns]{};
};

bool ReadPanelByte(const BYTE* payload, uint32_t payloadLength, uint32_t& offset, uint32_t& value)
{
    if (offset >= payloadLength) {
        return false;
    }
    value = payload[offset++];
    return true;
}

bool ReadPanelBe16(const BYTE* payload, uint32_t payloadLength, uint32_t& offset, uint32_t& value)
{
    if (offset > payloadLength || payloadLength - offset < 2) {
        return false;
    }
    value = ReadBe16Unaligned(payload + offset);
    offset += 2;
    return true;
}

bool ReadPanelBe32(const BYTE* payload, uint32_t payloadLength, uint32_t& offset, uint32_t& value)
{
    if (offset > payloadLength || payloadLength - offset < 4) {
        return false;
    }
    value = ReadBe32Unaligned(payload + offset);
    offset += 4;
    return true;
}

bool SkipPanelUtf(const BYTE* payload, uint32_t payloadLength, uint32_t& offset)
{
    uint32_t textLength = 0;
    if (!ReadPanelBe16(payload, payloadLength, offset, textLength) ||
        textLength > payloadLength - offset) {
        return false;
    }
    offset += textLength;
    return true;
}

bool SkipPanelBonusList(const BYTE* payload, uint32_t payloadLength, uint32_t& offset)
{
    uint32_t count = 0;
    if (!ReadPanelBe16(payload, payloadLength, offset, count)) {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t ignored = 0;
        if (!ReadPanelBe16(payload, payloadLength, offset, ignored) ||
            !ReadPanelBe32(payload, payloadLength, offset, ignored) ||
            !SkipPanelUtf(payload, payloadLength, offset)) {
            return false;
        }
    }
    return true;
}

bool ParsePanel(const BYTE* payload, uint32_t payloadLength, PanelState& panel)
{
    if (!payload || payloadLength < 15) {
        return false;
    }

    uint32_t offset = 0;
    uint32_t ignored = 0;
    if (!ReadPanelBe32(payload, payloadLength, offset, panel.layerId) ||
        !ReadPanelByte(payload, payloadLength, offset, panel.openFlag) ||
        !SkipPanelUtf(payload, payloadLength, offset) ||
        !ReadPanelBe32(payload, payloadLength, offset, ignored) ||
        !ReadPanelBe32(payload, payloadLength, offset, panel.stamina) ||
        !ReadPanelBe32(payload, payloadLength, offset, ignored)) {
        return false;
    }

    uint32_t layerCount = 0;
    if (!ReadPanelBe16(payload, payloadLength, offset, layerCount)) {
        return false;
    }
    for (uint32_t i = 0; i < layerCount; ++i) {
        if (!ReadPanelBe32(payload, payloadLength, offset, ignored) ||
            !SkipPanelUtf(payload, payloadLength, offset) ||
            !ReadPanelByte(payload, payloadLength, offset, ignored) ||
            !SkipPanelUtf(payload, payloadLength, offset)) {
            return false;
        }
    }

    uint32_t totalStages = 0;
    if (!ReadPanelBe16(payload, payloadLength, offset, totalStages)) {
        return false;
    }
    for (uint32_t i = 0; i < totalStages; ++i) {
        uint32_t stageId = 0;
        uint32_t state = 0;
        uint32_t rewardState = 0;
        if (!ReadPanelBe32(payload, payloadLength, offset, stageId) ||
            !SkipPanelUtf(payload, payloadLength, offset) ||
            !SkipPanelUtf(payload, payloadLength, offset) ||
            !SkipPanelUtf(payload, payloadLength, offset) ||
            !ReadPanelBe32(payload, payloadLength, offset, ignored) ||
            !ReadPanelBe32(payload, payloadLength, offset, state) ||
            !ReadPanelBe32(payload, payloadLength, offset, rewardState) ||
            !SkipPanelBonusList(payload, payloadLength, offset) ||
            !SkipPanelBonusList(payload, payloadLength, offset) ||
            !SkipPanelBonusList(payload, payloadLength, offset) ||
            !SkipPanelUtf(payload, payloadLength, offset)) {
            return false;
        }
        if (panel.stageCount < kMaxPatterns) {
            const size_t index = panel.stageCount;
            panel.stageIds[index] = stageId;
            panel.stageStates[index] = state;
            panel.stageRewardStates[index] = rewardState;
            ++panel.stageCount;
        }
    }
    return true;
}

struct ClaimTarget
{
    bool found = false;
    uint32_t stageId = 0;
    uint32_t stageIndex = 0;
};

bool RetryReady(LONG tick, DWORD now)
{
    return tick == 0 ||
        static_cast<LONG>(now - static_cast<DWORD>(tick)) >= 0;
}

ClaimTarget FindClaimTarget(const PanelState& panel, DWORD now)
{
    ClaimTarget target;
    if (panel.openFlag == 0 || panel.layerId < 1 || panel.layerId > kMaxLayers) {
        return target;
    }

    for (uint32_t i = 0; i < panel.stageCount; ++i) {
        volatile LONG* sentTick = &g_claimSentTick[panel.layerId - 1][i];
        if (panel.stageRewardStates[i] != 1) {
            InterlockedExchange(sentTick, 0);
            continue;
        }
        if (RetryReady(*sentTick, now)) {
            target.found = true;
            target.stageId = panel.stageIds[i];
            target.stageIndex = i + 1;
            break;
        }
    }
    return target;
}

void ParsePayload(const BYTE* payload, uint32_t payloadLength)
{
    PanelState panel;
    const bool panelParsed = ParsePanel(payload, payloadLength, panel);
    if (!payload || payloadLength < 15) {
        return;
    }

    const DWORD now = GetGameTick();
    const bool claimArmed = InterlockedExchange(&g_claimActionArmed, 0) != 0;
    if (panelParsed) {
        InterlockedExchange(&g_stageCount, static_cast<LONG>(panel.stageCount));
        for (size_t i = 0; i < kMaxPatterns; ++i) {
            g_stageIds[i] = panel.stageIds[i];
            g_stageStates[i] = panel.stageStates[i];
            g_stageRewardStates[i] = panel.stageRewardStates[i];
        }

        const ClaimTarget claim = FindClaimTarget(panel, now);
        if (claim.found) {
            if (!claimArmed) {
                return;
            }
            SendClaim(panel.layerId, claim.stageId, claim.stageIndex);
            InterlockedExchange(
                &g_claimSentTick[panel.layerId - 1][claim.stageIndex - 1],
                static_cast<LONG>(now));
            return;
        }
    }

    InterlockedExchange(&g_day, payload[0x03]);
    InterlockedExchange(&g_stamina, payload[0x0E]);
    InterlockedExchange(&g_patternCount, 0);
    InterlockedExchange(&g_payload8Count, 0);
    InterlockedExchange(&g_candidateStage, 0);
    InterlockedExchange(&g_clearCount, 0);
    std::memset(g_payload8s, 0, sizeof(g_payload8s));

    const uint32_t scanLimit = payloadLength - 14;
    for (uint32_t offset = 0; offset <= scanLimit;) {
        const BYTE* cursor = payload + offset;
        if (ReadU32Unaligned(cursor) != 0x0000302E || cursor[4] != 0x27) {
            ++offset;
            continue;
        }

        const LONG patternIndex = g_patternCount;
        if (patternIndex >= static_cast<LONG>(kMaxPatterns)) {
            break;
        }

        InterlockedExchange(&g_patternCount, patternIndex + 1);
        std::memcpy(g_payload8s + patternIndex * 8, cursor, 8);
        InterlockedIncrement(&g_payload8Count);

        const BYTE after5 = cursor[9];
        if (after5 == 1) {
            InterlockedIncrement(&g_clearCount);
        }
        if (g_candidateStage == 0 && after5 == 0) {
            InterlockedExchange(&g_candidateStage, patternIndex + 1);
        }

        if (g_patternCount >= static_cast<LONG>(kMaxPatterns)) {
            break;
        }
        offset += 5;
    }

    if (g_stamina == 0 || g_patternCount < static_cast<LONG>(kMaxPatterns)) {
        return;
    }
    if (g_clearCount == static_cast<LONG>(kMaxPatterns)) {
        SendSweep();
        return;
    }
    if (g_payload8Count >= static_cast<LONG>(kMaxPatterns) && g_candidateStage != 0) {
        SendBattle();
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    const uint32_t op = opcode & 0xFFFF;
    if (op != 0x4C84 && op != 0x844C) {
        return;
    }

    ParsePayload(payload, payloadLength);
}

__declspec(noinline) void __stdcall SendHook()
{
    if (ReadGameU32(g_mainBase + 0x230370) == 0) {
        return;
    }

    InterlockedExchange(&g_claimActionArmed, 1);
    SendPacket(0x4C83, &g_payload4C83, sizeof(g_payload4C83));
}

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

}

namespace PersonalTask
{

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteLog(const wchar_t* text)
{
    GameLog::Write(reinterpret_cast<const wchar_t*>(g_mainBase + 0x1FE56C), text);
}

const wchar_t* SelectPromoLog()
{
    if (g_level == 0x32) {
        return kLogPromoHigh;
    }
    if (g_level == 0x33) {
        return kLogPromoFinal;
    }

    return kLogPromoMid;
}

const wchar_t* SelectSmallLog(size_t index)
{
    if (index >= 3) {
        index = 0;
    }

    if (g_level == 0x32) {
        return kLogSmallHigh[index];
    }
    if (g_level == 0x33) {
        return kLogSmallFinal[index];
    }

    return kLogSmallMid[index];
}

void ResetPending()
{
    InterlockedExchange(&g_pendingPromo, 0);
    for (size_t i = 0; i < 3; ++i) {
        g_claimPending[i] = 0;
    }
}

void SendQuery()
{
    SendPacket(0x4E60, &g_payloadZero, 0);
}

void SendPromo()
{
    SendPacket(0x4E63, &g_payloadZero, 0);
}

void SendClaim(size_t index)
{
    if (index >= 3) {
        return;
    }

    g_payload4E62 = static_cast<uint32_t>(g_rewardIds[index]) << 16;
    SendPacket(0x4E62, &g_payload4E62, sizeof(g_payload4E62));
}

bool HasPendingClaim()
{
    return g_claimPending[0] == 1 || g_claimPending[1] == 1 || g_claimPending[2] == 1;
}

void Tick()
{
    InterlockedExchange(&g_didWork, 0);

    if (g_pendingPromo == 1) {
        if (g_level == 0x33) {
            InterlockedExchange(&g_pendingPromo, 0);
            InterlockedExchange(&g_didWork, 1);
            return;
        }

        WriteLog(SelectPromoLog());
        SendPromo();
        InterlockedExchange(&g_pendingPromo, 0);
        InterlockedExchange(&g_didWork, 1);
        return;
    }

    for (size_t i = 0; i < 3; ++i) {
        if (g_claimPending[i] != 1) {
            continue;
        }

        WriteLog(SelectSmallLog(i));
        SendClaim(i);
        g_claimPending[i] = 0;
        InterlockedExchange(&g_didWork, 1);
        return;
    }
}

uint32_t CountMatchingTail(const BYTE* payload, uint32_t payloadLength, uint16_t tail)
{
    uint32_t count = 0;
    for (uint32_t offset = 2; offset <= payloadLength - 4; ++offset) {
        if (payload[offset] != 0 || payload[offset + 1] != 0x14) {
            continue;
        }

        uint16_t candidate = 0;
        std::memcpy(&candidate, payload + offset + 2, sizeof(candidate));
        if (candidate == tail) {
            ++count;
        }
    }

    return count;
}

void ScanRewardIds(const BYTE* payload, uint32_t payloadLength)
{
    size_t rewardIndex = 0;
    for (uint32_t offset = 2; offset <= payloadLength - 4; ++offset) {
        if (payload[offset] != 0 || payload[offset + 1] != 0x14) {
            continue;
        }
        if (rewardIndex >= 3) {
            continue;
        }

        uint16_t tail = 0;
        std::memcpy(&tail, payload + offset + 2, sizeof(tail));
        if (CountMatchingTail(payload, payloadLength, tail) < 3) {
            continue;
        }

        g_rewardIds[rewardIndex] = static_cast<uint16_t>(payload[offset - 2] | (payload[offset - 1] << 8));
        g_rewardValid[rewardIndex] = 1;
        ++rewardIndex;
    }
}

void ScanClaimStatus(const BYTE* payload, uint32_t payloadLength)
{
    size_t statusIndex = 0;
    for (uint32_t offset = 1; offset <= payloadLength - 4; ++offset) {
        if (payload[offset] != 0 ||
            payload[offset + 1] != 0x03 ||
            payload[offset + 2] != 0 ||
            payload[offset + 3] != 0xC8) {
            continue;
        }

        if (statusIndex < 3 &&
            payload[offset - 1] == 2 &&
            g_rewardValid[statusIndex] == 1) {
            g_claimPending[statusIndex] = 1;
        }
        ++statusIndex;
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) != 0x4E61 || !payload || payloadLength < 0x0E) {
        return;
    }

    if (g_pendingPromo == 1 || HasPendingClaim()) {
        return;
    }

    InterlockedExchange(&g_pendingPromo, 0);
    for (size_t i = 0; i < 4; ++i) {
        g_rewardIds[i] = 0;
        g_rewardValid[i] = 0;
        g_claimPending[i] = 0;
    }

    InterlockedExchange(&g_level, payload[3]);
    if (payload[0x0D] == 3) {
        InterlockedExchange(&g_pendingPromo, 1);
        return;
    }

    ScanRewardIds(payload, payloadLength);
    ScanClaimStatus(payload, payloadLength);
}

__declspec(noinline) void __stdcall SendHook()
{
    if (ReadGameU32(g_mainBase + 0x23028C) == 0) {
        ResetPending();
        return;
    }

    Tick();
    if (g_didWork == 1) {
        return;
    }

    SendQuery();
}

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&SendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

}

namespace TaskDispatch
{

struct Reader
{
    const BYTE* cursor;
    const BYTE* end;

    bool CanRead(size_t bytes) const
    {
        return cursor && end && cursor <= end && bytes <= static_cast<size_t>(end - cursor);
    }

    bool ReadU16(uint32_t& value)
    {
        if (!CanRead(2)) {
            InterlockedExchange(&g_parseError, 1);
            value = 0;
            return false;
        }

        value = (static_cast<uint32_t>(cursor[0]) << 8) | cursor[1];
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) {
            InterlockedExchange(&g_parseError, 1);
            value = 0;
            return false;
        }

        value = (static_cast<uint32_t>(cursor[0]) << 24) |
            (static_cast<uint32_t>(cursor[1]) << 16) |
            (static_cast<uint32_t>(cursor[2]) << 8) |
            cursor[3];
        cursor += 4;
        return true;
    }

    bool Skip(size_t bytes)
    {
        if (!CanRead(bytes)) {
            InterlockedExchange(&g_parseError, 1);
            return false;
        }

        cursor += bytes;
        return true;
    }

    bool SkipString()
    {
        uint32_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool Copy(TaskId& id)
    {
        if (!CanRead(sizeof(id.bytes))) {
            InterlockedExchange(&g_parseError, 1);
            return false;
        }

        std::memcpy(id.bytes, cursor, sizeof(id.bytes));
        cursor += sizeof(id.bytes);
        return true;
    }
};

bool SameTaskId(const TaskId& lhs, const TaskId& rhs)
{
    return std::memcmp(lhs.bytes, rhs.bytes, sizeof(lhs.bytes)) == 0;
}

void ClearTaskId(TaskId& id)
{
    std::memset(id.bytes, 0, sizeof(id.bytes));
}

void ClearOutputs(bool clearSkipList)
{
    InterlockedExchange(&g_parseError, 0);
    InterlockedExchange(&g_currentDispatch, 0);
    InterlockedExchange(&g_maxDispatch, 0);
    InterlockedExchange(&g_freeSlots, 0);
    InterlockedExchange(&g_unassignedCount, 0);
    InterlockedExchange(&g_dispatchedCount, 0);
    InterlockedExchange(&g_unassignedSeen, 0);
    InterlockedExchange(&g_dispatchedSeen, 0);
    InterlockedExchange(&g_claimPending, 0);
    ClearTaskId(g_claimTaskId);
    InterlockedExchange(&g_bestPending, 0);
    ClearTaskId(g_bestTaskId);
    InterlockedExchange(&g_bestRank, 0x63);
    InterlockedExchange(&g_bestQuality, 0);
    InterlockedExchange(&g_configReady, 0);
    ClearTaskId(g_configTaskId);
    g_4B45PayloadLen = 0;
    std::memset(g_4B45Payload, 0, sizeof(g_4B45Payload));
    std::memset(g_unassigned, 0, sizeof(g_unassigned));
    std::memset(g_dispatched, 0, sizeof(g_dispatched));
    if (clearSkipList) {
        InterlockedExchange(&g_skipCount, 0);
        std::memset(g_skipIds, 0, sizeof(g_skipIds));
    }
}

void OnEnabledChanged(LONG enabled)
{
    if (enabled != 0) {
        return;
    }

    ClearOutputs(true);
    InterlockedExchange(&g_waitConfig, 0);
    InterlockedExchange(&g_waitTick, 0);
    ClearTaskId(g_waitTaskId);
}

uint32_t RankType(uint32_t rewardType)
{
    switch (rewardType) {
    case 0x08: return 1;
    case 0x10: return 2;
    case 0x11: return 3;
    case 0x26: return 4;
    case 0x1A: return 5;
    case 0x1C: return 6;
    case 0x06: return 7;
    case 0x2E: return 8;
    case 0x05: return 9;
    default: return 0x63;
    }
}

bool IsSkipped(const TaskId& id)
{
    LONG count = g_skipCount;
    if (count > static_cast<LONG>(kMaxTaskCount)) {
        count = static_cast<LONG>(kMaxTaskCount);
    }

    for (LONG i = 0; i < count; ++i) {
        if (SameTaskId(g_skipIds[i], id)) {
            return true;
        }
    }

    return false;
}

void AddSkip(const TaskId& id)
{
    LONG count = g_skipCount;
    if (count >= static_cast<LONG>(kMaxTaskCount)) {
        return;
    }

    g_skipIds[count] = id;
    InterlockedExchange(&g_skipCount, count + 1);
}

bool ParseNormalRewards(Reader& reader, TaskInfo& task)
{
    uint32_t count = 0;
    task.rank = 0x63;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t rewardType = 0;
        uint32_t unused = 0;
        if (!reader.ReadU16(rewardType)) {
            return false;
        }
        const uint32_t rank = RankType(rewardType);
        if (rank < task.rank) {
            task.rank = rank;
        }
        if (!reader.ReadU32(unused) || !reader.SkipString()) {
            return false;
        }
    }

    return true;
}

bool SkipRewards(Reader& reader)
{
    uint32_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t unused = 0;
        if (!reader.ReadU16(unused) || !reader.ReadU32(unused) || !reader.SkipString()) {
            return false;
        }
    }

    return true;
}

bool SkipConditions(Reader& reader)
{
    uint32_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t unused = 0;
        if (!reader.ReadU32(unused) ||
            !reader.ReadU32(unused) ||
            !reader.ReadU32(unused) ||
            !reader.SkipString() ||
            !reader.SkipString() ||
            !reader.Skip(1) ||
            !reader.SkipString()) {
            return false;
        }
    }

    return true;
}

bool SkipHeroes(Reader& reader)
{
    uint32_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t unused = 0;
        if (!reader.ReadU32(unused) ||
            !reader.SkipString() ||
            !reader.ReadU32(unused) ||
            !reader.ReadU32(unused) ||
            !reader.SkipString()) {
            return false;
        }
    }

    return true;
}

bool CopyBytes(Reader& reader, BYTE*& write, size_t bytes)
{
    if (!reader.CanRead(bytes) || write + bytes > g_4B45Payload + sizeof(g_4B45Payload)) {
        InterlockedExchange(&g_parseError, 1);
        return false;
    }

    std::memcpy(write, reader.cursor, bytes);
    reader.cursor += bytes;
    write += bytes;
    return true;
}

bool ParseConfigHeroes(Reader& reader)
{
    uint32_t heroCount = 0;
    if (!reader.ReadU16(heroCount)) {
        return false;
    }

    g_4B45Payload[8] = static_cast<BYTE>((heroCount >> 8) & 0xFF);
    g_4B45Payload[9] = static_cast<BYTE>(heroCount & 0xFF);
    BYTE* write = g_4B45Payload + 0x0A;

    for (uint32_t i = 0; i < heroCount; ++i) {
        if (!CopyBytes(reader, write, 4)) {
            return false;
        }
        if (!reader.CanRead(2)) {
            InterlockedExchange(&g_parseError, 1);
            return false;
        }
        const size_t nameBytes = (static_cast<size_t>(reader.cursor[0]) << 8) + reader.cursor[1] + 2;
        if (!CopyBytes(reader, write, nameBytes) ||
            !CopyBytes(reader, write, 4) ||
            !CopyBytes(reader, write, 4) ||
            !reader.SkipString()) {
            return false;
        }
    }

    g_4B45PayloadLen = static_cast<uint32_t>(write - g_4B45Payload);
    if (heroCount != 0) {
        InterlockedExchange(&g_configReady, 1);
    }
    return true;
}

bool SkipOptionalExtra(Reader& reader, uint32_t mode, uint32_t index, uint32_t count)
{
    if (!reader.CanRead(2)) {
        return true;
    }
    if (mode == 1 && index + 1 < count && reader.cursor[0] == 0 && reader.cursor[1] == 0) {
        return true;
    }

    return reader.SkipString();
}

bool ParseTask(Reader& reader, uint32_t mode, uint32_t index, uint32_t count)
{
    TaskInfo task{};
    if (!reader.Copy(task.id)) {
        return false;
    }

    if (mode == 2) {
        std::memcpy(g_configTaskId.bytes, task.id.bytes, sizeof(task.id.bytes));
        std::memcpy(g_4B45Payload, task.id.bytes, sizeof(task.id.bytes));
    }

    uint32_t unused = 0;
    if (!reader.SkipString() ||
        !reader.SkipString() ||
        !reader.ReadU32(task.quality) ||
        !reader.ReadU32(task.status) ||
        !reader.ReadU32(unused) ||
        !reader.ReadU32(unused) ||
        !reader.ReadU32(unused) ||
        !reader.SkipString() ||
        !reader.ReadU32(unused) ||
        !ParseNormalRewards(reader, task) ||
        !SkipRewards(reader) ||
        !SkipConditions(reader)) {
        return false;
    }

    if (mode == 2) {
        if (!ParseConfigHeroes(reader)) {
            return false;
        }
    } else if (!SkipHeroes(reader)) {
        return false;
    }

    if (!SkipOptionalExtra(reader, mode, index, count)) {
        return false;
    }

    if (mode == 1) {
        LONG seen = g_unassignedSeen;
        if (seen < static_cast<LONG>(kMaxTaskCount)) {
            g_unassigned[seen] = task;
            InterlockedExchange(&g_unassignedSeen, seen + 1);
        }

        if (g_freeSlots > 0 &&
            task.status == 1 &&
            !IsSkipped(task.id) &&
            (task.rank < static_cast<uint32_t>(g_bestRank) ||
                (task.rank == static_cast<uint32_t>(g_bestRank) && task.quality > static_cast<uint32_t>(g_bestQuality)))) {
            InterlockedExchange(&g_bestRank, static_cast<LONG>(task.rank));
            InterlockedExchange(&g_bestQuality, static_cast<LONG>(task.quality));
            g_bestTaskId = task.id;
            InterlockedExchange(&g_bestPending, 1);
        }
    } else if (mode == 3) {
        LONG seen = g_dispatchedSeen;
        if (seen < static_cast<LONG>(kMaxTaskCount)) {
            g_dispatched[seen] = task;
            InterlockedExchange(&g_dispatchedSeen, seen + 1);
        }
        if (g_claimPending == 0 && task.status == 3) {
            g_claimTaskId = task.id;
            InterlockedExchange(&g_claimPending, 1);
        }
    }

    return true;
}

void Handle4B49(const BYTE* payload, uint32_t payloadLength)
{
    if (TaskDispatchUi::g_switch == 0 ||
        ReadGameU32(g_mainBase + 0x2311F0) == 0) {
        return;
    }

    ClearOutputs(false);
    Reader reader{ payload, payload + payloadLength };
    uint32_t current = 0;
    uint32_t maximum = 0;
    uint32_t unused = 0;
    uint32_t unassignedCount = 0;
    uint32_t dispatchedCount = 0;

    if (!reader.ReadU32(current) ||
        !reader.ReadU32(maximum) ||
        !reader.ReadU32(unused) ||
        !reader.Skip(1) ||
        !reader.ReadU32(unused) ||
        !reader.ReadU16(unassignedCount)) {
        return;
    }

    InterlockedExchange(&g_currentDispatch, static_cast<LONG>(current));
    InterlockedExchange(&g_maxDispatch, static_cast<LONG>(maximum));
    InterlockedExchange(&g_freeSlots, static_cast<LONG>(maximum) - static_cast<LONG>(current));

    if (unassignedCount > 20) {
        unassignedCount = 20;
    }
    InterlockedExchange(&g_unassignedCount, static_cast<LONG>(unassignedCount));
    for (uint32_t i = 0; i < unassignedCount && g_parseError == 0; ++i) {
        ParseTask(reader, 1, i, unassignedCount);
    }

    if (g_bestPending == 0 && g_freeSlots > 0 && g_skipCount != 0) {
        InterlockedExchange(&g_skipCount, 0);
        std::memset(g_skipIds, 0, sizeof(g_skipIds));
    }

    if (g_parseError != 0 || !reader.ReadU16(dispatchedCount)) {
        return;
    }
    if (dispatchedCount > 20) {
        dispatchedCount = 20;
    }
    InterlockedExchange(&g_dispatchedCount, static_cast<LONG>(dispatchedCount));
    for (uint32_t i = 0; i < dispatchedCount && g_parseError == 0; ++i) {
        ParseTask(reader, 3, i, dispatchedCount);
    }

    if (g_parseError == 0) {
        reader.SkipString();
    }
}

void Handle4B4B(const BYTE* payload, uint32_t payloadLength)
{
    if (TaskDispatchUi::g_switch == 0 ||
        ReadGameU32(g_mainBase + 0x2311F0) == 0) {
        return;
    }

    InterlockedExchange(&g_configReady, 0);
    g_4B45PayloadLen = 0;
    ClearTaskId(g_configTaskId);
    std::memset(g_4B45Payload, 0, sizeof(g_4B45Payload));
    InterlockedExchange(&g_parseError, 0);

    Reader reader{ payload, payload + payloadLength };
    ParseTask(reader, 2, 0, 1);
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!payload) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case 0x4B49:
        Handle4B49(payload, payloadLength);
        break;
    case 0x4B4B:
        Handle4B4B(payload, payloadLength);
        break;
    default:
        break;
    }
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteLog(const wchar_t* text)
{
    GameLog::Write(reinterpret_cast<const wchar_t*>(g_mainBase + 0x1FE56C), text);
}

void SendTick()
{
    InterlockedIncrement(&g_senderTickCount);
    if (TaskDispatchUi::g_switch == 0 ||
        ReadGameU32(g_mainBase + 0x2311F0) == 0) {
        InterlockedExchange(&g_waitConfig, 0);
        InterlockedExchange(&g_skipCount, 0);
        return;
    }

    if (g_claimPending == 1) {
        g_payload4B47 = g_claimTaskId;
        SendPacket(0x4B47, &g_payload4B47, sizeof(g_payload4B47));
        WriteLog(kLogClaim);
        InterlockedIncrement(&g_senderSendCount);
        InterlockedExchange(&g_senderLastOpcode, 0x4B47);
        g_senderLastTaskId = g_payload4B47;
        InterlockedExchange(&g_claimPending, 0);
        InterlockedExchange(&g_skipCount, 0);
        return;
    }

    if (g_configReady == 1) {
        if (g_waitConfig == 1 &&
            SameTaskId(g_configTaskId, g_waitTaskId) &&
            g_4B45PayloadLen != 0) {
            SendPacket(0x4B45, g_4B45Payload, g_4B45PayloadLen);
            WriteLog(kLogDispatch);
            InterlockedIncrement(&g_senderSendCount);
            InterlockedExchange(&g_senderLastOpcode, 0x4B45);
            g_senderLastTaskId = g_configTaskId;
            InterlockedExchange(&g_configReady, 0);
            InterlockedExchange(&g_bestPending, 0);
            InterlockedExchange(&g_waitConfig, 0);
            InterlockedExchange(&g_skipCount, 0);
            return;
        }

        InterlockedExchange(&g_configReady, 0);
        g_4B45PayloadLen = 0;
        InterlockedExchange(&g_waitConfig, 0);
        InterlockedExchange(&g_bestPending, 0);
        return;
    }

    if (g_waitConfig == 1) {
        const DWORD now = GetGameTick();
        if (now - static_cast<DWORD>(g_waitTick) < kConfigWaitMs) {
            return;
        }

        AddSkip(g_waitTaskId);
        InterlockedExchange(&g_waitConfig, 0);
        InterlockedExchange(&g_bestPending, 0);
    } else if (g_bestPending == 1) {
        g_payload4B4A = g_bestTaskId;
        g_waitTaskId = g_bestTaskId;
        SendPacket(0x4B4A, &g_payload4B4A, sizeof(g_payload4B4A));
        InterlockedIncrement(&g_senderSendCount);
        InterlockedExchange(&g_senderLastOpcode, 0x4B4A);
        g_senderLastTaskId = g_payload4B4A;
        InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        InterlockedExchange(&g_waitConfig, 1);
        return;
    }

    SendPacket(0x4B48, &g_payloadZero, 0);
    InterlockedIncrement(&g_senderSendCount);
    InterlockedExchange(&g_senderLastOpcode, 0x4B48);
}

}

namespace TaskDispatchUi
{

bool TryGetConfigPath(const wchar_t** pathOut)
{
    if (g_mainBase == 0 || !pathOut) {
        return false;
    }

    const uint32_t pathAddress = ReadGameU32(g_mainBase + 0x230280);
    if (pathAddress == 0) {
        return false;
    }

    const wchar_t* path = reinterpret_cast<const wchar_t*>(static_cast<uintptr_t>(pathAddress));
    __try {
        const uint32_t pathLength = *(reinterpret_cast<const uint32_t*>(path) - 3);
        if (pathLength == 0 || pathLength >= 1024 || path[pathLength] != L'\0') {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    *pathOut = path;
    return true;
}

bool PersistBattleTokenSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kBattleTokenConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_battleTokenKeyReady, 1);
    InterlockedExchange(&g_battleTokenDirty, 0);
    return true;
}

bool PersistZhaoXianNaKeSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kZhaoXianNaKeConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_zhaoXianNaKeKeyReady, 1);
    InterlockedExchange(&g_zhaoXianNaKeDirty, 0);
    return true;
}

bool PersistTeamBattleRewardSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kTeamBattleRewardConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_teamBattleRewardKeyReady, 1);
    InterlockedExchange(&g_teamBattleRewardDirty, 0);
    return true;
}

bool PersistCrossJiudingRewardSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }
    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kCrossJiudingRewardConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_crossJiudingRewardKeyReady, 1);
    InterlockedExchange(&g_crossJiudingRewardDirty, 0);
    return true;
}

bool PersistDianFengZhuLuSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(kBattleTokenConfigSection, kDianFengZhuLuConfigKey,
                value != 0 ? L"1" : L"0", path)) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_dianFengZhuLuKeyReady, 1);
    InterlockedExchange(&g_dianFengZhuLuDirty, 0);
    return true;
}

bool PersistHuanJingSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(kBattleTokenConfigSection, kHuanJingConfigKey,
                value != 0 ? L"1" : L"0", path)) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_huanJingKeyReady, 1);
    InterlockedExchange(&g_huanJingDirty, 0);
    return true;
}

bool PersistTaskDispatchSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kTaskDispatchConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_taskDispatchKeyReady, 1);
    InterlockedExchange(&g_taskDispatchDirty, 0);
    return true;
}

bool LoadTaskDispatchSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kTaskDispatchConfigKey,
            missingMarker,
            value,
            static_cast<DWORD>(sizeof(value) / sizeof(value[0])),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_switch, 1);
            TaskDispatch::OnEnabledChanged(1);
            WriteSwitch(1);
            return PersistTaskDispatchSwitch(1);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kTaskDispatchConfigKey,
            1,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_switch, enabled);
        TaskDispatch::OnEnabledChanged(enabled);
        WriteSwitch(static_cast<uint32_t>(enabled));
        InterlockedExchange(&g_taskDispatchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadBattleTokenSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kBattleTokenConfigKey,
            missingMarker,
            value,
            static_cast<DWORD>(sizeof(value) / sizeof(value[0])),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_battleTokenSwitch, 1);
            return PersistBattleTokenSwitch(1);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kBattleTokenConfigKey,
            1,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_battleTokenSwitch, enabled);
        BattleToken::OnEnabledChanged(enabled);
        InterlockedExchange(&g_battleTokenKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadZhaoXianNaKeSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kZhaoXianNaKeConfigKey,
            missingMarker,
            value,
            static_cast<DWORD>(sizeof(value) / sizeof(value[0])),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_zhaoXianNaKeSwitch, 1);
            return PersistZhaoXianNaKeSwitch(1);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kZhaoXianNaKeConfigKey,
            1,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_zhaoXianNaKeSwitch, enabled);
        ZhaoXianNaKe::OnEnabledChanged(enabled);
        InterlockedExchange(&g_zhaoXianNaKeKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadTeamBattleRewardSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kTeamBattleRewardConfigKey,
            missingMarker,
            value,
            static_cast<DWORD>(sizeof(value) / sizeof(value[0])),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_teamBattleRewardSwitch, 1);
            TeamBattleReward::OnEnabledChanged(1);
            return PersistTeamBattleRewardSwitch(1);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kTeamBattleRewardConfigKey,
            1,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_teamBattleRewardSwitch, enabled);
        TeamBattleReward::OnEnabledChanged(enabled);
        InterlockedExchange(&g_teamBattleRewardKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadCrossJiudingRewardSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kCrossJiudingRewardConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_crossJiudingRewardSwitch, 0);
            CrossJiudingReward::OnEnabledChanged(0);
            return PersistCrossJiudingRewardSwitch(0);
        }
        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kCrossJiudingRewardConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_crossJiudingRewardSwitch, enabled);
        CrossJiudingReward::OnEnabledChanged(enabled);
        InterlockedExchange(&g_crossJiudingRewardKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadDianFengZhuLuSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(kBattleTokenConfigSection,
            kDianFengZhuLuConfigKey, missingMarker, value, _countof(value), path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_dianFengZhuLuSwitch, 1);
            DianFengZhuLu::OnEnabledChanged(1);
            return PersistDianFengZhuLuSwitch(1);
        }
        const LONG enabled = GetPrivateProfileIntW(kBattleTokenConfigSection,
            kDianFengZhuLuConfigKey, 1, path) != 0 ? 1 : 0;
        InterlockedExchange(&g_dianFengZhuLuSwitch, enabled);
        DianFengZhuLu::OnEnabledChanged(enabled);
        InterlockedExchange(&g_dianFengZhuLuKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LoadHuanJingSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(kBattleTokenConfigSection,
            kHuanJingConfigKey, missingMarker, value, _countof(value), path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_huanJingSwitch, 1);
            HuanJing::OnEnabledChanged(1);
            return PersistHuanJingSwitch(1);
        }
        const LONG enabled = GetPrivateProfileIntW(kBattleTokenConfigSection,
            kHuanJingConfigKey, 1, path) != 0 ? 1 : 0;
        InterlockedExchange(&g_huanJingSwitch, enabled);
        HuanJing::OnEnabledChanged(enabled);
        InterlockedExchange(&g_huanJingKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PersistCrossLeagueSignupSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kCrossLeagueSignupConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_crossLeagueSignupKeyReady, 1);
    InterlockedExchange(&g_crossLeagueSignupDirty, 0);
    return true;
}

bool LoadCrossLeagueSignupSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kCrossLeagueSignupConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_crossLeagueSignupSwitch, 0);
            return PersistCrossLeagueSignupSwitch(0);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kCrossLeagueSignupConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_crossLeagueSignupSwitch, enabled);
        InterlockedExchange(&g_crossLeagueSignupKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PersistCrossArenaSignupSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kCrossArenaSignupConfigKey,
                value != 0 ? L"1" : L"0",
                path)) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_crossArenaSignupKeyReady, 1);
    InterlockedExchange(&g_crossArenaSignupDirty, 0);
    return true;
}

bool LoadCrossArenaSignupSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kCrossArenaSignupConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_crossArenaSignupSwitch, 0);
            CrossArenaSignup::OnEnabledChanged(0);
            return PersistCrossArenaSignupSwitch(0);
        }
        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kCrossArenaSignupConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_crossArenaSignupSwitch, enabled);
        CrossArenaSignup::OnEnabledChanged(enabled);
        InterlockedExchange(&g_crossArenaSignupKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PersistSupremeVoteSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        if (!WritePrivateProfileStringW(
                kBattleTokenConfigSection,
                kSupremeVoteConfigKey,
                value != 0 ? L"1" : L"0",
                path)) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    InterlockedExchange(&g_supremeVoteKeyReady, 1);
    InterlockedExchange(&g_supremeVoteDirty, 0);
    return true;
}

bool LoadSupremeVoteSwitch()
{
    const wchar_t* path = nullptr;
    if (!TryGetConfigPath(&path)) return false;
    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kBattleTokenConfigSection,
            kSupremeVoteConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_supremeVoteSwitch, 0);
            SupremeVote::OnEnabledChanged(0);
            return PersistSupremeVoteSwitch(0);
        }
        const LONG enabled = GetPrivateProfileIntW(
            kBattleTokenConfigSection,
            kSupremeVoteConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_supremeVoteSwitch, enabled);
        SupremeVote::OnEnabledChanged(enabled);
        InterlockedExchange(&g_supremeVoteKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void WriteSwitch(uint32_t value)
{
    if (g_mainBase == 0) {
        return;
    }

    *reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x2311F0) = value;
}

void IncSwitchOnCounter()
{
    if (g_mainBase == 0) {
        return;
    }

    ++(*reinterpret_cast<volatile uint32_t*>(g_mainBase + 0x2311F4));
}

void SyncSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    const LRESULT checked = SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0);
    const LONG value = checked != 0 ? 1 : 0;
    InterlockedExchange(&g_switch, value);
    TaskDispatch::OnEnabledChanged(value);
    WriteSwitch(static_cast<uint32_t>(value));
    if (value != 0 && g_lastValue == 0) {
        IncSwitchOnCounter();
    }
    InterlockedExchange(&g_lastValue, value);
}

void SyncBattleTokenSwitch()
{
    if (!g_battleTokenCheckboxHwnd || !IsWindow(g_battleTokenCheckboxHwnd)) {
        return;
    }

    const LONG value = SendMessageW(g_battleTokenCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_battleTokenSwitch, value);
    BattleToken::OnEnabledChanged(value);
    InterlockedExchange(&g_battleTokenDirty, 1);
    PersistBattleTokenSwitch(value);
}

void SyncZhaoXianNaKeSwitch()
{
    if (!g_zhaoXianNaKeCheckboxHwnd || !IsWindow(g_zhaoXianNaKeCheckboxHwnd)) {
        return;
    }

    const LONG value = SendMessageW(g_zhaoXianNaKeCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_zhaoXianNaKeSwitch, value);
    ZhaoXianNaKe::OnEnabledChanged(value);
    InterlockedExchange(&g_zhaoXianNaKeDirty, 1);
    PersistZhaoXianNaKeSwitch(value);
}

void SyncTeamBattleRewardSwitch()
{
    if (!g_teamBattleRewardCheckboxHwnd || !IsWindow(g_teamBattleRewardCheckboxHwnd)) {
        return;
    }

    const LONG value = SendMessageW(g_teamBattleRewardCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_teamBattleRewardSwitch, value);
    TeamBattleReward::OnEnabledChanged(value);
    InterlockedExchange(&g_teamBattleRewardDirty, 1);
    PersistTeamBattleRewardSwitch(value);
}

void SyncCrossJiudingRewardSwitch()
{
    if (!g_crossJiudingRewardCheckboxHwnd || !IsWindow(g_crossJiudingRewardCheckboxHwnd)) {
        return;
    }
    const LONG value =
        SendMessageW(g_crossJiudingRewardCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_crossJiudingRewardSwitch, value);
    CrossJiudingReward::OnEnabledChanged(value);
    InterlockedExchange(&g_crossJiudingRewardDirty, 1);
    PersistCrossJiudingRewardSwitch(value);
}

void SyncDianFengZhuLuSwitch()
{
    if (!g_dianFengZhuLuCheckboxHwnd || !IsWindow(g_dianFengZhuLuCheckboxHwnd)) return;
    const LONG value = SendMessageW(g_dianFengZhuLuCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_dianFengZhuLuSwitch, value);
    DianFengZhuLu::OnEnabledChanged(value);
    InterlockedExchange(&g_dianFengZhuLuDirty, 1);
    PersistDianFengZhuLuSwitch(value);
}

void SyncHuanJingSwitch()
{
    if (!g_huanJingCheckboxHwnd || !IsWindow(g_huanJingCheckboxHwnd)) return;
    const LONG value = SendMessageW(g_huanJingCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_huanJingSwitch, value);
    HuanJing::OnEnabledChanged(value);
    InterlockedExchange(&g_huanJingDirty, 1);
    PersistHuanJingSwitch(value);
}

void SyncCrossLeagueSignupSwitch()
{
    if (!g_crossLeagueSignupCheckboxHwnd || !IsWindow(g_crossLeagueSignupCheckboxHwnd)) {
        return;
    }

    const LONG value =
        SendMessageW(g_crossLeagueSignupCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_crossLeagueSignupSwitch, value);
    InterlockedExchange(&g_crossLeagueSignupDirty, 1);
    PersistCrossLeagueSignupSwitch(value);
}

void SyncCrossArenaSignupSwitch()
{
    if (!g_crossArenaSignupCheckboxHwnd || !IsWindow(g_crossArenaSignupCheckboxHwnd)) return;
    const LONG value =
        SendMessageW(g_crossArenaSignupCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_crossArenaSignupSwitch, value);
    CrossArenaSignup::OnEnabledChanged(value);
    InterlockedExchange(&g_crossArenaSignupDirty, 1);
    PersistCrossArenaSignupSwitch(value);
}

void SyncSupremeVoteSwitch()
{
    if (!g_supremeVoteCheckboxHwnd || !IsWindow(g_supremeVoteCheckboxHwnd)) return;
    const LONG value =
        SendMessageW(g_supremeVoteCheckboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_supremeVoteSwitch, value);
    SupremeVote::OnEnabledChanged(value);
    InterlockedExchange(&g_supremeVoteDirty, 1);
    PersistSupremeVoteSwitch(value);
}

void RefreshPersistentSwitches()
{
    if (g_taskDispatchKeyReady == 0) {
        bool ready = false;
        if (g_taskDispatchDirty != 0) {
            ready = PersistTaskDispatchSwitch(g_switch);
        } else {
            ready = LoadTaskDispatchSwitch();
        }
        if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
            SendMessageW(g_checkboxHwnd, BM_SETCHECK, g_switch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
            SyncSwitch();
        }
    }

    if (g_battleTokenKeyReady == 0) {
        bool ready = false;
        if (g_battleTokenDirty != 0) {
            ready = PersistBattleTokenSwitch(g_battleTokenSwitch);
        } else {
            ready = LoadBattleTokenSwitch();
        }
        if (ready && g_battleTokenCheckboxHwnd && IsWindow(g_battleTokenCheckboxHwnd)) {
            SendMessageW(
                g_battleTokenCheckboxHwnd,
                BM_SETCHECK,
                g_battleTokenSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_zhaoXianNaKeKeyReady == 0) {
        bool ready = false;
        if (g_zhaoXianNaKeDirty != 0) {
            ready = PersistZhaoXianNaKeSwitch(g_zhaoXianNaKeSwitch);
        } else {
            ready = LoadZhaoXianNaKeSwitch();
        }
        if (ready && g_zhaoXianNaKeCheckboxHwnd && IsWindow(g_zhaoXianNaKeCheckboxHwnd)) {
            SendMessageW(
                g_zhaoXianNaKeCheckboxHwnd,
                BM_SETCHECK,
                g_zhaoXianNaKeSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_teamBattleRewardKeyReady == 0) {
        bool ready = false;
        if (g_teamBattleRewardDirty != 0) {
            ready = PersistTeamBattleRewardSwitch(g_teamBattleRewardSwitch);
        } else {
            ready = LoadTeamBattleRewardSwitch();
        }
        if (ready && g_teamBattleRewardCheckboxHwnd && IsWindow(g_teamBattleRewardCheckboxHwnd)) {
            SendMessageW(
                g_teamBattleRewardCheckboxHwnd,
                BM_SETCHECK,
                g_teamBattleRewardSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_crossJiudingRewardKeyReady == 0) {
        const bool ready = g_crossJiudingRewardDirty != 0
            ? PersistCrossJiudingRewardSwitch(g_crossJiudingRewardSwitch)
            : LoadCrossJiudingRewardSwitch();
        if (ready && g_crossJiudingRewardCheckboxHwnd &&
            IsWindow(g_crossJiudingRewardCheckboxHwnd)) {
            SendMessageW(
                g_crossJiudingRewardCheckboxHwnd,
                BM_SETCHECK,
                g_crossJiudingRewardSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_dianFengZhuLuKeyReady == 0) {
        bool ready = g_dianFengZhuLuDirty != 0
            ? PersistDianFengZhuLuSwitch(g_dianFengZhuLuSwitch)
            : LoadDianFengZhuLuSwitch();
        if (ready && g_dianFengZhuLuCheckboxHwnd && IsWindow(g_dianFengZhuLuCheckboxHwnd)) {
            SendMessageW(g_dianFengZhuLuCheckboxHwnd, BM_SETCHECK,
                g_dianFengZhuLuSwitch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
        }
    }

    if (g_huanJingKeyReady == 0) {
        bool ready = g_huanJingDirty != 0
            ? PersistHuanJingSwitch(g_huanJingSwitch)
            : LoadHuanJingSwitch();
        if (ready && g_huanJingCheckboxHwnd && IsWindow(g_huanJingCheckboxHwnd)) {
            SendMessageW(g_huanJingCheckboxHwnd, BM_SETCHECK,
                g_huanJingSwitch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
        }
    }

    if (g_crossLeagueSignupKeyReady == 0) {
        const bool ready = g_crossLeagueSignupDirty != 0
            ? PersistCrossLeagueSignupSwitch(g_crossLeagueSignupSwitch)
            : LoadCrossLeagueSignupSwitch();
        if (ready && g_crossLeagueSignupCheckboxHwnd &&
            IsWindow(g_crossLeagueSignupCheckboxHwnd)) {
            SendMessageW(
                g_crossLeagueSignupCheckboxHwnd,
                BM_SETCHECK,
                g_crossLeagueSignupSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_crossArenaSignupKeyReady == 0) {
        const bool ready = g_crossArenaSignupDirty != 0
            ? PersistCrossArenaSignupSwitch(g_crossArenaSignupSwitch)
            : LoadCrossArenaSignupSwitch();
        if (ready && g_crossArenaSignupCheckboxHwnd &&
            IsWindow(g_crossArenaSignupCheckboxHwnd)) {
            SendMessageW(
                g_crossArenaSignupCheckboxHwnd,
                BM_SETCHECK,
                g_crossArenaSignupSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }

    if (g_supremeVoteKeyReady == 0) {
        const bool ready = g_supremeVoteDirty != 0
            ? PersistSupremeVoteSwitch(g_supremeVoteSwitch)
            : LoadSupremeVoteSwitch();
        if (ready && g_supremeVoteCheckboxHwnd && IsWindow(g_supremeVoteCheckboxHwnd)) {
            SendMessageW(
                g_supremeVoteCheckboxHwnd,
                BM_SETCHECK,
                g_supremeVoteSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if ((message == WM_SHOWWINDOW && wParam == FALSE) || message == WM_DESTROY) {
        PersistTaskDispatchSwitch(g_switch);
        PersistBattleTokenSwitch(g_battleTokenSwitch);
        PersistZhaoXianNaKeSwitch(g_zhaoXianNaKeSwitch);
        PersistTeamBattleRewardSwitch(g_teamBattleRewardSwitch);
        PersistCrossJiudingRewardSwitch(g_crossJiudingRewardSwitch);
        PersistDianFengZhuLuSwitch(g_dianFengZhuLuSwitch);
        PersistHuanJingSwitch(g_huanJingSwitch);
        PersistCrossLeagueSignupSwitch(g_crossLeagueSignupSwitch);
        PersistCrossArenaSignupSwitch(g_crossArenaSignupSwitch);
        PersistSupremeVoteSwitch(g_supremeVoteSwitch);
        CountryTransport::PersistSwitch(CountryTransport::g_uiSwitch);
        SecretTreasure::PersistSwitch(SecretTreasure::g_uiSwitch);
        AutoOpenBox::PersistSwitch(AutoOpenBox::g_uiSwitch);
    }

    return g_settingsOldProc
        ? CallWindowProcW(g_settingsOldProc, hwnd, message, wParam, lParam)
        : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CALLBACK CrossLeagueParentWndProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_COMMAND &&
        LOWORD(wParam) == kCrossLeagueSignupCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossLeagueSignupSwitch();
    }
    if (message == WM_COMMAND &&
        LOWORD(wParam) == kCrossArenaSignupCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossArenaSignupSwitch();
    }
    if (message == WM_COMMAND &&
        LOWORD(wParam) == kSupremeVoteCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncSupremeVoteSwitch();
    }
    if (message == WM_COMMAND &&
        LOWORD(wParam) == kCrossJiudingRewardCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossJiudingRewardSwitch();
    }

    return g_crossLeagueOldProc
        ? CallWindowProcW(g_crossLeagueOldProc, hwnd, message, wParam, lParam)
        : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CALLBACK ParentWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_COMMAND && CountryTransport::HandleUiCommand(wParam)) {
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && SecretTreasure::HandleUiCommand(wParam)) {
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && AutoOpenBox::HandleUiCommand(wParam)) {
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && (LOWORD(wParam) == kCheckboxId)) {
        SyncSwitch();
        InterlockedExchange(&g_taskDispatchDirty, 1);
        PersistTaskDispatchSwitch(g_switch);
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kBattleTokenCheckboxId && HIWORD(wParam) == BN_CLICKED) {
        SyncBattleTokenSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kZhaoXianNaKeCheckboxId && HIWORD(wParam) == BN_CLICKED) {
        SyncZhaoXianNaKeSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kTeamBattleRewardCheckboxId && HIWORD(wParam) == BN_CLICKED) {
        SyncTeamBattleRewardSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kDianFengZhuLuCheckboxId && HIWORD(wParam) == BN_CLICKED) {
        SyncDianFengZhuLuSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kHuanJingCheckboxId && HIWORD(wParam) == BN_CLICKED) {
        SyncHuanJingSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kCrossLeagueSignupCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossLeagueSignupSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kCrossArenaSignupCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossArenaSignupSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kSupremeVoteCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncSupremeVoteSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && LOWORD(wParam) == kCrossJiudingRewardCheckboxId &&
        HIWORD(wParam) == BN_CLICKED) {
        SyncCrossJiudingRewardSwitch();
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && CountryDonate::HandleUiCommand(wParam)) {
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (message == WM_COMMAND && SupremeWash::HandleUiCommand(wParam)) {
        return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam)
                         : DefWindowProcW(hwnd, message, wParam, lParam);
    }

    if (message == WM_TIMER && wParam == kTimerId) {
        RefreshPersistentSwitches();
        CountryTransport::RefreshPersistentSwitch();
        SecretTreasure::RefreshPersistentSwitch();
        AutoOpenBox::RefreshPersistentSwitch();
        CountryDonate::RefreshPersistentSwitch();
        SupremeWash::RefreshPersistentSwitch();
        SyncSwitch();
        return 1;
    }

    if (message == kPrivateMessage) {
        if (wParam == 1) {
            LoadTaskDispatchSwitch();
            LoadBattleTokenSwitch();
            LoadZhaoXianNaKeSwitch();
            LoadTeamBattleRewardSwitch();
            LoadCrossJiudingRewardSwitch();
            LoadDianFengZhuLuSwitch();
            LoadHuanJingSwitch();
            LoadCrossLeagueSignupSwitch();
            LoadCrossArenaSignupSwitch();
            LoadSupremeVoteSwitch();
            CountryTransport::RefreshPersistentSwitch();
            SecretTreasure::RefreshPersistentSwitch();
            AutoOpenBox::RefreshPersistentSwitch();
            CountryDonate::RefreshPersistentSwitch();
            SupremeWash::RefreshPersistentSwitch();
            if (!g_checkboxHwnd) {
                g_checkboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kCheckboxText,
                    0x50018003,
                    g_x,
                    g_y,
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (!g_battleTokenCheckboxHwnd) {
                g_battleTokenCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kBattleTokenCheckboxText,
                    0x50018003,
                    g_x,
                    g_y + g_h,
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kBattleTokenCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (!g_zhaoXianNaKeCheckboxHwnd) {
                g_zhaoXianNaKeCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kZhaoXianNaKeCheckboxText,
                    0x50018003,
                    g_x,
                    g_y + (g_h * 2),
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kZhaoXianNaKeCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (!g_teamBattleRewardCheckboxHwnd) {
                g_teamBattleRewardCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kTeamBattleRewardCheckboxText,
                    0x50018003,
                    g_x,
                    g_y + (g_h * 3),
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kTeamBattleRewardCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (!g_dianFengZhuLuCheckboxHwnd) {
                g_dianFengZhuLuCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kDianFengZhuLuCheckboxText,
                    0x50018003,
                    g_x,
                    g_y + (g_h * 4),
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kDianFengZhuLuCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (!g_huanJingCheckboxHwnd) {
                g_huanJingCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kHuanJingCheckboxText,
                    0x50018003,
                    g_x,
                    g_y + (g_h * 5),
                    g_w,
                    g_h,
                    g_parentHwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kHuanJingCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (g_crossLeagueParentHwnd && !g_crossLeagueGroupHwnd) {
                g_crossLeagueGroupHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kCrossLeagueGroupText,
                    0x50000007,
                    g_crossLeagueGroupX,
                    g_crossLeagueGroupY,
                    g_crossLeagueGroupW,
                    g_crossLeagueGroupH,
                    g_crossLeagueParentHwnd,
                    nullptr,
                    nullptr,
                    nullptr);
            }
            if (g_crossLeagueParentHwnd && !g_crossLeagueSignupCheckboxHwnd) {
                const int contentWidth = g_crossLeagueGroupW - 32;
                const int halfWidth = (contentWidth - 8) / 2;
                g_crossLeagueSignupCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kCrossLeagueSignupCheckboxText,
                    0x50018003,
                    g_crossLeagueGroupX + 16,
                    g_crossLeagueGroupY + 28,
                    halfWidth,
                    g_h,
                    g_crossLeagueParentHwnd,
                    reinterpret_cast<HMENU>(
                        static_cast<UINT_PTR>(kCrossLeagueSignupCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (g_crossLeagueParentHwnd && !g_crossArenaSignupCheckboxHwnd) {
                const int contentWidth = g_crossLeagueGroupW - 32;
                const int halfWidth = (contentWidth - 8) / 2;
                g_crossArenaSignupCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kCrossArenaSignupCheckboxText,
                    0x50018003,
                    g_crossLeagueGroupX + 16 + halfWidth + 8,
                    g_crossLeagueGroupY + 28,
                    contentWidth - halfWidth - 8,
                    g_h,
                    g_crossLeagueParentHwnd,
                    reinterpret_cast<HMENU>(
                        static_cast<UINT_PTR>(kCrossArenaSignupCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (g_crossLeagueParentHwnd && !g_supremeVoteCheckboxHwnd) {
                const int contentWidth = g_crossLeagueGroupW - 32;
                const int halfWidth = (contentWidth - 8) / 2;
                g_supremeVoteCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kSupremeVoteCheckboxText,
                    0x50018003,
                    g_crossLeagueGroupX + 16,
                    g_crossLeagueGroupY + 28 + g_h,
                    halfWidth,
                    g_h,
                    g_crossLeagueParentHwnd,
                    reinterpret_cast<HMENU>(
                        static_cast<UINT_PTR>(kSupremeVoteCheckboxId)),
                    nullptr,
                    nullptr);
            }
            if (g_crossLeagueParentHwnd && !g_crossJiudingRewardCheckboxHwnd) {
                const int contentWidth = g_crossLeagueGroupW - 32;
                const int halfWidth = (contentWidth - 8) / 2;
                g_crossJiudingRewardCheckboxHwnd = CreateWindowExW(
                    0,
                    L"Button",
                    kCrossJiudingRewardCheckboxText,
                    0x50018003,
                    g_crossLeagueGroupX + 16 + halfWidth + 8,
                    g_crossLeagueGroupY + 28 + g_h,
                    contentWidth - halfWidth - 8,
                    g_h,
                    g_crossLeagueParentHwnd,
                    reinterpret_cast<HMENU>(
                        static_cast<UINT_PTR>(kCrossJiudingRewardCheckboxId)),
                    nullptr,
                    nullptr);
            }
            CountryTransport::EnsureCheckbox(g_parentHwnd, g_x - g_w - 6, g_y, g_w, g_h);
            SecretTreasure::EnsureCheckbox(
                g_parentHwnd,
                g_x - g_w - 6,
                g_y + g_h,
                g_w,
                g_h);
            AutoOpenBox::EnsureCheckbox(
                g_parentHwnd,
                g_x - g_w - 6,
                g_y + (g_h * 2),
                g_w,
                g_h);
            CountryDonate::EnsureCheckbox(
                g_parentHwnd,
                g_x - g_w - 6,
                g_y + (g_h * 3),
                g_w,
                g_h);
            SupremeWash::EnsureCheckbox(
                g_parentHwnd,
                g_x - g_w - 6,
                g_y + (g_h * 4),
                g_w,
                g_h);

            if (g_checkboxHwnd) {
                HFONT font = reinterpret_cast<HFONT>(SendMessageW(g_weeklyHwnd, WM_GETFONT, 0, 0));
                if (font) {
                    SendMessageW(g_checkboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    if (g_battleTokenCheckboxHwnd) {
                        SendMessageW(g_battleTokenCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_zhaoXianNaKeCheckboxHwnd) {
                        SendMessageW(g_zhaoXianNaKeCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_teamBattleRewardCheckboxHwnd) {
                        SendMessageW(g_teamBattleRewardCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_dianFengZhuLuCheckboxHwnd) {
                        SendMessageW(g_dianFengZhuLuCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_huanJingCheckboxHwnd) {
                        SendMessageW(g_huanJingCheckboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_crossLeagueGroupHwnd) {
                        SendMessageW(g_crossLeagueGroupHwnd, WM_SETFONT,
                            reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_crossLeagueSignupCheckboxHwnd) {
                        SendMessageW(g_crossLeagueSignupCheckboxHwnd, WM_SETFONT,
                            reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_crossArenaSignupCheckboxHwnd) {
                        SendMessageW(g_crossArenaSignupCheckboxHwnd, WM_SETFONT,
                            reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_supremeVoteCheckboxHwnd) {
                        SendMessageW(g_supremeVoteCheckboxHwnd, WM_SETFONT,
                            reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    if (g_crossJiudingRewardCheckboxHwnd) {
                        SendMessageW(g_crossJiudingRewardCheckboxHwnd, WM_SETFONT,
                            reinterpret_cast<WPARAM>(font), TRUE);
                    }
                    CountryTransport::SetCheckboxFont(font);
                    SecretTreasure::SetCheckboxFont(font);
                    AutoOpenBox::SetCheckboxFont(font);
                    CountryDonate::SetCheckboxFont(font);
                    SupremeWash::SetCheckboxFont(font);
                }
                ShowWindow(g_checkboxHwnd, SW_SHOW);
                if (g_battleTokenCheckboxHwnd) {
                    SendMessageW(
                        g_battleTokenCheckboxHwnd,
                        BM_SETCHECK,
                        g_battleTokenSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_battleTokenCheckboxHwnd, SW_SHOW);
                }
                if (g_zhaoXianNaKeCheckboxHwnd) {
                    SendMessageW(
                        g_zhaoXianNaKeCheckboxHwnd,
                        BM_SETCHECK,
                        g_zhaoXianNaKeSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_zhaoXianNaKeCheckboxHwnd, SW_SHOW);
                }
                if (g_teamBattleRewardCheckboxHwnd) {
                    SendMessageW(
                        g_teamBattleRewardCheckboxHwnd,
                        BM_SETCHECK,
                        g_teamBattleRewardSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_teamBattleRewardCheckboxHwnd, SW_SHOW);
                }
                if (g_dianFengZhuLuCheckboxHwnd) {
                    SendMessageW(g_dianFengZhuLuCheckboxHwnd, BM_SETCHECK,
                        g_dianFengZhuLuSwitch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
                    ShowWindow(g_dianFengZhuLuCheckboxHwnd, SW_SHOW);
                }
                if (g_huanJingCheckboxHwnd) {
                    SendMessageW(g_huanJingCheckboxHwnd, BM_SETCHECK,
                        g_huanJingSwitch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
                    ShowWindow(g_huanJingCheckboxHwnd, SW_SHOW);
                }
                if (g_crossLeagueGroupHwnd) {
                    ShowWindow(g_crossLeagueGroupHwnd, SW_SHOW);
                }
                if (g_crossLeagueSignupCheckboxHwnd) {
                    SendMessageW(
                        g_crossLeagueSignupCheckboxHwnd,
                        BM_SETCHECK,
                        g_crossLeagueSignupSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_crossLeagueSignupCheckboxHwnd, SW_SHOW);
                }
                if (g_crossArenaSignupCheckboxHwnd) {
                    SendMessageW(
                        g_crossArenaSignupCheckboxHwnd,
                        BM_SETCHECK,
                        g_crossArenaSignupSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_crossArenaSignupCheckboxHwnd, SW_SHOW);
                }
                if (g_supremeVoteCheckboxHwnd) {
                    SendMessageW(
                        g_supremeVoteCheckboxHwnd,
                        BM_SETCHECK,
                        g_supremeVoteSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_supremeVoteCheckboxHwnd, SW_SHOW);
                }
                if (g_crossJiudingRewardCheckboxHwnd) {
                    SendMessageW(
                        g_crossJiudingRewardCheckboxHwnd,
                        BM_SETCHECK,
                        g_crossJiudingRewardSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                        0);
                    ShowWindow(g_crossJiudingRewardCheckboxHwnd, SW_SHOW);
                }
                CountryTransport::ShowCheckbox();
                SecretTreasure::ShowCheckbox();
                AutoOpenBox::ShowCheckbox();
                CountryDonate::ShowCheckbox();
                SupremeWash::ShowCheckbox();
                SetTimer(g_parentHwnd, kTimerId, 1000, nullptr);
                SendMessageW(g_checkboxHwnd, BM_SETCHECK, g_switch != 0 ? BST_CHECKED : BST_UNCHECKED, 0);
                SyncSwitch();
                InterlockedExchange(&g_status, 7);
            }
            return 1;
        }

        if (wParam == 2) {
            PersistTaskDispatchSwitch(g_switch);
            PersistBattleTokenSwitch(g_battleTokenSwitch);
            PersistZhaoXianNaKeSwitch(g_zhaoXianNaKeSwitch);
            PersistTeamBattleRewardSwitch(g_teamBattleRewardSwitch);
            PersistCrossJiudingRewardSwitch(g_crossJiudingRewardSwitch);
            PersistDianFengZhuLuSwitch(g_dianFengZhuLuSwitch);
            PersistHuanJingSwitch(g_huanJingSwitch);
            PersistCrossLeagueSignupSwitch(g_crossLeagueSignupSwitch);
            PersistCrossArenaSignupSwitch(g_crossArenaSignupSwitch);
            PersistSupremeVoteSwitch(g_supremeVoteSwitch);
            CountryTransport::PersistSwitch(CountryTransport::g_uiSwitch);
            SecretTreasure::PersistSwitch(SecretTreasure::g_uiSwitch);
            AutoOpenBox::PersistSwitch(AutoOpenBox::g_uiSwitch);
            CountryDonate::PersistSwitch(CountryDonate::g_uiSwitch);
            SupremeWash::PersistSwitch(SupremeWash::g_uiSwitch);
            KillTimer(g_parentHwnd, kTimerId);
            if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
                DestroyWindow(g_checkboxHwnd);
            }
            if (g_battleTokenCheckboxHwnd && IsWindow(g_battleTokenCheckboxHwnd)) {
                DestroyWindow(g_battleTokenCheckboxHwnd);
            }
            if (g_zhaoXianNaKeCheckboxHwnd && IsWindow(g_zhaoXianNaKeCheckboxHwnd)) {
                DestroyWindow(g_zhaoXianNaKeCheckboxHwnd);
            }
            if (g_teamBattleRewardCheckboxHwnd && IsWindow(g_teamBattleRewardCheckboxHwnd)) {
                DestroyWindow(g_teamBattleRewardCheckboxHwnd);
            }
            if (g_dianFengZhuLuCheckboxHwnd && IsWindow(g_dianFengZhuLuCheckboxHwnd)) {
                DestroyWindow(g_dianFengZhuLuCheckboxHwnd);
            }
            if (g_huanJingCheckboxHwnd && IsWindow(g_huanJingCheckboxHwnd)) {
                DestroyWindow(g_huanJingCheckboxHwnd);
            }
            if (g_crossLeagueSignupCheckboxHwnd && IsWindow(g_crossLeagueSignupCheckboxHwnd)) {
                DestroyWindow(g_crossLeagueSignupCheckboxHwnd);
            }
            if (g_crossArenaSignupCheckboxHwnd && IsWindow(g_crossArenaSignupCheckboxHwnd)) {
                DestroyWindow(g_crossArenaSignupCheckboxHwnd);
            }
            if (g_supremeVoteCheckboxHwnd && IsWindow(g_supremeVoteCheckboxHwnd)) {
                DestroyWindow(g_supremeVoteCheckboxHwnd);
            }
            if (g_crossJiudingRewardCheckboxHwnd && IsWindow(g_crossJiudingRewardCheckboxHwnd)) {
                DestroyWindow(g_crossJiudingRewardCheckboxHwnd);
            }
            if (g_crossLeagueGroupHwnd && IsWindow(g_crossLeagueGroupHwnd)) {
                DestroyWindow(g_crossLeagueGroupHwnd);
            }
            CountryTransport::DestroyCheckbox();
            SecretTreasure::DestroyCheckbox();
            AutoOpenBox::DestroyCheckbox();
            CountryDonate::DestroyCheckbox();
            SupremeWash::DestroyCheckbox();
            g_checkboxHwnd = nullptr;
            g_battleTokenCheckboxHwnd = nullptr;
            g_zhaoXianNaKeCheckboxHwnd = nullptr;
            g_teamBattleRewardCheckboxHwnd = nullptr;
            g_dianFengZhuLuCheckboxHwnd = nullptr;
            g_huanJingCheckboxHwnd = nullptr;
            g_crossLeagueSignupCheckboxHwnd = nullptr;
            g_crossArenaSignupCheckboxHwnd = nullptr;
            g_supremeVoteCheckboxHwnd = nullptr;
            g_crossJiudingRewardCheckboxHwnd = nullptr;
            g_crossLeagueGroupHwnd = nullptr;
            if (g_crossLeagueOldProc &&
                g_crossLeagueParentHwnd &&
                IsWindow(g_crossLeagueParentHwnd)) {
                SetWindowLongPtrW(
                    g_crossLeagueParentHwnd,
                    GWLP_WNDPROC,
                    reinterpret_cast<LONG_PTR>(g_crossLeagueOldProc));
            }
            g_crossLeagueOldProc = nullptr;
            g_crossLeagueParentHwnd = nullptr;
            WriteSwitch(0);
            InterlockedExchange(&g_status, 8);
            return 1;
        }
    }

    return g_oldProc ? CallWindowProcW(g_oldProc, hwnd, message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
}

struct EnumState
{
    HWND candidateWeekly = nullptr;
    HWND candidateDaily = nullptr;
    HWND candidateWeeklyParent = nullptr;
    HWND candidateDailyParent = nullptr;
    int bestTop = INT_MAX;
};

HWND g_ownSettingsHwnd = nullptr;

BOOL CALLBACK FindOwnSettingsProc(HWND hwnd, LPARAM)
{
    DWORD processId = 0;
    GetWindowThreadProcessId(hwnd, &processId);
    if (processId != GetCurrentProcessId()) {
        return TRUE;
    }

    wchar_t title[64]{};
    GetWindowTextW(hwnd, title, _countof(title));
    if (std::wcscmp(title, kSettingsTitle) != 0) {
        return TRUE;
    }

    g_ownSettingsHwnd = hwnd;
    return FALSE;
}

HWND FindOwnSettingsWindow()
{
    g_ownSettingsHwnd = nullptr;
    EnumWindows(FindOwnSettingsProc, 0);
    return g_ownSettingsHwnd;
}

BOOL CALLBACK EnumChildProc(HWND hwnd, LPARAM lParam)
{
    EnumState* state = reinterpret_cast<EnumState*>(lParam);
    wchar_t text[64]{};
    GetWindowTextW(hwnd, text, _countof(text));
    if (std::wcscmp(text, kCrossArenaAnchorText) == 0) {
        g_crossArenaAnchorHwnd = hwnd;
    }

    const int id = GetDlgCtrlID(hwnd) & 0xFFFF;
    HWND parent = GetParent(hwnd);
    if (!parent) {
        return TRUE;
    }

    if (id == 0x0403) {
        if (state->candidateDaily && state->candidateDailyParent == parent) {
            RECT rect{};
            GetWindowRect(hwnd, &rect);
            if (rect.top < state->bestTop) {
                state->bestTop = rect.top;
                g_weeklyHwnd = hwnd;
                g_dailyHwnd = state->candidateDaily;
            }
        } else {
            state->candidateWeekly = hwnd;
            state->candidateWeeklyParent = parent;
        }
    } else if (id == 0x0402) {
        if (state->candidateWeekly && state->candidateWeeklyParent == parent) {
            RECT rect{};
            GetWindowRect(state->candidateWeekly, &rect);
            if (rect.top < state->bestTop) {
                state->bestTop = rect.top;
                g_weeklyHwnd = state->candidateWeekly;
                g_dailyHwnd = hwnd;
            }
        } else {
            state->candidateDaily = hwnd;
            state->candidateDailyParent = parent;
        }
    }

    return TRUE;
}

bool FindAndInstall()
{
    g_settingsHwnd = FindOwnSettingsWindow();
    if (!g_settingsHwnd) {
        return false;
    }
    InterlockedExchange(&g_status, 2);

    EnumState state{};
    g_weeklyHwnd = nullptr;
    g_dailyHwnd = nullptr;
    g_crossArenaAnchorHwnd = nullptr;
    EnumChildWindows(g_settingsHwnd, EnumChildProc, reinterpret_cast<LPARAM>(&state));
    if (!g_weeklyHwnd || !g_dailyHwnd) {
        return false;
    }
    SetWindowTextW(g_dailyHwnd, kActivityLoginCheckboxText);
    InterlockedExchange(&g_status, 3);

    g_parentHwnd = GetParent(g_weeklyHwnd);
    if (!g_parentHwnd) {
        return false;
    }
    g_crossLeagueParentHwnd = g_crossArenaAnchorHwnd
        ? GetParent(g_crossArenaAnchorHwnd)
        : nullptr;
    if (!g_crossLeagueParentHwnd) {
        return false;
    }

    RECT weeklyRect{};
    POINT weeklyPoint{};
    if (!GetWindowRect(g_weeklyHwnd, &weeklyRect)) {
        return false;
    }
    weeklyPoint.x = weeklyRect.left;
    weeklyPoint.y = weeklyRect.top;
    ScreenToClient(g_parentHwnd, &weeklyPoint);
    g_w = weeklyRect.right - weeklyRect.left;
    g_h = weeklyRect.bottom - weeklyRect.top;
    g_x = weeklyPoint.x - g_w - 6;
    g_y = weeklyPoint.y;
    g_crossLeagueGroupX = g_x;
    g_crossLeagueGroupY = g_y + (g_h * 6) + 12;
    g_crossLeagueGroupW = g_w * 4 > 520 ? g_w * 4 : 520;
    g_crossLeagueGroupH = (g_h * 2) + 30 > 88 ? (g_h * 2) + 30 : 88;
    if (g_crossArenaAnchorHwnd && g_crossLeagueParentHwnd) {
        RECT arenaRect{};
        if (GetWindowRect(g_crossArenaAnchorHwnd, &arenaRect)) {
            POINT arenaTop{ arenaRect.left, arenaRect.top };
            POINT arenaBottom{ arenaRect.left, arenaRect.bottom };
            if (ScreenToClient(g_crossLeagueParentHwnd, &arenaTop) &&
                ScreenToClient(g_crossLeagueParentHwnd, &arenaBottom)) {
                g_crossLeagueGroupX = arenaTop.x;
                g_crossLeagueGroupY = arenaBottom.y + 8;
                const int arenaWidth = arenaRect.right - arenaRect.left;
                g_crossLeagueGroupW = arenaWidth > 520 ? arenaWidth : 520;
                g_crossLeagueGroupH = (g_h * 2) + 30 > 88 ? (g_h * 2) + 30 : 88;
            }
        }
    }
    InterlockedExchange(&g_status, 4);

    g_settingsOldProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_settingsHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(SettingsWndProc)));
    if (!g_settingsOldProc) {
        return false;
    }
    g_oldProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_parentHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ParentWndProc)));
    if (!g_oldProc) {
        SetWindowLongPtrW(g_settingsHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_settingsOldProc));
        g_settingsOldProc = nullptr;
        return false;
    }
    if (g_crossLeagueParentHwnd != g_parentHwnd) {
        g_crossLeagueOldProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(
                g_crossLeagueParentHwnd,
                GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(CrossLeagueParentWndProc)));
        if (!g_crossLeagueOldProc) {
            SetWindowLongPtrW(
                g_parentHwnd,
                GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(g_oldProc));
            SetWindowLongPtrW(g_settingsHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_settingsOldProc));
            g_oldProc = nullptr;
            g_settingsOldProc = nullptr;
            return false;
        }
    }
    InterlockedExchange(&g_status, 5);

    SendMessageW(g_parentHwnd, kPrivateMessage, 1, 0);
    InterlockedExchange(&g_status, 6);
    return true;
}

DWORD WINAPI SetupThread(LPVOID)
{
    InterlockedIncrement(&g_hitCount);
    InterlockedExchange(&g_status, 1);
    InterlockedExchange(&g_switch, 0);
    InterlockedExchange(&g_lastValue, 0);
    WriteSwitch(0);
    TaskDispatch::OnEnabledChanged(0);

    for (;;) {
        if (g_teamBattleRewardKeyReady == 0) {
            LoadTeamBattleRewardSwitch();
        }
        if (g_crossJiudingRewardKeyReady == 0) {
            LoadCrossJiudingRewardSwitch();
        }
        if (g_dianFengZhuLuKeyReady == 0) {
            LoadDianFengZhuLuSwitch();
        }
        if (g_huanJingKeyReady == 0) {
            LoadHuanJingSwitch();
        }
        if (g_crossLeagueSignupKeyReady == 0) {
            LoadCrossLeagueSignupSwitch();
        }
        if (g_crossArenaSignupKeyReady == 0) {
            LoadCrossArenaSignupSwitch();
        }
        if (g_supremeVoteKeyReady == 0) {
            LoadSupremeVoteSwitch();
        }
        CountryDonate::RefreshPersistentSwitch();
        SupremeWash::RefreshPersistentSwitch();
        if (FindAndInstall()) {
            return 0;
        }
        Sleep(250);
    }
}

void Start()
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) {
        return;
    }

    HANDLE thread = CreateThread(nullptr, 0, SetupThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
}

}

namespace CrossLeagueSignup
{

constexpr uint32_t kEnter = 0x4544;
constexpr uint32_t kSignupPanel = 0x4546;
constexpr uint32_t kSignup = 0x4547;
constexpr uint32_t kOpenMap = 0x4545;
constexpr uint32_t kStateChange = 0x4564;

// 封包尾端 20 6A / 20 D8 是 GameSocket 自動追加的 messageIndex，不是 body。
const wchar_t kSignupLog[] =
    L"\x806F\x76DF\x722D\x9738 \x5831\x540D";
const wchar_t kAlreadySignupLog[] =
    L"\x806F\x76DF\x722D\x9738 \x5DF2\x5831\x540D";
const wchar_t kNotOpenLog[] =
    L"\x806F\x76DF\x722D\x9738 \x76EE\x524D\x672A\x958B\x653E";

volatile LONG g_queryIssued = 0;
volatile LONG g_waiting = 0;
volatile LONG g_resolved = 0;

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) return false;
        cursor += length;
        return true;
    }
};

void SendEmpty(uint32_t opcode)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360)(opcode, nullptr, 0);
}

void WriteOnce(const wchar_t* text)
{
    if (InterlockedCompareExchange(&g_resolved, 1, 0) == 0) {
        InterlockedExchange(&g_waiting, 0);
        GameLog::Write(L"%s", text);
    }
}

bool ParseSignupPanel(
    const BYTE* payload,
    uint32_t payloadLength,
    int32_t& leftTime,
    int32_t& signUpState)
{
    if (!payload || payloadLength < 14) return false;

    Reader reader{ payload, payload + payloadLength };
    uint16_t regionCount = 0;
    if (!reader.ReadU16(regionCount) || regionCount > 16) return false;

    for (uint16_t index = 0; index < regionCount; ++index) {
        uint32_t ignored = 0;
        if (!reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.SkipUtf() ||
            !reader.SkipUtf() ||
            !reader.SkipUtf()) {
            return false;
        }
    }

    uint32_t minLevel = 0;
    uint32_t remaining = 0;
    uint32_t state = 0;
    if (!reader.ReadU32(minLevel) ||
        !reader.ReadU32(remaining) ||
        !reader.ReadU32(state)) {
        return false;
    }

    leftTime = static_cast<int32_t>(remaining);
    signUpState = static_cast<int32_t>(state);
    return true;
}

void HandleSignupPanel(const BYTE* payload, uint32_t payloadLength)
{
    if (g_waiting == 0 || g_resolved != 0) return;

    int32_t leftTime = 0;
    int32_t signUpState = 0;
    if (!ParseSignupPanel(payload, payloadLength, leftTime, signUpState)) {
        return;
    }

    // AS CrossAllianceRegister：0=可報名、1=已報名、其他=不可報名。
    if (signUpState == 1) {
        WriteOnce(kAlreadySignupLog);
        return;
    }

    if (signUpState == 0 && leftTime > 0) {
        SendEmpty(kSignup);
        WriteOnce(kSignupLog);
        return;
    }

    WriteOnce(kNotOpenLog);
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (g_waiting == 0 || g_resolved != 0) return;

    switch (opcode & 0xFFFF) {
    case kSignupPanel:
        HandleSignupPanel(payload, payloadLength);
        break;
    case kStateChange:
        if (payload && payloadLength >= 8) {
            const int32_t activityState =
                static_cast<int32_t>(ReadBe32Unaligned(payload));
            if (activityState == 0 || activityState == 5) {
                WriteOnce(kNotOpenLog);
            }
        }
        break;
    case kOpenMap:
        WriteOnce(kNotOpenLog);
        break;
    default:
        break;
    }
}

void Tick()
{
    if (g_mainBase == 0 || TaskDispatchUi::g_crossLeagueSignupSwitch == 0) {
        return;
    }

    if (InterlockedCompareExchange(&g_queryIssued, 1, 0) != 0) {
        return;
    }

    InterlockedExchange(&g_resolved, 0);
    InterlockedExchange(&g_waiting, 1);
    SendEmpty(kEnter);
}

}

namespace CountryTransport
{

constexpr UINT kCheckboxId = 0x7B0B;
constexpr uint32_t kPanelQuery = 0x521A;
constexpr uint32_t kPanelResult = 0x521B;
constexpr uint32_t kDonate = 0x521C;
constexpr uint32_t kRecordQuery = 0x521D;
constexpr uint32_t kRecordResult = 0x521E;
constexpr size_t kMaxDonationItems = 4;
constexpr size_t kMaxRecordCount = 64;
constexpr size_t kMaxPlayerName = 64;
constexpr uint32_t kSecondItemStartLevel = 7;
constexpr uint32_t kSecondItemIndex = 1;
const wchar_t kConfigKey[] = L"bCountryTransport";
const wchar_t kCheckboxText[] = L"\x570B\x5BB6\x904B\x8F38";
const wchar_t kSuccessLogFormat[] =
    L"\x570B\x5BB6\x904B\x8F38 %d\x7B49 \x6350\x8D08\x7269\x8CC7%d";
const wchar_t kAlreadyDonatedLog[] =
    L"\x570B\x5BB6\x904B\x8F38 \x5DF2\x6709\x6350\x8D08\x7D00\x9304";

enum State : LONG
{
    kIdle = 0,
    kWaitingPanel,
    kNeedRecord,
    kWaitingRecord,
    kNeedDonate,
    kWaitingDonateProof,
    kWaitingPanelAfterDonate,
    kNeedRecordAfterDonate,
    kWaitingRecordAfterDonate,
    kDone,
};

enum PendingLog : LONG
{
    kNoLog = 0,
    kExistingRecordLog = 1,
    kDonationSuccessLog = 2,
};

struct DonationItem
{
    uint32_t id = 0;
    uint32_t progressAdd = 0;
    bool goldCost = false;
    bool onCooldown = false;
};

struct DonationSnapshot
{
    uint32_t mode = 0;
    uint32_t level = 0;
    uint32_t maxProgress = 0;
    uint32_t progress = 0;
    bool maxed = false;
    uint32_t itemCount = 0;
    DonationItem items[kMaxDonationItems]{};
};

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t length) const
    {
        return cursor && end && cursor <= end && length <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool ReadUtf(const BYTE*& text, uint16_t& length)
    {
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) return false;
        text = cursor;
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        const BYTE* text = nullptr;
        uint16_t length = 0;
        return ReadUtf(text, length);
    }
};

volatile LONG g_uiSwitch = 0;
volatile LONG g_uiSwitchKeyReady = 0;
volatile LONG g_uiSwitchDirty = 0;
HWND g_checkboxHwnd = nullptr;

volatile LONG g_enabled = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_finished = 0;
volatile LONG g_tickRunning = 0;
volatile LONG g_state = kIdle;
volatile LONG g_pendingLog = kNoLog;
volatile LONG g_pendingLevel = 0;
volatile LONG g_pendingItemIndex = 0;
volatile LONG g_pendingItemId = 0;
volatile LONG g_pendingProgress = 0;

SRWLOCK g_snapshotLock = SRWLOCK_INIT;
DonationSnapshot g_snapshot{};

void SetEnabled(LONG enabled)
{
    InterlockedExchange(&g_enabled, enabled != 0 ? 1 : 0);
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                TaskDispatchUi::kBattleTokenConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_uiSwitchKeyReady, 1);
    InterlockedExchange(&g_uiSwitchDirty, 0);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            TaskDispatchUi::kBattleTokenConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_uiSwitch, 0);
            SetEnabled(0);
            return PersistSwitch(0);
        }

        const LONG enabled = GetPrivateProfileIntW(
            TaskDispatchUi::kBattleTokenConfigSection,
            kConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_uiSwitch, enabled);
        SetEnabled(enabled);
        InterlockedExchange(&g_uiSwitchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RefreshPersistentSwitch()
{
    if (g_uiSwitchKeyReady == 0) {
        const bool ready = g_uiSwitchDirty != 0
            ? PersistSwitch(g_uiSwitch)
            : LoadSwitch();
        if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
            SendMessageW(
                g_checkboxHwnd,
                BM_SETCHECK,
                g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
                0);
        }
    }
}

void SyncUiSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    const LONG value = SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_uiSwitch, value);
    SetEnabled(value);
    InterlockedExchange(&g_uiSwitchDirty, 1);
    PersistSwitch(value);
}

bool HandleUiCommand(WPARAM wParam)
{
    if (LOWORD(wParam) != kCheckboxId) {
        return false;
    }
    SyncUiSwitch();
    return true;
}

void EnsureCheckbox(HWND parent, int x, int y, int width, int height)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        return;
    }

    g_checkboxHwnd = CreateWindowExW(
        0,
        L"Button",
        kCheckboxText,
        0x50018003,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
        nullptr,
        nullptr);
}

void SetCheckboxFont(HFONT font)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd) && font) {
        SendMessageW(g_checkboxHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void ShowCheckbox()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    SendMessageW(
        g_checkboxHwnd,
        BM_SETCHECK,
        g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
        0);
    ShowWindow(g_checkboxHwnd, SW_SHOW);
}

void DestroyCheckbox()
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        DestroyWindow(g_checkboxHwnd);
    }
    g_checkboxHwnd = nullptr;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void SendDonate(uint32_t donationId)
{
    BYTE payload[4] = {
        static_cast<BYTE>((donationId >> 24) & 0xFF),
        static_cast<BYTE>((donationId >> 16) & 0xFF),
        static_cast<BYTE>((donationId >> 8) & 0xFF),
        static_cast<BYTE>(donationId & 0xFF),
    };
    SendPacket(kDonate, payload, sizeof(payload));
}

void WritePendingLog()
{
    const LONG pending = InterlockedExchange(&g_pendingLog, kNoLog);
    if (pending == kExistingRecordLog) {
        GameLog::Write(L"%s", kAlreadyDonatedLog);
    } else if (pending == kDonationSuccessLog) {
        GameLog::Write(
            kSuccessLogFormat,
            static_cast<int>(g_pendingLevel),
            static_cast<int>(g_pendingItemIndex) + 1);
    }
}

bool ContainsText(const wchar_t* text, const wchar_t* needle)
{
    return text && needle && *needle && std::wcsstr(text, needle) != nullptr;
}

bool TryGetPlayerName(wchar_t* output, size_t capacity)
{
    if (!output || capacity == 0 || g_mainBase == 0) {
        return false;
    }

    output[0] = L'\0';
    __try {
        const uint32_t textAddress = ReadGameU32(g_mainBase + 0x23050C);
        if (textAddress != 0) {
            const wchar_t* text = reinterpret_cast<const wchar_t*>(static_cast<uintptr_t>(textAddress));
            const uint32_t length = *(reinterpret_cast<const uint32_t*>(text) - 3);
            if (length > 0 && length < capacity && length != 0xFFFFFFFFu) {
                bool terminated = false;
                for (uint32_t i = 0; i < length; ++i) {
                    output[i] = text[i];
                    if (output[i] == L'\0') {
                        terminated = true;
                        break;
                    }
                }
                if (!terminated) {
                    output[length] = L'\0';
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output[0] = L'\0';
    }

    if (output[0] != L'\0') {
        return true;
    }

    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path) || !path) {
        return false;
    }
    const wchar_t* fileName = std::wcsrchr(path, L'\\');
    fileName = fileName ? fileName + 1 : path;
    size_t length = std::wcslen(fileName);
    const wchar_t suffix[] = L"_Set.dat";
    const size_t suffixLength = 8;
    if (length > suffixLength && _wcsicmp(fileName + length - suffixLength, suffix) == 0) {
        length -= suffixLength;
    } else {
        const wchar_t* extension = std::wcsrchr(fileName, L'.');
        if (extension && extension > fileName) {
            length = static_cast<size_t>(extension - fileName);
        }
    }
    if (length == 0 || length >= capacity) {
        return false;
    }
    std::wmemcpy(output, fileName, length);
    output[length] = L'\0';
    return true;
}

bool ContainsOwnName(const BYTE* text, uint16_t length)
{
    if (!text || length == 0) {
        return false;
    }

    wchar_t playerName[kMaxPlayerName]{};
    if (!TryGetPlayerName(playerName, _countof(playerName))) {
        return false;
    }

    wchar_t record[512]{};
    const int converted = MultiByteToWideChar(
        CP_UTF8,
        0,
        reinterpret_cast<const char*>(text),
        static_cast<int>(length),
        record,
        static_cast<int>(_countof(record) - 1));
    if (converted <= 0) {
        return false;
    }
    record[converted] = L'\0';
    return ContainsText(record, playerName);
}

void StoreSnapshot(const DonationSnapshot& snapshot)
{
    AcquireSRWLockExclusive(&g_snapshotLock);
    g_snapshot = snapshot;
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

DonationSnapshot LoadSnapshot()
{
    DonationSnapshot snapshot{};
    AcquireSRWLockShared(&g_snapshotLock);
    snapshot = g_snapshot;
    ReleaseSRWLockShared(&g_snapshotLock);
    return snapshot;
}

void HandlePanel(const BYTE* payload, uint32_t payloadLength)
{
    const LONG state = g_state;
    if (state != kWaitingPanel &&
        state != kWaitingDonateProof &&
        state != kWaitingPanelAfterDonate) {
        return;
    }

    Reader reader{ payload, payload + payloadLength };
    DonationSnapshot snapshot{};
    uint16_t itemCount = 0;
    BYTE maxedFlag = 0;
    if (!reader.ReadU32(snapshot.mode) ||
        !reader.ReadU32(snapshot.level) ||
        !reader.ReadU32(snapshot.maxProgress) ||
        !reader.ReadU32(snapshot.progress) ||
        !reader.ReadByte(maxedFlag) ||
        !reader.ReadU16(itemCount) ||
        itemCount > 64) {
        return;
    }

    snapshot.maxed = maxedFlag != 0;
    snapshot.itemCount = itemCount;
    for (uint16_t i = 0; i < itemCount; ++i) {
        DonationItem item{};
        uint16_t costCount = 0;
        if (!reader.ReadU32(item.id) || !reader.ReadU16(costCount) || costCount > 16) {
            return;
        }
        for (uint16_t costIndex = 0; costIndex < costCount; ++costIndex) {
            uint16_t bonusType = 0;
            uint32_t bonusValue = 0;
            if (!reader.ReadU16(bonusType) || !reader.ReadU32(bonusValue) || !reader.SkipUtf()) {
                return;
            }
            if (costIndex == 0 && bonusType == 1) {
                item.goldCost = true;
            }
        }
        uint32_t expAdd = 0;
        BYTE onCooldown = 0;
        uint32_t leftTime = 0;
        if (!reader.ReadU32(item.progressAdd) ||
            !reader.ReadU32(expAdd) ||
            !reader.ReadByte(onCooldown) ||
            !reader.ReadU32(leftTime) ||
            !reader.SkipUtf()) {
            return;
        }
        item.onCooldown = onCooldown != 0;
        if (i < kMaxDonationItems) {
            snapshot.items[i] = item;
        }
    }

    if (state == kWaitingPanel) {
        StoreSnapshot(snapshot);
        InterlockedExchange(&g_state, kNeedRecord);
        return;
    }

    const uint32_t previousLevel = static_cast<uint32_t>(g_pendingLevel);
    const uint32_t previousProgress = static_cast<uint32_t>(g_pendingProgress);
    const uint32_t selectedId = static_cast<uint32_t>(g_pendingItemId);
    bool selectedCoolingDown = false;
    for (uint32_t i = 0; i < snapshot.itemCount && i < kMaxDonationItems; ++i) {
        if (snapshot.items[i].id == selectedId) {
            selectedCoolingDown = snapshot.items[i].onCooldown;
            break;
        }
    }

    const bool succeeded =
        snapshot.level > previousLevel ||
        snapshot.progress > previousProgress ||
        selectedCoolingDown;
    if (succeeded) {
        StoreSnapshot(snapshot);
        InterlockedExchange(&g_pendingLog, kDonationSuccessLog);
        InterlockedExchange(&g_state, kDone);
        InterlockedExchange(&g_finished, 1);
        return;
    }

    StoreSnapshot(snapshot);
    InterlockedExchange(&g_state, kNeedRecordAfterDonate);
}

void SelectDonation()
{
    DonationSnapshot snapshot = LoadSnapshot();
    if (snapshot.maxed) {
        InterlockedExchange(&g_state, kDone);
        InterlockedExchange(&g_finished, 1);
        return;
    }

    wchar_t playerName[kMaxPlayerName]{};
    if (!TryGetPlayerName(playerName, _countof(playerName))) {
        InterlockedExchange(&g_state, kIdle);
        return;
    }

    const bool fixedSecondItem = snapshot.level >= kSecondItemStartLevel;
    const uint32_t firstIndex = fixedSecondItem ? kSecondItemIndex : 0;
    const uint32_t endIndex = fixedSecondItem
        ? kSecondItemIndex + 1
        : static_cast<uint32_t>(kMaxDonationItems);
    for (uint32_t i = firstIndex;
         i < snapshot.itemCount &&
         i < endIndex &&
         i < kMaxDonationItems;
         ++i) {
        const DonationItem& item = snapshot.items[i];
        if (item.id == 0 || item.onCooldown || item.goldCost) {
            continue;
        }

        InterlockedExchange(&g_pendingLevel, static_cast<LONG>(snapshot.level));
        InterlockedExchange(&g_pendingProgress, static_cast<LONG>(snapshot.progress));
        InterlockedExchange(&g_pendingItemId, static_cast<LONG>(item.id));
        InterlockedExchange(&g_pendingItemIndex, static_cast<LONG>(i));
        InterlockedExchange(&g_state, kNeedDonate);
        return;
    }

    InterlockedExchange(&g_state, kIdle);
}

void HandleRecord(const BYTE* payload, uint32_t payloadLength)
{
    const LONG state = g_state;
    if (state != kWaitingRecord && state != kWaitingRecordAfterDonate) {
        return;
    }

    Reader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU16(count) || count > kMaxRecordCount) {
        return;
    }

    const bool hasRecord = count != 0;
    for (uint16_t i = 0; i < count; ++i) {
        const BYTE* text = nullptr;
        uint16_t length = 0;
        if (!reader.ReadUtf(text, length)) {
            return;
        }
    }
    if (!reader.SkipUtf()) {
        return;
    }

    if (hasRecord) {
        InterlockedExchange(
            &g_pendingLog,
            state == kWaitingRecordAfterDonate ? kDonationSuccessLog : kExistingRecordLog);
        InterlockedExchange(&g_state, kDone);
        InterlockedExchange(&g_finished, 1);
        return;
    }

    if (state == kWaitingRecordAfterDonate) {
        InterlockedExchange(&g_state, kIdle);
        return;
    }

    SelectDonation();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (g_enabled == 0 || g_finished != 0 || !payload || payloadLength == 0) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case kPanelResult:
        HandlePanel(payload, payloadLength);
        break;
    case kRecordResult:
        HandleRecord(payload, payloadLength);
        break;
    default:
        break;
    }
}

void TickImpl()
{
    WritePendingLog();

    if (g_enabled == 0) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) {
            InterlockedExchange(&g_state, kIdle);
            InterlockedExchange(&g_pendingItemId, 0);
            InterlockedExchange(&g_pendingItemIndex, 0);
        }
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        InterlockedExchange(&g_state, kIdle);
    }
    if (g_finished != 0) {
        return;
    }

    switch (g_state) {
    case kIdle:
        SendPacket(kPanelQuery, nullptr, 0);
        InterlockedExchange(&g_state, kWaitingPanel);
        break;
    case kWaitingPanel:
        SendPacket(kPanelQuery, nullptr, 0);
        break;
    case kNeedRecord:
        SendPacket(kRecordQuery, nullptr, 0);
        InterlockedExchange(&g_state, kWaitingRecord);
        break;
    case kWaitingRecord:
        SendPacket(kRecordQuery, nullptr, 0);
        break;
    case kNeedDonate: {
        const uint32_t donationId = static_cast<uint32_t>(g_pendingItemId);
        if (donationId == 0) {
            InterlockedExchange(&g_state, kIdle);
            break;
        }
        SendDonate(donationId);
        InterlockedExchange(&g_state, kWaitingDonateProof);
        break;
    }
    case kWaitingDonateProof:
        SendPacket(kPanelQuery, nullptr, 0);
        InterlockedExchange(&g_state, kWaitingPanelAfterDonate);
        break;
    case kWaitingPanelAfterDonate:
        SendPacket(kPanelQuery, nullptr, 0);
        break;
    case kNeedRecordAfterDonate:
        SendPacket(kRecordQuery, nullptr, 0);
        InterlockedExchange(&g_state, kWaitingRecordAfterDonate);
        break;
    case kWaitingRecordAfterDonate:
        SendPacket(kRecordQuery, nullptr, 0);
        break;
    case kDone:
    default:
        break;
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace SecretTreasure
{

constexpr UINT kCheckboxId = 0x7B0C;
constexpr uint32_t kActivityType = 20043;
constexpr uint32_t kPanelQuery = 0x25EE;
constexpr uint32_t kPanelResult = 0x48C9;
constexpr uint32_t kDraw = 0x48CA;
constexpr uint32_t kClaim = 0x48CB;
constexpr uint32_t kExchangePanelQuery = 0x48CF;
constexpr uint32_t kExchangePanelResult = 0x48D0;
constexpr uint32_t kExchange = 0x48D1;
constexpr uint32_t kExchangeSuccess = 0x48D2;
constexpr uint32_t kCouponProductId = 7;
constexpr uint32_t kBorrowProductId = 11;
constexpr uint32_t kExchangeModeSingle = 1;
constexpr DWORD kPanelTimeoutMs = 15000;
constexpr DWORD kActionTimeoutMs = 60000;
constexpr DWORD kMissingActivityRetryMs = 30000;
constexpr DWORD kIdleIntervalMs = 20 * 60 * 1000;
constexpr size_t kMaxBonusCount = 512;
constexpr size_t kMaxBoxCount = 64;
constexpr size_t kMaxExchangeCount = 256;
const wchar_t kConfigKey[] = L"bSecretTreasure";
const wchar_t kCheckboxText[] = L"\x79D8\x5883\x596A\x5BF6";
const wchar_t kDrawLog[] = L"\x79D8\x5883\x596A\x5BF6\x0020\x62BD\x734E";
const wchar_t kClaimLog[] = L"\x79D8\x5883\x596A\x5BF6\x0020\x9818\x734E";
const wchar_t kCouponLog[] =
    L"\x79D8\x5883\x596A\x5BF6\x63DB\x53D6\x9EDE\x5238";
const wchar_t kBorrowLog[] =
    L"\x79D8\x5883\x596A\x5BF6\x63DB\x53D6\x501F\x5175\x4EE4";

enum State : LONG
{
    kIdle = 0,
    kNeedPanel,
    kWaitingPanel,
    kNeedDraw,
    kWaitingDraw,
    kNeedClaim,
    kWaitingClaim,
    kNeedExchangePanel,
    kWaitingExchangePanel,
    kNeedExchange,
    kWaitingExchange,
};

enum PendingAction : LONG
{
    kNoAction = 0,
    kDrawPending,
    kClaimPending,
    kExchangePending,
};

enum PendingLog : LONG
{
    kNoLog = 0,
    kDrawLogPending,
    kClaimLogPending,
    kCouponLogPending,
    kBorrowLogPending,
};

struct PanelSnapshot
{
    bool valid = false;
    uint32_t activityId = 0;
    int32_t coinCount = 0;
    int32_t fragmentCount = 0;
    int32_t resultIndex = -1;
    uint32_t drawCount = 0;
};

struct ExchangeProduct
{
    bool present = false;
    uint32_t cost = 0;
};

struct ExchangeSnapshot
{
    bool valid = false;
    uint32_t activityId = 0;
    int32_t fragmentCount = 0;
    ExchangeProduct coupon;
    ExchangeProduct borrow;
};

struct Reader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool CanRead(size_t length) const
    {
        return cursor && end && cursor <= end &&
            length <= static_cast<size_t>(end - cursor);
    }

    bool ReadByte(BYTE& value)
    {
        if (!CanRead(1)) return false;
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!CanRead(2)) return false;
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!CanRead(4)) return false;
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!CanRead(length)) return false;
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

volatile LONG g_uiSwitch = 0;
volatile LONG g_uiSwitchKeyReady = 0;
volatile LONG g_uiSwitchDirty = 0;
HWND g_checkboxHwnd = nullptr;

volatile LONG g_enabled = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_tickRunning = 0;
volatile LONG g_state = kIdle;
volatile LONG g_targetId = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_nextTick = 0;
volatile LONG g_pendingAction = kNoAction;
volatile LONG g_pendingProductId = 0;
volatile LONG g_pendingLog = kNoLog;
volatile LONG g_beforeCoinCount = 0;
volatile LONG g_beforeDrawCount = 0;
volatile LONG g_parseErrors = 0;
volatile LONG g_queryCount = 0;
volatile LONG g_drawCount = 0;
volatile LONG g_claimCount = 0;
volatile LONG g_exchangeCount = 0;

SRWLOCK g_panelLock = SRWLOCK_INIT;
PanelSnapshot g_panel{};
SRWLOCK g_exchangeLock = SRWLOCK_INIT;
ExchangeSnapshot g_exchangePanel{};

void ResetState()
{
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_targetId, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextTick, 0);
    InterlockedExchange(&g_pendingAction, kNoAction);
    InterlockedExchange(&g_pendingProductId, 0);
    InterlockedExchange(&g_beforeCoinCount, 0);
    InterlockedExchange(&g_beforeDrawCount, 0);
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_wasEnabled, enabled != 0 ? 1 : 0);
    ResetState();
}

void SetEnabled(LONG enabled)
{
    InterlockedExchange(&g_enabled, enabled != 0 ? 1 : 0);
    OnEnabledChanged(enabled);
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                TaskDispatchUi::kBattleTokenConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_uiSwitchKeyReady, 1);
    InterlockedExchange(&g_uiSwitchDirty, 0);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            TaskDispatchUi::kBattleTokenConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_uiSwitch, 0);
            SetEnabled(0);
            return PersistSwitch(0);
        }

        const LONG enabled = GetPrivateProfileIntW(
            TaskDispatchUi::kBattleTokenConfigSection,
            kConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_uiSwitch, enabled);
        SetEnabled(enabled);
        InterlockedExchange(&g_uiSwitchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RefreshPersistentSwitch()
{
    if (g_uiSwitchKeyReady != 0) {
        return;
    }

    const bool ready = g_uiSwitchDirty != 0
        ? PersistSwitch(g_uiSwitch)
        : LoadSwitch();
    if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        SendMessageW(
            g_checkboxHwnd,
            BM_SETCHECK,
            g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
    }
}

void SyncUiSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    const LONG value =
        SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_uiSwitch, value);
    SetEnabled(value);
    InterlockedExchange(&g_uiSwitchDirty, 1);
    PersistSwitch(value);
}

bool HandleUiCommand(WPARAM wParam)
{
    if (LOWORD(wParam) != kCheckboxId) {
        return false;
    }
    SyncUiSwitch();
    return true;
}

void EnsureCheckbox(HWND parent, int x, int y, int width, int height)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        return;
    }

    g_checkboxHwnd = CreateWindowExW(
        0,
        L"Button",
        kCheckboxText,
        0x50018003,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
        nullptr,
        nullptr);
}

void SetCheckboxFont(HFONT font)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd) && font) {
        SendMessageW(
            g_checkboxHwnd,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(font),
            TRUE);
    }
}

void ShowCheckbox()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    SendMessageW(
        g_checkboxHwnd,
        BM_SETCHECK,
        g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
        0);
    ShowWindow(g_checkboxHwnd, SW_SHOW);
}

void DestroyCheckbox()
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        DestroyWindow(g_checkboxHwnd);
    }
    g_checkboxHwnd = nullptr;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void WriteBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

uint32_t FindNativeActivityId()
{
    if (g_mainBase == 0) {
        return 0;
    }

    __try {
        const uint32_t listAddress = ReadGameU32(g_mainBase + 0x2309F8);
        const uint32_t count = ReadGameU32(g_mainBase + 0x2309FC);
        if (listAddress == 0 || count == 0 || count > 4096) {
            return 0;
        }

        const uint32_t* entries =
            reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(listAddress));
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t entryAddress = entries[index];
            if (entryAddress == 0) {
                continue;
            }
            const uintptr_t entry = static_cast<uintptr_t>(entryAddress);
            if (ReadGameU32(entry + 8) == kActivityType) {
                return ReadGameU32(entry);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }

    return 0;
}

void StorePanel(const PanelSnapshot& panel)
{
    AcquireSRWLockExclusive(&g_panelLock);
    g_panel = panel;
    ReleaseSRWLockExclusive(&g_panelLock);
}

PanelSnapshot LoadPanel()
{
    PanelSnapshot panel{};
    AcquireSRWLockShared(&g_panelLock);
    panel = g_panel;
    ReleaseSRWLockShared(&g_panelLock);
    return panel;
}

void StoreExchangePanel(const ExchangeSnapshot& panel)
{
    AcquireSRWLockExclusive(&g_exchangeLock);
    g_exchangePanel = panel;
    ReleaseSRWLockExclusive(&g_exchangeLock);
}

ExchangeSnapshot LoadExchangePanel()
{
    ExchangeSnapshot panel{};
    AcquireSRWLockShared(&g_exchangeLock);
    panel = g_exchangePanel;
    ReleaseSRWLockShared(&g_exchangeLock);
    return panel;
}

bool ParsePanel(const BYTE* payload, uint32_t payloadLength, PanelSnapshot& panel)
{
    if (!payload || payloadLength == 0) {
        return false;
    }

    Reader reader{ payload, payload + payloadLength };
    uint32_t activityId = 0;
    uint16_t bonusCount = 0;
    if (!reader.ReadU32(activityId) ||
        !reader.ReadU16(bonusCount) ||
        bonusCount > kMaxBonusCount) {
        return false;
    }

    for (uint16_t index = 0; index < bonusCount; ++index) {
        uint32_t ignored = 0;
        if (!reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.SkipUtf() ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.SkipUtf()) {
            return false;
        }
    }

    uint32_t ignored = 0;
    BYTE ignoredByte = 0;
    uint32_t coinCount = 0;
    uint32_t fragmentCount = 0;
    uint32_t resultIndex = 0;
    uint32_t drawCount = 0;
    uint16_t boxCount = 0;
    if (!reader.SkipUtf() ||
        !reader.ReadU32(ignored) ||
        !reader.ReadByte(ignoredByte) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(coinCount) ||
        !reader.ReadU32(fragmentCount) ||
        !reader.ReadU32(resultIndex) ||
        !reader.ReadU32(ignored) ||
        !reader.SkipUtf() ||
        !reader.ReadU32(drawCount) ||
        !reader.ReadU16(boxCount) ||
        boxCount > kMaxBoxCount) {
        return false;
    }

    for (uint16_t index = 0; index < boxCount; ++index) {
        if (!reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.SkipUtf()) {
            return false;
        }
    }
    if (!reader.SkipUtf()) {
        return false;
    }

    panel.valid = true;
    panel.activityId = activityId;
    panel.coinCount = static_cast<int32_t>(coinCount);
    panel.fragmentCount = static_cast<int32_t>(fragmentCount);
    panel.resultIndex = static_cast<int32_t>(resultIndex);
    panel.drawCount = drawCount;
    return true;
}

bool ParseExchangePanel(
    const BYTE* payload,
    uint32_t payloadLength,
    ExchangeSnapshot& panel)
{
    if (!payload || payloadLength == 0) {
        return false;
    }

    Reader reader{ payload, payload + payloadLength };
    uint32_t activityId = 0;
    uint32_t fragmentCount = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadU32(activityId) ||
        !reader.ReadU32(fragmentCount) ||
        !reader.ReadU16(itemCount) ||
        itemCount > kMaxExchangeCount) {
        return false;
    }

    ExchangeProduct coupon{};
    ExchangeProduct borrow{};
    for (uint16_t index = 0; index < itemCount; ++index) {
        uint32_t productId = 0;
        uint32_t ignored = 0;
        BYTE ignoredByte = 0;
        uint32_t cost = 0;
        if (!reader.ReadU32(productId) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.SkipUtf() ||
            !reader.ReadByte(ignoredByte) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadU32(cost) ||
            !reader.ReadByte(ignoredByte) ||
            !reader.ReadU32(ignored) ||
            !reader.ReadByte(ignoredByte) ||
            !reader.SkipUtf()) {
            return false;
        }

        if (productId == kCouponProductId) {
            coupon.present = true;
            coupon.cost = cost;
        } else if (productId == kBorrowProductId) {
            borrow.present = true;
            borrow.cost = cost;
        }
    }
    if (!reader.SkipUtf()) {
        return false;
    }

    panel.valid = true;
    panel.activityId = activityId;
    panel.fragmentCount = static_cast<int32_t>(fragmentCount);
    panel.coupon = coupon;
    panel.borrow = borrow;
    return true;
}

bool ParseExchangeSuccess(
    const BYTE* payload,
    uint32_t payloadLength,
    uint32_t& productId,
    int32_t& fragmentCount)
{
    if (!payload || payloadLength == 0) {
        return false;
    }

    Reader reader{ payload, payload + payloadLength };
    uint32_t ignored = 0;
    uint32_t newFragmentCount = 0;
    BYTE ignoredByte = 0;
    if (!reader.ReadU32(productId) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.SkipUtf() ||
        !reader.ReadByte(ignoredByte) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadByte(ignoredByte) ||
        !reader.ReadU32(ignored) ||
        !reader.ReadU32(newFragmentCount) ||
        !reader.ReadByte(ignoredByte) ||
        !reader.SkipUtf()) {
        return false;
    }

    fragmentCount = static_cast<int32_t>(newFragmentCount);
    return true;
}

void DecideNext(const PanelSnapshot& panel, DWORD now)
{
    if (panel.resultIndex >= 0) {
        InterlockedExchange(&g_state, kNeedClaim);
        return;
    }
    if (panel.coinCount > 0) {
        InterlockedExchange(&g_state, kNeedDraw);
        return;
    }
    if (panel.fragmentCount > 0) {
        InterlockedExchange(&g_state, kNeedExchangePanel);
        return;
    }

    InterlockedExchange(
        &g_nextTick,
        static_cast<LONG>(now + kIdleIntervalMs));
    InterlockedExchange(&g_state, kIdle);
}

void HandlePanel(const BYTE* payload, uint32_t payloadLength)
{
    PanelSnapshot panel{};
    if (!ParsePanel(payload, payloadLength, panel)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }

    LONG targetId = g_targetId;
    if (targetId == 0) {
        targetId = static_cast<LONG>(panel.activityId);
        InterlockedExchange(&g_targetId, targetId);
    }
    if (panel.activityId != static_cast<uint32_t>(targetId)) {
        return;
    }

    StorePanel(panel);
    const DWORD now = GetGameTick();
    const LONG state = g_state;
    if (state == kWaitingDraw) {
        const bool changed =
            panel.coinCount < g_beforeCoinCount ||
            panel.resultIndex >= 0 ||
            panel.drawCount != static_cast<uint32_t>(g_beforeDrawCount);
        if (changed) {
            InterlockedExchange(&g_pendingAction, kNoAction);
            InterlockedExchange(&g_pendingLog, kDrawLogPending);
            DecideNext(panel, now);
        }
        return;
    }
    if (state == kWaitingClaim) {
        if (panel.resultIndex < 0) {
            InterlockedExchange(&g_pendingAction, kNoAction);
            InterlockedExchange(&g_pendingLog, kClaimLogPending);
            DecideNext(panel, now);
        }
        return;
    }

    DecideNext(panel, now);
}

void HandleExchangePanel(const BYTE* payload, uint32_t payloadLength)
{
    ExchangeSnapshot panel{};
    if (!ParseExchangePanel(payload, payloadLength, panel)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }

    const LONG targetId = g_targetId;
    if (targetId != 0 && panel.activityId != static_cast<uint32_t>(targetId)) {
        return;
    }

    StoreExchangePanel(panel);
    if (g_state == kWaitingExchangePanel) {
        if (panel.fragmentCount <= 0) {
            InterlockedExchange(
                &g_nextTick,
                static_cast<LONG>(GetGameTick() + kIdleIntervalMs));
            InterlockedExchange(&g_state, kIdle);
        } else {
            InterlockedExchange(&g_state, kNeedExchange);
        }
    }
}

void HandleExchangeSuccess(const BYTE* payload, uint32_t payloadLength)
{
    uint32_t productId = 0;
    int32_t fragmentCount = 0;
    if (!ParseExchangeSuccess(payload, payloadLength, productId, fragmentCount)) {
        InterlockedIncrement(&g_parseErrors);
        return;
    }

    if (g_state != kWaitingExchange ||
        g_pendingAction != kExchangePending ||
        productId != static_cast<uint32_t>(g_pendingProductId)) {
        return;
    }

    PanelSnapshot panel = LoadPanel();
    if (panel.valid &&
        panel.activityId == static_cast<uint32_t>(g_targetId)) {
        panel.fragmentCount = fragmentCount;
        StorePanel(panel);
    }

    if (productId == kCouponProductId) {
        InterlockedExchange(&g_pendingLog, kCouponLogPending);
    } else if (productId == kBorrowProductId) {
        InterlockedExchange(&g_pendingLog, kBorrowLogPending);
    }
    InterlockedIncrement(&g_exchangeCount);
    InterlockedExchange(&g_pendingAction, kNoAction);
    InterlockedExchange(&g_pendingProductId, 0);
    InterlockedExchange(&g_state, kNeedPanel);
}

void HandleRecvPacket(
    uint32_t opcode,
    const BYTE* payload,
    uint32_t payloadLength)
{
    if (g_enabled == 0 || !payload || payloadLength == 0) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case kPanelResult:
        HandlePanel(payload, payloadLength);
        break;
    case kExchangePanelResult:
        HandleExchangePanel(payload, payloadLength);
        break;
    case kExchangeSuccess:
        HandleExchangeSuccess(payload, payloadLength);
        break;
    default:
        break;
    }
}

void DrainPendingLog()
{
    const LONG pending = InterlockedExchange(&g_pendingLog, kNoLog);
    if (pending == kDrawLogPending) {
        GameLog::Write(L"%s", kDrawLog);
    } else if (pending == kClaimLogPending) {
        GameLog::Write(L"%s", kClaimLog);
    } else if (pending == kCouponLogPending) {
        GameLog::Write(L"%s", kCouponLog);
    } else if (pending == kBorrowLogPending) {
        GameLog::Write(L"%s", kBorrowLog);
    }
}

void SendPanelQuery()
{
    BYTE payload[8]{};
    WriteBe32(payload, kActivityType);
    WriteBe32(payload + 4, static_cast<uint32_t>(g_targetId));
    InterlockedIncrement(&g_queryCount);
    SendPacket(kPanelQuery, payload, sizeof(payload));
}

void SendDraw()
{
    InterlockedIncrement(&g_drawCount);
    InterlockedExchange(&g_pendingAction, kDrawPending);
    SendPacket(kDraw, nullptr, 0);
}

void SendClaim()
{
    BYTE payload[4]{};
    WriteBe32(payload, static_cast<uint32_t>(g_targetId));
    InterlockedIncrement(&g_claimCount);
    InterlockedExchange(&g_pendingAction, kClaimPending);
    SendPacket(kClaim, payload, sizeof(payload));
}

void SendExchangeQuery()
{
    SendPacket(kExchangePanelQuery, nullptr, 0);
}

bool SendExchange(uint32_t productId)
{
    BYTE payload[8]{};
    WriteBe32(payload, kExchangeModeSingle);
    WriteBe32(payload + 4, productId);
    InterlockedExchange(
        &g_pendingProductId,
        static_cast<LONG>(productId));
    InterlockedExchange(&g_pendingAction, kExchangePending);
    InterlockedIncrement(&g_exchangeCount);
    SendPacket(kExchange, payload, sizeof(payload));
    return true;
}

bool TickReached(DWORD now, LONG target)
{
    return target == 0 ||
        static_cast<LONG>(now - static_cast<DWORD>(target)) >= 0;
}

void TickImpl()
{
    DrainPendingLog();
    if (g_enabled == 0) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) {
            ResetState();
        }
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        ResetState();
    }

    const DWORD now = GetGameTick();
    const LONG state = g_state;
    if ((state == kWaitingPanel ||
         state == kWaitingDraw ||
         state == kWaitingClaim ||
         state == kWaitingExchangePanel ||
         state == kWaitingExchange) &&
        TickReached(now, g_deadlineTick)) {
        InterlockedExchange(&g_pendingAction, kNoAction);
        InterlockedExchange(&g_state, kNeedPanel);
        return;
    }

    switch (state) {
    case kIdle:
        if (!TickReached(now, g_nextTick)) {
            return;
        }
        InterlockedExchange(&g_nextTick, 0);
        InterlockedExchange(&g_state, kNeedPanel);
        return;
    case kNeedPanel: {
        const uint32_t activityId = FindNativeActivityId();
        InterlockedExchange(&g_targetId, static_cast<LONG>(activityId));
        if (activityId == 0) {
            InterlockedExchange(
                &g_nextTick,
                static_cast<LONG>(now + kMissingActivityRetryMs));
            InterlockedExchange(&g_state, kIdle);
            return;
        }
        InterlockedExchange(
            &g_deadlineTick,
            static_cast<LONG>(now + kPanelTimeoutMs));
        SendPanelQuery();
        InterlockedExchange(&g_state, kWaitingPanel);
        return;
    }
    case kNeedDraw: {
        const PanelSnapshot panel = LoadPanel();
        if (!panel.valid) {
            InterlockedExchange(&g_state, kNeedPanel);
            return;
        }
        if (panel.resultIndex >= 0) {
            InterlockedExchange(&g_state, kNeedClaim);
            return;
        }
        if (panel.coinCount <= 0) {
            DecideNext(panel, now);
            return;
        }
        InterlockedExchange(&g_beforeCoinCount, panel.coinCount);
        InterlockedExchange(&g_beforeDrawCount, static_cast<LONG>(panel.drawCount));
        InterlockedExchange(
            &g_deadlineTick,
            static_cast<LONG>(now + kActionTimeoutMs));
        SendDraw();
        InterlockedExchange(&g_state, kWaitingDraw);
        return;
    }
    case kNeedClaim: {
        const PanelSnapshot panel = LoadPanel();
        if (!panel.valid || panel.resultIndex < 0) {
            InterlockedExchange(&g_state, kNeedPanel);
            return;
        }
        InterlockedExchange(
            &g_deadlineTick,
            static_cast<LONG>(now + kActionTimeoutMs));
        SendClaim();
        InterlockedExchange(&g_state, kWaitingClaim);
        return;
    }
    case kNeedExchangePanel: {
        const PanelSnapshot panel = LoadPanel();
        if (!panel.valid || panel.fragmentCount <= 0) {
            if (panel.valid) {
                DecideNext(panel, now);
            } else {
                InterlockedExchange(&g_state, kNeedPanel);
            }
            return;
        }
        InterlockedExchange(
            &g_deadlineTick,
            static_cast<LONG>(now + kPanelTimeoutMs));
        SendExchangeQuery();
        InterlockedExchange(&g_state, kWaitingExchangePanel);
        return;
    }
    case kNeedExchange: {
        const PanelSnapshot panel = LoadPanel();
        const ExchangeSnapshot exchange = LoadExchangePanel();
        if (!panel.valid || !exchange.valid) {
            InterlockedExchange(&g_state, kNeedPanel);
            return;
        }

        uint32_t productId = 0;
        if (panel.fragmentCount >= 2 && exchange.coupon.present) {
            productId = kCouponProductId;
        } else if (panel.fragmentCount == 1 && exchange.borrow.present) {
            productId = kBorrowProductId;
        }
        if (productId == 0) {
            InterlockedExchange(
                &g_nextTick,
                static_cast<LONG>(now + kIdleIntervalMs));
            InterlockedExchange(&g_state, kIdle);
            return;
        }

        InterlockedExchange(
            &g_deadlineTick,
            static_cast<LONG>(now + kActionTimeoutMs));
        SendExchange(productId);
        InterlockedExchange(&g_state, kWaitingExchange);
        return;
    }
    default:
        InterlockedExchange(&g_state, kNeedPanel);
        return;
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace AutoOpenBox
{

constexpr UINT kCheckboxId = 0x7B0E;
constexpr uintptr_t kItemArrayOffset = 0x230664;
constexpr uintptr_t kItemCountOffset = 0x230668;
constexpr uint32_t kOpenChestOpcode = 0x0BC2;
constexpr uint16_t kStorageBagId = 1;
constexpr uint32_t kMaxItemCount = 512;
constexpr uint32_t kSoulWarehouseOpcode = 0x4C5A;
constexpr uint32_t kSoulWarehouseItemsOpcode = 0x4C5C;
constexpr uint32_t kSoulDestroyInfoOpcode = 0x4C66;
constexpr uint32_t kSoulDestroyInfoResultOpcode = 0x4C67;
constexpr uint32_t kSoulDestroySaveOpcode = 0x4C68;
constexpr DWORD kSoulResponseTimeoutMs = 10000;
constexpr DWORD kSoulIdleRecheckMs = 10 * 60 * 1000;
constexpr LONG kMaxSoulVerifyPasses = 3;
constexpr uint16_t kMaxSoulPages = 32;
constexpr size_t kMaxSoulCandidates = 512;
constexpr size_t kMaxSoulIdBytes = 64;
const wchar_t kConfigSection[] = L"MAIN";
const wchar_t kConfigKey[] = L"bAutoOpenBox";
const wchar_t kCheckboxText[] = L"\x81EA\x52D5\x958B\x7BB1";
const wchar_t kUseLogFormat[] = L"\x4F7F\x7528 %s";

const wchar_t* const kTargetNames[] = {
    L"\x5C07\x661F\x798F\x888B",
    L"\x4E94\x884C\x77F3\x798F\x888B",
    L"\x6D17\x7149\x798F\x888B",
    L"\x6230\x9B42-\x7532\x96A8\x6A5F\x5BF6\x7BB1",
    L"\x6230\x9B42-\x4E59\x96A8\x6A5F\x5BF6\x7BB1",
    L"\x6230\x9B42-\x4E19\x96A8\x6A5F\x5BF6\x7BB1",
    L"\x6230\x9B42-\x4E01\x96A8\x6A5F\x5BF6\x7BB1",
    L"\x6230\x9B42-\x620A\x96A8\x6A5F\x5BF6\x7BB1",
    L"\x6230\x9B42-\x5DF1\x96A8\x6A5F\x5BF6\x7BB1",
    L"3\x7D1A\x4E94\x884C\x77F3",
    L"\x5F37\x5316\x798F\x888B",
};

volatile LONG g_uiSwitch = 0;
volatile LONG g_uiSwitchKeyReady = 0;
volatile LONG g_uiSwitchDirty = 0;
volatile LONG g_enabled = 0;
HWND g_checkboxHwnd = nullptr;

enum OpenPhase : LONG
{
    kDecomposePhase = 0,
    kOpenPhase = 1
};

enum DecomposeState : LONG
{
    kDecomposeIdle = 0,
    kWaitingWarehouse = 1,
    kSendDestroyInfo = 2,
    kWaitingDestroyInfo = 3,
    kWaitingAfterSave = 4
};

struct SoulCandidate
{
    uint16_t idLength = 0;
    uint32_t fightSoulType = 0;
    char id[kMaxSoulIdBytes]{};
};

volatile LONG g_openPhase = kDecomposePhase;
volatile LONG g_decomposeState = kDecomposeIdle;
volatile LONG g_decomposeDeadlineTick = 0;
volatile LONG g_nextDecomposeActionTick = 0;
volatile LONG g_nextDecomposeCheckTick = 0;
volatile LONG g_openCycleHadBox = 0;
volatile LONG g_verifyPass = 0;
volatile LONG g_queryComplete = 0;
volatile LONG g_seenPageMask = 0;
volatile LONG g_seenPageCount = 0;
volatile LONG g_totalPages = 0;
volatile LONG g_candidateCount = 0;
volatile LONG g_candidateIndex = 0;
volatile LONG g_destroyInfoReady = 0;
volatile LONG g_pendingSoulType = 0;
volatile LONG g_pendingSoulIdLength = 0;
SoulCandidate g_candidates[kMaxSoulCandidates]{};
char g_pendingSoulId[kMaxSoulIdBytes]{};

void ResetDecomposeCycle()
{
    InterlockedExchange(&g_openPhase, kDecomposePhase);
    InterlockedExchange(&g_decomposeState, kDecomposeIdle);
    InterlockedExchange(&g_decomposeDeadlineTick, 0);
    InterlockedExchange(&g_nextDecomposeActionTick, 0);
    InterlockedExchange(&g_nextDecomposeCheckTick, 0);
    InterlockedExchange(&g_openCycleHadBox, 0);
    InterlockedExchange(&g_verifyPass, 0);
    InterlockedExchange(&g_queryComplete, 0);
    InterlockedExchange(&g_seenPageMask, 0);
    InterlockedExchange(&g_seenPageCount, 0);
    InterlockedExchange(&g_totalPages, 0);
    InterlockedExchange(&g_candidateCount, 0);
    InterlockedExchange(&g_candidateIndex, 0);
    InterlockedExchange(&g_destroyInfoReady, 0);
    InterlockedExchange(&g_pendingSoulType, 0);
    InterlockedExchange(&g_pendingSoulIdLength, 0);
}

void SetEnabled(LONG enabled)
{
    const LONG next = enabled != 0 ? 1 : 0;
    const LONG previous = InterlockedExchange(&g_enabled, next);
    if (previous != next) {
        ResetDecomposeCycle();
    }
}

bool PersistSwitch(LONG value)
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        if (!WritePrivateProfileStringW(
                kConfigSection,
                kConfigKey,
                value != 0 ? L"1" : L"0",
                path)) {
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    InterlockedExchange(&g_uiSwitchKeyReady, 1);
    InterlockedExchange(&g_uiSwitchDirty, 0);
    return true;
}

bool LoadSwitch()
{
    const wchar_t* path = nullptr;
    if (!TaskDispatchUi::TryGetConfigPath(&path)) {
        return false;
    }

    __try {
        wchar_t value[16]{};
        const wchar_t missingMarker[] = { 0xFFFF, 0x0000 };
        const DWORD length = GetPrivateProfileStringW(
            kConfigSection,
            kConfigKey,
            missingMarker,
            value,
            _countof(value),
            path);
        const bool missing = length == 0 ||
            (length == 1 && value[0] == missingMarker[0] && value[1] == L'\0');
        if (missing) {
            InterlockedExchange(&g_uiSwitch, 0);
            SetEnabled(0);
            return PersistSwitch(0);
        }

        const LONG enabled = GetPrivateProfileIntW(
            kConfigSection,
            kConfigKey,
            0,
            path) != 0 ? 1 : 0;
        InterlockedExchange(&g_uiSwitch, enabled);
        SetEnabled(enabled);
        InterlockedExchange(&g_uiSwitchKeyReady, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RefreshPersistentSwitch()
{
    if (g_uiSwitchKeyReady != 0) {
        return;
    }

    const bool ready = g_uiSwitchDirty != 0
        ? PersistSwitch(g_uiSwitch)
        : LoadSwitch();
    if (ready && g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        SendMessageW(
            g_checkboxHwnd,
            BM_SETCHECK,
            g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
            0);
    }
}

void SyncUiSwitch()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    const LONG value =
        SendMessageW(g_checkboxHwnd, BM_GETCHECK, 0, 0) != 0 ? 1 : 0;
    InterlockedExchange(&g_uiSwitch, value);
    SetEnabled(value);
    InterlockedExchange(&g_uiSwitchDirty, 1);
    PersistSwitch(value);
}

bool HandleUiCommand(WPARAM wParam)
{
    if (LOWORD(wParam) != kCheckboxId) {
        return false;
    }
    SyncUiSwitch();
    return true;
}

void EnsureCheckbox(HWND parent, int x, int y, int width, int height)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        return;
    }

    g_checkboxHwnd = CreateWindowExW(
        0,
        L"Button",
        kCheckboxText,
        0x50018003,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kCheckboxId)),
        nullptr,
        nullptr);
}

void SetCheckboxFont(HFONT font)
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd) && font) {
        SendMessageW(
            g_checkboxHwnd,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(font),
            TRUE);
    }
}

void ShowCheckbox()
{
    if (!g_checkboxHwnd || !IsWindow(g_checkboxHwnd)) {
        return;
    }

    SendMessageW(
        g_checkboxHwnd,
        BM_SETCHECK,
        g_uiSwitch != 0 ? BST_CHECKED : BST_UNCHECKED,
        0);
    ShowWindow(g_checkboxHwnd, SW_SHOW);
}

void DestroyCheckbox()
{
    if (g_checkboxHwnd && IsWindow(g_checkboxHwnd)) {
        DestroyWindow(g_checkboxHwnd);
    }
    g_checkboxHwnd = nullptr;
}

bool ReadItemName(uint32_t address, wchar_t* output, size_t capacity)
{
    if (!address || !output || capacity == 0) {
        return false;
    }
    __try {
        const wchar_t* text =
            reinterpret_cast<const wchar_t*>(static_cast<uintptr_t>(address));
        const uint32_t length = *(reinterpret_cast<const uint32_t*>(text) - 3);
        if (length >= capacity || text[length] != L'\0') {
            return false;
        }
        std::memcpy(output, text, static_cast<size_t>(length + 1) * sizeof(wchar_t));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsTargetName(const wchar_t* name)
{
    if (!name || !name[0]) {
        return false;
    }
    for (const wchar_t* target : kTargetNames) {
        if (_wcsicmp(name, target) == 0) {
            return true;
        }
    }
    return false;
}

void SendOpenChest(uint16_t bagId, uint16_t index)
{
    BYTE payload[4] = {
        static_cast<BYTE>((bagId >> 8) & 0xFF),
        static_cast<BYTE>(bagId & 0xFF),
        static_cast<BYTE>((index >> 8) & 0xFF),
        static_cast<BYTE>(index & 0xFF),
    };
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket =
        reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(kOpenChestOpcode, payload, sizeof(payload));
}

class SoulPacketReader
{
public:
    SoulPacketReader(const BYTE* data, uint32_t length)
        : cursor_(data), end_(data ? data + length : nullptr)
    {
    }

    bool ReadByte(BYTE& value)
    {
        if (!cursor_ || cursor_ >= end_) {
            return false;
        }
        value = *cursor_++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor_ || cursor_ + 2 > end_) {
            return false;
        }
        value = ReadBe16Unaligned(cursor_);
        cursor_ += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor_ || cursor_ + 4 > end_) {
            return false;
        }
        value = ReadBe32Unaligned(cursor_);
        cursor_ += 4;
        return true;
    }

    bool ReadUtf(char* output, size_t capacity, uint16_t& length)
    {
        if (!ReadU16(length) || length > static_cast<size_t>(end_ - cursor_)) {
            return false;
        }
        if (output && capacity > 0) {
            const size_t copyLength =
                length < capacity - 1 ? length : capacity - 1;
            if (copyLength > 0) {
                std::memcpy(output, cursor_, copyLength);
            }
            output[copyLength] = '\0';
        }
        cursor_ += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadUtf(nullptr, 0, length);
    }

private:
    const BYTE* cursor_ = nullptr;
    const BYTE* end_ = nullptr;
};

void SendSoulPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket =
        reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void BeginWarehouseQuery(DWORD now, LONG verifyPass)
{
    InterlockedExchange(&g_verifyPass, verifyPass);
    InterlockedExchange(&g_queryComplete, 0);
    InterlockedExchange(&g_seenPageMask, 0);
    InterlockedExchange(&g_seenPageCount, 0);
    InterlockedExchange(&g_totalPages, 0);
    InterlockedExchange(&g_candidateCount, 0);
    InterlockedExchange(&g_candidateIndex, 0);
    InterlockedExchange(&g_destroyInfoReady, 0);
    InterlockedExchange(&g_decomposeState, kWaitingWarehouse);
    InterlockedExchange(
        &g_decomposeDeadlineTick,
        static_cast<LONG>(now + kSoulResponseTimeoutMs));

    const BYTE payload[4]{};
    SendSoulPacket(kSoulWarehouseOpcode, payload, sizeof(payload));
}

void FinishDecomposeToOpen(DWORD now)
{
    InterlockedExchange(&g_decomposeState, kDecomposeIdle);
    InterlockedExchange(&g_destroyInfoReady, 0);
    InterlockedExchange(
        &g_nextDecomposeCheckTick,
        static_cast<LONG>(now + kSoulIdleRecheckMs));
    InterlockedExchange(&g_openPhase, kOpenPhase);
}

bool AppendSoulCandidate(
    const char* id,
    uint16_t idLength,
    uint32_t fightSoulType)
{
    if (!id || idLength == 0 || idLength >= kMaxSoulIdBytes ||
        fightSoulType < 1 || fightSoulType > 6) {
        return false;
    }

    const LONG count = InterlockedCompareExchange(&g_candidateCount, 0, 0);
    if (count < 0 || static_cast<size_t>(count) >= kMaxSoulCandidates) {
        return true;
    }

    SoulCandidate& candidate = g_candidates[count];
    std::memcpy(candidate.id, id, idLength);
    candidate.id[idLength] = '\0';
    candidate.idLength = idLength;
    candidate.fightSoulType = fightSoulType;
    InterlockedIncrement(&g_candidateCount);
    return true;
}

void HandleWarehouseItems(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength == 0 ||
        InterlockedCompareExchange(&g_decomposeState, 0, 0) !=
            kWaitingWarehouse) {
        return;
    }

    SoulPacketReader reader(payload, payloadLength);
    uint16_t page = 0;
    uint16_t totalPages = 0;
    uint16_t itemCount = 0;
    if (!reader.ReadU16(page) || !reader.ReadU16(totalPages) ||
        !reader.ReadU16(itemCount) || page == 0 || page > totalPages ||
        totalPages == 0 || totalPages > kMaxSoulPages) {
        InterlockedExchange(&g_queryComplete, -1);
        return;
    }

    if (page == 1) {
        InterlockedExchange(&g_seenPageMask, 0);
        InterlockedExchange(&g_seenPageCount, 0);
        InterlockedExchange(&g_candidateCount, 0);
        InterlockedExchange(&g_totalPages, totalPages);
    } else if (static_cast<uint16_t>(
                   InterlockedCompareExchange(&g_totalPages, 0, 0)) !=
               totalPages) {
        InterlockedExchange(&g_queryComplete, -1);
        return;
    }

    const uint32_t pageBit = 1u << (page - 1);
    if ((static_cast<uint32_t>(
             InterlockedCompareExchange(&g_seenPageMask, 0, 0)) &
         pageBit) != 0) {
        return;
    }

    bool parsed = true;
    for (uint16_t i = 0; i < itemCount && parsed; ++i) {
        char id[kMaxSoulIdBytes]{};
        uint16_t idLength = 0;
        uint32_t fightSoulType = 0;
        uint32_t quality = 0;
        uint32_t nowLevel = 0;
        uint32_t maxLevel = 0;
        BYTE equipment = 0;
        BYTE lock = 0;
        uint16_t listCount = 0;

        parsed = reader.ReadUtf(id, sizeof(id), idLength) &&
            reader.ReadU32(fightSoulType) &&
            reader.ReadU32(quality) &&
            reader.SkipUtf() &&
            reader.SkipUtf() &&
            reader.ReadU32(nowLevel) &&
            reader.ReadU32(maxLevel) &&
            reader.ReadByte(equipment) &&
            reader.SkipUtf() &&
            reader.ReadByte(lock);

        if (!parsed) {
            break;
        }

        if (!reader.ReadU16(listCount)) {
            parsed = false;
            break;
        }
        for (uint16_t baseIndex = 0; baseIndex < listCount; ++baseIndex) {
            if (!reader.SkipUtf() || !reader.SkipUtf() || !reader.SkipUtf()) {
                parsed = false;
                break;
            }
        }
        if (!parsed) {
            break;
        }

        if (!reader.ReadU16(listCount)) {
            parsed = false;
            break;
        }
        for (uint16_t randomIndex = 0; randomIndex < listCount; ++randomIndex) {
            uint32_t ignoredNowLevel = 0;
            uint32_t ignoredMaxLevel = 0;
            if (!reader.SkipUtf() || !reader.SkipUtf() ||
                !reader.ReadU32(ignoredNowLevel) ||
                !reader.ReadU32(ignoredMaxLevel) || !reader.SkipUtf()) {
                parsed = false;
                break;
            }
        }
        if (!parsed || !reader.SkipUtf()) {
            parsed = false;
            break;
        }

        if ((quality == 1 || quality == 2) &&
            equipment == 0 && lock == 0) {
            AppendSoulCandidate(id, idLength, fightSoulType);
        }
    }

    if (!parsed) {
        InterlockedExchange(&g_queryComplete, -1);
        return;
    }

    InterlockedOr(&g_seenPageMask, static_cast<LONG>(pageBit));
    const LONG seenPages = InterlockedIncrement(&g_seenPageCount);
    const LONG expectedPages =
        InterlockedCompareExchange(&g_totalPages, 0, 0);
    if (seenPages == expectedPages) {
        InterlockedExchange(&g_queryComplete, 1);
    }
}

void SendSoulDestroyInfo(const SoulCandidate& candidate)
{
    if (candidate.idLength == 0 ||
        candidate.idLength >= kMaxSoulIdBytes ||
        candidate.fightSoulType < 1 ||
        candidate.fightSoulType > 6) {
        return;
    }

    InterlockedExchange(
        &g_pendingSoulIdLength,
        static_cast<LONG>(candidate.idLength));
    InterlockedExchange(
        &g_pendingSoulType,
        static_cast<LONG>(candidate.fightSoulType));
    std::memcpy(
        g_pendingSoulId,
        candidate.id,
        static_cast<size_t>(candidate.idLength));
    g_pendingSoulId[candidate.idLength] = '\0';
    InterlockedExchange(&g_destroyInfoReady, 0);

    BYTE payload[2 + kMaxSoulIdBytes + 4]{};
    size_t cursor = 0;
    payload[cursor++] =
        static_cast<BYTE>((candidate.idLength >> 8) & 0xFF);
    payload[cursor++] = static_cast<BYTE>(candidate.idLength & 0xFF);
    std::memcpy(payload + cursor, candidate.id, candidate.idLength);
    cursor += candidate.idLength;
    payload[cursor++] =
        static_cast<BYTE>((candidate.fightSoulType >> 24) & 0xFF);
    payload[cursor++] =
        static_cast<BYTE>((candidate.fightSoulType >> 16) & 0xFF);
    payload[cursor++] =
        static_cast<BYTE>((candidate.fightSoulType >> 8) & 0xFF);
    payload[cursor++] =
        static_cast<BYTE>(candidate.fightSoulType & 0xFF);
    SendSoulPacket(
        kSoulDestroyInfoOpcode,
        payload,
        static_cast<uint32_t>(cursor));
}

void SendSoulDestroySave()
{
    const LONG idLength = InterlockedCompareExchange(
        &g_pendingSoulIdLength, 0, 0);
    const LONG fightSoulType = InterlockedCompareExchange(
        &g_pendingSoulType, 0, 0);
    if (idLength <= 0 || idLength >= static_cast<LONG>(kMaxSoulIdBytes) ||
        fightSoulType < 1 || fightSoulType > 6) {
        return;
    }

    BYTE payload[2 + kMaxSoulIdBytes + 1 + 4]{};
    size_t cursor = 0;
    payload[cursor++] = static_cast<BYTE>((idLength >> 8) & 0xFF);
    payload[cursor++] = static_cast<BYTE>(idLength & 0xFF);
    std::memcpy(
        payload + cursor,
        g_pendingSoulId,
        static_cast<size_t>(idLength));
    cursor += static_cast<size_t>(idLength);
    payload[cursor++] = 1;
    const uint32_t type = static_cast<uint32_t>(fightSoulType);
    payload[cursor++] = static_cast<BYTE>((type >> 24) & 0xFF);
    payload[cursor++] = static_cast<BYTE>((type >> 16) & 0xFF);
    payload[cursor++] = static_cast<BYTE>((type >> 8) & 0xFF);
    payload[cursor++] = static_cast<BYTE>(type & 0xFF);
    SendSoulPacket(
        kSoulDestroySaveOpcode,
        payload,
        static_cast<uint32_t>(cursor));
}

bool TrySendSoulDestroySave(DWORD now)
{
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_decomposeState, 0, 0) !=
            kWaitingDestroyInfo) {
        return false;
    }

    if (InterlockedCompareExchange(&g_destroyInfoReady, 0, 1) != 1) {
        return false;
    }

    if (InterlockedCompareExchange(
            &g_decomposeState,
            kWaitingAfterSave,
            kWaitingDestroyInfo) != kWaitingDestroyInfo) {
        InterlockedExchange(&g_destroyInfoReady, 1);
        return false;
    }

    SendSoulDestroySave();
    InterlockedExchange(
        &g_decomposeDeadlineTick,
        static_cast<LONG>(now + kSoulResponseTimeoutMs));
    return true;
}

void ConfirmTick()
{
    TrySendSoulDestroySave(GetGameTick());
}

void HandleSoulDestroyInfo(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength == 0 ||
        InterlockedCompareExchange(&g_decomposeState, 0, 0) !=
            kWaitingDestroyInfo) {
        return;
    }

    SoulPacketReader reader(payload, payloadLength);
    char id[kMaxSoulIdBytes]{};
    uint16_t idLength = 0;
    uint32_t fightSoulType = 0;
    if (!reader.SkipUtf() ||
        !reader.ReadUtf(id, sizeof(id), idLength) ||
        !reader.ReadU32(fightSoulType) ||
        !reader.SkipUtf()) {
        return;
    }

    const LONG pendingLength = InterlockedCompareExchange(
        &g_pendingSoulIdLength, 0, 0);
    const LONG pendingType = InterlockedCompareExchange(
        &g_pendingSoulType, 0, 0);
    if (pendingLength != static_cast<LONG>(idLength) ||
        pendingType != static_cast<LONG>(fightSoulType) ||
        pendingLength <= 0 ||
        pendingLength >= static_cast<LONG>(kMaxSoulIdBytes) ||
        std::memcmp(
            id,
            g_pendingSoulId,
            static_cast<size_t>(pendingLength)) != 0) {
        return;
    }

    InterlockedExchange(&g_destroyInfoReady, 1);
}

void TickDecompose(DWORD now)
{
    const LONG state = InterlockedCompareExchange(&g_decomposeState, 0, 0);
    if (state == kDecomposeIdle) {
        const LONG nextAction = InterlockedCompareExchange(
            &g_nextDecomposeActionTick, 0, 0);
        if (static_cast<LONG>(
                now - static_cast<DWORD>(nextAction)) < 0) {
            return;
        }
        BeginWarehouseQuery(now, 0);
        return;
    }

    if (state == kWaitingWarehouse) {
        const LONG queryComplete = InterlockedCompareExchange(
            &g_queryComplete, 0, 0);
        if (queryComplete != 0) {
            if (queryComplete < 0) {
                FinishDecomposeToOpen(now);
                return;
            }
            const LONG candidateCount = InterlockedCompareExchange(
                &g_candidateCount, 0, 0);
            if (candidateCount <= 0) {
                FinishDecomposeToOpen(now);
                return;
            }
            InterlockedExchange(&g_candidateIndex, 0);
            InterlockedExchange(&g_decomposeState, kSendDestroyInfo);
            InterlockedExchange(
                &g_nextDecomposeActionTick,
                static_cast<LONG>(now));
            return;
        }

        const LONG deadline = InterlockedCompareExchange(
            &g_decomposeDeadlineTick, 0, 0);
        if (static_cast<LONG>(now - static_cast<DWORD>(deadline)) >= 0) {
            FinishDecomposeToOpen(now);
        }
        return;
    }

    if (state == kSendDestroyInfo) {
        const LONG nextAction = InterlockedCompareExchange(
            &g_nextDecomposeActionTick, 0, 0);
        if (static_cast<LONG>(
                now - static_cast<DWORD>(nextAction)) < 0) {
            return;
        }

        const LONG candidateCount = InterlockedCompareExchange(
            &g_candidateCount, 0, 0);
        LONG candidateIndex = InterlockedCompareExchange(
            &g_candidateIndex, 0, 0);
        if (candidateIndex < 0) {
            candidateIndex = 0;
            InterlockedExchange(&g_candidateIndex, candidateIndex);
        }
        if (candidateIndex >= candidateCount) {
            const LONG verifyPass = InterlockedCompareExchange(
                &g_verifyPass, 0, 0);
            if (verifyPass >= kMaxSoulVerifyPasses) {
                FinishDecomposeToOpen(now);
            } else {
                BeginWarehouseQuery(now, verifyPass + 1);
            }
            return;
        }

        SendSoulDestroyInfo(g_candidates[candidateIndex]);
        InterlockedExchange(&g_destroyInfoReady, 0);
        InterlockedExchange(&g_decomposeState, kWaitingDestroyInfo);
        InterlockedExchange(
            &g_decomposeDeadlineTick,
            static_cast<LONG>(now + kSoulResponseTimeoutMs));
        return;
    }

    if (state == kWaitingDestroyInfo) {
        if (TrySendSoulDestroySave(now)) {
            return;
        }

        const LONG deadline = InterlockedCompareExchange(
            &g_decomposeDeadlineTick, 0, 0);
        if (static_cast<LONG>(now - static_cast<DWORD>(deadline)) >= 0) {
            InterlockedIncrement(&g_candidateIndex);
            InterlockedExchange(&g_decomposeState, kSendDestroyInfo);
        }
        return;
    }

    if (state == kWaitingAfterSave) {
        InterlockedIncrement(&g_candidateIndex);
        InterlockedExchange(&g_decomposeState, kSendDestroyInfo);
        InterlockedExchange(
            &g_nextDecomposeActionTick,
            static_cast<LONG>(now));
    }
}

bool TryOpenOneChest()
{
    if (!SupremeWash::IsMainBagSafeToOpen()) {
        return false;
    }

    const uint32_t itemArray =
        ReadGameU32(g_mainBase + kItemArrayOffset);
    const uint32_t itemCount =
        ReadGameU32(g_mainBase + kItemCountOffset);
    if (itemArray == 0 || itemCount == 0 || itemCount > kMaxItemCount) {
        return false;
    }

    for (const wchar_t* target : kTargetNames) {
        for (uint32_t i = 0; i < itemCount; ++i) {
            const uint32_t item =
                ReadGameU32(itemArray + i * sizeof(uint32_t));
            if (item == 0) {
                continue;
            }

            const uint32_t key = ReadGameU32(item);
            const uint16_t bagId =
                static_cast<uint16_t>((key >> 16) & 0xFFFF);
            const uint16_t index =
                static_cast<uint16_t>(key & 0xFFFF);
            if (bagId != kStorageBagId ||
                ReadGameU16(item + 0x18) == 0) {
                continue;
            }

            wchar_t name[64]{};
            if (!ReadItemName(ReadGameU32(item + 0x14), name, _countof(name)) ||
                _wcsicmp(name, target) != 0) {
                continue;
            }

            SupremeWash::InvalidateMainBagAfterOpen();
            SendOpenChest(bagId, index);
            GameLog::Write(kUseLogFormat, name);
            return true;
        }
    }
    return false;
}

void HandleRecvPacket(
    uint32_t opcode,
    const BYTE* payload,
    uint32_t payloadLength)
{
    if (g_mainBase == 0 ||
        InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case kSoulWarehouseItemsOpcode:
        HandleWarehouseItems(payload, payloadLength);
        break;
    case kSoulDestroyInfoResultOpcode:
        HandleSoulDestroyInfo(payload, payloadLength);
        break;
    default:
        break;
    }
}

void Tick()
{
    if (g_mainBase == 0 ||
        InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        return;
    }

    __try {
        const DWORD now = GetGameTick();
        if (InterlockedCompareExchange(&g_openPhase, 0, 0) ==
            kDecomposePhase) {
            TickDecompose(now);
            return;
        }

        if (TryOpenOneChest()) {
            InterlockedExchange(&g_openCycleHadBox, 1);
            InterlockedExchange(&g_nextDecomposeCheckTick, 0);
            return;
        }

        const bool openedThisCycle =
            InterlockedCompareExchange(&g_openCycleHadBox, 0, 0) != 0;
        const DWORD nextCheck = static_cast<DWORD>(
            InterlockedCompareExchange(&g_nextDecomposeCheckTick, 0, 0));
        if (openedThisCycle ||
            static_cast<LONG>(now - nextCheck) >= 0) {
            InterlockedExchange(&g_openCycleHadBox, 0);
            InterlockedExchange(&g_openPhase, kDecomposePhase);
            InterlockedExchange(&g_decomposeState, kDecomposeIdle);
            InterlockedExchange(
                &g_nextDecomposeActionTick,
                static_cast<LONG>(now));
            TickDecompose(now);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
}

}

namespace ShenBingPu
{

constexpr uint32_t kPanelQueryOpcode = 0x33B5;
constexpr uint32_t kPanelResultOpcode = 0x33B6;
constexpr uint32_t kExtractResultOpcode = 0x33B8;
constexpr uint32_t kExtractOpcode = 0x33B9;
constexpr uint32_t kFreeSingleType = 1;
constexpr uint32_t kItemSingleType = 2;
constexpr uint32_t kYellowAndBelow = 1;
constexpr DWORD kPanelTimeoutMs = 60000;
constexpr DWORD kResultTimeoutMs = 60000;
constexpr DWORD kIdleRefreshMs = 20 * 60 * 1000;
constexpr uintptr_t kSystemSwitchOffset = 0x230324;
constexpr uintptr_t kPropertiesOffset = 0x23051C;
constexpr uintptr_t kPropertyLookupOffset = 0x309A0;
constexpr uint32_t kUnlockPropertyId = 404;
constexpr uint32_t kUnlockPropertyValue = 0x62;
const wchar_t kRemainingLogFormat[] = L"\x795E\x5175\x7B26 %d";

enum State : LONG
{
    kIdle = 0,
    kWaitingPanel = 1,
    kWaitingResult = 2
};

volatile LONG g_state = kIdle;
volatile LONG g_deadlineTick = 0;
volatile LONG g_nextRefreshTick = 0;
volatile LONG g_panelValid = 0;
volatile LONG g_panelEvent = 0;
volatile LONG g_charmCount = -1;
volatile LONG g_freeCount = 0;
volatile LONG g_priceOfItem = 1;
volatile LONG g_logAfterRefresh = 0;
volatile LONG g_pendingLog = 0;
volatile LONG g_pendingLogCount = 0;
volatile LONG g_wasEnabled = 0;

bool IsEnabled()
{
    return g_mainBase != 0 &&
        ReadGameU32(g_mainBase + kSystemSwitchOffset) != 0;
}

bool IsUnlocked()
{
    if (g_mainBase == 0) {
        return false;
    }

    __try {
        using LookupFn = int(__thiscall*)(void*, int);
        LookupFn lookup =
            reinterpret_cast<LookupFn>(g_mainBase + kPropertyLookupOffset);
        const uintptr_t record = static_cast<uintptr_t>(
            lookup(
                reinterpret_cast<void*>(g_mainBase + kPropertiesOffset),
                static_cast<int>(kUnlockPropertyId)));
        return record != 0 &&
            ReadGameU32(record + 4) >= kUnlockPropertyValue;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void SendShenBingPacket(
    uint32_t opcode,
    const void* payload,
    uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket =
        reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void ResetTransient()
{
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextRefreshTick, 0);
    InterlockedExchange(&g_panelValid, 0);
    InterlockedExchange(&g_panelEvent, 0);
    InterlockedExchange(&g_logAfterRefresh, 0);
    InterlockedExchange(&g_pendingLog, 0);
}

void SendPanelQuery()
{
    InterlockedExchange(
        &g_deadlineTick,
        static_cast<LONG>(GetGameTick() + kPanelTimeoutMs));
    InterlockedExchange(&g_state, kWaitingPanel);
    SendShenBingPacket(kPanelQueryOpcode, nullptr, 0);
}

void SendExtract(uint32_t type)
{
    BYTE payload[8]{};
    payload[3] = static_cast<BYTE>(type & 0xFF);
    payload[7] = static_cast<BYTE>(kYellowAndBelow & 0xFF);
    InterlockedExchange(&g_logAfterRefresh, 1);
    InterlockedExchange(
        &g_deadlineTick,
        static_cast<LONG>(GetGameTick() + kResultTimeoutMs));
    InterlockedExchange(&g_state, kWaitingResult);
    SendShenBingPacket(kExtractOpcode, payload, sizeof(payload));
}

void DrainPendingLog()
{
    if (InterlockedExchange(&g_pendingLog, 0) == 0) {
        return;
    }
    const LONG remaining =
        InterlockedCompareExchange(&g_pendingLogCount, 0, 0);
    GameLog::Write(kRemainingLogFormat, remaining);
}

void HandlePanel(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 16) {
        return;
    }

    const LONG charmCount =
        static_cast<LONG>(ReadBe32Unaligned(payload));
    const LONG priceOfItem =
        static_cast<LONG>(ReadBe32Unaligned(payload + 8));
    const LONG freeCount =
        static_cast<LONG>(ReadBe32Unaligned(payload + 12));
    InterlockedExchange(&g_charmCount, charmCount);
    InterlockedExchange(&g_priceOfItem, priceOfItem > 0 ? priceOfItem : 1);
    InterlockedExchange(&g_freeCount, freeCount);
    InterlockedExchange(&g_panelValid, 1);
    InterlockedExchange(&g_panelEvent, 1);
    InterlockedExchange(&g_state, kIdle);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextRefreshTick, 0);

    if (InterlockedExchange(&g_logAfterRefresh, 0) != 0) {
        InterlockedExchange(&g_pendingLogCount, charmCount);
        InterlockedExchange(&g_pendingLog, 1);
    }
}

void HandleRecvPacket(
    uint32_t opcode,
    const BYTE* payload,
    uint32_t payloadLength)
{
    if (!IsEnabled()) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case kPanelResultOpcode:
        HandlePanel(payload, payloadLength);
        break;
    case kExtractResultOpcode:
        if (InterlockedCompareExchange(
                &g_state, 0, 0) != kWaitingResult) {
            break;
        }
        InterlockedExchange(&g_state, kIdle);
        InterlockedExchange(&g_deadlineTick, 0);
        InterlockedExchange(&g_panelValid, 0);
        InterlockedExchange(&g_nextRefreshTick, 0);
        break;
    default:
        break;
    }
}

void Tick()
{
    if (g_mainBase == 0) {
        return;
    }

    const bool enabled = IsEnabled();
    const bool wasEnabled =
        InterlockedExchange(&g_wasEnabled, enabled ? 1 : 0) != 0;
    if (!enabled) {
        if (wasEnabled) {
            ResetTransient();
        }
        return;
    }
    if (!wasEnabled) {
        ResetTransient();
    }
    if (!IsUnlocked()) {
        return;
    }

    DrainPendingLog();
    const DWORD now = GetGameTick();
    const LONG state = InterlockedCompareExchange(&g_state, 0, 0);
    if (state == kWaitingPanel || state == kWaitingResult) {
        const DWORD deadline = static_cast<DWORD>(
            InterlockedCompareExchange(&g_deadlineTick, 0, 0));
        if (static_cast<LONG>(now - deadline) >= 0) {
            InterlockedExchange(&g_state, kIdle);
            InterlockedExchange(&g_deadlineTick, 0);
            InterlockedExchange(
                &g_nextRefreshTick,
                static_cast<LONG>(now + kIdleRefreshMs));
        }
        return;
    }

    if (InterlockedExchange(&g_panelEvent, 0) != 0) {
        const LONG freeCount =
            InterlockedCompareExchange(&g_freeCount, 0, 0);
        if (freeCount > 0) {
            SendExtract(kFreeSingleType);
            return;
        }

        const LONG charmCount =
            InterlockedCompareExchange(&g_charmCount, 0, 0);
        const LONG priceOfItem =
            InterlockedCompareExchange(&g_priceOfItem, 0, 0);
        if (charmCount > 1 && priceOfItem > 0 &&
            charmCount >= priceOfItem) {
            SendExtract(kItemSingleType);
            return;
        }

        InterlockedExchange(
            &g_nextRefreshTick,
            static_cast<LONG>(now + kIdleRefreshMs));
        return;
    }

    const DWORD nextRefresh = static_cast<DWORD>(
        InterlockedCompareExchange(&g_nextRefreshTick, 0, 0));
    if (InterlockedCompareExchange(&g_panelValid, 0, 0) == 0 ||
        static_cast<LONG>(now - nextRefresh) >= 0) {
        SendPanelQuery();
    }
}

}

namespace ActivityLogin
{
constexpr uint32_t kActivityType = 20030;
constexpr DWORD kDailySwitchOffset = 0x2302EC;
constexpr DWORD kInitialRetryMs = 10000;
constexpr DWORD kClaimToQueryMs = 2000;
constexpr DWORD kVerifyRetryMs = 5000;
constexpr DWORD kNextClaimMs = 1000;
constexpr DWORD kCycleIntervalMs = 20 * 60 * 1000;
constexpr DWORD kActivityMissingRetryMs = 30000;
constexpr LONG kMaxVerifyRetries = 3;
constexpr size_t kMaxRewards = 256;

struct RewardEntry
{
    BYTE state = 0;
    BYTE rewardId = 0;
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) {
            return false;
        }
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

volatile LONG g_tickRunning = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_state = 0;
volatile LONG g_targetId = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_nextCheckTick = 0;
volatile LONG g_detailVersion = 0;
volatile LONG g_seenDetailVersion = 0;
volatile LONG g_detailType = 0;
volatile LONG g_detailId = 0;
volatile LONG g_rewardCount = 0;
volatile LONG g_pendingReward = -1;
volatile LONG g_verifyRetries = 0;
volatile LONG g_queryCount = 0;
volatile LONG g_claimCount = 0;
volatile LONG g_verifiedCount = 0;
volatile LONG g_pendingLog = 0;
volatile LONG g_pendingLogDay = 0;
volatile LONG g_logCount = 0;
volatile LONG g_parseError = 0;
RewardEntry g_rewards[kMaxRewards]{};
BYTE g_blockedRewards[256]{};
BYTE g_queryPayload[8]{};
BYTE g_claimPayload[9]{};

const wchar_t kRewardLogFormat[] =
    L"\x6D3B\x52D5\x767B\x5165\x0020\x7B2C%d\x65E5\x734E\x52F5";

bool IsEnabled()
{
    return g_mainBase != 0 && ReadGameU32(g_mainBase + kDailySwitchOffset) != 0;
}

void WriteBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void ResetState()
{
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_targetId, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_nextCheckTick, 0);
    InterlockedExchange(&g_pendingReward, -1);
    InterlockedExchange(&g_verifyRetries, 0);
    std::memset(g_blockedRewards, 0, sizeof(g_blockedRewards));
}

void ResetCycle()
{
    InterlockedExchange(&g_pendingReward, -1);
    InterlockedExchange(&g_verifyRetries, 0);
    std::memset(g_blockedRewards, 0, sizeof(g_blockedRewards));
}

uint32_t FindNativeActivityId()
{
    if (g_mainBase == 0) {
        return 0;
    }

    __try {
        const uint32_t listAddress = ReadGameU32(g_mainBase + 0x2309F8);
        const uint32_t count = ReadGameU32(g_mainBase + 0x2309FC);
        if (listAddress == 0 || count == 0 || count > 4096) {
            return 0;
        }

        const uint32_t* entries = reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(listAddress));
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t entryAddress = entries[index];
            if (entryAddress == 0) {
                continue;
            }
            const uintptr_t entry = static_cast<uintptr_t>(entryAddress);
            if (ReadGameU32(entry + 8) == kActivityType) {
                return ReadGameU32(entry);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }

    return 0;
}

void BuildBasePayload(BYTE* payload, uint32_t activityId)
{
    WriteBe32(payload, kActivityType);
    WriteBe32(payload + 4, activityId);
}

void SendQuery(DWORD now)
{
    BuildBasePayload(g_queryPayload, static_cast<uint32_t>(g_targetId));
    InterlockedExchange(&g_seenDetailVersion, g_detailVersion);
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kInitialRetryMs));
    InterlockedIncrement(&g_queryCount);
    SendPacket(0x25EC, g_queryPayload, sizeof(g_queryPayload));
}

void SendClaim(BYTE rewardId, DWORD now)
{
    BuildBasePayload(g_claimPayload, static_cast<uint32_t>(g_targetId));
    g_claimPayload[8] = rewardId;
    InterlockedExchange(&g_pendingReward, rewardId);
    InterlockedExchange(&g_verifyRetries, 0);
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kClaimToQueryMs));
    InterlockedExchange(&g_state, 2);
    InterlockedIncrement(&g_claimCount);
    SendPacket(0x25EF, g_claimPayload, sizeof(g_claimPayload));
}

LONG FindRewardState(LONG rewardId)
{
    const LONG count = g_rewardCount;
    for (LONG index = 0; index < count && index < static_cast<LONG>(kMaxRewards); ++index) {
        if (g_rewards[index].rewardId == static_cast<BYTE>(rewardId)) {
            return g_rewards[index].state;
        }
    }
    return -1;
}

void DrainPendingLog()
{
    if (InterlockedExchange(&g_pendingLog, 0) == 0) {
        return;
    }
    GameLog::Write(kRewardLogFormat, static_cast<uint32_t>(g_pendingLogDay));
    InterlockedIncrement(&g_logCount);
}

void FinishCycle(DWORD now)
{
    InterlockedExchange(&g_nextCheckTick, static_cast<LONG>(now + kCycleIntervalMs));
    InterlockedExchange(&g_state, 0);
}

void ProcessClaimableRewards(DWORD now)
{
    if (g_detailType != static_cast<LONG>(kActivityType) || g_detailId != g_targetId) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kInitialRetryMs));
        InterlockedExchange(&g_state, 1);
        return;
    }

    const LONG count = g_rewardCount;
    for (LONG index = 0; index < count && index < static_cast<LONG>(kMaxRewards); ++index) {
        const RewardEntry reward = g_rewards[index];
        if (reward.state == 2 && g_blockedRewards[reward.rewardId] == 0) {
            SendClaim(reward.rewardId, now);
            return;
        }
    }
    FinishCycle(now);
}

void RetryOrBlockPending(DWORD now)
{
    const LONG retry = InterlockedIncrement(&g_verifyRetries);
    if (retry >= kMaxVerifyRetries) {
        const LONG rewardId = g_pendingReward;
        if (rewardId >= 0 && rewardId <= 255) {
            g_blockedRewards[rewardId] = 1;
        }
        InterlockedExchange(&g_pendingReward, -1);
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kNextClaimMs));
        InterlockedExchange(&g_state, 4);
        return;
    }
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kVerifyRetryMs));
    InterlockedExchange(&g_state, 2);
}

void HandleDetail(const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || payloadLength < 11) {
        InterlockedIncrement(&g_parseError);
        return;
    }

    PacketReader reader{ payload, payload + payloadLength };
    uint32_t activityType = 0;
    uint32_t activityId = 0;
    BYTE panelState = 0;
    uint16_t rewardCount = 0;
    if (!reader.ReadU32(activityType) ||
        !reader.ReadU32(activityId) ||
        !reader.SkipUtf() ||
        !reader.ReadByte(panelState) ||
        !reader.ReadU16(rewardCount)) {
        InterlockedIncrement(&g_parseError);
        return;
    }

    RewardEntry parsed[kMaxRewards]{};
    LONG storedCount = 0;
    for (uint16_t index = 0; index < rewardCount; ++index) {
        BYTE state = 0;
        BYTE rewardId = 0;
        uint16_t detailCount = 0;
        if (!reader.SkipUtf() ||
            !reader.ReadByte(state) ||
            !reader.ReadByte(rewardId) ||
            !reader.ReadU16(detailCount)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        for (uint16_t detailIndex = 0; detailIndex < detailCount; ++detailIndex) {
            BYTE prizeType = 0;
            uint32_t amount = 0;
            if (!reader.ReadByte(prizeType) ||
                !reader.SkipUtf() ||
                !reader.ReadU32(amount) ||
                !reader.SkipUtf()) {
                InterlockedIncrement(&g_parseError);
                return;
            }
        }
        if (!reader.SkipUtf() || !reader.SkipUtf()) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        if (storedCount < static_cast<LONG>(kMaxRewards)) {
            parsed[storedCount++] = RewardEntry{ state, rewardId };
        }
    }

    if (activityType != kActivityType) {
        return;
    }

    std::memcpy(g_rewards, parsed, static_cast<size_t>(storedCount) * sizeof(RewardEntry));
    InterlockedExchange(&g_rewardCount, storedCount);
    InterlockedExchange(&g_detailType, static_cast<LONG>(activityType));
    InterlockedExchange(&g_detailId, static_cast<LONG>(activityId));
    InterlockedIncrement(&g_detailVersion);
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if ((opcode & 0xFFFF) == 0x25ED) {
        HandleDetail(payload, payloadLength);
    }
}

void TickImpl()
{
    DrainPendingLog();
    if (!IsEnabled()) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) {
            ResetState();
        }
        return;
    }

    const DWORD now = GetGameTick();
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        ResetState();
    }

    switch (g_state) {
    case 0:
        if (g_nextCheckTick != 0 &&
            static_cast<LONG>(now - static_cast<DWORD>(g_nextCheckTick)) < 0) {
            return;
        }
        ResetCycle();
        InterlockedExchange(&g_targetId, static_cast<LONG>(FindNativeActivityId()));
        if (g_targetId == 0) {
            InterlockedExchange(&g_nextCheckTick, static_cast<LONG>(now + kActivityMissingRetryMs));
            return;
        }
        SendQuery(now);
        InterlockedExchange(&g_state, 1);
        return;
    case 1:
        if (g_detailVersion != g_seenDetailVersion) {
            InterlockedExchange(&g_seenDetailVersion, g_detailVersion);
            ProcessClaimableRewards(now);
        } else if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) >= 0) {
            SendQuery(now);
        }
        return;
    case 2:
        if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) >= 0) {
            SendQuery(now);
            InterlockedExchange(&g_state, 3);
        }
        return;
    case 3:
        if (g_detailVersion != g_seenDetailVersion) {
            InterlockedExchange(&g_seenDetailVersion, g_detailVersion);
            const LONG pending = g_pendingReward;
            if (pending >= 0 && FindRewardState(pending) == 3) {
                InterlockedExchange(&g_pendingLogDay, pending + 1);
                InterlockedExchange(&g_pendingLog, 1);
                InterlockedIncrement(&g_verifiedCount);
                InterlockedExchange(&g_pendingReward, -1);
                InterlockedExchange(&g_verifyRetries, 0);
                InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kNextClaimMs));
                InterlockedExchange(&g_state, 4);
            } else {
                RetryOrBlockPending(now);
            }
        } else if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) >= 0) {
            RetryOrBlockPending(now);
        }
        return;
    case 4:
        if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) >= 0) {
            ProcessClaimableRewards(now);
        }
        return;
    default:
        InterlockedExchange(&g_state, 0);
        return;
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

bool BuildDailyGuardCode(uintptr_t base, CodeBuffer& code)
{
    return AppendCmpDwordAbsImm8(code, static_cast<uint32_t>(base + kDailySwitchOffset), 0) &&
        AppendJeShort(code, 0x01) &&
        AppendByte(code, 0xC3) &&
        AppendFunctionPrologueWithStack(code, 0x14) &&
        AppendRel32Instruction(code, 0xE9, base + 0x39F26);
}

}

namespace TeamBattleReward
{
constexpr DWORD kRetryDelayMs = 30 * 60 * 1000;
constexpr DWORD kResponseTimeoutMs = 15000;

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) {
            return false;
        }
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }
};

volatile LONG g_tickRunning = 0;
volatile LONG g_wasEnabled = 0;
volatile LONG g_state = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_dailyNextTick = 0;
volatile LONG g_rankNextTick = 0;
volatile LONG g_dailyDoneDate = 0;
volatile LONG g_rankDoneDate = 0;
volatile LONG g_pendingLog = 0;
volatile LONG g_parseError = 0;
volatile LONG g_dailyQueryCount = 0;
volatile LONG g_dailyClaimCount = 0;
volatile LONG g_rankQueryCount = 0;
volatile LONG g_rankClaimCount = 0;
volatile LONG g_dailySuccessCount = 0;
volatile LONG g_rankSuccessCount = 0;
BYTE g_dailyQueryPayload[4]{};

const wchar_t kLogFormat[] = L"%s";
const wchar_t kDailyRewardLog[] = L"\x7D44\x968A\x6230\x0020\x6BCF\x65E5\x734E\x52F5";
const wchar_t kRankRewardLog[] = L"\x7D44\x968A\x6230\x0020\x6230\x968A\x734E\x52F5";

bool IsEnabled()
{
    return TaskDispatchUi::g_teamBattleRewardSwitch != 0;
}

LONG DateKey(const SYSTEMTIME& time)
{
    return static_cast<LONG>(time.wYear * 10000 + time.wMonth * 100 + time.wDay);
}

bool TickReached(DWORD now, LONG target)
{
    return target == 0 || static_cast<LONG>(now - static_cast<DWORD>(target)) >= 0;
}

bool SkipBonusArray(PacketReader& reader, uint16_t* countOut = nullptr)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }
    if (countOut) {
        *countOut = count;
    }
    for (uint16_t index = 0; index < count; ++index) {
        if (!reader.Skip(6) || !reader.SkipUtf()) {
            return false;
        }
    }
    return true;
}

bool SkipRankList(PacketReader& reader)
{
    uint16_t rankCount = 0;
    if (!reader.ReadU16(rankCount)) {
        return false;
    }
    for (uint16_t rankIndex = 0; rankIndex < rankCount; ++rankIndex) {
        if (!reader.Skip(4) || !reader.SkipUtf() || !reader.Skip(6)) {
            return false;
        }
        uint16_t memberCount = 0;
        if (!reader.ReadU16(memberCount)) {
            return false;
        }
        for (uint16_t memberIndex = 0; memberIndex < memberCount; ++memberIndex) {
            if (!reader.Skip(8) || !reader.SkipUtf() || !reader.Skip(1) || !reader.SkipUtf()) {
                return false;
            }
        }
        if (!reader.SkipUtf()) {
            return false;
        }
    }
    return true;
}

bool ParseDailyPanel(const BYTE* payload, uint32_t payloadLength, bool& claimable)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t battleState = 0;
    BYTE receiveState = 0;
    uint32_t goldReward = 0;
    claimable = false;
    if (!reader.ReadU32(battleState) ||
        !reader.Skip(28) ||
        !reader.SkipUtf() ||
        !reader.Skip(18) ||
        !reader.SkipUtf() ||
        !reader.Skip(2) ||
        !SkipBonusArray(reader) ||
        !reader.ReadByte(receiveState) ||
        !reader.ReadU32(goldReward)) {
        return false;
    }
    claimable = battleState == 2 && receiveState == 0 && static_cast<int32_t>(goldReward) <= 0;
    return true;
}

bool ParseRankPanel(const BYTE* payload, uint32_t payloadLength, bool& claimable)
{
    PacketReader reader{ payload, payload + payloadLength };
    uint32_t ownRank = 0;
    uint16_t rewardCount = 0;
    BYTE receiveState = 0;
    uint32_t goldReward = 0;
    uint32_t teamBattleState = 0;
    claimable = false;
    if (!SkipRankList(reader) ||
        !reader.ReadU32(ownRank) ||
        !SkipBonusArray(reader, &rewardCount) ||
        !reader.ReadByte(receiveState) ||
        !reader.ReadU32(goldReward) ||
        !reader.ReadU32(teamBattleState) ||
        !reader.SkipUtf()) {
        return false;
    }
    claimable = teamBattleState != 1 &&
        ownRank > 0 &&
        rewardCount > 0 &&
        goldReward == 0 &&
        receiveState == 0;
    return true;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void DrainPendingLog()
{
    const LONG pending = InterlockedExchange(&g_pendingLog, 0);
    if (pending == 1) {
        GameLog::Write(kLogFormat, kDailyRewardLog);
    } else if (pending == 2) {
        GameLog::Write(kLogFormat, kRankRewardLog);
    }
}

void ResetState()
{
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_dailyNextTick, 0);
    InterlockedExchange(&g_rankNextTick, 0);
}

void OnEnabledChanged(LONG enabled)
{
    InterlockedExchange(&g_wasEnabled, enabled != 0 ? 1 : 0);
    ResetState();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    const uint32_t packetOpcode = opcode & 0xFFFF;
    const DWORD now = GetGameTick();
    if (packetOpcode == 0x34C4) {
        bool claimable = false;
        if (!ParseDailyPanel(payload, payloadLength, claimable)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        if (g_state != 1) {
            return;
        }
        if (claimable) {
            InterlockedExchange(&g_state, 2);
        } else {
            InterlockedExchange(&g_dailyNextTick, static_cast<LONG>(now + kRetryDelayMs));
            InterlockedExchange(&g_state, 0);
        }
        return;
    }
    if (packetOpcode == 0x34C3) {
        bool claimable = false;
        if (!ParseRankPanel(payload, payloadLength, claimable)) {
            InterlockedIncrement(&g_parseError);
            return;
        }
        if (g_state != 4) {
            return;
        }
        if (claimable) {
            InterlockedExchange(&g_state, 5);
        } else {
            InterlockedExchange(&g_rankNextTick, static_cast<LONG>(now + kRetryDelayMs));
            InterlockedExchange(&g_state, 0);
        }
        return;
    }
    if (packetOpcode == 0x34D5 && g_state == 3) {
        SYSTEMTIME localTime{};
        GetLocalTime(&localTime);
        InterlockedExchange(&g_dailyDoneDate, DateKey(localTime));
        InterlockedExchange(&g_dailyNextTick, 0);
        InterlockedExchange(&g_pendingLog, 1);
        InterlockedIncrement(&g_dailySuccessCount);
        InterlockedExchange(&g_state, 0);
        return;
    }
    if (packetOpcode == 0x34D6 && g_state == 6) {
        SYSTEMTIME localTime{};
        GetLocalTime(&localTime);
        InterlockedExchange(&g_rankDoneDate, DateKey(localTime));
        InterlockedExchange(&g_rankNextTick, 0);
        InterlockedExchange(&g_pendingLog, 2);
        InterlockedIncrement(&g_rankSuccessCount);
        InterlockedExchange(&g_state, 0);
    }
}

void TickImpl()
{
    DrainPendingLog();
    if (!IsEnabled()) {
        if (InterlockedExchange(&g_wasEnabled, 0) != 0) {
            ResetState();
        }
        return;
    }
    if (InterlockedExchange(&g_wasEnabled, 1) == 0) {
        ResetState();
    }

    const DWORD now = GetGameTick();
    const LONG state = g_state;
    if ((state == 1 || state == 3 || state == 4 || state == 6) &&
        TickReached(now, g_deadlineTick)) {
        if (state == 1 || state == 3) {
            InterlockedExchange(&g_dailyNextTick, static_cast<LONG>(now + kRetryDelayMs));
        } else {
            InterlockedExchange(&g_rankNextTick, static_cast<LONG>(now + kRetryDelayMs));
        }
        InterlockedExchange(&g_state, 0);
        return;
    }
    if (state == 2) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, 3);
        InterlockedIncrement(&g_dailyClaimCount);
        SendPacket(0x34C7, nullptr, 0);
        return;
    }
    if (state == 5) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, 6);
        InterlockedIncrement(&g_rankClaimCount);
        SendPacket(0x34C6, nullptr, 0);
        return;
    }
    if (state != 0) {
        return;
    }

    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    const LONG today = DateKey(localTime);
    if (localTime.wHour >= 16 &&
        g_dailyDoneDate != today &&
        TickReached(now, g_dailyNextTick)) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, 1);
        InterlockedIncrement(&g_dailyQueryCount);
        SendPacket(0x34C0, g_dailyQueryPayload, sizeof(g_dailyQueryPayload));
        return;
    }
    if (localTime.wDayOfWeek == 0 &&
        localTime.wHour >= 16 &&
        g_rankDoneDate != today &&
        TickReached(now, g_rankNextTick)) {
        InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
        InterlockedExchange(&g_state, 4);
        InterlockedIncrement(&g_rankQueryCount);
        SendPacket(0x34BF, nullptr, 0);
    }
}

void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace BattleToken
{
constexpr DWORD kSendGapMs = 400;
constexpr DWORD kResponseTimeoutMs = 10000;
constexpr DWORD kCycleIntervalMs = 30000;
constexpr size_t kMaxTaskRewards = 128;
constexpr size_t kMaxLevelRewards = 256;
constexpr size_t kTaskDescriptionLength = 256;

struct TaskReward
{
    uint32_t week = 0;
    uint32_t taskId = 0;
    wchar_t description[kTaskDescriptionLength]{};
};

struct LevelReward
{
    uint32_t type = 0;
    uint32_t level = 0;
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) {
            return false;
        }
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool ReadUtf(wchar_t* output, size_t capacity)
    {
        uint16_t length = 0;
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) {
            return false;
        }

        if (output && capacity != 0) {
            output[0] = L'\0';
            if (length != 0) {
                const int converted = MultiByteToWideChar(
                    CP_UTF8,
                    0,
                    reinterpret_cast<const char*>(cursor),
                    length,
                    output,
                    static_cast<int>(capacity - 1));
                if (converted > 0) {
                    output[converted] = L'\0';
                }
            }
        }

        cursor += length;
        return true;
    }
};

volatile LONG g_state = 0;
volatile LONG g_lastSendTick = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_cycleTick = 0;
volatile LONG g_currentLevel = 0;
volatile LONG g_parseError = 0;
volatile LONG g_taskCount = 0;
volatile LONG g_taskIndex = 0;
volatile LONG g_levelRewardCount = 0;
volatile LONG g_levelRewardIndex = 0;
volatile LONG g_pendingLevel = 0;
volatile LONG g_pendingType = 0;
volatile LONG g_pendingLevelValid = 0;
volatile LONG g_lastTaskAck = -1;
volatile LONG g_lastLevelAck = -1;
volatile LONG g_tickRunning = 0;
volatile LONG g_pendingTaskLog = 0;
volatile LONG g_pendingTaskLogWeek = 0;
volatile LONG g_pendingLevelLog = 0;
volatile LONG g_pendingLevelLogLevel = 0;
TaskReward g_taskRewards[kMaxTaskRewards]{};
LevelReward g_levelRewards[kMaxLevelRewards]{};
WCHAR g_pendingTaskLogDescription[kTaskDescriptionLength]{};
BYTE g_taskPayload[8]{};
BYTE g_levelPayload[8]{};

const wchar_t kTaskRewardLog[] = L"\x6230\x4EE4\xFF1A\x9818\x53D6\x7B2C%d\x9031\x300C%s\x300D\x4EFB\x52D9\x734E\x52F5";
const wchar_t kLevelRewardLog[] = L"\x6230\x4EE4\xFF1A\x9818\x53D6\x7B2C%d\x7D1A\x6230\x4EE4\x734E\x52F5";

void RefreshBattleTokenLog()
{
    using RefreshLogFn = void(__stdcall*)(uint32_t, uint32_t, uint32_t, uint32_t);
    RefreshLogFn refreshLog = *reinterpret_cast<RefreshLogFn*>(g_mainBase + 0x1C46B0);
    if (refreshLog) {
        refreshLog(
            ReadGameU32(g_mainBase + 0x2300A4),
            ReadGameU32(g_mainBase + 0x2304D8),
            0,
            0);
    }
}

void WriteTaskRewardLog(LONG week, const wchar_t* description)
{
    using PrintLogFn = void(__cdecl*)(uintptr_t, const wchar_t*, ...);
    PrintLogFn printLog = reinterpret_cast<PrintLogFn>(g_mainBase + 0x2EF0);
    printLog(g_mainBase + 0x230504, kTaskRewardLog, week, description ? description : L"");
    RefreshBattleTokenLog();
}

void WriteLevelRewardLog(LONG level)
{
    using PrintLogFn = void(__cdecl*)(uintptr_t, const wchar_t*, ...);
    PrintLogFn printLog = reinterpret_cast<PrintLogFn>(g_mainBase + 0x2EF0);
    printLog(g_mainBase + 0x230504, kLevelRewardLog, level);
    RefreshBattleTokenLog();
}

void QueueTaskRewardLog(const TaskReward& reward)
{
    InterlockedExchange(&g_pendingTaskLogWeek, static_cast<LONG>(reward.week));
    std::wcsncpy(g_pendingTaskLogDescription, reward.description, kTaskDescriptionLength - 1);
    g_pendingTaskLogDescription[kTaskDescriptionLength - 1] = L'\0';
    InterlockedExchange(&g_pendingTaskLog, 1);
}

void QueueLevelRewardLog(uint32_t level)
{
    InterlockedExchange(&g_pendingLevelLogLevel, static_cast<LONG>(level));
    InterlockedExchange(&g_pendingLevelLog, 1);
}

void DrainPendingLogs()
{
    if (InterlockedExchange(&g_pendingTaskLog, 0) != 0) {
        WriteTaskRewardLog(g_pendingTaskLogWeek, g_pendingTaskLogDescription);
    }
    if (InterlockedExchange(&g_pendingLevelLog, 0) != 0) {
        WriteLevelRewardLog(g_pendingLevelLogLevel);
    }
}

bool IsEnabled()
{
    return TaskDispatchUi::g_battleTokenSwitch != 0;
}

void ResetState()
{
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_lastSendTick, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_cycleTick, 0);
    InterlockedExchange(&g_taskCount, 0);
    InterlockedExchange(&g_taskIndex, 0);
    InterlockedExchange(&g_levelRewardCount, 0);
    InterlockedExchange(&g_levelRewardIndex, 0);
    InterlockedExchange(&g_pendingLevelValid, 0);
}

void OnEnabledChanged(LONG enabled)
{
    ResetState();
    if (enabled != 0) {
        InterlockedExchange(&g_state, 0);
    }
}

void WriteBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

bool SkipBonusArray(PacketReader& reader)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }
    for (uint16_t i = 0; i < count; ++i) {
        if (!reader.Skip(6) || !reader.SkipUtf()) {
            return false;
        }
    }
    return true;
}

bool ParseLevelRewardArray(PacketReader& reader, bool& pendingStillClaimable)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }

    for (uint16_t i = 0; i < count; ++i) {
        uint32_t level = 0;
        uint32_t type = 0;
        uint32_t state = 0;
        if (!reader.ReadU32(level) || !reader.ReadU32(type) || !reader.ReadU32(state) ||
            !SkipBonusArray(reader) || !reader.SkipUtf()) {
            return false;
        }

        if (state != 1) {
            continue;
        }
        if (g_pendingLevelValid != 0 &&
            level == static_cast<uint32_t>(g_pendingLevel) &&
            type == static_cast<uint32_t>(g_pendingType)) {
            pendingStillClaimable = true;
        }
        if (level > static_cast<uint32_t>(g_currentLevel)) {
            continue;
        }

        const LONG index = g_levelRewardCount;
        if (index < 0 || index >= static_cast<LONG>(kMaxLevelRewards)) {
            continue;
        }
        g_levelRewards[index].type = type;
        g_levelRewards[index].level = level;
        InterlockedExchange(&g_levelRewardCount, index + 1);
    }
    return true;
}

void HandlePanel(const BYTE* payload, uint32_t payloadLength)
{
    const LONG state = g_state;
    if ((state != 1 && state != 7) || !payload) {
        return;
    }

    PacketReader reader{ payload, payload + payloadLength };
    uint32_t level = 0;
    bool pendingStillClaimable = false;
    InterlockedExchange(&g_parseError, 0);
    InterlockedExchange(&g_levelRewardCount, 0);
    InterlockedExchange(&g_levelRewardIndex, 0);

    if (!reader.Skip(8) || !reader.SkipUtf() || !reader.ReadU32(level)) {
        InterlockedExchange(&g_parseError, 1);
        InterlockedExchange(&g_state, state == 1 ? 0 : 6);
        return;
    }
    InterlockedExchange(&g_currentLevel, static_cast<LONG>(level));

    if (!reader.Skip(11) ||
        !ParseLevelRewardArray(reader, pendingStillClaimable) ||
        !ParseLevelRewardArray(reader, pendingStillClaimable) ||
        !reader.SkipUtf() || !reader.SkipUtf() || !reader.Skip(8) ||
        !reader.SkipUtf() || !reader.SkipUtf()) {
        InterlockedExchange(&g_parseError, 1);
        InterlockedExchange(&g_levelRewardCount, 0);
        InterlockedExchange(&g_state, state == 1 ? 0 : 6);
        return;
    }

    if (state == 7 && g_pendingLevelValid != 0 && !pendingStillClaimable) {
        QueueLevelRewardLog(static_cast<uint32_t>(g_pendingLevel));
        InterlockedExchange(&g_pendingLevelValid, 0);
    }
    InterlockedExchange(&g_state, state == 1 ? 2 : 8);
}

void HandleTaskPanel(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 3 || !payload) {
        return;
    }

    PacketReader reader{ payload, payload + payloadLength };
    InterlockedExchange(&g_parseError, 0);
    InterlockedExchange(&g_taskCount, 0);
    InterlockedExchange(&g_taskIndex, 0);

    if (!reader.Skip(9)) {
        InterlockedExchange(&g_parseError, 1);
        InterlockedExchange(&g_state, 2);
        return;
    }

    uint16_t weekCount = 0;
    if (!reader.ReadU16(weekCount)) {
        InterlockedExchange(&g_parseError, 1);
        InterlockedExchange(&g_state, 2);
        return;
    }

    for (uint16_t weekIndex = 0; weekIndex < weekCount; ++weekIndex) {
        uint32_t week = 0;
        uint16_t taskCount = 0;
        if (!reader.ReadU32(week) || !reader.Skip(9) || !reader.ReadU16(taskCount)) {
            InterlockedExchange(&g_parseError, 1);
            InterlockedExchange(&g_taskCount, 0);
            InterlockedExchange(&g_state, 2);
            return;
        }

        for (uint16_t taskIndex = 0; taskIndex < taskCount; ++taskIndex) {
            uint32_t taskId = 0;
            uint32_t taskState = 0;
            wchar_t description[kTaskDescriptionLength]{};
            if (!reader.ReadU32(taskId) || !reader.Skip(4) ||
                !reader.ReadUtf(description, _countof(description)) ||
                !reader.Skip(8) || !reader.ReadU32(taskState) ||
                !SkipBonusArray(reader) || !reader.SkipUtf()) {
                InterlockedExchange(&g_parseError, 1);
                InterlockedExchange(&g_taskCount, 0);
                InterlockedExchange(&g_state, 2);
                return;
            }

            if (taskState != 1) {
                continue;
            }
            const LONG queueIndex = g_taskCount;
            if (queueIndex < 0 || queueIndex >= static_cast<LONG>(kMaxTaskRewards)) {
                continue;
            }
            g_taskRewards[queueIndex].week = week;
            g_taskRewards[queueIndex].taskId = taskId;
            std::wcsncpy(
                g_taskRewards[queueIndex].description,
                description,
                kTaskDescriptionLength - 1);
            g_taskRewards[queueIndex].description[kTaskDescriptionLength - 1] = L'\0';
            InterlockedExchange(&g_taskCount, queueIndex + 1);
        }

        if (!reader.SkipUtf()) {
            InterlockedExchange(&g_parseError, 1);
            InterlockedExchange(&g_taskCount, 0);
            InterlockedExchange(&g_state, 2);
            return;
        }
    }

    if (!reader.SkipUtf()) {
        InterlockedExchange(&g_parseError, 1);
        InterlockedExchange(&g_taskCount, 0);
        InterlockedExchange(&g_state, 2);
        return;
    }
    InterlockedExchange(&g_state, 4);
}

void HandleTaskAck(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 5 || !payload || payloadLength < 1) {
        return;
    }
    const LONG ack = payload[0];
    InterlockedExchange(&g_lastTaskAck, ack);
    const LONG index = g_taskIndex;
    if (ack == 1 && index >= 0 && index < g_taskCount) {
        QueueTaskRewardLog(g_taskRewards[index]);
    }
    InterlockedExchange(&g_taskIndex, index + 1);
    InterlockedExchange(&g_state, 4);
}

void HandleLevelAck(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 9 || !payload || payloadLength < 1) {
        return;
    }
    const LONG ack = payload[0];
    InterlockedExchange(&g_lastLevelAck, ack);
    const LONG index = g_levelRewardIndex;
    if (ack == 1 && index >= 0 && index < g_levelRewardCount) {
        QueueLevelRewardLog(g_levelRewards[index].level);
        InterlockedExchange(&g_pendingLevelValid, 0);
    }
    InterlockedExchange(&g_levelRewardIndex, index + 1);
    InterlockedExchange(&g_state, 8);
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!IsEnabled()) {
        return;
    }
    switch (opcode & 0xFFFF) {
    case 0x478C:
        HandlePanel(payload, payloadLength);
        break;
    case 0x4792:
        HandleTaskPanel(payload, payloadLength);
        break;
    case 0x4794:
        HandleTaskAck(payload, payloadLength);
        break;
    case 0x4796:
        HandleLevelAck(payload, payloadLength);
        break;
    default:
        break;
    }
}

void SetWaitingState(LONG state, DWORD now)
{
    InterlockedExchange(&g_lastSendTick, static_cast<LONG>(now));
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(&g_state, state);
}

void SendInitialPanel(DWORD now)
{
    InterlockedExchange(&g_taskCount, 0);
    InterlockedExchange(&g_taskIndex, 0);
    InterlockedExchange(&g_levelRewardCount, 0);
    InterlockedExchange(&g_levelRewardIndex, 0);
    SetWaitingState(1, now);
    SendPacket(0x478B, nullptr, 0);
}

void SendTaskPanel(DWORD now)
{
    InterlockedExchange(&g_taskCount, 0);
    InterlockedExchange(&g_taskIndex, 0);
    SetWaitingState(3, now);
    SendPacket(0x4791, nullptr, 0);
}

void SendTaskReward(DWORD now)
{
    const LONG index = g_taskIndex;
    if (index < 0 || index >= g_taskCount) {
        InterlockedExchange(&g_state, 6);
        return;
    }
    WriteBe32(g_taskPayload, g_taskRewards[index].week);
    WriteBe32(g_taskPayload + 4, g_taskRewards[index].taskId);
    SetWaitingState(5, now);
    SendPacket(0x4793, g_taskPayload, sizeof(g_taskPayload));
}

void SendFinalPanel(DWORD now)
{
    InterlockedExchange(&g_levelRewardCount, 0);
    InterlockedExchange(&g_levelRewardIndex, 0);
    SetWaitingState(7, now);
    SendPacket(0x478B, nullptr, 0);
}

void SendLevelReward(DWORD now)
{
    const LONG index = g_levelRewardIndex;
    if (index < 0 || index >= g_levelRewardCount) {
        InterlockedExchange(&g_cycleTick, static_cast<LONG>(now));
        InterlockedExchange(&g_state, 10);
        return;
    }
    const LevelReward reward = g_levelRewards[index];
    WriteBe32(g_levelPayload, reward.type);
    WriteBe32(g_levelPayload + 4, reward.level);
    InterlockedExchange(&g_pendingType, static_cast<LONG>(reward.type));
    InterlockedExchange(&g_pendingLevel, static_cast<LONG>(reward.level));
    InterlockedExchange(&g_pendingLevelValid, 1);
    SetWaitingState(9, now);
    SendPacket(0x4795, g_levelPayload, sizeof(g_levelPayload));
}

void TickImpl()
{
    DrainPendingLogs();
    if (!IsEnabled()) {
        ResetState();
        return;
    }

    const DWORD now = GetGameTick();
    if (now - static_cast<DWORD>(g_lastSendTick) < kSendGapMs) {
        return;
    }

    switch (g_state) {
    case 0:
        SendInitialPanel(now);
        return;
    case 2:
        SendTaskPanel(now);
        return;
    case 4:
        if (g_taskIndex >= g_taskCount) {
            SendFinalPanel(now);
        } else {
            SendTaskReward(now);
        }
        return;
    case 6:
        SendFinalPanel(now);
        return;
    case 8:
        SendLevelReward(now);
        return;
    case 10:
        if (now - static_cast<DWORD>(g_cycleTick) >= kCycleIntervalMs) {
            InterlockedExchange(&g_state, 0);
        }
        return;
    default:
        break;
    }

    if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) < 0) {
        return;
    }
    switch (g_state) {
    case 1:
        SendInitialPanel(now);
        break;
    case 3:
    case 5:
        SendTaskPanel(now);
        break;
    case 7:
    case 9:
        SendFinalPanel(now);
        break;
    default:
        InterlockedExchange(&g_state, 0);
        break;
    }
}

__declspec(noinline) void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace ZhaoXianNaKe
{
constexpr DWORD kSendGapMs = 400;
constexpr DWORD kResponseTimeoutMs = 10000;
constexpr DWORD kIdleIntervalMs = 300000;
constexpr uint32_t kRequiredMotivateCount = 4;
constexpr size_t kNameLength = 64;

enum Action : LONG
{
    kActionNone = 0,
    kActionRecruit = 1,
    kActionMotivate = 2,
    kActionCollect = 3
};

struct PacketReader
{
    const BYTE* cursor = nullptr;
    const BYTE* end = nullptr;

    bool ReadByte(BYTE& value)
    {
        if (!cursor || cursor >= end) {
            return false;
        }
        value = *cursor++;
        return true;
    }

    bool ReadU16(uint16_t& value)
    {
        if (!cursor || cursor + 2 > end) {
            return false;
        }
        value = ReadBe16Unaligned(cursor);
        cursor += 2;
        return true;
    }

    bool ReadU32(uint32_t& value)
    {
        if (!cursor || cursor + 4 > end) {
            return false;
        }
        value = ReadBe32Unaligned(cursor);
        cursor += 4;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!cursor || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        cursor += length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) && Skip(length);
    }

    bool ReadUtf(wchar_t* output, size_t capacity)
    {
        uint16_t length = 0;
        if (!ReadU16(length) || length > static_cast<size_t>(end - cursor)) {
            return false;
        }
        if (output && capacity != 0) {
            output[0] = L'\0';
            if (length != 0) {
                const int converted = MultiByteToWideChar(
                    CP_UTF8,
                    0,
                    reinterpret_cast<const char*>(cursor),
                    length,
                    output,
                    static_cast<int>(capacity - 1));
                if (converted > 0) {
                    output[converted] = L'\0';
                }
            }
        }
        cursor += length;
        return true;
    }
};

volatile LONG g_state = 0;
volatile LONG g_lastSendTick = 0;
volatile LONG g_deadlineTick = 0;
volatile LONG g_cycleTick = 0;
volatile LONG g_tickRunning = 0;
volatile LONG g_pendingAction = kActionNone;
volatile LONG g_pendingId = 0;
volatile LONG g_pendingBonusType = 0;
volatile LONG g_pendingBeforeMotivate = 0;
volatile LONG g_pendingBeforeCollect = 0;
volatile LONG g_pendingLogAction = kActionNone;
wchar_t g_pendingName[kNameLength]{};
wchar_t g_pendingLogName[kNameLength]{};
BYTE g_actionPayload[8]{};

const wchar_t kMotivateLog[] = {
    0x62DB, 0x52DF, 0x8CE2, 0x5BA2, 0x0020, 0x0028, 0x0025, 0x0073,
    0x0029, 0x0020, 0x8AEB, 0x8A00, 0x0000
};
const wchar_t kCollectLog[] = {
    0x62DB, 0x52DF, 0x8CE2, 0x5BA2, 0x0020, 0x0028, 0x0025, 0x0073,
    0x0029, 0x0020, 0x7D0D, 0x8AEB, 0x0000
};

bool IsEnabled()
{
    return TaskDispatchUi::g_zhaoXianNaKeSwitch != 0;
}

void WriteBe32(BYTE* output, uint32_t value)
{
    output[0] = static_cast<BYTE>((value >> 24) & 0xFF);
    output[1] = static_cast<BYTE>((value >> 16) & 0xFF);
    output[2] = static_cast<BYTE>((value >> 8) & 0xFF);
    output[3] = static_cast<BYTE>(value & 0xFF);
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void ResetState()
{
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_lastSendTick, 0);
    InterlockedExchange(&g_deadlineTick, 0);
    InterlockedExchange(&g_cycleTick, 0);
    InterlockedExchange(&g_pendingAction, kActionNone);
}

void OnEnabledChanged(LONG)
{
    ResetState();
}

void QueueActionLog(LONG action, const wchar_t* name)
{
    if (action != kActionMotivate && action != kActionCollect) {
        return;
    }
    std::wcsncpy(g_pendingLogName, name ? name : L"", kNameLength - 1);
    g_pendingLogName[kNameLength - 1] = L'\0';
    InterlockedExchange(&g_pendingLogAction, action);
}

void WriteActionLog(const wchar_t* format, const wchar_t* name)
{
    using PrintLogFn = void(__cdecl*)(uintptr_t, const wchar_t*, ...);
    using RefreshLogFn = void(__stdcall*)(uint32_t, uint32_t, uint32_t, uint32_t);
    PrintLogFn printLog = reinterpret_cast<PrintLogFn>(g_mainBase + 0x2EF0);
    printLog(g_mainBase + 0x230504, format, name ? name : L"");
    RefreshLogFn refreshLog = *reinterpret_cast<RefreshLogFn*>(g_mainBase + 0x1C46B0);
    if (refreshLog) {
        refreshLog(
            ReadGameU32(g_mainBase + 0x2300A4),
            ReadGameU32(g_mainBase + 0x2304D8),
            0,
            0);
    }
}

void DrainPendingLog()
{
    const LONG action = InterlockedExchange(&g_pendingLogAction, kActionNone);
    if (action == kActionMotivate) {
        WriteActionLog(kMotivateLog, g_pendingLogName);
    } else if (action == kActionCollect) {
        WriteActionLog(kCollectLog, g_pendingLogName);
    }
}

bool SkipBonusArray(PacketReader& reader)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }
    for (uint16_t i = 0; i < count; ++i) {
        if (!reader.Skip(6) || !reader.SkipUtf()) {
            return false;
        }
    }
    return true;
}

bool ReadBonusSelection(PacketReader& reader, uint16_t& chosenType)
{
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        return false;
    }
    uint16_t firstType = 0;
    uint16_t defaultType = 0;
    uint16_t selectedType = 0;
    for (uint16_t i = 0; i < count; ++i) {
        uint16_t type = 0;
        uint32_t value = 0;
        wchar_t extra[128]{};
        if (!reader.ReadU16(type) || !reader.ReadU32(value) ||
            !reader.ReadUtf(extra, _countof(extra))) {
            return false;
        }
        if (i == 0) {
            firstType = type;
        }
        if (std::wcsstr(extra, L"\"selectedBonus\":true")) {
            selectedType = type;
        }
        if (std::wcsstr(extra, L"\"defaultBonus\":true")) {
            defaultType = type;
        }
    }
    chosenType = selectedType != 0 ? selectedType : (defaultType != 0 ? defaultType : firstType);
    return true;
}

void CommitAction(LONG action, uint32_t id, uint16_t bonusType,
    uint32_t beforeMotivate, uint32_t beforeCollect, const wchar_t* name)
{
    InterlockedExchange(&g_pendingAction, action);
    InterlockedExchange(&g_pendingId, static_cast<LONG>(id));
    InterlockedExchange(&g_pendingBonusType, static_cast<LONG>(bonusType));
    InterlockedExchange(&g_pendingBeforeMotivate, static_cast<LONG>(beforeMotivate));
    InterlockedExchange(&g_pendingBeforeCollect, static_cast<LONG>(beforeCollect));
    std::wcsncpy(g_pendingName, name ? name : L"", kNameLength - 1);
    g_pendingName[kNameLength - 1] = L'\0';
}

void HandleMainPanel(const BYTE* payload, uint32_t payloadLength)
{
    const LONG state = g_state;
    if ((state != 1 && state != 5) || !payload) {
        return;
    }

    PacketReader reader{ payload, payload + payloadLength };
    uint16_t taskCount = 0;
    if (!reader.ReadU16(taskCount)) {
        InterlockedExchange(&g_state, 0);
        return;
    }
    for (uint16_t i = 0; i < taskCount; ++i) {
        if (!reader.SkipUtf() || !reader.Skip(8) || !reader.SkipUtf()) {
            InterlockedExchange(&g_state, 0);
            return;
        }
    }

    uint16_t menkeCount = 0;
    if (!reader.ReadU16(menkeCount)) {
        InterlockedExchange(&g_state, 0);
        return;
    }

    bool candidateValid = false;
    LONG candidateAction = kActionNone;
    uint32_t candidateId = 0;
    uint16_t candidateBonusType = 0;
    uint32_t candidateMotivate = 0;
    uint32_t candidateCollect = 0;
    wchar_t candidateName[kNameLength]{};
    bool pendingSucceeded = false;

    for (uint16_t i = 0; i < menkeCount; ++i) {
        uint32_t id = 0;
        wchar_t name[kNameLength]{};
        uint32_t icon = 0;
        uint32_t curCollect = 0;
        uint32_t maxCollect = 0;
        uint16_t bonusType = 0;
        uint32_t curMotivate = 0;
        uint32_t maxMotivate = 0;
        uint32_t outputAdd = 0;
        uint32_t menkeState = 0;
        uint32_t rarity = 0;
        BYTE collectToday = 0;
        uint32_t talkState = 0;
        if (!reader.ReadU32(id) || !reader.ReadUtf(name, _countof(name)) ||
            !reader.ReadU32(icon) || !reader.ReadU32(curCollect) ||
            !reader.ReadU32(maxCollect) || !ReadBonusSelection(reader, bonusType) ||
            !reader.ReadU32(curMotivate) || !reader.ReadU32(maxMotivate) ||
            !reader.ReadU32(outputAdd) || !reader.ReadU32(menkeState) ||
            !reader.ReadU32(rarity) || !reader.ReadByte(collectToday) ||
            !reader.ReadU32(talkState) || !reader.SkipUtf()) {
            InterlockedExchange(&g_state, 0);
            return;
        }

        if (state == 5 && id == static_cast<uint32_t>(g_pendingId)) {
            if (g_pendingAction == kActionMotivate &&
                curMotivate > static_cast<uint32_t>(g_pendingBeforeMotivate)) {
                pendingSucceeded = true;
            } else if (g_pendingAction == kActionCollect &&
                (curCollect > static_cast<uint32_t>(g_pendingBeforeCollect) || collectToday == 0)) {
                pendingSucceeded = true;
            }
        }

        if (!candidateValid && curCollect < maxCollect && collectToday != 0 && bonusType != 0 &&
            (curMotivate >= kRequiredMotivateCount || curMotivate < maxMotivate)) {
            candidateValid = true;
            candidateAction = curMotivate >= kRequiredMotivateCount ? kActionCollect : kActionMotivate;
            candidateId = id;
            candidateBonusType = bonusType;
            candidateMotivate = curMotivate;
            candidateCollect = curCollect;
            std::wcsncpy(candidateName, name, kNameLength - 1);
            candidateName[kNameLength - 1] = L'\0';
        }
    }

    BYTE canRecruit = 0;
    if (!reader.ReadByte(canRecruit) || !reader.SkipUtf()) {
        InterlockedExchange(&g_state, 0);
        return;
    }

    if (state == 5) {
        if (pendingSucceeded) {
            QueueActionLog(g_pendingAction, g_pendingName);
        }
        InterlockedExchange(&g_pendingAction, kActionNone);
    }

    if (canRecruit != 0) {
        InterlockedExchange(&g_state, 2);
    } else if (candidateValid) {
        CommitAction(candidateAction, candidateId, candidateBonusType,
            candidateMotivate, candidateCollect, candidateName);
        InterlockedExchange(&g_state, 4);
    } else {
        InterlockedExchange(&g_cycleTick, static_cast<LONG>(GetGameTick()));
        InterlockedExchange(&g_state, 10);
    }
}

void HandleRecruitPanel(const BYTE* payload, uint32_t payloadLength)
{
    const LONG state = g_state;
    if ((state != 3 && state != 6) || !payload) {
        return;
    }
    PacketReader reader{ payload, payload + payloadLength };
    uint16_t count = 0;
    if (!reader.ReadU16(count)) {
        InterlockedExchange(&g_state, 0);
        return;
    }

    bool candidateValid = false;
    uint32_t candidateTaskId = 0;
    wchar_t candidateName[kNameLength]{};
    bool pendingFound = false;
    uint32_t pendingState = 0;

    for (uint16_t i = 0; i < count; ++i) {
        uint32_t taskId = 0;
        uint32_t current = 0;
        uint32_t maximum = 0;
        uint32_t maxCollect = 0;
        uint32_t rarity = 0;
        uint32_t menkeState = 0;
        wchar_t taskName[128]{};
        wchar_t menkeName[kNameLength]{};
        if (!reader.ReadU32(taskId) || !reader.ReadUtf(taskName, _countof(taskName)) ||
            !reader.ReadU32(current) || !reader.ReadU32(maximum) ||
            !reader.ReadUtf(menkeName, _countof(menkeName)) ||
            !reader.ReadU32(maxCollect) || !reader.ReadU32(rarity) ||
            !reader.ReadU32(menkeState) || !SkipBonusArray(reader) || !reader.SkipUtf()) {
            InterlockedExchange(&g_state, 0);
            return;
        }
        if (state == 6 && taskId == static_cast<uint32_t>(g_pendingId)) {
            pendingFound = true;
            pendingState = menkeState;
        }
        if (!candidateValid && menkeState == 1) {
            candidateValid = true;
            candidateTaskId = taskId;
            std::wcsncpy(candidateName, menkeName, kNameLength - 1);
            candidateName[kNameLength - 1] = L'\0';
        }
    }

    uint32_t days = 0;
    if (!reader.ReadU32(days) || !reader.SkipUtf()) {
        InterlockedExchange(&g_state, 0);
        return;
    }

    if (state == 6) {
        if (pendingFound && pendingState == 1) {
            InterlockedExchange(&g_state, 4);
        } else {
            InterlockedExchange(&g_pendingAction, kActionNone);
            InterlockedExchange(&g_state, 0);
        }
        return;
    }

    if (candidateValid) {
        CommitAction(kActionRecruit, candidateTaskId, 0, 0, 0, candidateName);
        InterlockedExchange(&g_state, 4);
    } else {
        InterlockedExchange(&g_state, 0);
    }
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!IsEnabled()) {
        return;
    }
    switch (opcode & 0xFFFF) {
    case 0x5359:
        HandleMainPanel(payload, payloadLength);
        break;
    case 0x535D:
        HandleRecruitPanel(payload, payloadLength);
        break;
    default:
        break;
    }
}

void SetWaitingState(LONG state, DWORD now)
{
    InterlockedExchange(&g_lastSendTick, static_cast<LONG>(now));
    InterlockedExchange(&g_deadlineTick, static_cast<LONG>(now + kResponseTimeoutMs));
    InterlockedExchange(&g_state, state);
}

void SendMainPanel(DWORD now)
{
    SetWaitingState(1, now);
    SendPacket(0x5358, nullptr, 0);
}

void SendRecruitPanel(DWORD now)
{
    SetWaitingState(3, now);
    SendPacket(0x535C, nullptr, 0);
}

void RecheckMainPanel(DWORD now)
{
    SetWaitingState(5, now);
    SendPacket(0x5358, nullptr, 0);
}

void RecheckRecruitPanel(DWORD now)
{
    SetWaitingState(6, now);
    SendPacket(0x535C, nullptr, 0);
}

void SendPendingAction(DWORD now)
{
    const LONG action = g_pendingAction;
    if (action == kActionRecruit) {
        WriteBe32(g_actionPayload, static_cast<uint32_t>(g_pendingId));
        SetWaitingState(6, now);
        SendPacket(0x535E, g_actionPayload, 4);
        return;
    }
    if (action == kActionMotivate || action == kActionCollect) {
        WriteBe32(g_actionPayload, static_cast<uint32_t>(g_pendingId));
        WriteBe32(g_actionPayload + 4, static_cast<uint32_t>(g_pendingBonusType));
        SetWaitingState(5, now);
        SendPacket(action == kActionMotivate ? 0x535A : 0x535B, g_actionPayload, 8);
        return;
    }
    InterlockedExchange(&g_state, 0);
}

void TickImpl()
{
    DrainPendingLog();
    if (!IsEnabled()) {
        ResetState();
        return;
    }

    const DWORD now = GetGameTick();
    if (now - static_cast<DWORD>(g_lastSendTick) < kSendGapMs) {
        return;
    }

    switch (g_state) {
    case 0:
        SendMainPanel(now);
        return;
    case 2:
        SendRecruitPanel(now);
        return;
    case 4:
        SendPendingAction(now);
        return;
    case 10:
        if (now - static_cast<DWORD>(g_cycleTick) >= kIdleIntervalMs) {
            InterlockedExchange(&g_state, 0);
        }
        return;
    default:
        break;
    }

    if (static_cast<LONG>(now - static_cast<DWORD>(g_deadlineTick)) < 0) {
        return;
    }
    switch (g_state) {
    case 1:
        SendMainPanel(now);
        break;
    case 5:
        RecheckMainPanel(now);
        break;
    case 3:
        SendRecruitPanel(now);
        break;
    case 6:
        RecheckRecruitPanel(now);
        break;
    default:
        InterlockedExchange(&g_state, 0);
        break;
    }
}

__declspec(noinline) void Tick()
{
    if (InterlockedCompareExchange(&g_tickRunning, 1, 0) != 0) {
        return;
    }
    __try {
        TickImpl();
    } __finally {
        InterlockedExchange(&g_tickRunning, 0);
    }
}

}

namespace LegionDungeon
{

const uint16_t kDungeonIds[kDungeonCount] = {
    0xE903, 0xD107, 0xB90B, 0xA10F, 0x8913, 0x7117, 0x591B, 0x411F, 0x2923
};

const wchar_t kDungeonName0[] = { 0x5F35, 0x89D2, 0x0000 };
const wchar_t kDungeonName1[] = { 0x8463, 0x5353, 0x0000 };
const wchar_t kDungeonName2[] = { 0x8881, 0x7D39, 0x0000 };
const wchar_t kDungeonName3[] = { 0x5B6B, 0x5805, 0x0000 };
const wchar_t kDungeonName4[] = { 0x5442, 0x5E03, 0x0000 };
const wchar_t kDungeonName5[] = { 0x5289, 0x5099, 0x0000 };
const wchar_t kDungeonName6[] = { 0x66F9, 0x64CD, 0x0000 };
const wchar_t kDungeonName7[] = { 0x5B6B, 0x6B0A, 0x0000 };
const wchar_t kDungeonName8[] = { 0x53F8, 0x99AC, 0x708E, 0x0000 };

const wchar_t* const kDungeonNames[kDungeonCount] = {
    kDungeonName0, kDungeonName1, kDungeonName2, kDungeonName3, kDungeonName4,
    kDungeonName5, kDungeonName6, kDungeonName7, kDungeonName8
};

const wchar_t kLogSingleFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x55AE, 0x4EBA, 0x6311,
    0x6230, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogRewardFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x9818, 0x53D6, 0x734E,
    0x52F5, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogCreateFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x5EFA, 0x7ACB, 0x7D44,
    0x968A, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogGroupFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x7D44, 0x968A, 0x6311,
    0x6230, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogMaxFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x6700, 0x9AD8, 0x55AE,
    0x901A, 0x0020, 0x0025, 0x0073, 0x0000
};
const wchar_t kLogJoin[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x9032, 0x5165, 0x7D44,
    0x968A, 0x0000
};
const wchar_t kLogFailFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x55AE, 0x4EBA, 0x6311,
    0x6230, 0x0020, 0x0025, 0x0073, 0x0020, 0x5931, 0x6557, 0x0000
};
const wchar_t kLogUnlimit[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x7121, 0x9650, 0x6311,
    0x6230, 0x0000
};
const wchar_t kLogTimeOpenFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x5269, 0x9918, 0x958B,
    0x653E, 0x6642, 0x9593, 0x0020, 0x0025, 0x0075, 0x5929, 0x0025,
    0x0075, 0x5C0F, 0x6642, 0x0025, 0x0075, 0x5206, 0x9418, 0x0000
};
const wchar_t kLogTimeClosedFormat[] = {
    0x8ECD, 0x5718, 0x526F, 0x672C, 0x0020, 0x672A, 0x958B, 0x653E,
    0x0020, 0x5269, 0x9918, 0x6642, 0x9593, 0x0020, 0x0025, 0x0075,
    0x5929, 0x0025, 0x0075, 0x5C0F, 0x6642, 0x0025, 0x0075, 0x5206,
    0x9418, 0x0000
};
uint16_t ReadLe16(const BYTE* data)
{
    return static_cast<uint16_t>(data[0] | (static_cast<uint16_t>(data[1]) << 8));
}

uint32_t ReadLe32(const BYTE* data)
{
    return static_cast<uint32_t>(data[0]) |
        (static_cast<uint32_t>(data[1]) << 8) |
        (static_cast<uint32_t>(data[2]) << 16) |
        (static_cast<uint32_t>(data[3]) << 24);
}

uint16_t ReadBe16(const BYTE* data)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(data[0]) << 8) | data[1]);
}

uint32_t ReadBe32(const BYTE* data)
{
    return (static_cast<uint32_t>(data[0]) << 24) |
        (static_cast<uint32_t>(data[1]) << 16) |
        (static_cast<uint32_t>(data[2]) << 8) |
        static_cast<uint32_t>(data[3]);
}

bool IsEnabled()
{
    return ReadGameU32(g_mainBase + kActionSwitchOffset) != 0;
}

void SendPacket(uint32_t opcode, const void* payload, uint32_t payloadLength)
{
    using SendPacketFn = void(__stdcall*)(uint32_t, const void*, uint32_t);
    SendPacketFn sendPacket = reinterpret_cast<SendPacketFn>(g_mainBase + 0x4A360);
    sendPacket(opcode, payload, payloadLength);
}

void RefreshLog()
{
    GameLog::RefreshCurrent();
}

void WriteDungeonLog(const wchar_t* format, LONG index)
{
    if (index < 0 || index >= static_cast<LONG>(kDungeonCount)) {
        return;
    }

    GameLog::Write(format, kDungeonNames[index]);
}

void WriteJoinLog()
{
    GameLog::Write(reinterpret_cast<const wchar_t*>(g_mainBase + 0x1FE56C), kLogJoin);
}

void WriteRawLog(const wchar_t* text)
{
    GameLog::Write(reinterpret_cast<const wchar_t*>(g_mainBase + 0x1FE56C), text);
}

void WriteTimeLog(const wchar_t* format, uint32_t leftSeconds)
{
    const uint32_t roundedMinutes = (leftSeconds + 59) / 60;
    const uint32_t days = roundedMinutes / 1440;
    const uint32_t hours = (roundedMinutes % 1440) / 60;
    const uint32_t minutes = roundedMinutes % 60;

    GameLog::Write(format, days, hours, minutes);
}

void WriteTimeOpenLog(uint32_t leftSeconds)
{
    WriteTimeLog(kLogTimeOpenFormat, leftSeconds);
}

void WriteTimeClosedLog(uint32_t leftSeconds)
{
    WriteTimeLog(kLogTimeClosedFormat, leftSeconds);
}
void PutIdPayload(BYTE* buffer, uint16_t id)
{
    buffer[0] = 0;
    buffer[1] = 0;
    std::memcpy(buffer + 2, &id, sizeof(id));
}

void Send4293()
{
    SendPacket(0x4293, &g_bufZero4, sizeof(g_bufZero4));
}

void Send4294()
{
    SendPacket(0x4294, nullptr, 0);
}

void Send42A6()
{
    SendPacket(0x42A6, nullptr, 0);
}

void Send42A8()
{
    std::memcpy(g_bufId4, &g_unlimitId, sizeof(g_unlimitId));
    SendPacket(0x42A8, g_bufId4, sizeof(g_bufId4));
}

void Send37A4()
{
    SendPacket(0x37A4, nullptr, 0);
}

void Send4297()
{
    PutIdPayload(g_bufId4, static_cast<uint16_t>(g_pendingId));
    SendPacket(0x4297, g_bufId4, sizeof(g_bufId4));
}

void Send429E()
{
    PutIdPayload(g_bufId4, static_cast<uint16_t>(g_pendingId));
    SendPacket(0x429E, g_bufId4, sizeof(g_bufId4));
}

void Send429EGroup()
{
    PutIdPayload(g_bufId6, static_cast<uint16_t>(g_pendingId));
    g_bufId6[4] = 0;
    g_bufId6[5] = 0x1A;
    SendPacket(0x429E, g_bufId6, sizeof(g_bufId6));
}

void Send429F()
{
    PutIdPayload(g_bufId4, static_cast<uint16_t>(g_pendingId));
    SendPacket(0x429F, g_bufId4, sizeof(g_bufId4));
}

void Send4296()
{
    const uint32_t teamId = static_cast<uint32_t>(g_teamId);
    g_bufTeam4[0] = static_cast<BYTE>((teamId >> 24) & 0xFF);
    g_bufTeam4[1] = static_cast<BYTE>((teamId >> 16) & 0xFF);
    g_bufTeam4[2] = static_cast<BYTE>((teamId >> 8) & 0xFF);
    g_bufTeam4[3] = static_cast<BYTE>(teamId & 0xFF);
    SendPacket(0x4296, g_bufTeam4, sizeof(g_bufTeam4));
}

void Send4296ById(uint32_t teamId)
{
    g_bufTeam4[0] = static_cast<BYTE>((teamId >> 24) & 0xFF);
    g_bufTeam4[1] = static_cast<BYTE>((teamId >> 16) & 0xFF);
    g_bufTeam4[2] = static_cast<BYTE>((teamId >> 8) & 0xFF);
    g_bufTeam4[3] = static_cast<BYTE>(teamId & 0xFF);
    SendPacket(0x4296, g_bufTeam4, sizeof(g_bufTeam4));
}

void Send429D()
{
    const uint32_t teamId = static_cast<uint32_t>(g_teamId);
    g_bufTeam4[0] = static_cast<BYTE>((teamId >> 24) & 0xFF);
    g_bufTeam4[1] = static_cast<BYTE>((teamId >> 16) & 0xFF);
    g_bufTeam4[2] = static_cast<BYTE>((teamId >> 8) & 0xFF);
    g_bufTeam4[3] = static_cast<BYTE>(teamId & 0xFF);
    SendPacket(0x429D, g_bufTeam4, sizeof(g_bufTeam4));
}

bool SaveExpectedOrder(const BYTE* member0, uint32_t len0, const BYTE* member1, uint32_t len1, const BYTE* member2, uint32_t len2)
{
    const BYTE* members[] = { member2, member0, member1 };
    const uint32_t lengths[] = { len2, len0, len1 };
    for (size_t i = 0; i < 3; ++i) {
        if (!members[i] || lengths[i] == 0 || lengths[i] > kOrderMemberMaxBytes) {
            return false;
        }
        std::memcpy(g_orderExpected[i], members[i], lengths[i]);
        g_orderExpectedLens[i] = lengths[i];
    }
    return true;
}

bool CurrentOrderMatchesExpected(const BYTE* member0, uint32_t len0, const BYTE* member1, uint32_t len1, const BYTE* member2, uint32_t len2)
{
    const BYTE* members[] = { member0, member1, member2 };
    const uint32_t lengths[] = { len0, len1, len2 };
    for (size_t i = 0; i < 3; ++i) {
        if (g_orderExpectedLens[i] == 0 || lengths[i] != g_orderExpectedLens[i]) {
            return false;
        }
        if (std::memcmp(members[i], g_orderExpected[i], lengths[i]) != 0) {
            return false;
        }
    }
    return true;
}

bool Send429A(const BYTE* member0, uint32_t len0, const BYTE* member1, uint32_t len1, const BYTE* member2, uint32_t len2)
{
    std::memset(g_bufOrder, 0, sizeof(g_bufOrder));
    g_bufOrder[0] = 0;
    g_bufOrder[1] = 3;
    BYTE* write = g_bufOrder + 2;
    BYTE* end = g_bufOrder + sizeof(g_bufOrder);

    const BYTE* members[] = { member2, member0, member1 };
    const uint32_t lengths[] = { len2, len0, len1 };
    for (size_t i = 0; i < 3; ++i) {
        if (!members[i] || lengths[i] == 0 || write + lengths[i] > end) {
            return false;
        }
        std::memcpy(write, members[i], lengths[i]);
        write += lengths[i];
    }

    SendPacket(0x429A, g_bufOrder, static_cast<uint32_t>(write - g_bufOrder));
    return true;
}

bool SendExpected429A()
{
    std::memset(g_bufOrder, 0, sizeof(g_bufOrder));
    g_bufOrder[0] = 0;
    g_bufOrder[1] = 3;
    BYTE* write = g_bufOrder + 2;
    BYTE* end = g_bufOrder + sizeof(g_bufOrder);

    for (size_t i = 0; i < 3; ++i) {
        const uint32_t length = g_orderExpectedLens[i];
        if (length == 0 || length > kOrderMemberMaxBytes || write + length > end) {
            return false;
        }
        std::memcpy(write, g_orderExpected[i], length);
        write += length;
    }

    SendPacket(0x429A, g_bufOrder, static_cast<uint32_t>(write - g_bufOrder));
    return true;
}

int GetIndexById(uint16_t id)
{
    for (size_t i = 0; i < kDungeonCount; ++i) {
        if (kDungeonIds[i] == id) {
            return static_cast<int>(i);
        }
    }

    return -1;
}

uint16_t GetIdByIndex(LONG index)
{
    if (index < 0 || index >= static_cast<LONG>(kDungeonCount)) {
        return 0;
    }

    return kDungeonIds[index];
}

bool EnsureCreateGate()
{
    if (g_createGateMutex && g_createGateMapping && g_sharedCreateGate) {
        return true;
    }

    HANDLE mutexHandle = CreateMutexW(nullptr, FALSE, L"Local\\MyPatch_LegionDungeon_CreateGate_Mutex_v1");
    if (!mutexHandle) {
        return false;
    }

    HANDLE mappingHandle = CreateFileMappingW(
        INVALID_HANDLE_VALUE,
        nullptr,
        PAGE_READWRITE,
        0,
        sizeof(SharedCreateGate),
        L"Local\\MyPatch_LegionDungeon_CreateGate_Mapping_v1");
    if (!mappingHandle) {
        CloseHandle(mutexHandle);
        return false;
    }

    auto* sharedGate = static_cast<SharedCreateGate*>(
        MapViewOfFile(mappingHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedCreateGate)));
    if (!sharedGate) {
        CloseHandle(mappingHandle);
        CloseHandle(mutexHandle);
        return false;
    }

    g_createGateMutex = mutexHandle;
    g_createGateMapping = mappingHandle;
    g_sharedCreateGate = sharedGate;
    return true;
}

bool LockCreateGate()
{
    if (!EnsureCreateGate()) {
        return false;
    }
    const DWORD waitResult = WaitForSingleObject(g_createGateMutex, 50);
    return waitResult == WAIT_OBJECT_0 || waitResult == WAIT_ABANDONED;
}

bool TryClaimCreateGate(uint16_t dungeonId)
{
    if (!LockCreateGate()) {
        return false;
    }

    const DWORD now = GetTickCount();
    const DWORD processId = GetCurrentProcessId();
    if (g_sharedCreateGate->magic != kCreateGateMagic) {
        std::memset(g_sharedCreateGate, 0, sizeof(*g_sharedCreateGate));
        g_sharedCreateGate->magic = kCreateGateMagic;
    }

    const bool expired = g_sharedCreateGate->ownerProcessId != 0 &&
        static_cast<LONG>(now - g_sharedCreateGate->expiresAt) >= 0;
    const bool alreadyOwned = g_sharedCreateGate->ownerProcessId == processId &&
        g_sharedCreateGate->dungeonId == dungeonId;
    const bool available = g_sharedCreateGate->ownerProcessId == 0 || expired;
    const bool claimed = alreadyOwned || available;
    if (claimed) {
        g_sharedCreateGate->ownerProcessId = processId;
        g_sharedCreateGate->dungeonId = dungeonId;
        g_sharedCreateGate->expiresAt = now + kCreateGateLeaseMs;
        InterlockedExchange(&g_createGateOwned, 1);
    }

    ReleaseMutex(g_createGateMutex);
    return claimed;
}

void ReleaseCreateGate()
{
    if (g_createGateOwned != 1 || !LockCreateGate()) {
        InterlockedExchange(&g_createGateOwned, 0);
        return;
    }

    if (g_sharedCreateGate->magic == kCreateGateMagic &&
        g_sharedCreateGate->ownerProcessId == GetCurrentProcessId()) {
        g_sharedCreateGate->ownerProcessId = 0;
        g_sharedCreateGate->dungeonId = 0;
        g_sharedCreateGate->expiresAt = 0;
    }
    ReleaseMutex(g_createGateMutex);
    InterlockedExchange(&g_createGateOwned, 0);
}

void KeepCreateGateLeaseAfterSend()
{
    InterlockedExchange(&g_createGateOwned, 0);
}

void ClearSoloBattleContext()
{
    InterlockedExchange(&g_soloBattleDungeonId, 0);
    InterlockedExchange(&g_soloFastRetrySent, 0);
    InterlockedExchange(&g_soloBattleStartTick, 0);
    InterlockedExchange(&g_soloPanelNextTick, 0);
}

void ResetState()
{
    ReleaseCreateGate();
    ClearSoloBattleContext();
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_currentId, 0);
    InterlockedExchange(&g_verifyId, 0);
    InterlockedExchange(&g_verifyIndex, -1);
    InterlockedExchange(&g_verifyMode, 0);
    InterlockedExchange(&g_verifyFailedMask, 0);
    InterlockedExchange(&g_waitBattleResult, 0);
    InterlockedExchange(&g_armyBattleConfirmed, 0);
    InterlockedExchange(&g_expectedWinValue, 0);
    InterlockedExchange(&g_soloVerifyBlocked, 0);
    InterlockedExchange(&g_maxSoloIndex, -1);
    InterlockedExchange(&g_unlimitPassedOnce, 0);
    InterlockedExchange(&g_battleMode, 0);
    InterlockedExchange(&g_timeBlocked, 0);
    InterlockedExchange(&g_timeWaitPassed, 0);
    InterlockedExchange(&g_timeOpenLogged, 0);
    InterlockedExchange(&g_activityState, 0);
    InterlockedExchange(&g_leftTime, 0);
    InterlockedExchange(&g_unlimitQueryCount, 0);
    InterlockedExchange(&g_teamOrderSent, 0);
    InterlockedExchange(&g_teamOrderRetries, 0);
    InterlockedExchange(&g_createTeamMissCount, 0);
    InterlockedExchange(&g_createFinalCheck, 0);
    InterlockedExchange(&g_consolidateOwnTeamId, 0);
    InterlockedExchange(&g_consolidateRefreshCount, 0);
    InterlockedExchange(&g_restoredTeamId, 0);
    InterlockedExchange(&g_consolidateDone, 0);
    InterlockedExchange(&g_consolidateDueTick, 0);
    std::memset(g_orderExpected, 0, sizeof(g_orderExpected));
    std::memset(g_orderExpectedLens, 0, sizeof(g_orderExpectedLens));
}

void Finish()
{
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_nextTick, static_cast<LONG>(GetGameTick() + kIdleIntervalMs));
}

void CompleteCycle()
{
    // 本週已無事可做：開放中且知道剩餘開放時間 → 等到本次開放結束；
    // 結束後 42A1 會回報「未開放 剩餘時間」，由 TryApply42A1TimeBlock 等到下週開放。
    DWORD waitMs = kCycleRestMs;
    const DWORD leftSeconds = static_cast<DWORD>(g_leftTime);
    if (g_activityState == 0 && leftSeconds != 0) {
        waitMs = (leftSeconds < kMaxClosedWaitSeconds ? leftSeconds : kMaxClosedWaitSeconds) * 1000 + 1000;
    }
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_nextTick, static_cast<LONG>(GetGameTick() + waitMs));
}

void UpdateMaxSolo()
{
    InterlockedExchange(&g_verifyId, 0);
    InterlockedExchange(&g_currentId, 0);
    InterlockedExchange(&g_verifyMode, 0);
    InterlockedExchange(&g_waitBattleResult, 0);
    InterlockedExchange(&g_armyBattleConfirmed, 0);
    const LONG index = g_verifyIndex;
    if (index == -1) {
        return;
    }
    if (index <= g_maxSoloIndex) {
        InterlockedExchange(&g_verifyIndex, -1);
        return;
    }

    InterlockedExchange(&g_maxSoloIndex, index);
    WriteDungeonLog(kLogMaxFormat, index);
    InterlockedExchange(&g_verifyIndex, -1);
}

void StartSolo()
{
    const DWORD now = GetGameTick();
    InterlockedExchange(&g_battleMode, 1);
    InterlockedExchange(&g_soloBattleDungeonId, g_pendingId);
    InterlockedExchange(&g_soloFastRetrySent, 0);
    InterlockedExchange(&g_soloBattleStartTick, static_cast<LONG>(now));
    InterlockedExchange(&g_soloPanelNextTick, static_cast<LONG>(now + kSoloPanelQueryDelayMs));
    Send4297();
    Send429E();
    Send37A4();
    InterlockedExchange(&g_currentId, g_pendingId);
    InterlockedExchange(&g_verifyId, g_pendingId);
    if (g_verifyMode == 1) {
        InterlockedExchange(&g_verifyIndex, g_logIndex);
        InterlockedExchange(&g_waitBattleResult, 1);
        InterlockedExchange(&g_armyBattleConfirmed, 0);
        InterlockedExchange(&g_expectedWinValue, 0);
        InterlockedExchange(&g_state, 5);
        InterlockedExchange(&g_waitTick, static_cast<LONG>(now));
    }
    WriteDungeonLog(kLogSingleFormat, g_logIndex);
}

void StartUnlimitQuery()
{
    if (g_unlimitPassedOnce == 1 ||
        g_unlimitQueryCount >= kUnlimitQueryMaxAttempts) {
        CompleteCycle();
        return;
    }

    InterlockedIncrement(&g_unlimitQueryCount);
    Send42A6();
    InterlockedExchange(&g_state, 6);
    InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
}

void ClearBattleAndFinish()
{
    InterlockedExchange(&g_waitBattleResult, 0);
    InterlockedExchange(&g_armyBattleConfirmed, 0);
    InterlockedExchange(&g_expectedWinValue, 0);
    InterlockedExchange(&g_battleMode, 0);
    Finish();
}

void StartStatus08Battle(LONG matchIndex)
{
    const uint16_t dungeonId = GetIdByIndex(matchIndex);
    if (dungeonId == 0 || static_cast<uint16_t>(g_soloBattleDungeonId) != dungeonId) {
        Finish();
        return;
    }

    const DWORD now = GetGameTick();
    if (g_soloBattleStartTick == 0 ||
        now - static_cast<DWORD>(g_soloBattleStartTick) > kSoloResumeWindowMs) {
        ClearSoloBattleContext();
        Finish();
        return;
    }

    InterlockedExchange(&g_battleMode, 1);
    InterlockedExchange(&g_waitBattleResult, 1);
    InterlockedExchange(&g_state, 5);
    InterlockedExchange(&g_waitTick, static_cast<LONG>(now));
    InterlockedExchange(&g_soloPanelNextTick, static_cast<LONG>(now + kSoloPanelQueryIntervalMs));
    if (InterlockedCompareExchange(&g_soloFastRetrySent, 1, 0) == 0) {
        Send4294();
        Send37A4();
    }
}

bool SkipUtf(const BYTE*& cursor, const BYTE* end)
{
    if (cursor + 2 > end) {
        return false;
    }

    const uint32_t length = ReadBe16(cursor);
    cursor += 2;
    if (cursor + length > end) {
        return false;
    }

    cursor += length;
    return true;
}

bool TryRead42A1TeamId(const BYTE* payload, uint32_t payloadLength, uint32_t& teamId)
{
    teamId = 0;
    if (!payload || payloadLength < 2) {
        return false;
    }

    const BYTE* cursor = payload;
    const BYTE* end = payload + payloadLength;
    const uint16_t count = ReadBe16(cursor);
    cursor += 2;
    for (uint16_t i = 0; i < count; ++i) {
        if (i >= 0x20 || cursor + 4 > end) {
            return false;
        }
        cursor += 4;
        if (!SkipUtf(cursor, end) || cursor + 0x10 > end) {
            return false;
        }
        cursor += 0x10;
        if (!SkipUtf(cursor, end)) {
            return false;
        }
    }

    if (cursor + 8 > end) {
        return false;
    }
    cursor += 8;
    if (!SkipUtf(cursor, end) || cursor + 4 > end) {
        return false;
    }

    teamId = ReadBe32(cursor);
    return true;
}

bool TryApply42A1TimeBlock(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedExchange(&g_timeBlocked, 0);
    if (!payload || payloadLength < 0x0A) {
        return false;
    }

    const BYTE* cursor = payload;
    const BYTE* end = payload + payloadLength;
    if (cursor + 2 > end) {
        return false;
    }

    const uint16_t count = ReadBe16(cursor);
    cursor += 2;
    for (uint16_t i = 0; i < count; ++i) {
        if (i >= 0x20 || cursor + 4 > end) {
            return false;
        }

        cursor += 4;
        if (!SkipUtf(cursor, end) || cursor + 0x10 > end) {
            return false;
        }

        cursor += 0x10;
        if (!SkipUtf(cursor, end)) {
            return false;
        }
    }

    if (cursor + 8 > end) {
        return false;
    }

    const uint32_t activityState = ReadBe32(cursor);
    cursor += 4;
    uint32_t leftSeconds = ReadBe32(cursor);
    InterlockedExchange(&g_activityState, static_cast<LONG>(activityState));
    InterlockedExchange(&g_leftTime, static_cast<LONG>(leftSeconds));

    if (activityState == 0) {
        InterlockedExchange(&g_timeWaitPassed, 0);
        InterlockedExchange(&g_timeBlocked, 0);
        if (g_timeOpenLogged != 1) {
            InterlockedExchange(&g_timeOpenLogged, 1);
            WriteTimeOpenLog(leftSeconds);
        }
        return false;
    }

    InterlockedExchange(&g_timeOpenLogged, 0);
    if (leftSeconds > kMaxClosedWaitSeconds) {
        leftSeconds = kMaxClosedWaitSeconds;
    }

    const DWORD waitMs = leftSeconds == 0 ? kIdleIntervalMs : (leftSeconds + 1) * 1000;
    InterlockedExchange(&g_nextTick, static_cast<LONG>(GetGameTick() + waitMs));
    InterlockedExchange(&g_state, 0);
    InterlockedExchange(&g_timeBlocked, 1);
    InterlockedExchange(&g_timeWaitPassed, 1);
    WriteTimeClosedLog(leftSeconds);
    return true;
}

bool TryHandleSoloBattleStatus(const BYTE* payload, uint32_t payloadLength)
{
    if (g_soloBattleDungeonId == 0) {
        return false;
    }

    LONG matchIndex = 0;
    for (uint32_t offset = 0; offset + 4 <= payloadLength; ++offset) {
        if (ReadLe32(payload + offset) != 0x7D7B0200) {
            continue;
        }
        if (matchIndex >= static_cast<LONG>(kDungeonCount)) {
            break;
        }
        if (offset >= 9) {
            const BYTE status = payload[offset - 9];
            const uint16_t dungeonId = GetIdByIndex(matchIndex);
            if ((status == 0x08 || status == 0x09) &&
                dungeonId == static_cast<uint16_t>(g_soloBattleDungeonId)) {
                StartStatus08Battle(matchIndex);
                return true;
            }
        }
        ++matchIndex;
    }
    return false;
}

void Handle42A1(const BYTE* payload, uint32_t payloadLength)
{
    if ((g_state != 1 && g_state != 5) || payloadLength < 0x0D) {
        return;
    }

    if (TryApply42A1TimeBlock(payload, payloadLength)) {
        return;
    }

    if (TryHandleSoloBattleStatus(payload, payloadLength)) {
        return;
    }

    if (g_state == 5 && g_waitBattleResult == 1) {
        return;
    }

    uint32_t serverTeamId = 0;
    if (TryRead42A1TeamId(payload, payloadLength, serverTeamId)) {
        if (serverTeamId != 0) {
            InterlockedExchange(&g_teamId, static_cast<LONG>(serverTeamId));
            InterlockedExchange(&g_battleMode, 3);
            if (g_restoredTeamId != static_cast<LONG>(serverTeamId)) {
                InterlockedExchange(&g_restoredTeamId, static_cast<LONG>(serverTeamId));
                Send4296ById(serverTeamId);
                Send4293();
                WriteJoinLog();
            }
            Finish();
            return;
        }
        InterlockedExchange(&g_restoredTeamId, 0);
    }

    LONG matchIndex = 0;
    LONG ownTeamIndex = -1;
    for (uint32_t offset = 0; offset + 8 <= payloadLength; ++offset) {
        if (ReadLe32(payload + offset) != 0x7D7B0200) {
            continue;
        }
        if (matchIndex >= static_cast<LONG>(kDungeonCount)) {
            break;
        }
        if (offset < 9) {
            ++matchIndex;
            continue;
        }
        if (matchIndex == 8 && ReadLe32(payload + offset + 4) != 0) {
            Finish();
            return;
        }
        const BYTE status = payload[offset - 9];
        if (status == 0x08 || status == 0x09) {
            StartStatus08Battle(matchIndex);
            return;
        }
        if (status == 0x07) {
            InterlockedExchange(&g_battleMode, 3);
            Finish();
            return;
        }
        if (status == 0x04 && ownTeamIndex < 0) {
            ownTeamIndex = matchIndex;
        }
        ++matchIndex;
    }

    if (ownTeamIndex >= 0) {
        InterlockedExchange(&g_logIndex, ownTeamIndex);
        InterlockedExchange(&g_pendingId, GetIdByIndex(ownTeamIndex));
        InterlockedExchange(&g_currentId, g_pendingId);
        InterlockedExchange(&g_battleMode, 3);
        Send4294();
        InterlockedExchange(&g_state, 2);
        InterlockedExchange(&g_teamOrderSent, 0);
        InterlockedExchange(&g_teamOrderRetries, 0);
        InterlockedExchange(&g_createTeamMissCount, 0);
        std::memset(g_orderExpected, 0, sizeof(g_orderExpected));
        std::memset(g_orderExpectedLens, 0, sizeof(g_orderExpectedLens));
        InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        return;
    }

    matchIndex = 0;
    for (uint32_t offset = 0; offset + 4 <= payloadLength; ++offset) {
        if (ReadLe32(payload + offset) != 0x7D7B0200) {
            continue;
        }
        if (matchIndex >= static_cast<LONG>(kDungeonCount)) {
            StartUnlimitQuery();
            return;
        }
        if (offset < 9) {
            ++matchIndex;
            continue;
        }

        const BYTE status = payload[offset - 9];
        InterlockedExchange(&g_logIndex, matchIndex);
        InterlockedExchange(&g_pendingId, GetIdByIndex(matchIndex));

        if (status == 0x06) {
            ++matchIndex;
            continue;
        }

        if (status == 0x03) {
            if (g_waitBattleResult == 1) {
                ++matchIndex;
                continue;
            }
            if (g_soloVerifyBlocked == 1) {
                InterlockedExchange(&g_currentId, g_pendingId);
                Send4294();
                InterlockedExchange(&g_state, 3);
                InterlockedExchange(&g_createTeamMissCount, 0);
                InterlockedExchange(&g_createFinalCheck, 0);
                InterlockedExchange(&g_consolidateDone, 0);
                InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
                return;
            }
            const LONG mask = 1 << g_logIndex;
            if ((g_verifyFailedMask & mask) != 0) {
                ++matchIndex;
                continue;
            }
            if (static_cast<uint16_t>(g_pendingId) == static_cast<uint16_t>(g_currentId)) {
                if (g_verifyMode == 1) {
                    ++matchIndex;
                    continue;
                }
                Send4294();
                InterlockedExchange(&g_state, 3);
                InterlockedExchange(&g_createTeamMissCount, 0);
                InterlockedExchange(&g_createFinalCheck, 0);
                InterlockedExchange(&g_consolidateDone, 0);
                InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
                return;
            }
            InterlockedExchange(&g_verifyMode, 1);
            StartSolo();
            return;
        }

        if (status == 0x04) {
            Send4294();
            InterlockedExchange(&g_state, 2);
            InterlockedExchange(&g_teamOrderSent, 0);
            InterlockedExchange(&g_teamOrderRetries, 0);
            InterlockedExchange(&g_createTeamMissCount, 0);
            std::memset(g_orderExpected, 0, sizeof(g_orderExpected));
            std::memset(g_orderExpectedLens, 0, sizeof(g_orderExpectedLens));
            InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
            return;
        }

        if (status == 0x05) {
            if (static_cast<uint16_t>(g_pendingId) == static_cast<uint16_t>(g_verifyId)) {
                UpdateMaxSolo();
            }
            if (static_cast<uint16_t>(g_soloBattleDungeonId) == static_cast<uint16_t>(g_pendingId)) {
                ClearSoloBattleContext();
            }
            InterlockedExchange(&g_battleMode, 0);
            Send429F();
            WriteDungeonLog(kLogRewardFormat, g_logIndex);
            Finish();
            return;
        }

        if (status == 0x01) {
            if (g_unlimitPassedOnce != 1) {
                ++matchIndex;
                continue;
            }
            CompleteCycle();
            return;
        }

        if (status == 0x02) {
            if (g_unlimitPassedOnce == 1) {
                CompleteCycle();
                return;
            }
            StartUnlimitQuery();
            return;
        }

        if (status == 0x08) {
            StartStatus08Battle(matchIndex);
            return;
        }

        if (status == 0x07) {
            InterlockedExchange(&g_battleMode, 3);
            Finish();
            return;
        }

        ++matchIndex;
    }

    StartUnlimitQuery();
}

void Handle42A2(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 2 || payloadLength < 0x1A) {
        return;
    }

    // 42A2 第一個 int 是自己的 teamId（AS GC_ARMY_RAID_TEAM_INFO param1）
    if (payloadLength >= 4) {
        InterlockedExchange(&g_teamId, static_cast<LONG>(ReadBe32(payload)));
    }

    const BYTE* cursor = payload + 4;
    const BYTE* end = payload + payloadLength;
    if (!SkipUtf(cursor, end) || cursor + 6 > end) {
        return;
    }

    cursor += 4;
    const uint16_t memberCount = ReadBe16(cursor);
    cursor += 2;

    // 合併：自己房一直只有 1 人、超過等待時間且本輪尚未合併 → 解散 → 查列表 → 加入更靠前的同難度房
    const LONG ownTeamId = g_teamId;
    if (memberCount == 1 && ownTeamId != 0 && g_consolidateDone == 0 &&
        static_cast<LONG>(GetGameTick() - static_cast<DWORD>(g_consolidateDueTick)) >= 0) {
        InterlockedExchange(&g_consolidateOwnTeamId, ownTeamId);
        InterlockedExchange(&g_consolidateRefreshCount, 0);
        InterlockedExchange(&g_consolidateDone, 1);
        Send429D();
        Send4294();
        InterlockedExchange(&g_state, 7);
        InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        return;
    }

    if (memberCount != 3) {
        return;
    }

    const BYTE* memberPtrs[3]{};
    uint32_t memberLens[3]{};
    for (size_t i = 0; i < 3; ++i) {
        if (cursor + 2 > end) {
            return;
        }
        memberPtrs[i] = cursor;
        memberLens[i] = static_cast<uint32_t>(ReadBe16(cursor)) + 2;
        cursor += memberLens[i];
        if (cursor > end || !SkipUtf(cursor, end) || cursor + 0x0C > end) {
            return;
        }
        cursor += 0x0C;
        if (!SkipUtf(cursor, end)) {
            return;
        }
    }

    if (g_teamOrderSent != 1) {
        if (!SaveExpectedOrder(memberPtrs[0], memberLens[0], memberPtrs[1], memberLens[1], memberPtrs[2], memberLens[2])) {
            Finish();
            return;
        }
        if (Send429A(memberPtrs[0], memberLens[0], memberPtrs[1], memberLens[1], memberPtrs[2], memberLens[2])) {
            InterlockedExchange(&g_teamOrderSent, 1);
            InterlockedExchange(&g_teamOrderRetries, 1);
            Send4294();
            InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        }
        return;
    }

    if (!CurrentOrderMatchesExpected(memberPtrs[0], memberLens[0], memberPtrs[1], memberLens[1], memberPtrs[2], memberLens[2])) {
        if (g_teamOrderRetries >= kOrderRetryMax) {
            Finish();
            return;
        }
        if (SendExpected429A()) {
            InterlockedExchange(&g_teamOrderRetries, g_teamOrderRetries + 1);
            Send4294();
            InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        }
        return;
    }

    InterlockedExchange(&g_battleMode, 3);
    Send429EGroup();
    WriteDungeonLog(kLogGroupFormat, g_logIndex);
    Finish();
}

bool ParseTeams(const BYTE* payload, uint32_t payloadLength)
{
    InterlockedExchange(&g_teamCount, 0);
    InterlockedExchange(&g_peopleCount, 0);
    std::memset(g_teamIds, 0, sizeof(g_teamIds));
    std::memset(g_teamDungeonIds, 0, sizeof(g_teamDungeonIds));
    std::memset(g_teamPeople, 0, sizeof(g_teamPeople));
    if (payloadLength < 2) {
        return false;
    }

    const BYTE* cursor = payload;
    const BYTE* end = payload + payloadLength;
    const uint16_t payloadTeamCount = ReadBe16(cursor);
    cursor += 2;
    if (payloadTeamCount > 100) {
        return false;
    }

    LONG storedCount = 0;
    for (uint16_t teamIndex = 0; teamIndex < payloadTeamCount; ++teamIndex) {
        if (cursor + 8 > end) {
            return false;
        }

        const uint32_t teamId = ReadBe32(cursor);
        cursor += 4;
        const uint16_t dungeonId = ReadLe16(cursor + 2);
        cursor += 4;
        if (!SkipUtf(cursor, end) || cursor + 4 > end) {
            return false;
        }

        cursor += 4;
        if (!SkipUtf(cursor, end) || cursor + 8 > end) {
            return false;
        }

        const uint32_t currentPeople = ReadBe32(cursor);
        cursor += 4;
        cursor += 4;
        if (!SkipUtf(cursor, end)) {
            return false;
        }

        if (storedCount < static_cast<LONG>(kMaxTeams)) {
            g_teamIds[storedCount] = teamId;
            g_teamDungeonIds[storedCount] = dungeonId;
            g_teamPeople[storedCount] = currentPeople <= 0xFF ? static_cast<BYTE>(currentPeople) : 0xFF;
            ++storedCount;
        }
    }

    if (!SkipUtf(cursor, end)) {
        return false;
    }

    InterlockedExchange(&g_teamCount, storedCount);
    InterlockedExchange(&g_peopleCount, storedCount);
    return true;
}

bool WaitBeforeCreateTeam()
{
    const LONG nextMiss = g_createTeamMissCount + 1;
    InterlockedExchange(&g_createTeamMissCount, nextMiss);
    if (nextMiss < kCreateTeamMissMax) {
        Send4294();
        InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        return true;
    }

    if (TryClaimCreateGate(static_cast<uint16_t>(g_currentId))) {
        InterlockedExchange(&g_createTeamMissCount, 0);
        InterlockedExchange(&g_createFinalCheck, 1);
        Send4294();
        InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
        return true;
    }

    InterlockedExchange(&g_createTeamMissCount, 0);
    InterlockedExchange(&g_createFinalCheck, 0);
    Finish();
    return true;
}

void Handle42A4(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 3 && g_state != 7) {
        return;
    }

    if (!ParseTeams(payload, payloadLength)) {
        InterlockedExchange(&g_createFinalCheck, 0);
        ReleaseCreateGate();
        Finish();
        return;
    }
    if (g_state == 7) {
        // 合併：依伺服器列表順序找第一個「同難度 + 1 人」房，且不得選回剛解散的自身房
        const uint32_t consolidateOwnTeamId = static_cast<uint32_t>(g_consolidateOwnTeamId);
        bool ownStillListed = false;
        LONG targetIndex = -1;
        const LONG count = g_teamCount < static_cast<LONG>(kMaxTeams) ? g_teamCount : static_cast<LONG>(kMaxTeams);
        for (LONG i = 0; i < count; ++i) {
            if (consolidateOwnTeamId != 0 && g_teamIds[i] == consolidateOwnTeamId) {
                ownStillListed = true;
                continue;
            }
            if (g_teamDungeonIds[i] != static_cast<uint16_t>(g_currentId) || g_teamPeople[i] != 1) {
                continue;
            }
            targetIndex = i;
            break;
        }
        if (targetIndex >= 0) {
            InterlockedExchange(&g_consolidateOwnTeamId, 0);
            InterlockedExchange(&g_consolidateRefreshCount, 0);
            InterlockedExchange(&g_battleMode, 3);
            InterlockedExchange(&g_teamId, g_teamIds[targetIndex]);
            Send4296();
            Send4293();
            WriteJoinLog();
            Finish();
            return;
        }

        if (g_consolidateRefreshCount < kConsolidateRefreshMax) {
            InterlockedExchange(&g_consolidateRefreshCount, g_consolidateRefreshCount + 1);
            Send4294();
            InterlockedExchange(&g_waitTick, static_cast<LONG>(GetGameTick()));
            return;
        }

        if (ownStillListed && consolidateOwnTeamId != 0) {
            // 沒有更前面的候選房時回到原房，避免因舊列表而重複建房
            InterlockedExchange(&g_consolidateOwnTeamId, 0);
            InterlockedExchange(&g_consolidateRefreshCount, 0);
            InterlockedExchange(&g_battleMode, 3);
            InterlockedExchange(&g_teamId, consolidateOwnTeamId);
            Send4296ById(consolidateOwnTeamId);
            Send4293();
            Finish();
            return;
        }

        InterlockedExchange(&g_consolidateOwnTeamId, 0);
        InterlockedExchange(&g_consolidateRefreshCount, 0);
        InterlockedExchange(&g_battleMode, 3);
        InterlockedExchange(&g_consolidateDueTick, static_cast<LONG>(GetGameTick() + kConsolidateDelayMs));
        Send4297();
        WriteDungeonLog(kLogCreateFormat, g_logIndex);
        Finish();
        return;
    }
    if (g_state == 3) {
        const LONG count = g_teamCount < static_cast<LONG>(kMaxTeams) ? g_teamCount : static_cast<LONG>(kMaxTeams);
        for (LONG i = 0; i < count; ++i) {
            if (g_teamDungeonIds[i] != static_cast<uint16_t>(g_currentId) || g_teamPeople[i] != 1) {
                continue;
            }
            InterlockedExchange(&g_createTeamMissCount, 0);
            InterlockedExchange(&g_createFinalCheck, 0);
            ReleaseCreateGate();
            InterlockedExchange(&g_battleMode, 3);
            InterlockedExchange(&g_teamId, g_teamIds[i]);
            Send4296();
            Send4293();
            WriteJoinLog();
            Finish();
            return;
        }

        if (g_createFinalCheck != 1) {
            WaitBeforeCreateTeam();
            return;
        }

        InterlockedExchange(&g_createFinalCheck, 0);
        InterlockedExchange(&g_battleMode, 3);
        InterlockedExchange(&g_consolidateDueTick, static_cast<LONG>(GetGameTick() + kConsolidateDelayMs));
        Send4297();
        KeepCreateGateLeaseAfterSend();
        WriteDungeonLog(kLogCreateFormat, g_logIndex);
        Finish();
        return;
    }
}

void Handle42A7(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 6 || payloadLength < 2) {
        return;
    }

    const BYTE* cursor = payload;
    const BYTE* end = payload + payloadLength;
    const uint16_t count = ReadBe16(cursor);
    InterlockedExchange(&g_unlimitCount, count);
    cursor += 2;

    for (uint16_t i = 0; i < count; ++i) {
        if (cursor + 4 > end) {
            return;
        }
        std::memcpy(&g_unlimitId, cursor, sizeof(g_unlimitId));
        cursor += 4;
        if (!SkipUtf(cursor, end) || cursor + 0x10 > end) {
            return;
        }
        cursor += 4;
        if (ReadLe32(cursor) == 0x04000000) {
            if (InterlockedCompareExchange(&g_unlimitPassedOnce, 1, 0) == 0) {
                Send42A8();
                WriteRawLog(kLogUnlimit);
                InterlockedExchange(&g_battleMode, 0);
                InterlockedExchange(&g_armyBattleConfirmed, 0);
                InterlockedExchange(&g_expectedWinValue, 0);
            }
            CompleteCycle();
            return;
        }
        cursor += 0x0C;
        if (!SkipUtf(cursor, end)) {
            return;
        }
    }
    CompleteCycle();
}

void Handle1460(const BYTE* payload, uint32_t payloadLength)
{
    if (g_state != 5 || payloadLength < 0x0A) {
        return;
    }

    const BYTE marker[] = { 'a', 'r', 'm', 'y', 'R', 'a', 'i', 'd', 'F', 'B' };
    bool foundArmyBattle = false;
    for (uint32_t offset = 0; offset + sizeof(marker) <= payloadLength; ++offset) {
        if (std::memcmp(payload + offset, marker, sizeof(marker)) == 0) {
            InterlockedExchange(&g_armyBattleConfirmed, 1);
            InterlockedExchange(&g_expectedWinValue, 0);
            foundArmyBattle = true;
            break;
        }
    }

    if (!foundArmyBattle || payloadLength < 0x0F) {
        return;
    }

    const BYTE locationMarker[] = { 'c', 'h', 'a', 'r', 'L', 'o', 'c', 'a', 't', 'i', 'o', 'n' };
    for (uint32_t offset = 0; offset + 0x0F <= payloadLength; ++offset) {
        if (std::memcmp(payload + offset, locationMarker, sizeof(locationMarker)) != 0) {
            continue;
        }
        if (payload[offset + 0x0E] == '1') {
            InterlockedExchange(&g_expectedWinValue, 1);
        }
        return;
    }
}

void Handle1464(const BYTE* payload, uint32_t payloadLength)
{
    if (payloadLength == 0) {
        return;
    }

    if (g_state != 5 || g_waitBattleResult != 1) {
        return;
    }
    if (g_armyBattleConfirmed != 1) {
        if (g_battleMode != 1) {
            return;
        }
        InterlockedExchange(&g_armyBattleConfirmed, 1);
        InterlockedExchange(&g_expectedWinValue, 0);
    }
    if (g_armyBattleConfirmed != 1) {
        return;
    }
    if (g_verifyMode != 1) {
        ClearSoloBattleContext();
        ClearBattleAndFinish();
        return;
    }

    if (payload[0] == static_cast<BYTE>(g_expectedWinValue)) {
        UpdateMaxSolo();
    } else {
        const LONG index = g_verifyIndex;
        if (index >= 0 && index < static_cast<LONG>(kDungeonCount)) {
            WriteDungeonLog(kLogFailFormat, index);
            InterlockedExchange(&g_verifyFailedMask, g_verifyFailedMask | (1 << index));
        }
        InterlockedExchange(&g_currentId, 0);
        InterlockedExchange(&g_verifyId, 0);
        InterlockedExchange(&g_verifyMode, 0);
        InterlockedExchange(&g_verifyIndex, -1);
        InterlockedExchange(&g_soloVerifyBlocked, 1);
    }

    ClearSoloBattleContext();
    ClearBattleAndFinish();
}

void HandleRecvPacket(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    if (!payload || !IsEnabled()) {
        return;
    }

    switch (opcode & 0xFFFF) {
    case 0x42A1:
        Handle42A1(payload, payloadLength);
        break;
    case 0x42A2:
        Handle42A2(payload, payloadLength);
        break;
    case 0x42A4:
        Handle42A4(payload, payloadLength);
        break;
    case 0x42A7:
        Handle42A7(payload, payloadLength);
        break;
    case 0x1460:
        Handle1460(payload, payloadLength);
        break;
    case 0x1464:
        Handle1464(payload, payloadLength);
        break;
    default:
        break;
    }
}

__declspec(noinline) void __stdcall Tick()
{
    if (!IsEnabled()) {
        ResetState();
        return;
    }
    const DWORD now = GetGameTick();
    if (g_waitBattleResult == 1) {
        if (now - static_cast<DWORD>(g_waitTick) >= kBattleResultTimeoutMs) {
            if (g_verifyMode == 1) {
                // 單人驗證逾時未收到結果：比照失敗處理，讓該關回到找房／建房流程
                const LONG index = g_verifyIndex;
                if (index >= 0 && index < static_cast<LONG>(kDungeonCount)) {
                    InterlockedExchange(&g_verifyFailedMask, g_verifyFailedMask | (1 << index));
                }
                InterlockedExchange(&g_currentId, 0);
                InterlockedExchange(&g_verifyId, 0);
                InterlockedExchange(&g_verifyMode, 0);
                InterlockedExchange(&g_verifyIndex, -1);
                InterlockedExchange(&g_soloVerifyBlocked, 1);
            }
            ClearBattleAndFinish();
            return;
        }
        if (g_soloBattleDungeonId != 0 && g_soloFastRetrySent == 0 &&
            now >= static_cast<DWORD>(g_soloPanelNextTick)) {
            Send4293();
            InterlockedExchange(&g_soloPanelNextTick, static_cast<LONG>(now + kSoloPanelQueryIntervalMs));
        }
        return;
    }

    if (g_state != 0) {
        if (g_state == 5) {
            return;
        }
        if (now - static_cast<DWORD>(g_waitTick) >= kWaitTimeoutMs) {
            if (g_state == 3) {
                InterlockedExchange(&g_createFinalCheck, 0);
                ReleaseCreateGate();
            }
            InterlockedExchange(&g_state, 0);
        }
        return;
    }

    if (now < static_cast<DWORD>(g_nextTick)) {
        return;
    }

    if (g_soloBattleDungeonId != 0 &&
        now - static_cast<DWORD>(g_soloBattleStartTick) > kSoloResumeWindowMs) {
        ClearSoloBattleContext();
    }

    Send4293();
    InterlockedExchange(&g_state, 1);
    InterlockedExchange(&g_waitTick, static_cast<LONG>(now));
    InterlockedExchange(&g_nextTick, static_cast<LONG>(now + kIdleIntervalMs));
}

bool BuildTickCode(uintptr_t, CodeBuffer& code)
{
    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&Tick)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendByte(code, 0xC3);
}

}

namespace FastDailyBattle
{

bool BuildSend37A4Code(uintptr_t base, CodeBuffer& code)
{
    return AppendPushImm32(code, static_cast<uint32_t>(base + 0x2304BC)) &&
        AppendCallPtr(code, static_cast<uint32_t>(base + 0x1C4418)) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendByte(code, 0x6A) && AppendByte(code, 0x00) &&
        AppendPushImm32(code, 0x37A4) &&
        AppendRel32Instruction(code, 0xE8, base + 0x4A360) &&
        AppendRel32Instruction(code, 0xE9, base + 0x4A790);
}

}

namespace DailySign
{

bool BuildSendCode(uintptr_t, CodeBuffer& code)
{
    return AppendPushad(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&DailySignSendHook)) &&
        AppendPopad(code) &&
        AppendByte(code, 0xC3);
}

}

namespace AutoHighestRole
{

constexpr uintptr_t kSelectedRoleUuidOffset = 0x230510;
constexpr uint16_t kMaximumRoleCount = 64;
constexpr uint16_t kMaximumStringBytes = 4096;
constexpr size_t kMaximumPacketBytes = 65536;
constexpr LONG kEntryDormant = 0;
constexpr LONG kEntryWaitingForMainCycle = 1;

const BYTE kExpectedRoleListEntryBytes[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF };
volatile LONG g_entryState = kEntryDormant;

struct PacketCursor
{
    const BYTE* current = nullptr;
    size_t remaining = 0;

    bool ReadU16(uint16_t& value)
    {
        if (!current || remaining < 2) {
            return false;
        }
        value = static_cast<uint16_t>(
            (static_cast<uint16_t>(current[0]) << 8) |
            static_cast<uint16_t>(current[1]));
        current += 2;
        remaining -= 2;
        return true;
    }

    bool ReadBytes(BYTE* output, size_t length)
    {
        if (!output || !current || length > remaining) {
            return false;
        }
        std::memcpy(output, current, length);
        current += length;
        remaining -= length;
        return true;
    }

    bool Skip(size_t length)
    {
        if (!current || length > remaining) {
            return false;
        }
        current += length;
        remaining -= length;
        return true;
    }

    bool SkipUtf()
    {
        uint16_t length = 0;
        return ReadU16(length) &&
            length <= kMaximumStringBytes &&
            Skip(length);
    }
};

bool SelectHighestRoleUuid(const BYTE* payload, BYTE (&selectedUuid)[8])
{
    PacketCursor reader{ payload, kMaximumPacketBytes };
    uint16_t roleCount = 0;
    if (!reader.ReadU16(roleCount) ||
        roleCount <= 1 ||
        roleCount > kMaximumRoleCount) {
        return false;
    }

    bool hasSelection = false;
    uint16_t highestLevel = 0;
    for (uint16_t i = 0; i < roleCount; ++i) {
        BYTE roleUuid[8]{};
        uint16_t level = 0;
        if (!reader.Skip(8) ||
            !reader.ReadBytes(roleUuid, sizeof(roleUuid)) ||
            !reader.SkipUtf() ||
            !reader.ReadU16(level) ||
            !reader.Skip(4) ||
            !reader.Skip(4) ||
            !reader.Skip(2) ||
            !reader.SkipUtf()) {
            return false;
        }

        if (!hasSelection || level > highestLevel) {
            std::memcpy(selectedUuid, roleUuid, sizeof(roleUuid));
            highestLevel = level;
            hasSelection = true;
        }
    }
    return hasSelection;
}

__declspec(noinline) void __stdcall SelectHighestRoleFromPacket(const BYTE* payload)
{
    if (g_mainBase == 0 || !payload) {
        return;
    }

    BYTE selectedUuid[8]{};
    bool selected = false;
    __try {
        selected = SelectHighestRoleUuid(payload, selectedUuid);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        selected = false;
    }
    if (!selected) {
        InterlockedExchange(&g_entryState, kEntryDormant);
        return;
    }

    std::memcpy(
        reinterpret_cast<void*>(g_mainBase + kSelectedRoleUuidOffset),
        selectedUuid,
        sizeof(selectedUuid));
    InterlockedExchange(&g_entryState, kEntryWaitingForMainCycle);
}

void OnMainCycle()
{
    InterlockedCompareExchange(
        &g_entryState,
        kEntryDormant,
        kEntryWaitingForMainCycle);
}

bool BuildRoleListCode(uintptr_t base, CodeBuffer& code)
{
    if (std::memcmp(
            reinterpret_cast<const void*>(base + 0x43CB0),
            kExpectedRoleListEntryBytes,
            sizeof(kExpectedRoleListEntryBytes)) != 0) {
        return false;
    }

    return AppendByte(code, 0x9C) &&
        AppendPushad(code) &&
        AppendByte(code, 0x51) &&
        AppendRel32Instruction(
            code,
            0xE8,
            reinterpret_cast<uintptr_t>(&SelectHighestRoleFromPacket)) &&
        AppendPopad(code) &&
        AppendByte(code, 0x9D) &&
        AppendOriginalFunctionPrologue(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x43CB5);
}

}

namespace SharedRecvRouter
{

__declspec(noinline) void __stdcall DispatchHook(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    InterlockedExchange(&g_clearStackArg, 0);
    if (InterlockedCompareExchange(&g_dispatchActive, 1, 0) != 0) {
        return;
    }

    ::AutoOpenRecvDispatch(opcode);
    BarbarianBorrow::HandleRecvPacket(opcode, payload, payloadLength);
    WorldTransition::HandleRecvPacket(opcode);
    BloodBattleStatus::HandleRecvPacket(opcode, payload, payloadLength);
    NativeWash::HandleRecvPacket(opcode, payload, payloadLength);
    AutoExpBook::HandleRecvPacket(opcode, payload, payloadLength);
    AutoOpenBox::HandleRecvPacket(opcode, payload, payloadLength);
    CountryDonate::HandleRecvPacket(opcode, payload, payloadLength);
    SupremeWash::HandleRecvPacket(opcode, payload, payloadLength);
    ShenBingPu::HandleRecvPacket(opcode, payload, payloadLength);
    WorldCityBattle::HandleRecvPacket(opcode, payload, payloadLength);
    DailySign::HandleRecvPacket(opcode, payload, payloadLength);
    PrizePool::HandleRecvPacket(opcode, payload, payloadLength);
    WeeklyReward::HandleRecvPacket(opcode, payload, payloadLength);
    Jrnt::HandleRecvPacket(opcode, payload, payloadLength);
    Xyfp::HandleRecvPacket(opcode, payload, payloadLength);
    PersonalTask::HandleRecvPacket(opcode, payload, payloadLength);
    TaskDispatch::HandleRecvPacket(opcode, payload, payloadLength);
    CountryTransport::HandleRecvPacket(opcode, payload, payloadLength);
    SecretTreasure::HandleRecvPacket(opcode, payload, payloadLength);
    BattleToken::HandleRecvPacket(opcode, payload, payloadLength);
    ZhaoXianNaKe::HandleRecvPacket(opcode, payload, payloadLength);
    ActivityLogin::HandleRecvPacket(opcode, payload, payloadLength);
    TeamBattleReward::HandleRecvPacket(opcode, payload, payloadLength);
    CrossJiudingReward::HandleRecvPacket(opcode, payload, payloadLength);
    DianFengZhuLu::HandleRecvPacket(opcode, payload, payloadLength);
    HuanJing::HandleRecvPacket(opcode, payload, payloadLength);
    CrossLeagueSignup::HandleRecvPacket(opcode, payload, payloadLength);
    CrossArenaSignup::HandleRecvPacket(opcode, payload, payloadLength);
    SupremeVote::HandleRecvPacket(opcode, payload, payloadLength);
    ExpeditionGuard::HandleRecvPacket(opcode);
    const BYTE* const legionPayload = payload;
    const uint32_t legionPayloadLength = payloadLength;
    AlBattle::HandleRecvPacket(opcode, payload, payloadLength);
    LegionDungeon::HandleRecvPacket(opcode, legionPayload, legionPayloadLength);
    InterlockedExchange(&g_dispatchActive, 0);
}

bool BuildCode(uintptr_t base, CodeBuffer& code)
{
    const uint32_t clearStackArg = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_clearStackArg));

    return AppendPushad(code) &&
        AppendMovDwordAbsImm32(code, clearStackArg, 0) &&
        AppendPushDwordPtrEspOffset(code, 0x24) &&
        AppendPushEdx(code) &&
        AppendMovzxEaxCx(code) &&
        AppendPushEax(code) &&
        AppendRel32Instruction(code, 0xE8, reinterpret_cast<uintptr_t>(&DispatchHook)) &&
        AppendCmpDwordAbsImm8(code, clearStackArg, 0) &&
        AppendJeShort(code, 0x08) &&
        AppendMovDwordPtrEspOffsetImm32(code, 0x24, 0) &&
        AppendPopad(code) &&
        AppendOriginalFunctionPrologue(code) &&
        AppendRel32Instruction(code, 0xE9, base + 0x42AD5);
}

}

size_t AppendMessage(char* buffer, size_t capacity, size_t used, const char* text)
{
    if (used >= capacity) {
        return used;
    }

    const int written = std::snprintf(buffer + used, capacity - used, "%s", text);
    if (written <= 0) {
        return used;
    }

    const size_t added = static_cast<size_t>(written);
    return used + (added < capacity - used ? added : capacity - used - 1);
}

size_t AppendWideMessage(wchar_t* buffer, size_t capacity, size_t used, const wchar_t* text)
{
    if (used >= capacity) {
        return used;
    }

    const int written = std::swprintf(buffer + used, capacity - used, L"%s", text);
    if (written <= 0) {
        return used;
    }

    const size_t added = static_cast<size_t>(written);
    return used + (added < capacity - used ? added : capacity - used - 1);
}

bool IsPatchApplied(const PatchResult* results, size_t count, const char* name)
{
    for (size_t i = 0; i < count; ++i) {
        if (results[i].patch && std::strcmp(results[i].patch->name, name) == 0) {
            return results[i].applied;
        }
    }

    return false;
}

bool IsJumpPatchApplied(const JumpPatchResult* results, size_t count, const char* name)
{
    for (size_t i = 0; i < count; ++i) {
        if (results[i].patch && std::strcmp(results[i].patch->name, name) == 0) {
            return results[i].applied;
        }
    }

    return false;
}

void AppendFeatureStatus(wchar_t* message, size_t capacity, size_t& used, const wchar_t* name, bool ok)
{
    wchar_t line[128]{};
    std::swprintf(line, sizeof(line) / sizeof(line[0]), L"%s %s\n", name, ok ? L"OK" : L"FAILED");
    used = AppendWideMessage(message, capacity, used, line);
}
}

namespace AutoOpenAgent
{
// 真正的進場完成點是 GC_ENTER_GAME / 0x04C4。
// 只依開掛鈕 enabled 會在本機 0x04B9 處理完成時就點擊，早於伺服器進場。
const wchar_t kDisconnectText[] = L"\x7DB2\x7D61\x65B7\x7DDA";  // 網絡斷線
const wchar_t kReconnectText[] = L"\x81EA\x52D5\x91CD\x9023";  // 自動重連
constexpr UINT kOpenButtonId = 1010;                            // 開掛
constexpr UINT kRefreshButtonId = 0x3EC;                        // 刷新
constexpr uint32_t kRoleListOpcode = 0x04B7;
constexpr uint32_t kEnterGameOpcode = 0x04C4;
constexpr DWORD kReadySettleMs = 150;
constexpr DWORD kReconnectWaitMs = 45000;

volatile LONG g_loginGeneration = 0;
volatile LONG g_enterReadyGeneration = 0;

HWND MainHwnd()
{
    if (g_mainBase == 0) {
        return nullptr;
    }
    HWND hwnd = *reinterpret_cast<HWND volatile*>(g_mainBase + 0x2300A4);
    return (hwnd && IsWindow(hwnd)) ? hwnd : nullptr;
}

HWND Button(UINT controlId)
{
    HWND mainHwnd = MainHwnd();
    return mainHwnd ? GetDlgItem(mainHwnd, controlId) : nullptr;
}

bool OpenButtonEnabled()
{
    HWND hwnd = Button(kOpenButtonId);
    return hwnd && IsWindowEnabled(hwnd) != FALSE;
}

void HandleRecvPacket(uint32_t opcode)
{
    const uint32_t packet = opcode & 0xFFFF;
    if (packet == kRoleListOpcode) {
        InterlockedIncrement(&g_loginGeneration);
        return;
    }
    if (packet != kEnterGameOpcode) {
        return;
    }

    LONG generation = InterlockedCompareExchange(&g_loginGeneration, 0, 0);
    if (generation <= 0) {
        generation = InterlockedIncrement(&g_loginGeneration);
    }
    InterlockedExchange(&g_enterReadyGeneration, generation);
}

const wchar_t* FindLastSubstring(const wchar_t* haystack, const wchar_t* needle)
{
    if (!haystack || !needle || !*needle) {
        return nullptr;
    }
    const wchar_t* found = nullptr;
    const wchar_t* p = haystack;
    while ((p = std::wcsstr(p, needle)) != nullptr) {
        found = p;
        ++p;
    }
    return found;
}

size_t CountOccurrences(const wchar_t* text, const wchar_t* needle)
{
    if (!text || !needle || !*needle) {
        return 0;
    }
    size_t count = 0;
    const wchar_t* p = text;
    while ((p = std::wcsstr(p, needle)) != nullptr) {
        ++count;
        ++p;
    }
    return count;
}

// LOG 最新狀態是否為「斷線」：最後一次「網絡斷線」比最後一次「自動重連」更晚，
// 或根本還沒出現過「自動重連」。
bool LogLatestDisconnected()
{
    const wchar_t* text = GameLog::CurrentText();
    if (!text || !*text) {
        return false;
    }
    const wchar_t* lastDisconnect = FindLastSubstring(text, kDisconnectText);
    if (!lastDisconnect) {
        return false;
    }
    const wchar_t* lastReconnect = FindLastSubstring(text, kReconnectText);
    if (!lastReconnect) {
        return true;
    }
    return lastDisconnect > lastReconnect;
}

void ClickButton(UINT controlId)
{
    HWND hwnd = Button(controlId);
    if (hwnd && IsWindow(hwnd)) {
        SendMessageW(hwnd, BM_CLICK, 0, 0);
    }
}

DWORD WINAPI Thread(LPVOID)
{
    LONG handledGeneration = 0;

    for (;;) {
        LONG readyGeneration = 0;
        while (readyGeneration == 0 || readyGeneration == handledGeneration) {
            readyGeneration = InterlockedCompareExchange(&g_enterReadyGeneration, 0, 0);
            if (readyGeneration == 0 || readyGeneration == handledGeneration) {
                Sleep(100);
            }
        }

        // 同一登入世代要等伺服器 0x04C4 與原生按鈕同時就緒。
        while (InterlockedCompareExchange(&g_enterReadyGeneration, 0, 0) == readyGeneration &&
               !OpenButtonEnabled()) {
            Sleep(100);
        }
        if (InterlockedCompareExchange(&g_enterReadyGeneration, 0, 0) != readyGeneration) {
            continue;
        }

        Sleep(kReadySettleMs);
        if (InterlockedCompareExchange(&g_enterReadyGeneration, 0, 0) != readyGeneration ||
            !OpenButtonEnabled()) {
            continue;
        }

        // 登入時已斷線 → 先點刷新重連
        if (LogLatestDisconnected()) {
            handledGeneration = readyGeneration;
            ClickButton(kRefreshButtonId);

            // 重連必須產生新的角色清單與新的 0x04C4，舊世代不可重用。
            DWORD reconnectStart = GetTickCount();
            while ((GetTickCount() - reconnectStart) < kReconnectWaitMs) {
                const LONG newerGeneration =
                    InterlockedCompareExchange(&g_enterReadyGeneration, 0, 0);
                if (newerGeneration != 0 &&
                    newerGeneration != readyGeneration &&
                    !LogLatestDisconnected()) {
                    break;
                }
                Sleep(200);
            }
            continue;
        }

        // 每個伺服器確認的登入世代只點一次。停掛不會產生新世代，因此不會自動開回。
        ClickButton(kOpenButtonId);
        handledGeneration = readyGeneration;

        // 等開掛鈕變 disabled（確認已開啟），避免立刻重複點
        DWORD offStart = GetTickCount();
        while ((GetTickCount() - offStart) < 5000 && OpenButtonEnabled()) {
            Sleep(100);
        }
    }
    return 0;
}

}

void AutoOpenRecvDispatch(uint32_t opcode)
{
    AutoOpenAgent::HandleRecvPacket(opcode);
}

namespace BeforeUnloadGuard
{
// 登入後內嵌 IE 會跳出「是否要離開此頁面」的 beforeunload 對話框。
// 這是很舊的程式，JS 注入無效；改用原生方式：偵測該對話框視窗，自動按下「離開這個網頁」。
volatile LONG g_started = 0;

void DebugLog(const wchar_t* text)
{
    wchar_t path[MAX_PATH]{};
    if (GetTempPathW(_countof(path), path) == 0) {
        return;
    }
    wcscat_s(path, L"beforeunload_debug.log");
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t line[1024]{};
    _snwprintf_s(line, _countof(line), _TRUNCATE, L"[%02u:%02u:%02u] %s\r\n",
        st.wHour, st.wMinute, st.wSecond, text);
    DWORD bytes = static_cast<DWORD>(wcslen(line) * sizeof(wchar_t));
    DWORD written = 0;
    WriteFile(f, line, bytes, &written, nullptr);
    CloseHandle(f);
}

// 找按鈕文字包含「離開」的子按鈕
BOOL CALLBACK FindLeaveButtonProc(HWND hwnd, LPARAM lParam)
{
    HWND* out = reinterpret_cast<HWND*>(lParam);
    wchar_t text[256]{};
    if (GetWindowTextW(hwnd, text, _countof(text)) > 0 &&
        std::wcsstr(text, L"\x96E2\x958B") != nullptr) {  // 「離開」
        *out = hwnd;
        return FALSE;
    }
    return TRUE;
}

// 找標題含「Internet Explorer」的對話框（class #32770），按下「離開」
BOOL CALLBACK FindIeDialogProc(HWND hwnd, LPARAM)
{
    wchar_t cls[64]{};
    if (GetClassNameW(hwnd, cls, _countof(cls)) <= 0 || std::wcscmp(cls, L"#32770") != 0) {
        return TRUE;
    }
    wchar_t title[256]{};
    if (GetWindowTextW(hwnd, title, _countof(title)) <= 0 ||
        std::wcsstr(title, L"Internet Explorer") == nullptr) {
        return TRUE;
    }
    HWND leaveBtn = nullptr;
    EnumChildWindows(hwnd, FindLeaveButtonProc, reinterpret_cast<LPARAM>(&leaveBtn));
    if (leaveBtn != nullptr) {
        SendMessageW(leaveBtn, BM_CLICK, 0, 0);
        DebugLog(L"dismissed ie leave dialog");
        return FALSE;
    }
    return TRUE;
}

DWORD WINAPI DismissThread(LPVOID)
{
    for (;;) {
        EnumWindows(FindIeDialogProc, 0);
        Sleep(100);
    }
    return 0;
}

void Start()
{
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, DismissThread, nullptr, 0, nullptr);
    if (thread != nullptr) {
        CloseHandle(thread);
    }
}

}

DWORD WINAPI MainThread(LPVOID)
{
    VMP_ULTRA("Main.Gate");
    const bool gateAccepted = LauncherGate::ValidateAndStart();
    if (!gateAccepted)
        LauncherGate::TerminateSelf();
    VMP_END();
    if (!gateAccepted)
        return 1;

    HMODULE mainModule = GetModuleHandleA(nullptr);
    uintptr_t base = reinterpret_cast<uintptr_t>(mainModule);
    g_mainBase = base;
    BeforeUnloadGuard::Start();
    TaskDispatchUi::Start();
    LureSwitchUi::Start();
    AutoExpBook::Start();
    PatchResult results[kPatchCount]{};
    JumpPatchResult jumpResults[kJumpPatchCount]{};

    size_t appliedCount = 0;
    for (size_t i = 0; i < kPatchCount; ++i) {
        results[i] = ApplyPatch(base, kPatches[i]);
        if (results[i].applied) {
            ++appliedCount;
        }
    }

    size_t appliedJumpCount = 0;
    for (size_t i = 0; i < kJumpPatchCount; ++i) {
        jumpResults[i] = ApplyJumpPatch(base, kJumpPatches[i]);
        if (jumpResults[i].applied) {
            ++appliedJumpCount;
        }
    }

    const bool nativeResourceFixOk = NativeOptimization::Install(base);

    const DWORD pid = GetCurrentProcessId();
    wchar_t (&message)[2048] = g_patchStatusMessage;
    std::memset(message, 0, sizeof(message));
    const int headerLength = std::swprintf(
        message,
        sizeof(message) / sizeof(message[0]),
        L"PID: %lu\nPID hex: 0x%lX\nBase: %p\nByte patches: %zu/%zu applied\nJump patches: %zu/%zu applied\n\n",
        pid,
        pid,
        reinterpret_cast<void*>(base),
        appliedCount,
        kPatchCount,
        appliedJumpCount,
        kJumpPatchCount);
    size_t used = headerLength > 0 ? static_cast<size_t>(headerLength) : 0;

    const bool sharedRouterOk = IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Shared recv router");
    const bool dragonVeinOk = IsPatchApplied(results, kPatchCount, "Dragon vein fix");
    const bool breakEggOk = IsPatchApplied(results, kPatchCount, "Break egg fix");
    const bool dailySignOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Daily Sign send tick");
    const bool prizePoolOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Prize Pool sender");
    const bool weeklyRewardOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Weekly Reward sender");
    const bool jrntOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "JRNT sender");
    const bool xyfpOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "XYFP sender");
    const bool personalTaskOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Personal Task sender");
    const bool taskDispatchOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash main");
    const bool secretTreasureOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash main");
    const bool activityLoginOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash main") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Activity Login daily guard");
    const bool legionDungeonOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Legion Dungeon");
    const bool expeditionGuardOk = sharedRouterOk &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Expedition guard");
    const bool lgfOk = IsPatchApplied(results, kPatchCount, "LGF refresh interval") &&
        IsPatchApplied(results, kPatchCount, "LGF suppress action log") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "LGF status log") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "LGF 396F fast slot") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "LGF 396D guard") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "LGF 3970 guard");
    const bool fastDailyBattleOk = IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Fast Daily Battle");
    const bool autoLureDashOk = IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash main") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash guard") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoWorldWar blood guard") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash timer dispatch") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash timer bootstrap") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash config") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash total on") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "AutoLure dash resume");
    const bool mainLoopSpeedOk = IsPatchApplied(results, kPatchCount, "Main loop speed 3AC2F") &&
        IsPatchApplied(results, kPatchCount, "Main loop speed 403E5");
    const bool loginCredentialPromptOk =
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Login credential prompt");
    const bool nativeLogLimiterOk =
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Native log limiter");
    const bool nativeWashOk = sharedRouterOk &&
        IsPatchApplied(results, kPatchCount, "Native wash fixed total rule") &&
        IsPatchApplied(results, kPatchCount, "Native wash candidate order") &&
        IsPatchApplied(results, kPatchCount, "Native wash missing owner") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Native wash cycle gate") &&
        IsJumpPatchApplied(jumpResults, kJumpPatchCount, "Native wash after send refresh");
    const bool autoExpBookOk = sharedRouterOk;

    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x767B\x5165\x5E33\x5BC6\x63D0\x793A", loginCredentialPromptOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"Native LOG limit", nativeLogLimiterOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"Window DC release", nativeResourceFixOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x5171\x7528\x6536\x5305Router", sharedRouterOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x9F8D\x8108", dragonVeinOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x7838\x86CB", breakEggOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x6BCF\x65E5\x7C3D\x5230", dailySignOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x734E\x6C60\x653E\x9001", prizePoolOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x5468\x5E38\x4EFB\x52D9", weeklyRewardOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x570B\x5BB6\x52D5\x54E1", jrntOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x79D8\x5883\x63A2\x96AA", xyfpOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x500B\x4EBA\x4EFB\x52D9", personalTaskOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x4EFB\x52D9\x6D3E\x9063", taskDispatchOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x79D8\x5883\x596A\x5BF6", secretTreasureOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x6D3B\x52D5\x767B\x5165", activityLoginOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x8ECD\x5718\x526F\x672C", legionDungeonOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x500B\x4EBA\x5F81\x6230", expeditionGuardOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x7DF4\x529F\x623F", lgfOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x5FEB\x901F\x6BCF\x65E5\x6230\x9B25", fastDailyBattleOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x81EA\x52D5\x7A81\x9032", autoLureDashOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x4E3B\x5FAA\x74B0\x52A0\x901F", mainLoopSpeedOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x539F\x751F\x6D17\x934A", nativeWashOk);
    AppendFeatureStatus(message, sizeof(message) / sizeof(message[0]), used, L"\x81EA\x52D5\x7D93\x9A57\x5377", autoExpBookOk);

    HANDLE autoOpenAgentThread = CreateThread(nullptr, 0, AutoOpenAgent::Thread, nullptr, 0, nullptr);
    if (autoOpenAgentThread) {
        CloseHandle(autoOpenAgentThread);
    }

    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_selfModule = hModule;
        DisableThreadLibraryCalls(hModule);
        wchar_t modulePath[MAX_PATH]{};
        if (GetModuleFileNameW(hModule, modulePath, _countof(modulePath)) != 0) {
            const wchar_t* moduleName = std::wcsrchr(modulePath, L'\\');
            moduleName = moduleName ? moduleName + 1 : modulePath;
            if (_wcsicmp(moduleName, L"HuanTest8.dll") == 0) {
                g_mainBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
                return TRUE;
            }
        }
        HANDLE mainThread = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
        if (mainThread) {
            CloseHandle(mainThread);
        }
    }
    return TRUE;
}

extern "C" __declspec(dllexport)
void InitPatch()
{
}

extern "C" __declspec(dllexport)
void __stdcall HuanJingTestTick()
{
    InterlockedExchange(&HuanJing::g_testBypassReady, 1);
    HuanJing::Tick();
}

extern "C" __declspec(dllexport)
void __stdcall HuanJingTestRecv(uint32_t opcode, const BYTE* payload, uint32_t payloadLength)
{
    AlBattle::HandleRecvPacket(opcode, payload, payloadLength);
    HuanJing::HandleRecvPacket(opcode, payload, payloadLength);
}

extern "C" __declspec(dllexport)
uint32_t __stdcall HuanJingTestGet(uint32_t field)
{
    switch (field) {
    case 0: return static_cast<uint32_t>(g_mainBase);
    case 1: return static_cast<uint32_t>(HuanJing::g_state);
    case 2: return static_cast<uint32_t>(HuanJing::g_routerHits);
    case 3: return static_cast<uint32_t>(HuanJing::g_parseErrors);
    case 4: return static_cast<uint32_t>(HuanJing::g_grade);
    case 5: return static_cast<uint32_t>(HuanJing::g_currentCity);
    case 6: return static_cast<uint32_t>(HuanJing::g_currentTimes);
    case 7: {
        BYTE heroes[16 * 8]{};
        return static_cast<uint32_t>(AlBattle::CopyReadyHeroUuids(heroes, 16));
    }
    case 8: return static_cast<uint32_t>(HuanJing::g_haveMap);
    case 9: return static_cast<uint32_t>(HuanJing::g_haveCurrentCity);
    case 10: return static_cast<uint32_t>(HuanJing::g_dailyPauseDate);
    case 11: return static_cast<uint32_t>(HuanJing::g_testMoveSends);
    case 12: return static_cast<uint32_t>(HuanJing::g_testStepSends);
    case 13: return static_cast<uint32_t>(HuanJing::g_testBattleInfoSends);
    case 14: return static_cast<uint32_t>(HuanJing::g_testStartBattleSends);
    case 15: return static_cast<uint32_t>(HuanJing::g_testBattleEnds);
    default: return 0xFFFFFFFFu;
    }
}



