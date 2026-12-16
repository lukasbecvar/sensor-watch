cmake_minimum_required(VERSION 3.20)

set(SENSORWATCH_VERSION "" CACHE STRING
	"Project version; auto-detected from a git tag (vX.Y.Z) when empty")

if(SENSORWATCH_VERSION STREQUAL "")
	find_package(Git QUIET)
	if(Git_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
		execute_process(
			COMMAND ${GIT_EXECUTABLE} describe --tags --exact-match HEAD
			WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
			OUTPUT_VARIABLE _sw_git_tag
			ERROR_QUIET
			OUTPUT_STRIP_TRAILING_WHITESPACE
		)
		if(NOT _sw_git_tag STREQUAL "")
			set(SENSORWATCH_VERSION "${_sw_git_tag}")
		endif()
	endif()
endif()

if(SENSORWATCH_VERSION STREQUAL "")
	set(SENSORWATCH_VERSION "1.0.0")
endif()

string(REGEX REPLACE "^v" "" SENSORWATCH_VERSION "${SENSORWATCH_VERSION}")
string(REGEX MATCH "^[0-9]+(\.[0-9]+)*" _sw_version_match "${SENSORWATCH_VERSION}")
if(_sw_version_match)
	set(SENSORWATCH_VERSION "${_sw_version_match}")
else()
	set(SENSORWATCH_VERSION "1.0.0")
endif()

project(sensorwatch
	VERSION ${SENSORWATCH_VERSION}
	DESCRIPTION "Native Linux desktop hardware monitoring application"
	LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SENSORWATCH_WERROR "Treat compiler warnings as errors" OFF)
option(SENSORWATCH_BUILD_TESTS "Build tests" ON)
option(SENSORWATCH_USE_SYSTEM_SDL3 "Use system SDL3 package" ON)
find_package(Threads REQUIRED)
find_package(PkgConfig QUIET)

# SDL3
set(SDL3_FOUND OFF)
if(SENSORWATCH_USE_SYSTEM_SDL3)
	find_package(SDL3 QUIET CONFIG)
	if(NOT SDL3_FOUND AND PkgConfig_FOUND)
		pkg_check_modules(SDL3 QUIET IMPORTED_TARGET sdl3)
		if(SDL3_FOUND)
			add_library(SDL3::SDL3 ALIAS PkgConfig::SDL3)
		endif()
	endif()
endif()
if(NOT TARGET SDL3::SDL3)
	# Allow manual override
	find_library(SDL3_LIB NAMES SDL3)
	find_path(SDL3_INCLUDE_DIR SDL3/SDL.h)
	if(SDL3_LIB AND SDL3_INCLUDE_DIR)
		add_library(SDL3::SDL3 UNKNOWN IMPORTED)
		set_target_properties(SDL3::SDL3 PROPERTIES
			IMPORTED_LOCATION "${SDL3_LIB}"
			INTERFACE_INCLUDE_DIRECTORIES "${SDL3_INCLUDE_DIR}")
	else()
		message(FATAL_ERROR "SDL3 not found. Install SDL3 development files or provide SDL3 in the build environment.")
	endif()
endif()

# DBus (for tray / notifications / single instance)
if(NOT PkgConfig_FOUND)
	message(FATAL_ERROR "pkg-config is required")
endif()
pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)

add_library(sensorwatch_warnings INTERFACE)
target_compile_options(sensorwatch_warnings INTERFACE
	-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor
	-Woverloaded-virtual -Wformat=2)
if(SENSORWATCH_WERROR)
	target_compile_options(sensorwatch_warnings INTERFACE -Werror)
endif()

add_library(sensorwatch_core STATIC
	src/logging/logger.cpp
	src/config/config.cpp
	src/sensors/sensor.cpp
	src/sensors/sensor_manager.cpp
	src/sensors/hwmon_provider.cpp
	src/sensors/thermal_provider.cpp
	src/sensors/nvml_provider.cpp
	src/sensors/storage_provider.cpp
	src/monitoring/history.cpp
	src/monitoring/monitor.cpp
	src/alarms/alarm_manager.cpp
	src/system/dbus_client.cpp
	src/system/single_instance.cpp
	src/system/autostart.cpp
	src/system/notifications.cpp
	src/system/tray_sni.cpp
)

target_include_directories(sensorwatch_core PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(sensorwatch_core
	PUBLIC Threads::Threads
	PRIVATE PkgConfig::DBUS ${CMAKE_DL_LIBS} sensorwatch_warnings)
target_compile_definitions(sensorwatch_core PUBLIC
	SENSORWATCH_VERSION="${PROJECT_VERSION}")

add_library(sensorwatch_ui STATIC
	src/ui/font.cpp
	src/ui/renderer.cpp
	src/ui/widgets.cpp
	src/ui/dashboard.cpp
	src/ui/chart.cpp
	src/app/app.cpp
)

target_include_directories(sensorwatch_ui PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(sensorwatch_ui
	PUBLIC sensorwatch_core SDL3::SDL3
	PRIVATE sensorwatch_warnings)

add_executable(sensorwatch src/main.cpp)
target_link_libraries(sensorwatch PRIVATE sensorwatch_ui sensorwatch_core sensorwatch_warnings)

include(GNUInstallDirs)
install(TARGETS sensorwatch RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/desktop/sensorwatch.desktop
	DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/icons/sensorwatch.svg
	DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources")
	install(DIRECTORY resources/
		DESTINATION ${CMAKE_INSTALL_DATADIR}/sensorwatch/resources)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/man/sensorwatch.1")
	install(FILES packaging/man/sensorwatch.1
		DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
endif()

include(CTest)
if(BUILD_TESTING AND SENSORWATCH_BUILD_TESTS)
	find_package(GTest QUIET)
	if(NOT GTest_FOUND)
		include(FetchContent)
		FetchContent_Declare(googletest
			URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz)
		set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
		set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
		FetchContent_MakeAvailable(googletest)
	endif()
	add_subdirectory(tests)
endif()

set(CPACK_PACKAGE_NAME "sensorwatch")
set(CPACK_PACKAGE_VENDOR "SensorWatch")
set(CPACK_PACKAGE_CONTACT "SensorWatch <https://github.com/lukasbecvar/sensor-watch>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/lukasbecvar/sensor-watch")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_EXECUTABLES "sensorwatch;SensorWatch")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "SensorWatch")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libdbus-1-3")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_REQUIRES "")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_GENERATOR "")
include(CPack)

message(STATUS "sensorwatch ${PROJECT_VERSION}")
message(STATUS "  build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  tests:      ${BUILD_TESTING}")
message(STATUS "  sdl3:        ${SDL3_FOUND}")
