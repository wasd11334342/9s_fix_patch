#pragma once

// VMProtect marker。
// 預設關閉：巨集是空的，DLL 不依賴 VMProtectSDK32.dll，可直接測試。
// CMake 加 -DMYPATCH_VMPROTECT=ON 時才會連結 SDK；這種建置「必須」再用
// VMProtect 加殼，否則執行時會缺 VMProtectSDK32.dll 而載入失敗。

#if defined(MYPATCH_VMPROTECT)
#include <VMProtectSDK.h>
#define VMP_ULTRA(name) VMProtectBeginUltra(name)
#define VMP_VIRT(name) VMProtectBeginVirtualization(name)
#define VMP_MUTATE(name) VMProtectBeginMutation(name)
#define VMP_END() VMProtectEnd()
#define VMP_STR_W(text) VMProtectDecryptStringW(text)
#else
#define VMP_ULTRA(name) ((void)0)
#define VMP_VIRT(name) ((void)0)
#define VMP_MUTATE(name) ((void)0)
#define VMP_END() ((void)0)
#define VMP_STR_W(text) (text)
#endif
