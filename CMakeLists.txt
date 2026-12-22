cmake_minimum_required(VERSION 3.16)

# An in-source build would overwrite the Makefile.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "Build in a separate directory: run \"make\", or \"cmake -S . -B build/release\".")
endif()

project(TRPXX LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Allow callers to point to a specific macOS SDK if needed.
set(TRP_OSX_SYSROOT "" CACHE PATH "Optional macOS SDK root (leave empty to use system default)")
if(APPLE)
  if(TRP_OSX_SYSROOT)
    set(CMAKE_OSX_SYSROOT "${TRP_OSX_SYSROOT}" CACHE PATH "" FORCE)
  elseif(NOT CMAKE_OSX_SYSROOT)
    # Auto-detect SDK via xcrun (common on macOS with Xcode/CLT).
    execute_process(
      COMMAND xcrun --sdk macosx --show-sdk-path
      OUTPUT_VARIABLE _TRP_XCRUN_SDK
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET
    )
    if(_TRP_XCRUN_SDK AND EXISTS "${_TRP_XCRUN_SDK}")
      set(CMAKE_OSX_SYSROOT "${_TRP_XCRUN_SDK}" CACHE PATH "" FORCE)
    endif()
  endif()
endif()

# Read program name and version from repo files.
file(READ "${CMAKE_SOURCE_DIR}/PROGNAME" _PROGNAME_CONTENT)
string(REGEX MATCH "prog=([^\n\r]+)" _PROGNAME_MATCH "${_PROGNAME_CONTENT}")
set(TRP_PROGNAME "${CMAKE_MATCH_1}")
if(NOT TRP_PROGNAME)
  set(TRP_PROGNAME "trp++")
endif()

file(READ "${CMAKE_SOURCE_DIR}/VERSION" _VERSION_CONTENT)
string(REGEX MATCH "VERSION=([^\n\r]+)" _VERSION_MATCH "${_VERSION_CONTENT}")
set(TRP_VERSION "${CMAKE_MATCH_1}")
if(NOT TRP_VERSION)
  set(TRP_VERSION "v0.0.0")
endif()

# Default build type for single-config generators (e.g., make)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Build flags aligned with the legacy Makefile.inc
set(CMAKE_C_FLAGS_DEBUG "-g -O0" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0" CACHE STRING "" FORCE)

set(CMAKE_C_FLAGS_RELEASE "-O3 -fomit-frame-pointer -funroll-loops -ffast-math -mtune=generic" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -fomit-frame-pointer -funroll-loops -ffast-math -mtune=generic" CACHE STRING "" FORCE)

set(CMAKE_C_FLAGS_PROFILE "-pg -g -O3" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_PROFILE "-pg -g -O3" CACHE STRING "" FORCE)

# Dependencies for generated sources.
find_package(BISON REQUIRED)
find_package(FLEX REQUIRED)
find_program(GENGETOPT gengetopt REQUIRED)
# Only the header-only boost::object_pool is used, so old versions do: 1.75 is
# what Rocky/RHEL 9 packages.
# Prefer config packages if available; fall back to the module-based finder.
set(TRP_BOOST_MIN_VERSION 1.75)
find_package(Boost ${TRP_BOOST_MIN_VERSION} CONFIG QUIET)
if(NOT Boost_FOUND)
  find_package(Boost ${TRP_BOOST_MIN_VERSION} REQUIRED)
endif()

set(GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(PARSER_DIR "${GEN_DIR}/builder/trp")
set(GETOPT_DIR "${GEN_DIR}/getopt")
file(MAKE_DIRECTORY "${PARSER_DIR}")
file(MAKE_DIRECTORY "${GETOPT_DIR}")

BISON_TARGET(trp_parser
  "${CMAKE_SOURCE_DIR}/src/builder/trp/parse.y"
  "${PARSER_DIR}/parse.cc"
  DEFINES_FILE "${PARSER_DIR}/parse.h"
  COMPILE_FLAGS "-p trp_yy"
)

FLEX_TARGET(trp_scanner
  "${CMAKE_SOURCE_DIR}/src/builder/trp/scan.fl"
  "${PARSER_DIR}/scan.cc"
  COMPILE_FLAGS "-Ptrp_yy"
)

add_flex_bison_dependency(trp_scanner trp_parser)

# Select appropriate gengetopt input (repo uses flavor-suffixed files).
set(GGO_FILE "${CMAKE_SOURCE_DIR}/src/getopt/genoptions.ggo")
if(NOT EXISTS "${GGO_FILE}")
  if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(GGO_FILE "${CMAKE_SOURCE_DIR}/src/getopt/genoptions.ggo_debug")
  elseif(CMAKE_BUILD_TYPE STREQUAL "Profile")
    set(GGO_FILE "${CMAKE_SOURCE_DIR}/src/getopt/genoptions.ggo_profile")
  else()
    set(GGO_FILE "${CMAKE_SOURCE_DIR}/src/getopt/genoptions.ggo_release")
  endif()
endif()

add_custom_command(
  OUTPUT "${GETOPT_DIR}/genoptions.c" "${GETOPT_DIR}/genoptions.h"
  COMMAND "${GENGETOPT}" -i"${GGO_FILE}" -Fgenoptions --unamed-opts
  WORKING_DIRECTORY "${GETOPT_DIR}"
  DEPENDS "${GGO_FILE}"
  COMMENT "Generating gengetopt sources"
)

# Core sources (match legacy Makefile subdirs; avoid experimental/unused code)
file(GLOB TRP_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/src/*.cc"
  "${CMAKE_SOURCE_DIR}/src/*.c"
  "${CMAKE_SOURCE_DIR}/src/stl_tim/*.cc"
  "${CMAKE_SOURCE_DIR}/src/adaptor/*.cc"
  "${CMAKE_SOURCE_DIR}/src/builder/*.cc"
  "${CMAKE_SOURCE_DIR}/src/prover/*.cc"
  "${CMAKE_SOURCE_DIR}/src/getopt/*.cc"
  "${CMAKE_SOURCE_DIR}/src/misc/*.cc"
)

list(REMOVE_ITEM TRP_SOURCES
  "${CMAKE_SOURCE_DIR}/src/tools/realpath.c"
)

# Avoid compiling generated headers as sources.
set(TRP_BISON_SRCS ${BISON_trp_parser_OUTPUTS})
list(FILTER TRP_BISON_SRCS EXCLUDE REGEX "\\.h$")

# The LTL to SNF translator (a port of Clausifier/mine): a library for trp++
# and a program of its own, ltl2snf.
find_package(Threads REQUIRED)
file(GLOB TRP_LTL_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/ltl/*.cc")
add_library(trp_ltl STATIC ${TRP_LTL_SOURCES})
target_include_directories(trp_ltl PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_compile_options(trp_ltl PRIVATE -Wall)
target_link_libraries(trp_ltl PUBLIC Threads::Threads)

add_executable(ltl2snf "${CMAKE_SOURCE_DIR}/src/tools/ltl2snf.cc")
target_link_libraries(ltl2snf PRIVATE trp_ltl)
target_compile_options(ltl2snf PRIVATE -Wall)
set_target_properties(ltl2snf PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/bin/debug"
  RUNTIME_OUTPUT_DIRECTORY_PROFILE "${CMAKE_SOURCE_DIR}/bin/profile"
)

add_executable(trp
  ${TRP_SOURCES}
  ${TRP_BISON_SRCS}
  ${FLEX_trp_scanner_OUTPUTS}
  "${GETOPT_DIR}/genoptions.c"
)

# The parser and scanner sources include C++ code; compile them as C++.
set_source_files_properties(
  ${BISON_trp_parser_OUTPUTS}
  ${FLEX_trp_scanner_OUTPUTS}
  PROPERTIES LANGUAGE CXX
)

# Silence warnings from generated parser/scanner sources.
set_source_files_properties(
  ${BISON_trp_parser_OUTPUTS}
  ${FLEX_trp_scanner_OUTPUTS}
  PROPERTIES COMPILE_OPTIONS "-Wno-writable-strings;-Wno-unused-function"
)

# A program of its own for each build type: with a shared one, switching back
# to a build that is up to date would leave the other one in place.
set_target_properties(trp PROPERTIES
  OUTPUT_NAME "${TRP_PROGNAME}"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/bin/debug"
  RUNTIME_OUTPUT_DIRECTORY_PROFILE "${CMAKE_SOURCE_DIR}/bin/profile"
)

target_include_directories(trp PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${GEN_DIR}"
  "${GETOPT_DIR}"
)
# SYSTEM: do not report warnings in Boost's own headers.
target_include_directories(trp SYSTEM PRIVATE ${Boost_INCLUDE_DIRS})

if(APPLE)
  # Work around missing libc++ includes in some CLT setups if an SDK is defined.
  if(CMAKE_OSX_SYSROOT)
    set(_TRP_LIBCXX_DIR "${CMAKE_OSX_SYSROOT}/usr/include/c++/v1")
    if(EXISTS "${_TRP_LIBCXX_DIR}")
      target_include_directories(trp SYSTEM PRIVATE "${_TRP_LIBCXX_DIR}")
    endif()
  endif()
endif()

set(TRP_EXTRA_INCLUDE_DIR "" CACHE PATH "Extra include directory")
if(TRP_EXTRA_INCLUDE_DIR)
  target_include_directories(trp PRIVATE "${TRP_EXTRA_INCLUDE_DIR}")
endif()

# CaDiCaL 3 (recommended): needed for the lasso search, the induction and
# counting rules and --loop-search=frames. Set CMAKE_PREFIX_PATH to the folder it is installed
# in (or CADICAL_INCLUDE_DIR and CADICAL_LIBRARY to its two files), or
# TRP_WITH_CADICAL=OFF to build without it and without a warning.
option(TRP_WITH_CADICAL "Use CaDiCaL (lasso search, induction, counting, frames) if it is found" ON)
if(TRP_WITH_CADICAL)
  find_path(CADICAL_INCLUDE_DIR cadical.hpp)
  find_library(CADICAL_LIBRARY cadical)
  if(CADICAL_INCLUDE_DIR AND CADICAL_LIBRARY)
    # the headers of older versions lack these functions
    file(STRINGS "${CADICAL_INCLUDE_DIR}/cadical.hpp" _TRP_CADICAL_API
      REGEX "int declare_more_variables|int declare_one_more_variable|void constrain")
    list(LENGTH _TRP_CADICAL_API _TRP_CADICAL_API_COUNT)
    if(_TRP_CADICAL_API_COUNT LESS 3)
      set(_TRP_CADICAL_PROBLEM "${CADICAL_LIBRARY} is too old")
      set(_TRP_CADICAL_OK FALSE)
    else()
      set(_TRP_CADICAL_OK TRUE)
    endif()
  else()
    set(_TRP_CADICAL_PROBLEM "not found")
    set(_TRP_CADICAL_OK FALSE)
  endif()
  if(_TRP_CADICAL_OK)
    message(STATUS "CaDiCaL: ${CADICAL_LIBRARY}")
    target_include_directories(trp SYSTEM PRIVATE "${CADICAL_INCLUDE_DIR}")
    target_link_libraries(trp PRIVATE "${CADICAL_LIBRARY}")
    target_compile_definitions(trp PRIVATE TRP_HAVE_CADICAL)
  else()
    message(WARNING "CaDiCaL 3: ${_TRP_CADICAL_PROBLEM}. TRP++ is built without its "
      "SAT-based search and will be much slower on many formulas. See "
      "\"CaDiCaL\" in README.md, or set TRP_WITH_CADICAL=OFF.")
  endif()
else()
  message(STATUS "Building without CaDiCaL (TRP_WITH_CADICAL=OFF)")
endif()

target_link_libraries(trp PRIVATE trp_ltl)

# Common compile definitions and flags
target_compile_options(trp PRIVATE -Wall)

target_compile_definitions(trp PRIVATE
  VERSION="${TRP_VERSION}"
  $<$<CONFIG:Debug>:DEBUG>
)

# Build the legacy realpath helper as a standalone tool (optional)
add_executable(realpath_tool "${CMAKE_SOURCE_DIR}/src/tools/realpath.c")
set_target_properties(realpath_tool PROPERTIES OUTPUT_NAME realpath)

# Optionally strip Release builds
option(TRP_STRIP_RELEASE "Strip Release binaries" ON)
if(TRP_STRIP_RELEASE)
  find_program(STRIP_TOOL strip)
  if(STRIP_TOOL)
    add_custom_command(TARGET trp POST_BUILD
      COMMAND $<$<CONFIG:Release>:${STRIP_TOOL}> $<$<CONFIG:Release>:$<TARGET_FILE:trp>>
      COMMENT "Stripping Release binary"
    )
  endif()
endif()
