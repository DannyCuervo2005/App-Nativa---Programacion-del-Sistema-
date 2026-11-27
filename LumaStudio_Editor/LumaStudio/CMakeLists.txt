cmake_minimum_required(VERSION 3.20)
project(LumaStudio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

list(PREPEND CMAKE_PREFIX_PATH "$ENV{CONDA_PREFIX}")

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Multimedia MultimediaWidgets)
find_package(OpenCV REQUIRED)

if(APPLE)
    add_executable(LumaStudio MACOSX_BUNDLE main.cpp)
    set_target_properties(LumaStudio PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
        OUTPUT_NAME "LumaStudio"
    )
else()
    add_executable(LumaStudio main.cpp)
endif()

target_link_libraries(LumaStudio PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::MultimediaWidgets
    ${OpenCV_LIBS}
)

target_include_directories(LumaStudio PRIVATE ${OpenCV_INCLUDE_DIRS})
