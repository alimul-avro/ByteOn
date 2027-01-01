cmake_minimum_required(VERSION 3.22)
project(ByteOn VERSION 1.6.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_definitions(
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /MP)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

set(BYTEON_CORE_SOURCES
    src/core/Json.cpp
    src/core/Logger.cpp
    src/core/WinUtils.cpp
    src/core/SingleInstance.cpp
    src/core/StartupManager.cpp
    src/core/UpdateChecker.cpp
    src/analyzer/DiskScan.cpp
    src/analyzer/AnalyzerState.cpp
    src/monitoring/MonitoringEngine.cpp
    src/monitoring/CpuMonitor.cpp
    src/monitoring/MemoryMonitor.cpp
    src/monitoring/GpuMonitor.cpp
    src/monitoring/NetworkMonitor.cpp
    src/monitoring/StorageMonitor.cpp
    src/monitoring/BatteryHistoryStore.cpp
    src/monitoring/BatteryMonitor.cpp
    src/monitoring/ProcessMonitor.cpp
    src/monitoring/PowerMonitor.cpp
    src/monitoring/StartupAppsManager.cpp
    src/monitoring/ServiceMonitor.cpp
    src/monitoring/TelemetryRecorder.cpp
    src/theme/ThemeTypes.cpp
    src/theme/BuiltinThemes.cpp
    src/theme/ThemeEngine.cpp
    src/typography/TypographyTypes.cpp
    src/typography/TypographyEngine.cpp
    src/graphics/D2DContext.cpp
    src/graphics/ProcessIconCache.cpp
    src/graphics/VectorIcons.cpp
    src/graphics/GraphRenderer.cpp
    src/interaction/HoverEngine.cpp
    src/interaction/TooltipWindow.cpp
    src/config/ConfigModel.cpp
    src/config/ProfileManager.cpp
    src/config/PresetGallery.cpp
    src/taskbar/TaskbarRenderer.cpp
    src/taskbar/TaskbarMonitorWindow.cpp
    src/dashboard/UiToolkit.cpp
    src/dashboard/DashboardPagesHardware.cpp
    src/dashboard/DashboardPagesCustom.cpp
    src/dashboard/DashboardPagesTaskPower.cpp
    src/dashboard/DashboardPagesAnalyzer.cpp
    src/dashboard/DashboardWindow.cpp
    src/floating/FloatingMonitorWindow.cpp
    src/tray/TrayIconManager.cpp
    src/tray/TrayPopoverWindow.cpp
    src/app/AppController.cpp
)

add_library(byteon_core STATIC ${BYTEON_CORE_SOURCES})
target_include_directories(byteon_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/resources)
target_link_libraries(byteon_core PUBLIC
    d2d1
    dwrite
    dxgi
    dwmapi
    pdh
    iphlpapi
    ws2_32
    setupapi
    powrprof
    comdlg32
    shell32
    ole32
    oleaut32
    wbemuuid
    shlwapi
    uxtheme
    windowscodecs
    winhttp
    bcrypt
)

if(MINGW)
    add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00)
    target_link_libraries(byteon_core PUBLIC dwrite gdi32 user32 advapi32 version)
endif()

add_executable(ByteOn WIN32
    src/app/main.cpp
    resources/ByteOn.rc
    resources/ByteOn.manifest
)
target_link_libraries(ByteOn PRIVATE byteon_core)
set_target_properties(ByteOn PROPERTIES
    OUTPUT_NAME "ByteOn"
)

add_executable(ByteOnTests
    tests/TestMain.cpp
)
target_link_libraries(ByteOnTests PRIVATE byteon_core)
set_target_properties(ByteOnTests PROPERTIES
    OUTPUT_NAME "ByteOnTests"
)

add_executable(ByteOnUninstall WIN32
    src/installer/UninstallerMain.cpp
    resources/Uninstaller.rc
    resources/ByteOn.manifest
)
target_include_directories(ByteOnUninstall PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/resources)
target_link_libraries(ByteOnUninstall PRIVATE shell32 ole32 advapi32 user32)
set_target_properties(ByteOnUninstall PROPERTIES
    OUTPUT_NAME "ByteOnUninstall"
)

add_executable(ByteOnPacker
    src/installer/PackerMain.cpp
)
target_link_libraries(ByteOnPacker PRIVATE cabinet)
set_target_properties(ByteOnPacker PROPERTIES
    OUTPUT_NAME "ByteOnPacker"
)

option(BYTEON_BUILD_SETUP "Build ByteOnSetup embedding build/payload.bin" OFF)
if(BYTEON_BUILD_SETUP)
    set_source_files_properties(resources/Setup.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/payload.bin"
    )
    add_executable(ByteOnSetup WIN32
        src/installer/InstallerMain.cpp
        resources/Setup.rc
        resources/ByteOn.manifest
    )
    target_include_directories(ByteOnSetup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/resources)
    target_link_libraries(ByteOnSetup PRIVATE cabinet comctl32 shell32 ole32 advapi32 user32 gdi32)
    set_target_properties(ByteOnSetup PROPERTIES
        OUTPUT_NAME "ByteOnSetup"
    )
endif()

if(MINGW)
    set_target_properties(ByteOn PROPERTIES LINK_FLAGS "-municode")
    set_target_properties(ByteOnUninstall PROPERTIES LINK_FLAGS "-municode")
    set_target_properties(ByteOnPacker PROPERTIES LINK_FLAGS "-municode")
    if(BYTEON_BUILD_SETUP)
        set_target_properties(ByteOnSetup PROPERTIES LINK_FLAGS "-municode")
    endif()
endif()
