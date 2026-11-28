cmake_minimum_required(VERSION 3.15)
project(ScalaTunerDPF VERSION 0.2.0 LANGUAGES CXX C)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# DPF: a checkout next to this file ("dpf/"), else the one of SpectralTransfer on this machine.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dpf/CMakeLists.txt")
    set(DPF_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/dpf")
else()
    set(DPF_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/../../SpectralTransfer/dpf")
endif()
set(DPF_PATH "${DPF_DEFAULT}" CACHE PATH "Path to DPF")
if(NOT EXISTS "${DPF_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "DPF not found at '${DPF_PATH}'")
endif()
add_subdirectory(${DPF_PATH} dpf)

# The pitch core of the older ScalaTuner (zita-at1), used unchanged.
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFTW3F REQUIRED fftw3f)
set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

dpf_add_plugin(ScalaTunerDPF
    TARGETS clap
    FILES_DSP src/ScalaTunerPlugin.cpp
              ${CORE}/retuner.cc ${CORE}/resampler.cc ${CORE}/resampler-table.cc
    FILES_UI  src/ScalaTunerUI.cpp
)
target_include_directories(ScalaTunerDPF PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CORE} ${FFTW3F_INCLUDE_DIRS})
target_link_libraries(ScalaTunerDPF PUBLIC ${FFTW3F_LIBRARIES} pthread)
