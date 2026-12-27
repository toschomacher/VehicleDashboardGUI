cmake_minimum_required(VERSION 3.16)

project(VehicleDashboardGUI VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

qt_standard_project_setup(REQUIRES 6.4)

# Desktop builds are the default. Enable hardware explicitly on the Raspberry Pi:
#   cmake -S . -B build -DVEHICLE_ENABLE_RPI_HARDWARE=ON
option(VEHICLE_ENABLE_RPI_HARDWARE
       "Build Raspberry Pi GPIO and I2C hardware support"
       OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Quick SerialBus)

if(VEHICLE_ENABLE_RPI_HARDWARE)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "VEHICLE_ENABLE_RPI_HARDWARE is only supported on Linux.")
    endif()

    find_path(GPIOD_INCLUDE_DIR gpiod.h)
    find_library(GPIOD_LIBRARY NAMES gpiod)

    if(NOT GPIOD_INCLUDE_DIR OR NOT GPIOD_LIBRARY)
        message(FATAL_ERROR
            "Raspberry Pi hardware support requested, but libgpiod headers/library were not found.")
    endif()

    message(STATUS "Building with Raspberry Pi hardware support")
else()
    message(STATUS "Building in desktop simulation mode (no GPIO/I2C hardware)")
endif()

qt_add_executable(appVehicleDashboardGUI
    main.cpp
    CanBusManager.h
    CanBusManager.cpp
    CruiseController.h
    CruiseController.cpp
    HardwareController.h
    HardwareController.cpp
)

if(VEHICLE_ENABLE_RPI_HARDWARE)
    target_sources(appVehicleDashboardGUI PRIVATE
        SwitchHandler.h
    )
    target_compile_definitions(appVehicleDashboardGUI PRIVATE
        VEHICLE_ENABLE_RPI_HARDWARE
    )
    target_include_directories(appVehicleDashboardGUI PRIVATE
        ${GPIOD_INCLUDE_DIR}
    )
    target_link_libraries(appVehicleDashboardGUI PRIVATE
        ${GPIOD_LIBRARY}
    )
endif()

qt_add_qml_module(appVehicleDashboardGUI
    URI VehicleDashboardGUI
    VERSION 1.0
    RESOURCE_PREFIX "/"
    QML_FILES
        Main.qml
        Gauge.qml
    RESOURCES
        resources.qrc
        images/background.png
        images/ccon.png
        images/ccoff.png
        images/tempblue.png
        images/temporange.png
        images/tempred.png
        images/afr.png
        sounds/ready.wav
)

set_target_properties(appVehicleDashboardGUI PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appVehicleDashboardGUI
    PRIVATE Qt6::Quick Qt6::SerialBus
)

include(GNUInstallDirs)
install(TARGETS appVehicleDashboardGUI
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
