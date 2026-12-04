cmake_minimum_required(VERSION 3.25)

# The presets load vcpkg's toolchain from $env{VCPKG_ROOT}: without it CMake only says the toolchain file is missing.
if(NOT DEFINED ENV{VCPKG_ROOT} AND (NOT CMAKE_TOOLCHAIN_FILE OR NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}"))
	message(FATAL_ERROR "Set VCPKG_ROOT to your vcpkg folder (docs/BUILDING.md, Prerequisites)")
endif()

project(
	DovaStash
	VERSION 1.0.0
	DESCRIPTION "Auto-sorting loot storage for any Skyrim player home"
	LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

if("${PROJECT_SOURCE_DIR}" STREQUAL "${PROJECT_BINARY_DIR}")
	message(FATAL_ERROR "In-source builds are not allowed; use a preset (see CMakePresets.json).")
endif()

option(DOVASTASH_BUILD_PLUGIN "Build the SKSE plugin DLL (requires CommonLibSSE-NG)" ON)
option(DOVASTASH_BUILD_TESTS "Build the engine-independent unit tests" ON)
option(DOVASTASH_BUILD_EDITOR "Build Dova Stash Editor, the standalone template editor (docs/EDITOR.md)" OFF)

# The default of DOVASTASH_DEPLOY (src/plugin, editor). A linked git worktree, where .git is a file, builds without
# deploying: the MO2 mod folder holds the main checkout's build. -DDOVASTASH_DEPLOY=ON deploys from a worktree.
set(DOVASTASH_DEPLOY_DEFAULT ON)
if(EXISTS "${PROJECT_SOURCE_DIR}/.git" AND NOT IS_DIRECTORY "${PROJECT_SOURCE_DIR}/.git")
	set(DOVASTASH_DEPLOY_DEFAULT OFF)
endif()

# Engine-independent logic: no CommonLib, no game headers. Unit-testable.
add_subdirectory(src/core)

if(DOVASTASH_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()

# SKSE plugin: CommonLib adapters, events, input, UI.
if(DOVASTASH_BUILD_PLUGIN)
	add_subdirectory(src/plugin)
endif()

# Standalone template editor (Win32 + Dear ImGui), links dova_core. Preset `editor`.
if(DOVASTASH_BUILD_EDITOR)
	enable_testing()  # DovaStashEditorTests: `ctest --preset editor`
	add_subdirectory(editor)
endif()
