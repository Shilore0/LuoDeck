QT = core testlib

CONFIG += c++17 console testcase
TARGET = tst_core

INCLUDEPATH += ../src
QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    tst_core.cpp \
    ../src/layoutengine.cpp \
    ../src/pinyin.cpp \
    ../src/searchindex.cpp

HEADERS += \
    ../src/layoutengine.h \
    ../src/pinyin.h \
    ../src/searchindex.h \
    ../src/versionutil.h

win32 {
    LIBS += -luser32
}
