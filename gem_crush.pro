# 备用构建：Qt Creator 可直接打开本文件（不装 CMake 也能编译）
QT += widgets
CONFIG += c++17
TEMPLATE = app
TARGET = gem_crush

INCLUDEPATH += $$PWD/src

SOURCES += \
    src/main.cpp \
    src/core/board.cpp \
    src/core/matchengine.cpp \
    src/game/gamecontroller.cpp \
    src/ui/gameview.cpp

HEADERS += \
    src/core/types.h \
    src/core/board.h \
    src/core/matchengine.h \
    src/game/gamecontroller.h \
    src/ui/gameview.h
