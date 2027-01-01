#[[++

Copyright (C) 2020 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
	* Redistributions of source code must retain the above copyright
	  notice, this list of conditions and the following disclaimer.
	* Redistributions in binary form must reproduce the above copyright
	  notice, this list of conditions and the following disclaimer in the
	  documentation and/or other materials provided with the distribution.
	* Neither the name of the Autodesk Inc. nor the
	  names of its contributors may be used to endorse or promote products
	  derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

]]


cmake_minimum_required(VERSION 3.10)

# Visual Studio selects the first listed configuration whenever it reloads the regenerated solution.
if(CMAKE_GENERATOR MATCHES "Visual Studio")
	set(CMAKE_CONFIGURATION_TYPES "Release;Debug;RelWithDebInfo;MinSizeRel")
endif()

project(LibMC)

# Use ccache if available for faster rebuilds
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    message(STATUS "Using ccache: ${CCACHE_PROGRAM}")
endif()

option(INCLUDE_DRIVERS "Include the drivers in the build" ON)
option(INCLUDE_TESTS "Include the test system in the build" OFF)
option(INCLUDE_SDK_TESTS "Package the native test runner and signal example" OFF)
option(ENABLE_COVERAGE "Enable coverage instrumentation (GCC/Clang)" OFF)
set(AMCF_SANITIZER "" CACHE STRING "Linux runtime diagnostic: address, undefined or thread")
set_property(CACHE AMCF_SANITIZER PROPERTY STRINGS "" address undefined thread)

if(NOT AMCF_SANITIZER STREQUAL "")
	if(ENABLE_COVERAGE OR NOT AMCF_SANITIZER MATCHES "^(address|undefined|thread)$")
		message(FATAL_ERROR "Choose one AMCF_SANITIZER (address, undefined, thread) in a build without coverage")
	endif()
	if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$"
			OR NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang)$")
		message(FATAL_ERROR "AMCF_SANITIZER requires Linux with GCC or Clang")
	endif()
	# Apply instrumentation before adding the test plugins. The supervisor,
	# worker, loaded libraries and plugins need the same runtime.
	add_compile_options(-g1 -O1 -fno-omit-frame-pointer -fno-sanitize-recover=all "-fsanitize=${AMCF_SANITIZER}")
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fsanitize=${AMCF_SANITIZER}")
	set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -fsanitize=${AMCF_SANITIZER}")
endif()

set(CMAKE_AMCF_PLUGINNAME Examples/RemoteLPBF)

set(CMAKE_AMCF_PROJECTDIR ${PROJECT_BINARY_DIR})

add_subdirectory(${CMAKE_AMCF_PLUGINNAME})
set(CMAKE_CURRENT_PLUGINS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/${CMAKE_AMCF_PLUGINNAME})

if(ENABLE_COVERAGE)
	if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		message(STATUS "Coverage enabled")
		# Atomic counter updates, otherwise counters incremented concurrently by worker threads
		# lose updates and lcov fails on the resulting negative hit counts.
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O0 -g --coverage -fprofile-update=atomic")
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O0 -g --coverage -fprofile-update=atomic")
		set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} --coverage")
		set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} --coverage")
		if(UNIX AND NOT APPLE)
			add_custom_target(coverage
				COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/DevTools/coverage_linux.sh --unittest
				WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
				COMMENT "Running unit test coverage (Linux)"
				VERBATIM
			)
		endif()
	else()
		message(WARNING "Coverage enabled but compiler is not supported for --coverage")
	endif()
endif()

# Test plugins must inherit the same coverage instrumentation as the core.
if(INCLUDE_TESTS)
	message(STATUS "Including Tests in build")
	add_subdirectory(Tests)
elseif(INCLUDE_SDK_TESTS)
	add_subdirectory(Tests/SignalLoadTest)
	add_subdirectory(Tests/ManufacturingTest)
endif()

set (CMAKE_CXX_STANDARD 17)

# The vendored libzip predates C23, which promotes "bool" to a keyword and so rejects its
# "typedef ... bool" in zipint.h. GCC 15 defaults to C23, so pin the C standard explicitly.
set (CMAKE_C_STANDARD 17)

# The location of autogenerated interfaces
set(CMAKE_CURRENT_AUTOGENERATED_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Framework/InterfacesCore)
set(CMAKE_CURRENT_HEADERS_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Framework/HeadersCore/CppDynamic)
set(CMAKE_CURRENT_HEADERS_DEV_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Framework/HeadersDev/CppDynamic)


# setting target platform
if(OVERRIDE_PLATFORM)
	set(TARGETPLATFORM ${OVERRIDE_PLATFORM})

else()
	if(WIN32)
		set(TARGETPLATFORM "win64")
	else()
		set(TARGETPLATFORM "linux64")
	endif()
endif()

message(STATUS "Targetting platform ${TARGETPLATFORM}")

if (MSVC)
    message(STATUS "Enabling multicore compilation...")
    add_compile_options(/MP)
endif()

