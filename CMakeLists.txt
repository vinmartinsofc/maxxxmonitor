cmake_minimum_required(VERSION 3.20)

project(MyBar VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# WIN32 = aplicativo gráfico (sem janela de console preta)
add_executable(MyBar WIN32
    src/main.cpp
    src/taskbar.cpp
    src/bar_window.cpp
    src/system_stats.cpp
)

target_compile_definitions(MyBar PRIVATE
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00   # Windows 10 ou superior
)

# user32/gdi32/shell32: janela e desenho; pdh: contadores de CPU; iphlpapi: rede
target_link_libraries(MyBar PRIVATE user32 gdi32 shell32 pdh iphlpapi)

if(MSVC)
    # /W4 = avisos extras, /utf-8 = código-fonte em UTF-8 (acentos funcionam)
    target_compile_options(MyBar PRIVATE /W4 /utf-8)
endif()
