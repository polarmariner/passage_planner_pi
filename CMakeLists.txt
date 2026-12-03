cmake_minimum_required(VERSION 3.16)
project(passage_planner_pi VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(PLUGIN_SOURCES
    src/plugin_core/PassagePlannerPlugin.cpp
    src/plugin_core/PassagePlannerPlugin.h
    src/ice_charts/IceTypes.h
    src/ice_charts/IceProviderRegistry.h
    src/ice_charts/IceProviderRegistry.cpp
    src/weather_client/WeatherTypes.h
    src/weather_client/OpenMeteoClient.h
    src/weather_client/OpenMeteoClient.cpp
)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

# Find wxWidgets (3.2 for OpenCPN 5.10.2)
find_package(wxWidgets REQUIRED COMPONENTS core base net adv gl)
include(${wxWidgets_USE_FILE})

# OpenCPN Plugin API 118 (api-18)
add_subdirectory("${CMAKE_SOURCE_DIR}/libs/opencpn-libs/api-18")

set(PLUGIN_SOURCES
    src/plugin_core/PassagePlannerPlugin.cpp
    src/plugin_core/PassagePlannerPlugin.h
)

add_library(${PROJECT_NAME} SHARED ${PLUGIN_SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    ocpn::api
    ${wxWidgets_LIBRARIES}
)

if(APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX "lib"
        SUFFIX ".dylib"
        LINK_FLAGS "-undefined dynamic_lookup"
    )
elseif(WIN32)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
    )
endif()