# Setting platform dependent executables
if (${TARGETPLATFORM} MATCHES "win64")
	set(BUILDRESOURCES_EXECUTABLE ${PROJECT_BINARY_DIR}/DevPackage/Framework/buildresources.exe)
	set(BUILDRESOURCES_OUTPUT_NAME "buildresources")
	set(DLLEXTENSION "dll")
	set(LIB3MF_ARTIFACT "lib3mf_win64.dll")
elseif (${TARGETPLATFORM} MATCHES "linux64")
	set(BUILDRESOURCES_EXECUTABLE ${PROJECT_BINARY_DIR}/DevPackage/Framework/buildresources.linux64)
	set(BUILDRESOURCES_OUTPUT_NAME "buildresources.linux64")
	set(DLLEXTENSION "so")
	set(LIB3MF_ARTIFACT "lib3mf_linux64.so")
elseif (${TARGETPLATFORM} MATCHES "rpi")
	set(BUILDRESOURCES_EXECUTABLE ${PROJECT_BINARY_DIR}/DevPackage/Framework/buildresources.rpi)
	set(BUILDRESOURCES_OUTPUT_NAME "buildresources.rpi")
	set(DLLEXTENSION "so")
	set(LIB3MF_ARTIFACT "lib3mf_rpi.so")
else ()
	message( FATAL_ERROR "Unknown target platform" )	
endif ()


file(STRINGS ${PROJECT_BINARY_DIR}/githash.txt GLOBALGITHASH)
message(STATUS "Global git hash: \"${GLOBALGITHASH}\"")

file(STRINGS ${PROJECT_BINARY_DIR}/clientdirhash.txt CLIENTDIRHASH)
message(STATUS "Client hash: \"${CLIENTDIRHASH}\"")

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ Adding Drivers and collecting dependencies
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


add_custom_target(finished_drivers ALL)
add_dependencies(finished_drivers amc_server)
add_dependencies(finished_drivers copy_distribution_libraries)
add_dependencies(finished_drivers build_resources)
add_dependencies(finished_drivers create_core_resources)
add_dependencies(finished_drivers create_package_xml)
add_dependencies(finished_drivers create_deployment_zip)
add_dependencies(finished_drivers create_dev_package)
add_dependencies(finished_drivers build_configuration_xml)
add_dependencies(finished_drivers libmc)


if(INCLUDE_DRIVERS)
message(STATUS "Including Drivers in build")
add_subdirectory(Drivers)
endif()

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ SQLite Dependency
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

if(WIN32)
if(NOT MSVC)
	add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite)
endif()

elseif(UNIX AND NOT APPLE)
	add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite)
endif()

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ Copy Framework Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


add_custom_target(copy_framework ALL)
add_dependencies(copy_framework finished_drivers)


