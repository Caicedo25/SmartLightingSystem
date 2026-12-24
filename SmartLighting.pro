#依赖和列源码
QT       += core gui sql widgets

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = SmartLighting
TEMPLATE = app
CONFIG += c++11

INCLUDEPATH += core ui

SOURCES += \
    main.cpp \
    core/database.cpp \
    core/simulator.cpp \
    ui/charts.cpp \
    ui/lightingmap.cpp \
    ui/login.cpp \
    ui/dashboard.cpp \
    ui/devicespage.cpp \
    ui/policypage.cpp \
    ui/energypage.cpp \
    ui/recordpages.cpp \
    ui/mainwindow.cpp

HEADERS += \
    core/database.h \
    core/simulator.h \
    ui/charts.h \
    ui/lightingmap.h \
    ui/login.h \
    ui/dashboard.h \
    ui/devicespage.h \
    ui/policypage.h \
    ui/energypage.h \
    ui/recordpages.h \
    ui/alarmpage.h \
    ui/logpage.h \
    ui/userpage.h \
    ui/mainwindow.h
