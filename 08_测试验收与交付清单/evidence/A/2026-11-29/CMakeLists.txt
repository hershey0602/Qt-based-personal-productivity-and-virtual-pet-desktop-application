cmake_minimum_required(VERSION 3.21)
project(ACombinationAcceptance LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Svg Sql Multimedia Test)
set(FG_COMBINATION_SOURCE "" CACHE PATH "Combination Qt_UI_Starter source")
set(FG_COMBINATION_BUILD "" CACHE PATH "Combination build directory")
add_library(acceptance_ui SHARED IMPORTED)
set_target_properties(acceptance_ui PROPERTIES
 IMPORTED_IMPLIB "${FG_COMBINATION_BUILD}/libfg_ui.dll.a"
 IMPORTED_LOCATION "${FG_COMBINATION_BUILD}/libfg_ui.dll"
 INTERFACE_INCLUDE_DIRECTORIES "${FG_COMBINATION_SOURCE}/src"
 INTERFACE_LINK_LIBRARIES "Qt6::Widgets;Qt6::Svg;Qt6::Sql;Qt6::Multimedia")
add_executable(a_acceptance acceptance.cpp)
target_link_libraries(a_acceptance PRIVATE acceptance_ui Qt6::Test)
