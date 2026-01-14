cmake_minimum_required(VERSION 3.14)

project(
  Ramulator
  VERSION 2.0
  LANGUAGES CXX
)

#### Prompt the build type ####
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "" FORCE)
endif()
message("Configuring ${CMAKE_PROJECT_NAME} ${CMAKE_PROJECT_Version}...")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DRAMULATOR_DEBUG")
# set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
###############################

set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE INTERNAL "")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS OFF)

#### External libraries ####
include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip updating the external dependencies after populating them for the first time")

message("Configuring yaml-cpp...")
option(YAML_CPP_BUILD_CONTRIB "Enable yaml-cpp contrib in library" OFF)
option(YAML_CPP_BUILD_TOOLS "Enable parse tools" OFF)
option(YAML_BUILD_SHARED_LIBS "Build yaml-cpp as a shared library" OFF)
FetchContent_Declare(
  yaml-cpp                             
  GIT_REPOSITORY https://gh-proxy.org/https://github.com/jbeder/yaml-cpp.git
  # GIT_TAG        0.8.0                     
  SOURCE_DIR     ${PROJECT_SOURCE_DIR}/ext/yaml-cpp
)
FetchContent_MakeAvailable(yaml-cpp)
include_directories(${yaml-cpp_SOURCE_DIR}/include)
message("Done configuring yaml-cpp.")

message("Configuring spdlog...")
FetchContent_Declare(
  spdlog                             
  GIT_REPOSITORY https://gh-proxy.org/https://github.com/gabime/spdlog.git     
  GIT_TAG        v1.17.0
  SOURCE_DIR     ${PROJECT_SOURCE_DIR}/ext/spdlog
)
FetchContent_MakeAvailable(spdlog)
include_directories(${spdlog_SOURCE_DIR}/include)
message("Done configuring spdlog.")

message("Configuring argparse...")
FetchContent_Declare(
    argparse
    GIT_REPOSITORY https://gh-proxy.org/https://github.com/p-ranav/argparse.git
    # GIT_TAG        v3.2
    SOURCE_DIR     ${PROJECT_SOURCE_DIR}/ext/argparse
)
FetchContent_MakeAvailable(argparse)
include_directories(${argparse_SOURCE_DIR}/include)
message("Done configuring argparse.")
##################################

include_directories(${PROJECT_SOURCE_DIR}/src)

add_library(ramulator SHARED)
set_target_properties(ramulator PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY  ${PROJECT_SOURCE_DIR}
)

message(${PROJECT_SOURCE_DIR}/src)

# target_include_directories(ramulator PUBLIC ${PROJECT_SOURCE_DIR}/src)

target_link_libraries(
  ramulator 
  PUBLIC yaml-cpp
  PUBLIC spdlog
)

add_executable(ramulator-exe)

add_subdirectory(src)

target_link_libraries(
  ramulator-exe 
  # PRIVATE -Wl,--whole-archive ramulator -Wl,--no-whole-archive 
  PRIVATE ramulator
  PRIVATE fmt
#  PRIVATE argparse
)

set_target_properties(
  ramulator-exe
  PROPERTIES 
  OUTPUT_NAME ramulator2
)



# --- 在 ramulator/CMakeLists.txt 定义 target 后添加 ---
include(GNUInstallDirs)

# 1. 确保外部依赖的包含路径是 PUBLIC 的，这样 ns-3 才能看到
target_include_directories(ramulator PUBLIC 
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ext/spdlog/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ext/yaml-cpp/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/ramulator>
)

# 2. 将 ramulator 显式加入 ns-3 的导出集
install(TARGETS ramulator
    EXPORT ns3ExportTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(TARGETS spdlog
    EXPORT ns3ExportTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(TARGETS yaml-cpp
    EXPORT ns3ExportTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# 3. 安装 ramulator 及其依赖的头文件，否则导出集会因找不到文件而报错
install(DIRECTORY src/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
install(DIRECTORY ext/spdlog/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
install(DIRECTORY ext/yaml-cpp/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")

# set(CMAKE_INSTALL_INCLUDEDIR "/usr/local/include")

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/base/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/base
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/frontend/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/frontend
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/memory_system/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/memory_system
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/memory_system/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/memory_system
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/dram/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/dram
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/dram/lambdas/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/dram/lambdas
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/dram_controller/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/dram_controller
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/translation/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/translation
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/test/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/test
#   FILES_MATCHING PATTERN "*.h"
# )

# install(
#   DIRECTORY ${CMAKE_SOURCE_DIR}/src/addr_mapper/
#   DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ramulator/src/addr_mapper
#   FILES_MATCHING PATTERN "*.h"
# )

# install(TARGETS ramulator
#         LIBRARY DESTINATION lib
#         ARCHIVE DESTINATION lib
# )