file (GLOB framework_files_dev LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/Framework/HeadersDev/CppDynamic/*.*")
foreach(framework_file_dev ${framework_files_dev})

	get_filename_component(framework_file_devname ${framework_file_dev} NAME)
	
	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "copying ${framework_file_dev}...")

	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${framework_file_dev}
                ${CMAKE_CURRENT_BINARY_DIR}/Framework/HeadersDev/CppDynamic/${framework_file_devname})
				
				
endforeach()


file (GLOB framework_files_intfdev LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/Framework/InterfacesDev/*.*")
foreach(framework_file_intfdev ${framework_files_intfdev})

	get_filename_component(framework_file_intfdevname ${framework_file_intfdev} NAME)
	
	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "copying ${framework_file_intfdev}...")

	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${framework_file_intfdev}
                ${CMAKE_CURRENT_BINARY_DIR}/Framework/InterfacesDev/${framework_file_intfdevname})				
				
endforeach()


file (GLOB framework_files_plugincpp LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/Framework/PluginCpp/*.*")
foreach(framework_file_plugincpp ${framework_files_plugincpp})

	get_filename_component(framework_file_plugincppname ${framework_file_plugincpp} NAME)
	
	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "copying ${framework_file_plugincpp}...")

	add_custom_command(
        TARGET copy_framework PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${framework_file_plugincpp}
                ${CMAKE_CURRENT_BINARY_DIR}/Framework/PluginCpp/${framework_file_plugincppname})				
				
endforeach()

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ LibUUID for Unix targets
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]
if(UNIX)
	find_library(LIBUUID_PATH uuid)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
endif()

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ LibMC Core Library
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

file(GLOB LIBMC_SRC_CORE
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Core/*.cpp 
)

file(GLOB LIBMC_SRC_COMMON
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/*.cpp 
)

file(GLOB LIBMC_SRC_API
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/API/*.cpp
)

file(GLOB LIBMC_SRC_UI
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UI/*.cpp
)

file(GLOB LIBMC_SRC_LIBMC
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMC/*.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmc_interfaceexception.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmc_interfacewrapper.cpp
)
file(GLOB LIBMC_SRC_LIBMCENV
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCEnv/*.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmcenv_interfaceexception.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmcenv_interfacewrapper.cpp
)
file(GLOB LIBMC_SRC_DEP_ZIP
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libzip/*.c
)
file(GLOB LIBMC_SRC_DEP_ZLIB
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
)
file(GLOB LIBMC_SRC_DEP_LZ4
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/lz4/*.c
)
file(GLOB LIBMC_SRC_DEP_PUGIXML
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML/pugixml.cpp
)

file(GLOB LIBMC_SRC_DEP_CROSSGUID
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)
file(GLOB LIBMC_SRC_DEP_LODEPNG
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/LodePNG/lodepng.cpp
)
source_group("core" FILES ${LIBMC_SRC_CORE})
source_group("common" FILES ${LIBMC_SRC_COMMON})
source_group("api" FILES ${LIBMC_SRC_API})
source_group("ui" FILES ${LIBMC_SRC_UI})
source_group("libmc" FILES ${LIBMC_SRC_LIBMC})
source_group("libmcenv" FILES ${LIBMC_SRC_LIBMCENV})
source_group("dependencies\\crossguid" FILES ${LIBMC_SRC_DEP_CROSSGUID})
source_group("dependencies\\zip" FILES ${LIBMC_SRC_DEP_ZIP})
source_group("dependencies\\zlib" FILES ${LIBMC_SRC_DEP_ZLIB})
source_group("dependencies\\lz4" FILES ${LIBMC_SRC_DEP_LZ4})
source_group("dependencies\\pugixml" FILES ${LIBMC_SRC_DEP_PUGIXML})
source_group("dependencies\\lodepng" FILES ${LIBMC_SRC_DEP_LODEPNG})


set(LIBMC_SRC 
  ${LIBMC_SRC_CORE} 
  ${LIBMC_SRC_COMMON}
  ${LIBMC_SRC_API}
  ${LIBMC_SRC_UI}
  ${LIBMC_SRC_LIBMC}
  ${LIBMC_SRC_LIBMCENV}
  ${LIBMC_SRC_DEP_ZIP}
  ${LIBMC_SRC_DEP_ZLIB}
  ${LIBMC_SRC_DEP_LZ4}
  ${LIBMC_SRC_DEP_PUGIXML}
  ${LIBMC_SRC_DEP_CROSSGUID}
  ${LIBMC_SRC_DEP_LODEPNG}
)

add_library(libmc SHARED ${LIBMC_SRC})

add_dependencies(libmc copy_distribution_libraries)

# Do not prefix the binary's name with "lib" on Unix systems:
set_target_properties(libmc PROPERTIES PREFIX "" IMPORT_PREFIX "" )
# The following two properties are crucial to reduce the number of undesirably exported symbols
set_target_properties(libmc PROPERTIES CXX_VISIBILITY_PRESET hidden)
set_target_properties(libmc PROPERTIES VISIBILITY_INLINES_HIDDEN ON)

# This makes sure symbols are exported
target_compile_options(libmc PRIVATE "-D__LIBMC_EXPORTS")
target_compile_options(libmc PRIVATE "-D__GITHASH=${GLOBALGITHASH}")
target_compile_options(libmc PRIVATE "-D__CLIENTHASH=${CLIENTDIRHASH}")
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_AUTOGENERATED_DIR})
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_HEADERS_DEV_DIR})
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/API)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Core)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UI)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMC)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCEnv)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PicoSHA2)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libzip)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/lz4)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(libmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

if(UNIX)
	target_link_libraries(libmc ${LIBUUID_PATH})
endif()


if(WIN32)

	if (MSVC)
		target_link_libraries(libmc Winmm.lib)
		target_link_libraries(libmc Shlwapi.lib)
		target_link_libraries(libmc ws2_32.lib)
	else()
		target_link_libraries(libmc winmm.lib)
		target_link_libraries(libmc shlwapi.lib)
		target_link_libraries(libmc ws2_32.lib)
		target_link_options(libmc PRIVATE -static-libgcc -static-libstdc++ --static )
	endif (MSVC)
	
elseif(UNIX AND NOT APPLE)

endif()


set_target_properties(libmc
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	OUTPUT_NAME "${GLOBALGITHASH}_core_libmc"
	
	VS_DEBUGGER_COMMAND "${PROJECT_BINARY_DIR}/Output/amc_server.exe"
	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ LibMC Data Model Library
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

file(GLOB LIBMCDATA_SRC_DATAMODEL
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/DataModel/*.cpp
)

file(GLOB LIBMCDATA_SRC_COMMON
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/*.cpp
)

file(GLOB LIBMCDATA_SRC_LIBMCDATA
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCData/*.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmcdata_interfaceexception.cpp
	${CMAKE_CURRENT_AUTOGENERATED_DIR}/libmcdata_interfacewrapper.cpp
)

file(GLOB LIBMCDATA_SRC_DEP_CROSSGUID
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)

file(GLOB LIBMCDATA_SRC_DEP_ZLIB
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
)

set(LIBMCDATA_SRC ${LIBMCDATA_SRC_DATAMODEL} ${LIBMCDATA_SRC_LIBMCDATA} ${LIBMCDATA_SRC_COMMON} ${LIBMCDATA_SRC_DEP_CROSSGUID} ${LIBMCDATA_SRC_DEP_ZLIB})

source_group("common" FILES ${LIBMCDATA_SRC_COMMON})
source_group("datamodel" FILES ${LIBMCDATA_SRC_DATAMODEL})
source_group("libmcdata" FILES ${LIBMCDATA_SRC_LIBMCDATA})
source_group("dependencies\\crossguid" FILES ${LIBMCDATA_SRC_DEP_CROSSGUID})
source_group("dependencies\\zlib" FILES ${LIBMCDATA_SRC_DEP_ZLIB})

add_library(libmcdata SHARED ${LIBMCDATA_SRC})

# Do not prefix the binary's name with "lib" on Unix systems:
set_target_properties(libmcdata PROPERTIES PREFIX "" IMPORT_PREFIX "" )
# The following two properties are crucial to reduce the number of undesirably exported symbols
set_target_properties(libmcdata PROPERTIES CXX_VISIBILITY_PRESET hidden)
set_target_properties(libmcdata PROPERTIES VISIBILITY_INLINES_HIDDEN ON)



if(WIN32)

if (MSVC)
	target_link_libraries(libmcdata Winmm.lib)
	target_link_libraries(libmcdata Shlwapi.lib)
	target_link_libraries(libmcdata ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite/sqlite3.lib)
else()
	target_link_libraries(libmcdata winmm.lib)
	target_link_libraries(libmcdata shlwapi.lib)
	target_link_libraries(libmcdata SQLite3)
	target_link_options(libmcdata PRIVATE -static-libgcc -static-libstdc++ --static )
endif (MSVC)

elseif(UNIX AND NOT APPLE)
	target_link_libraries(libmcdata SQLite3)
endif()

# This makes sure symbols are exported
target_compile_options(libmcdata PRIVATE "-D__LIBMCDATA_EXPORTS")
target_compile_options(libmcdata PRIVATE "-D__GITHASH=${GLOBALGITHASH}")

if(UNIX)
	target_link_libraries(libmcdata ${LIBUUID_PATH})
endif()


target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_AUTOGENERATED_DIR})
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCData)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/DataModel)
target_include_directories(libmcdata PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)

set_target_properties(libmcdata
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	
	OUTPUT_NAME "${GLOBALGITHASH}_core_libmcdata"
	
	VS_DEBUGGER_COMMAND "${PROJECT_BINARY_DIR}/Output/amc_server.exe"
	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ Configuration XML Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

file(GLOB CONFIGURATION_SRC_XML
	${CMAKE_CURRENT_PLUGINS_DIR}/*.xml
)

add_custom_target(build_configuration_xml ALL DEPENDS ${CONFIGURATION_SRC_XML})

set_property(TARGET build_configuration_xml APPEND PROPERTY SOURCES ${CONFIGURATION_SRC_XML})


add_custom_command(
	TARGET build_configuration_xml PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E echo "creating output directory")

add_custom_command(
	TARGET build_configuration_xml PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory			
			${CMAKE_CURRENT_BINARY_DIR}/Output)

add_custom_command(
	TARGET build_configuration_xml PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E echo "copying config.xml...")


add_custom_command(
	TARGET build_configuration_xml PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy
			${CMAKE_CURRENT_PLUGINS_DIR}/config.xml
			${PROJECT_BINARY_DIR}/Output/${GLOBALGITHASH}_config.xml)



#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ Copy Distribution Libraries Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

add_custom_target(copy_distribution_libraries ALL)

add_custom_command(
	TARGET copy_distribution_libraries POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/Output)

add_custom_command(
	TARGET copy_distribution_libraries POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy
			${CMAKE_CURRENT_SOURCE_DIR}/Artifacts/lib3mf/${LIB3MF_ARTIFACT}
			${PROJECT_BINARY_DIR}/Output/${GLOBALGITHASH}_core_lib3mf.${DLLEXTENSION})

			

add_custom_target(create_core_resources ALL)
add_custom_command(
	TARGET create_core_resources POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/Output)

add_custom_command(
	TARGET create_core_resources POST_BUILD
	COMMAND ${BUILDRESOURCES_EXECUTABLE}
			${CMAKE_CURRENT_PLUGINS_DIR}/Resources/
			${PROJECT_BINARY_DIR}/Output/${GLOBALGITHASH}_core.data)

add_dependencies(create_core_resources build_resources)

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ AMC Server Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB SERVER_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_console.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_io.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_configuration.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML/pugixml.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_httprange.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_guid.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)

add_executable(amc_server ${SERVER_SRC})

target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/)
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib)
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl)
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(amc_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)
target_compile_options(amc_server PRIVATE "-D__GITHASH=${GLOBALGITHASH}")
target_compile_options(amc_server PRIVATE "-DLIBUS_NO_SSL")

if(WIN32)

	target_link_libraries(amc_server shlwapi.lib)
	target_link_libraries(amc_server ws2_32.lib)
	target_link_libraries(amc_server userenv.lib)
	target_link_libraries(amc_server psapi.lib)
	target_link_libraries(amc_server bcrypt.lib)	
	target_link_libraries(amc_server iphlpapi.lib)

if(MSVC)
	target_link_libraries(amc_server ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/tls-24.lib)
	target_link_libraries(amc_server ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/crypto-49.lib)
	target_link_libraries(amc_server ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/ssl-52.lib)
endif()

else()

	find_package(Threads REQUIRED)
	if(THREADS_HAVE_PTHREAD_ARG)
	  target_compile_options(amc_server PUBLIC "-pthread")
	endif()
	if(CMAKE_THREAD_LIBS_INIT)
	  target_link_libraries(amc_server "${CMAKE_THREAD_LIBS_INIT}")
	endif()

	target_link_libraries(amc_server dl)
	target_link_libraries(amc_server ${LIBUUID_PATH})

endif(WIN32)

set_target_properties(amc_server
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	
	OUTPUT_NAME "amc_server"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)


#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ AMC Win32 Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]

if(WIN32)
if(MSVC)

file(GLOB SERVER_WIN32_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_win32.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_io.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_server_configuration.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Server/amc_win32.rc
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML/pugixml.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_httprange.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_guid.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)


add_executable(amc_win32 WIN32 ${SERVER_WIN32_SRC})

target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/)
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib)
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl)
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(amc_win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)
target_compile_options(amc_win32 PRIVATE "-D__GITHASH=${GLOBALGITHASH}")
target_compile_options(amc_win32 PRIVATE "-DLIBUS_NO_SSL")
target_compile_options(amc_win32 PRIVATE "-DUNICODE")
target_compile_options(amc_win32 PRIVATE "-D_UNICODE")

	target_link_libraries(amc_win32 shlwapi.lib)
	target_link_libraries(amc_win32 ws2_32.lib)
	target_link_libraries(amc_win32 userenv.lib)
	target_link_libraries(amc_win32 psapi.lib)
	target_link_libraries(amc_win32 bcrypt.lib)	
	target_link_libraries(amc_win32 iphlpapi.lib)
	target_link_libraries(amc_win32 Shcore.lib)

if(MSVC)
	target_link_libraries(amc_win32 ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/tls-24.lib)
	target_link_libraries(amc_win32 ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/crypto-49.lib)
	target_link_libraries(amc_win32 ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/ssl-52.lib)
endif()

set_target_properties(amc_win32
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	
	OUTPUT_NAME "amc_win32"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)


endif(MSVC)
endif(WIN32)


#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ AMC UnitTest Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


# Exercise UI configuration and event dispatch through the normal plugin ABI.
add_library(amc_unittest_ui_plugin SHARED
	Implementation/UnitTest/amc_unittest_uiplugin.cpp
	Framework/PluginCpp/libmcui.cpp
	Framework/PluginCpp/libmcui_base.cpp
	Framework/InterfacesDev/libmcui_interfaceexception.cpp
	Framework/InterfacesDev/libmcui_interfacewrapper.cpp
)
target_include_directories(amc_unittest_ui_plugin PRIVATE
	Framework/InterfacesDev Framework/PluginCpp ${CMAKE_CURRENT_HEADERS_DEV_DIR})
target_compile_definitions(amc_unittest_ui_plugin PRIVATE __LIBMCPLUGIN_EXPORTS __LIBMCUI_EXPORTS)
set_target_properties(amc_unittest_ui_plugin PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	# Each fixture reloads the plugin with a fresh LibMCEnv injection.
	target_compile_options(amc_unittest_ui_plugin PRIVATE -fno-gnu-unique)
endif()
set_property(SOURCE Implementation/UnitTest/amc_unittests_ui.cpp Implementation/UnitTest/amc_unittests_advancedui.cpp APPEND PROPERTY
	COMPILE_DEFINITIONS "AMC_TEST_UI_PLUGIN=\"$<TARGET_FILE:amc_unittest_ui_plugin>\"")

set(UNITTEST_RUNNER_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittest_framework.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittest_group.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittest_console.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittest_io.cpp
)

# The context loads both plugin interfaces through its regular library registry.
add_library(amc_unittest_context_plugin SHARED
	Implementation/UnitTest/amc_unittest_contextplugin.cpp
	Framework/PluginCpp/libmcplugin.cpp
	Framework/PluginCpp/libmcplugin_base.cpp
	Framework/InterfacesDev/libmcplugin_interfaceexception.cpp
	Framework/InterfacesDev/libmcplugin_interfacewrapper.cpp
	Examples/MinimalSystem/UI/mc_userinterface.cpp
	Framework/PluginCpp/libmcui.cpp
	Framework/PluginCpp/libmcui_base.cpp
	Framework/InterfacesDev/libmcui_interfaceexception.cpp
	Framework/InterfacesDev/libmcui_interfacewrapper.cpp
)
target_include_directories(amc_unittest_context_plugin PRIVATE
	Framework/InterfacesDev Framework/PluginCpp ${CMAKE_CURRENT_HEADERS_DEV_DIR})
target_compile_definitions(amc_unittest_context_plugin PRIVATE __LIBMCPLUGIN_EXPORTS __LIBMCUI_EXPORTS)
set_target_properties(amc_unittest_context_plugin PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	# Allow each context to unload the plugin and inject a fresh environment.
	target_compile_options(amc_unittest_context_plugin PRIVATE -fno-gnu-unique)
endif()
set_property(SOURCE Implementation/UnitTest/amc_unittests_context.cpp APPEND PROPERTY
	COMPILE_DEFINITIONS "AMC_TEST_CONTEXT_PLUGIN=\"$<TARGET_FILE:amc_unittest_context_plugin>\"")

file(GLOB UNITTEST_SRC
	${UNITTEST_RUNNER_SRC}
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_libmcdata.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_control.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_operations.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_operationsdk.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_pluginenvironment.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_userservice.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_ui.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_advancedui.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_geometry.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_toolpathsdk.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_manufacturing.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_configuration.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_recipes.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_fileio.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_imageprocessing.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_tableexport.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_loopback.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_communication.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_process.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_telemetrysdk.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_visualization.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_signallifecycle.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_parameterintegrity.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_boundaries.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_api.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_environment.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_images.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_journalreader.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/amc_unittests_context.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML/pugixml.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_chrono.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
  ${LIBMC_SRC_CORE} 
  ${LIBMC_SRC_COMMON}
  ${LIBMC_SRC_API}
  ${LIBMC_SRC_UI}
  ${LIBMC_SRC_LIBMC}
  ${LIBMC_SRC_LIBMCENV}
  ${LIBMC_SRC_DEP_ZIP}
  ${LIBMC_SRC_DEP_ZLIB}
  ${LIBMC_SRC_DEP_LZ4}
  ${LIBMC_SRC_DEP_PUGIXML}
  ${LIBMC_SRC_DEP_CROSSGUID}
  ${LIBMC_SRC_DEP_LODEPNG}
  ${LIBMCDATA_SRC}
)

add_executable(amc_process_fixture Implementation/UnitTest/amc_process_fixture.cpp)
set_source_files_properties(Implementation/UnitTest/amc_unittests_process.cpp PROPERTIES
	COMPILE_DEFINITIONS "AMC_PROCESS_FIXTURE=\"$<TARGET_FILE:amc_process_fixture>\"")
add_executable(amc_unittest ${UNITTEST_SRC})
add_dependencies(amc_unittest amc_process_fixture)
add_dependencies(amc_unittest copy_distribution_libraries create_core_resources amc_unittest_ui_plugin)
set(AMC_TEST_RECIPE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UnitTest/Resources")
set(AMC_TEST_RECIPE_PACKAGE "${PROJECT_BINARY_DIR}/test_recipes.data")
add_custom_command(OUTPUT "${AMC_TEST_RECIPE_PACKAGE}"
	COMMAND ${BUILDRESOURCES_EXECUTABLE} "${AMC_TEST_RECIPE_DIR}/" "${AMC_TEST_RECIPE_PACKAGE}"
	DEPENDS build_resources "${AMC_TEST_RECIPE_DIR}/route.xml"
		"${AMC_TEST_RECIPE_DIR}/laser.xml" "${AMC_TEST_RECIPE_DIR}/laser_schema.xsd"
	VERBATIM)
add_custom_target(amc_test_recipes DEPENDS "${AMC_TEST_RECIPE_PACKAGE}")
add_dependencies(amc_unittest amc_test_recipes)
set_source_files_properties(Implementation/UnitTest/amc_unittests_operationsdk.cpp
	Implementation/UnitTest/amc_unittests_configuration.cpp
	Implementation/UnitTest/amc_unittests_pluginenvironment.cpp PROPERTIES
	COMPILE_DEFINITIONS "AMC_TEST_RECIPE_PACKAGE=\"${AMC_TEST_RECIPE_PACKAGE}\"")

if (MSVC)
	# Large test groups can exceed the default section limit of an object file.
	target_compile_options(amc_unittest PRIVATE /bigobj)
endif()

target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_AUTOGENERATED_DIR})
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_HEADERS_DEV_DIR})
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/API)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Core)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/UI)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMC)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCEnv)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/LibMCData)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/DataModel)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PicoSHA2)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libzip)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/lz4)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(amc_unittest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)
target_compile_options(amc_unittest PRIVATE "-D__GITHASH=${GLOBALGITHASH}")
target_compile_options(amc_unittest PRIVATE "-D__LIBMCDATA_EXPORTS")
add_dependencies(amc_unittest amc_unittest_context_plugin)

if(WIN32)
	
	if (MSVC)
		target_link_libraries(amc_unittest Winmm.lib)
		target_link_libraries(amc_unittest Shlwapi.lib)
		target_link_libraries(amc_unittest ws2_32.lib)
		target_link_libraries(amc_unittest ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SQLite/sqlite3.lib)
	else()
		target_link_libraries(amc_unittest winmm.lib)
		target_link_libraries(amc_unittest shlwapi.lib)
		target_link_libraries(amc_unittest ws2_32.lib)
		target_link_libraries(amc_unittest SQLite3)
		target_link_options(amc_unittest PRIVATE -static-libgcc -static-libstdc++ --static )
	endif (MSVC)
else()

	find_package(Threads REQUIRED)
	if(THREADS_HAVE_PTHREAD_ARG)
	  target_compile_options(amc_unittest PUBLIC "-pthread")
	endif()
	if(CMAKE_THREAD_LIBS_INIT)
	  target_link_libraries(amc_unittest "${CMAKE_THREAD_LIBS_INIT}")
	endif()

	target_link_libraries(amc_unittest dl)

endif(WIN32)

if(UNIX)
	target_link_libraries(amc_unittest ${LIBUUID_PATH})
	if (NOT APPLE)
		target_link_libraries(amc_unittest SQLite3)
	endif()
endif()


# Exercise the real console with controlled failures, separate from the product suite.
add_executable(amc_unittest_runner_fixture EXCLUDE_FROM_ALL
	${UNITTEST_RUNNER_SRC}
	Implementation/UnitTest/runner_fixture.cpp
	Implementation/Common/common_utils.cpp
	Libraries/PugiXML/pugixml.cpp
	${LIBMC_SRC_DEP_CROSSGUID}
)
target_include_directories(amc_unittest_runner_fixture PRIVATE $<TARGET_PROPERTY:amc_unittest,INCLUDE_DIRECTORIES>)
target_compile_definitions(amc_unittest_runner_fixture PRIVATE __GITHASH=${GLOBALGITHASH})
target_link_libraries(amc_unittest_runner_fixture PRIVATE $<TARGET_PROPERTY:amc_unittest,LINK_LIBRARIES>)

add_executable(amc_runner_tests EXCLUDE_FROM_ALL
	Implementation/Test/amc_runner_tests.cpp
	Implementation/Test/Support/amc_test_process.cpp
	Libraries/PugiXML/pugixml.cpp
)
target_include_directories(amc_runner_tests PRIVATE Libraries/PugiXML Framework/PluginCpp)

set_target_properties(amc_unittest amc_unittest_runner_fixture amc_runner_tests
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	
	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)

#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ AMC Test Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB TEST_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/Support/amc_test_process.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/amc_test.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/amc_test_library.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/amc_test_console.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/amc_test_definition.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Test/amc_test_io.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML/pugixml.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib/*.c
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
)

add_executable(amc_test ${TEST_SRC})

target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_HEADERS_CORE_DIR})
target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/)
target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/zlib)
target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(amc_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)
target_compile_options(amc_test PRIVATE "-D__GITHASH=${GLOBALGITHASH}")

if(WIN32)
	target_link_libraries(amc_test shlwapi.lib)
	target_link_libraries(amc_test ws2_32.lib)
else()

	find_package(Threads REQUIRED)
	if(THREADS_HAVE_PTHREAD_ARG)
	  target_compile_options(amc_test PUBLIC "-pthread")
	endif()
	if(CMAKE_THREAD_LIBS_INIT)
	  target_link_libraries(amc_test "${CMAKE_THREAD_LIBS_INIT}")
	endif()

	target_link_libraries(amc_test dl)

endif(WIN32)

set_target_properties(amc_test
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/Output"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/Output"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/Output"
	
	OUTPUT_NAME "amc_test"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	
    
)

if(INCLUDE_SDK_TESTS OR INCLUDE_TESTS)
	set(SDK_TEST_DIR "${PROJECT_BINARY_DIR}/DevPackage/Framework/Testing")
	add_custom_target(stage_sdk_tests ALL
		COMMAND ${CMAKE_COMMAND} -E make_directory "${SDK_TEST_DIR}"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"$<TARGET_FILE:amc_test>"
			"$<TARGET_FILE:libmctest_signalloadtest>"
			"$<TARGET_FILE:libmctest_manufacturingtest>"
			"${PROJECT_BINARY_DIR}/Output/${GLOBALGITHASH}_core.data"
			"${CMAKE_CURRENT_SOURCE_DIR}/Tests/signalloadtest.xml"
			"${CMAKE_CURRENT_SOURCE_DIR}/Tests/SignalLoadTest/mctest_signalloadtest.cpp"
			"${CMAKE_CURRENT_SOURCE_DIR}/Tests/manufacturing.xml"
			"${CMAKE_CURRENT_SOURCE_DIR}/Tests/ManufacturingTest/mctest_manufacturingtest.cpp"
			"${CMAKE_CURRENT_SOURCE_DIR}/Tests/SignalLoadTest/README.md"
			"${SDK_TEST_DIR}"
		DEPENDS amc_test libmctest_signalloadtest libmctest_manufacturingtest create_core_resources
		VERBATIM
	)
endif()

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT amc_server)


#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ create_package Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB CREATE_PACKAGE_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/createPackageXML.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_guid.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)

add_executable(create_package_xml ${CREATE_PACKAGE_SRC} ${LIBMC_SRC_DEP_PUGIXML})

target_include_directories(create_package_xml PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(create_package_xml PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)

set_target_properties(create_package_xml
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "create_package_xml"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(create_package_xml shlwapi.lib)
	target_link_libraries(create_package_xml ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(create_package_xml ${LIBUUID_PATH})
endif()




#[[++

++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ create_deployment_zip Target
++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB CREATE_DEPLOYMENT_ZIP_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/createDeploymentZIP.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_zip.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriter.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriterentry.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
	${LIBMC_SRC_DEP_ZLIB}
)

add_executable(create_deployment_zip ${CREATE_DEPLOYMENT_ZIP_SRC} ${LIBMC_SRC_DEP_PUGIXML})

target_include_directories(create_deployment_zip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(create_deployment_zip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(create_deployment_zip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(create_deployment_zip
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "create_deployment_zip"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(create_deployment_zip shlwapi.lib)
	target_link_libraries(create_deployment_zip ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(create_deployment_zip ${LIBUUID_PATH})
endif()



#[[++

+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ create_dev_package Target
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB CREATE_DEV_PACKAGE_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/createDevPackage.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_zip.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriter.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriterentry.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
	${LIBMC_SRC_DEP_ZLIB}
)

add_executable(create_dev_package ${CREATE_DEV_PACKAGE_SRC})

target_include_directories(create_dev_package PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(create_dev_package PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(create_dev_package PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(create_dev_package
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "create_dev_package"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(create_dev_package shlwapi.lib)
	target_link_libraries(create_dev_package ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(create_dev_package ${LIBUUID_PATH})
endif()



#[[++

+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ build_resources Target
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB BUILD_RESOURCES_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/buildResources.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_zip.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriter.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriterentry.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
	${LIBMC_SRC_DEP_PUGIXML}
	${LIBMC_SRC_DEP_ZLIB}
)

add_executable(build_resources ${BUILD_RESOURCES_SRC})

target_include_directories(build_resources PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(build_resources PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(build_resources PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(build_resources PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(build_resources
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "${BUILDRESOURCES_OUTPUT_NAME}"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(build_resources shlwapi.lib)
	target_link_libraries(build_resources ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(build_resources ${LIBUUID_PATH})
endif()



#[[++

+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
+ create_client_dist Target
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB CREATE_CLIENT_DIST_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/createClientDist.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_zip.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriter.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriterentry.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
	${LIBMC_SRC_DEP_PUGIXML}
	${LIBMC_SRC_DEP_ZLIB}
)

add_executable(create_client_dist ${CREATE_CLIENT_DIST_SRC})
target_sources(create_client_dist PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp)

target_include_directories(create_client_dist PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(create_client_dist PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(create_client_dist PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(create_client_dist PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(create_client_dist
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "create_client_dist"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(create_client_dist shlwapi.lib)
	target_link_libraries(create_client_dist ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(create_client_dist ${LIBUUID_PATH})
endif()



#[[++ 

+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
+ create_client_source Target
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


file(GLOB CREATE_CLIENT_SOURCE_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/createClientSource.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_zip.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriter.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_portablezipwriterentry.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
	${LIBMC_SRC_DEP_ZLIB}
)

add_executable(create_client_source ${CREATE_CLIENT_SOURCE_SRC})
target_sources(create_client_source PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp)

target_include_directories(create_client_source PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(create_client_source PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(create_client_source PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(create_client_source
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "create_client_source"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


if(WIN32)
	target_link_libraries(create_client_source shlwapi.lib)
	target_link_libraries(create_client_source ws2_32.lib)
endif(WIN32)

if(UNIX)
	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(create_client_source ${LIBUUID_PATH})
endif()



#[[++ 

+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
++ packageManager Target
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

]]


if(UNIX AND NOT APPLE)
  # If you ever want to force static later, set this to TRUE before find_package.
  # set(OPENSSL_USE_STATIC_LIBS TRUE)
  find_package(OpenSSL REQUIRED)     # provides OpenSSL::SSL and OpenSSL::Crypto
endif()

file(GLOB PACKAGE_MANAGER_SRC
	${CMAKE_CURRENT_SOURCE_DIR}/BuildScripts/packageManager.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_utils.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_importstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common/common_exportstream_native.cpp 
	${CMAKE_CURRENT_SOURCE_DIR}/Libraries/crossguid/guid.cpp
)

add_executable(package_manager ${PACKAGE_MANAGER_SRC} ${LIBMC_SRC_DEP_PUGIXML})

target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Implementation/Common)
target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PugiXML)
target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries)
target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/PicoSHA2)
if(MSVC)
target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl)
endif()
target_include_directories(package_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/)

set_target_properties(package_manager
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_BINARY_DIR}/DevPackage/Framework"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/DevPackage/Framework"
	
	OUTPUT_NAME "package_manager"	

	VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/Output"	    
)


target_compile_options(package_manager PRIVATE "-D__GITHASH=${GLOBALGITHASH}")
target_compile_options(package_manager PRIVATE "-DUNICODE")
target_compile_options(package_manager PRIVATE "-D_UNICODE")


if(MSVC)
	target_link_libraries(package_manager shlwapi.lib)
	target_link_libraries(package_manager ws2_32.lib)
	target_link_libraries(package_manager bcrypt.lib)	

	target_link_libraries(package_manager ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/tls-24.lib)
	target_link_libraries(package_manager ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/crypto-49.lib)
	target_link_libraries(package_manager ${CMAKE_CURRENT_SOURCE_DIR}/Libraries/libressl/win64/ssl-52.lib)
endif()

if(UNIX AND NOT APPLE)

	find_package(Threads REQUIRED)

	if(NOT LIBUUID_PATH)
		message(FATAL_ERROR "libuuid not found")
	endif()
	target_link_libraries(package_manager ${LIBUUID_PATH} OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
endif()
