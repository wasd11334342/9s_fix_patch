cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)
project(MyPatchDll LANGUAGES C CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(_WIN32_WINNT=0x0601 WINVER=0x0601)

set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/mbedtls EXCLUDE_FROM_ALL)

add_library(MyPatch SHARED
    dllmain.cpp
    launcher_gate.cpp
    native_optimization.cpp
    license_tls_client.cpp
    license_tls_resources.rc)

target_compile_features(MyPatch PRIVATE cxx_std_17)
target_compile_options(MyPatch PRIVATE /utf-8)
target_link_libraries(MyPatch PRIVATE MbedTLS::mbedtls Psapi Gdiplus Ole32 OleAut32 OleAcc Crypt32)

# VMProtect marker：ON 時產物依賴 VMProtectSDK32.dll，必須再經 VMProtect 加殼才能發布。
option(MYPATCH_VMPROTECT "Enable VMProtect SDK markers" OFF)
set(VMPROTECT_SDK_DIR "C:/Users/USER/Documents/Tool/VMProtect Lite 3.10.4 Build 2668"
    CACHE PATH "VMProtect installation directory (contains Include/ and Lib/)")
if(MYPATCH_VMPROTECT)
    target_compile_definitions(MyPatch PRIVATE MYPATCH_VMPROTECT=1)
    target_include_directories(MyPatch PRIVATE "${VMPROTECT_SDK_DIR}/Include/C")
    target_link_directories(MyPatch PRIVATE "${VMPROTECT_SDK_DIR}/Lib/Windows")
endif()

if(MSVC)
    target_compile_options(MyPatch PRIVATE
        $<$<CONFIG:Release>:/Zi>)

    # /MAP 讓 VMProtect 能用函式名稱選取要保護的程序。
    target_link_options(MyPatch PRIVATE
        $<$<CONFIG:Release>:/DEBUG:FULL>
        $<$<CONFIG:Release>:/MAP>)

    set_target_properties(MyPatch PROPERTIES
        PDB_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
        PDB_NAME "MyPatch")
endif()
