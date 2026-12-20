cmake_minimum_required(VERSION 3.21)
project(LokomotivStats LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql)

add_executable(lokomotiv-stats
    main.cpp
    mainwindow.h
    mainwindow.cpp
    gamedialog.h
    gamedialog.cpp
    teamutils.h
    resources.qrc
)

if(WIN32)
    set_target_properties(lokomotiv-stats PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(lokomotiv-stats PRIVATE
    Qt6::Widgets
    Qt6::Sql
)
