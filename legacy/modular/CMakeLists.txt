cmake_minimum_required(VERSION 3.16)
project(gem_crush LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# ---- 核心层：纯 C++，不依赖 Qt，可单独测试 ----
add_library(gc_core STATIC
    src/core/board.cpp
    src/core/matchengine.cpp
)
target_include_directories(gc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# ---- 单元测试：不需要 Qt ----
add_executable(gc_tests tests/test_core.cpp)
target_link_libraries(gc_tests PRIVATE gc_core)

# ---- GUI：需要 Qt5.12+ 或 Qt6 ----
option(GEM_CRUSH_BUILD_GUI "Build the Qt GUI" ON)
if (GEM_CRUSH_BUILD_GUI)
    find_package(Qt6 COMPONENTS Widgets QUIET)
    if (Qt6_FOUND)
        set(GEM_QT_LIBS Qt6::Widgets)
    else()
        find_package(Qt5 5.12 COMPONENTS Widgets REQUIRED)
        set(GEM_QT_LIBS Qt5::Widgets)
    endif()

    add_executable(gem_crush WIN32
        src/main.cpp
        src/game/gamecontroller.cpp
        src/game/gamecontroller.h
        src/ui/gameview.cpp
        src/ui/gameview.h
    )
    target_link_libraries(gem_crush PRIVATE gc_core ${GEM_QT_LIBS})
endif()