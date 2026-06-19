cmake_minimum_required(VERSION 3.10)
project(PixhawkGUI)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt5 COMPONENTS Widgets SerialPort REQUIRED)

# MAVLink headers directory (adjust if needed)
set(MAVLINK_DIR "/home/lagaca/Desktop/su-alti1/mavlink")
include_directories(${MAVLINK_DIR} ${MAVLINK_DIR}/common)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_executable(PixhawkGUI
    main.cpp
    mainwindow.cpp
    mainwindow.h
    attitudeindicator.cpp
    attitudeindicator.h
    quadmodel3d.cpp
    quadmodel3d.h
)

target_link_libraries(PixhawkGUI Qt5::Widgets Qt5::SerialPort)