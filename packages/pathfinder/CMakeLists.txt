message(STATUS "Cmake version: ${CMAKE_VERSION}")

# `import std` configuration (before project)
cmake_minimum_required(VERSION 4.0.0 FATAL_ERROR)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	if (CMAKE_VERSION VERSION_GREATER_EQUAL "4.4.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
	elseif (CMAKE_VERSION VERSION_GREATER_EQUAL "4.3.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
	else()
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "d0edc3af-4c50-42ea-a356-e2862fe7a444")
	endif()
endif()
set(CMAKE_CXX_EXTENSIONS OFF)
if(LINUX)
	# https://github.com/llvm/llvm-project/issues/121709
	add_compile_definitions(_FORTIFY_SOURCE=0)
	add_compile_options(-Wno-macro-redefined)
endif()
add_compile_options(
	$<$<CXX_COMPILER_ID:Clang>:-Wno-include-angled-in-module-purview>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-reserved-module-identifier>
)

# project & language settings
project(pathfinder LANGUAGES C CXX)
unset(CMAKE_CXX_SCAN_FOR_MODULES)
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	set(CMAKE_CXX_MODULE_STD ON)
endif()
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# if(NOT CMAKE_BUILD_TYPE STREQUAL Debug)
# 	set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
# endif()

# important compilation settings
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(APPLE)
	set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
	set(CMAKE_SHARED_LINKER_FLAGS "-dynamiclib -undefined dynamic_lookup")
elseif(WIN32)
	add_compile_definitions(NOMINMAX NOMSG WIN32_LEAN_AND_MEAN)
endif()

# optimization settings
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

# linker settings
set(CMAKE_LINKER_TYPE LLD)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
add_compile_options(-fdata-sections -ffunction-sections)
add_link_options(-Wl,--icf=all)
if(LINUX)
	# Not supported in ld64 [darwin], or lld-link [windows]
	add_link_options(-Wl,--gc-sections)
	# TODO: auto_js `std::format` dep
	add_link_options(-static-libstdc++)
endif()

# performance-guided optimizations
if(DEFINED PGO_OUT)
	add_compile_options(-fprofile-generate=${PGO_OUT})
	add_link_options(-fprofile-generate=${PGO_OUT})
elseif(DEFINED PGO_IN)
	add_compile_options(-fprofile-use=${PGO_IN})
	add_link_options(-fprofile-use=${PGO_IN})
endif()

# clang & gcc diagnostic flags
if(CMAKE_CXX_COMPILER_ID STREQUAL Clang OR CMAKE_CXX_COMPILER_ID STREQUAL GNU)
	add_compile_options(-fdiagnostics-color -Wall -Wextra -Wpedantic)
endif()

# get nodejs host triplet [darwin-x64, linux-arm64-gnu, win32-x64]
include(TripletUtil)
if(NOT DEFINED TRIPLET)
	triplet_util(TRIPLET %p)
	set(TRIPLET "${TRIPLET}" CACHE STRING "")
endif()
set(pathfinder "pf.${TRIPLET}")
set(node_modules "${CMAKE_SOURCE_DIR}/module/node_modules/@xxscreeps/pathfinder-${TRIPLET}")

# nodejs, @isolated-vm/experimental & legacy isolated-vm module, three-way module
add_library(${pathfinder} SHARED)
add_custom_target(pf)
add_dependencies(pf ${pathfinder})
set_target_properties(${pathfinder} PROPERTIES PREFIX "" SUFFIX ".node" SKIP_BUILD_RPATH TRUE)

include(FindNpmPackage)
set(NAPI_VERSION 10)
set(EXPORT_IS_EXPORT OFF)
find_package_from_npm(@auto_js/napi PROPAGATE napi_js)
find_package_from_npm(@auto_js/v8 PROPAGATE auto_js v8_js)
find_package_from_npm(@isolated-vm/experimental PROPAGATE isolated_vm)
target_link_libraries(${pathfinder} PRIVATE ${auto_js} ${napi_js} ${v8_js} ${isolated_vm} nodejs utility_js)

# sources
target_sources(${pathfinder}
	PUBLIC FILE_SET CXX_MODULES FILES
		src/astar.cc
		src/heap.cc
		src/heuristic.cc
		src/jps.cc
		src/open-closed.cc
		src/pf.cc
		src/pf.h.cc
		src/position.cc
		src/room.cc
		src/utility.cc
	PRIVATE
		src/main.cc
)

# copy to destination
add_custom_command(TARGET ${pathfinder} PRE_BUILD COMMAND ${CMAKE_COMMAND} -E make_directory "${node_modules}")
add_custom_command(
	TARGET ${pathfinder} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy
	"$<TARGET_FILE:${pathfinder}>" "${node_modules}/")
