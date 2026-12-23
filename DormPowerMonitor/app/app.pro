QT += core gui widgets network sql charts
CONFIG += c++17
TEMPLATE = app
TARGET = DormPowerMonitor

include(../common/common.pri)

INCLUDEPATH += $$PWD $$PWD/core $$PWD/model $$PWD/ui

SOURCES += \
    $$PWD/main.cpp \
    $$PWD/core/appcontroller.cpp \
    $$PWD/core/database.cpp \
    $$PWD/core/alarmengine.cpp \
    $$PWD/core/networkworker.cpp \
    $$PWD/model/roomtablemodel.cpp \
    $$PWD/model/alarmtablemodel.cpp \
    $$PWD/model/commlogmodel.cpp \
    $$PWD/model/telemetrytablemodel.cpp \
    $$PWD/ui/mainwindow.cpp \
    $$PWD/ui/pages.cpp \
    $$PWD/ui/charts.cpp \
    $$PWD/ui/historypage.cpp \
    $$PWD/ui/rankingpage.cpp \
    $$PWD/ui/settingspage.cpp

HEADERS += \
    $$PWD/core/appcontroller.h \
    $$PWD/core/database.h \
    $$PWD/core/alarmengine.h \
    $$PWD/core/networkworker.h \
    $$PWD/model/roomtablemodel.h \
    $$PWD/model/alarmtablemodel.h \
    $$PWD/model/commlogmodel.h \
    $$PWD/model/telemetrytablemodel.h \
    $$PWD/ui/mainwindow.h \
    $$PWD/ui/pages.h \
    $$PWD/ui/charts.h \
    $$PWD/ui/historypage.h \
    $$PWD/ui/rankingpage.h \
    $$PWD/ui/settingspage.h