cmake_minimum_required(VERSION 3.20)

project(MaXXXMonitor VERSION 0.6.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# WIN32 = GUI application (no console window)
add_executable(MaXXXMonitor WIN32
    src/main.cpp
    src/taskbar.cpp
    src/bar_window.cpp
    src/flyout_window.cpp
    src/prefs_window.cpp
    src/system_stats.cpp
    src/process_stats.cpp
    resources/app.rc
)

target_compile_definitions(MaXXXMonitor PRIVATE
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00   # Windows 10 or later
)

# user32/gdi32/shell32/comctl32: windowing, tooltips, and taskbar integration
# d2d1/dwrite: vector rendering with per-pixel alpha transparency
# pdh/iphlpapi/psapi/advapi32: CPU, disk, temperature, network, processes, and registry settings
# ole32/oleaut32/wbemuuid: WMI access for LibreHardwareMonitor / OpenHardwareMonitor sensors
target_link_libraries(MaXXXMonitor PRIVATE
    user32 gdi32 shell32 comctl32
    d2d1 dwrite
    pdh iphlpapi psapi advapi32
    ole32 oleaut32 wbemuuid
)

if(MSVC)
    # /W4 = extra warnings, /utf-8 = UTF-8 source encoding
    target_compile_options(MaXXXMonitor PRIVATE /W4 /utf-8)
endif()

install(TARGETS MaXXXMonitor RUNTIME DESTINATION .)
install(FILES README.md docs/BUILD.md DESTINATION docs)

set(CPACK_PACKAGE_NAME "MaXXXMonitor")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "ZIP")
include(CPack)
