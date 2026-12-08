QT += core gui widgets network
CONFIG += c++17
TARGET = MyDataSychronizer
TEMPLATE = app
DEFINES += QT_DEPRECATED_WARNINGS
win32-g++:QMAKE_CXXFLAGS += -finput-charset=UTF-8 -fexec-charset=UTF-8
win32-msvc:QMAKE_CXXFLAGS += /utf-8
SOURCES += src/main.cpp src/core.cpp src/wire.cpp src/engine.cpp src/window.cpp
HEADERS += src/core.h src/wire.h src/engine.h src/window.h
win32:RC_FILE = resources/application.rc
