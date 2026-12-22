QT += core network
QT -= gui
CONFIG += c++17 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = ElectricSim

include(../common/common.pri)

INCLUDEPATH += $$PWD

SOURCES += \
    $$PWD/main.cpp \
    $$PWD/simgateway.cpp

HEADERS += \
    $$PWD/simgateway.h