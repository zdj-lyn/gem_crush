cmake_minimum_required(VERSION 3.19)

# 项目名 / 生成的可执行文件名都叫 gem_crush（原来的 xiaoxiaole 换掉了）
project(gem_crush LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

qt_add_executable(gem_crush
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwidget.cpp
    mainwidget.h
    mainwidget.ui
    gamewidget.cpp
    gamewidget.h
)

# uic 会把 mainwidget.ui 编译成 build/.../ui_mainwidget.h，里面 #include "gamewidget.h"。
# 那个文件在 build 目录里，编译器默认不会去项目根目录找头文件，所以要手动加进来。
target_include_directories(gem_crush PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(gem_crush
    PRIVATE
        Qt::Core
        Qt::Widgets
)

install(TARGETS gem_crush
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET gem_crush
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
