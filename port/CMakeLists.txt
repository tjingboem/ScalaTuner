cmake_minimum_required(VERSION 3.15)
project(ScalaTuner VERSION 0.2.0 LANGUAGES CXX C)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
endif()

# DPF: a checkout in "dpf/" (a git submodule), else the one of SpectralTransfer on tjingboem's machine.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dpf/CMakeLists.txt")
    set(DPF_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/dpf")
else()
    set(DPF_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/../../SpectralTransfer/dpf")
endif()
set(DPF_PATH "${DPF_DEFAULT}" CACHE PATH "Path to DPF")
if(NOT EXISTS "${DPF_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "DPF not found at '${DPF_PATH}'. Run: git submodule update --init --recursive")
endif()
# [PROJECT-SCALES] 23 Dec 2026: DPF's CLAP wrapper gets a small patch (dpf-patch/, the same hook as ReaSamp's): every state
# value passes a filter that knows the CLAP host, so ScalaTuner can ask REAPER for the project folder and keep the chosen
# scale in <project>/Scales. DPF itself stays untouched: a copy in the build folder is patched.
set(DPF_PATCHED "${CMAKE_BINARY_DIR}/dpf-patched")
if(NOT EXISTS "${DPF_PATCHED}/.scalatuner-patched")
    file(REMOVE_RECURSE "${DPF_PATCHED}")
    file(COPY "${DPF_PATH}/" DESTINATION "${DPF_PATCHED}" PATTERN ".git" EXCLUDE)
    set(CLAP_CPP "${DPF_PATCHED}/distrho/src/DistrhoPluginCLAP.cpp")
    file(READ "${CLAP_CPP}" CLAP_TEXT)
    foreach(n 1 2 3 4)
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/dpf-patch/anchor${n}.txt" ANCHOR)
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/dpf-patch/replace${n}.txt" REPLACEMENT)
        string(FIND "${CLAP_TEXT}" "${ANCHOR}" POS)
        if(POS EQUAL -1)
            message(FATAL_ERROR "dpf-patch/anchor${n}.txt not found in the DPF at '${DPF_PATH}'")
        endif()
        string(REPLACE "${ANCHOR}" "${REPLACEMENT}" CLAP_TEXT "${CLAP_TEXT}")
    endforeach()
    file(WRITE "${CLAP_CPP}" "${CLAP_TEXT}")
    file(WRITE "${DPF_PATCHED}/.scalatuner-patched" "")
endif()
add_subdirectory(${DPF_PATCHED} dpf)

# FFTW (single precision) for the pitch core. Linux: the system package. Windows and macOS have none that
# is easy to use in CI, so FFTW is built from its source release together with the plug-in.
find_package(PkgConfig QUIET)
set(FFTW_FOUND_SYSTEM FALSE)
if(PkgConfig_FOUND AND NOT WIN32 AND NOT APPLE)
    pkg_check_modules(FFTW3F fftw3f)
    if(FFTW3F_FOUND)
        set(FFTW_FOUND_SYSTEM TRUE)
    endif()
endif()
if(FFTW_FOUND_SYSTEM)
    set(FFTW_LIBS ${FFTW3F_LIBRARIES})
    set(FFTW_INCLUDES ${FFTW3F_INCLUDE_DIRS})
else()
    include(FetchContent)
    set(ENABLE_FLOAT ON CACHE BOOL "" FORCE)
    set(ENABLE_THREADS OFF CACHE BOOL "" FORCE)
    set(ENABLE_OPENMP OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(DISABLE_FORTRAN ON CACHE BOOL "" FORCE)
    if(APPLE)   # one build for arm64 and x86_64: no x86 SIMD code
        foreach(opt ENABLE_SSE ENABLE_SSE2 ENABLE_AVX ENABLE_AVX2)
            set(${opt} OFF CACHE BOOL "" FORCE)
        endforeach()
    endif()
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)   # FFTW 3.3.10's CMakeLists asks for an old minimum that CMake 4 refuses ("Compatibility with CMake < 3.5 has been removed")
    FetchContent_Declare(fftw
        URL https://www.fftw.org/fftw-3.3.10.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(fftw)
    set(FFTW_LIBS fftw3f)
    set(FFTW_INCLUDES ${fftw_SOURCE_DIR}/api)
endif()
set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

find_package(Threads REQUIRED)

dpf_add_plugin(ScalaTuner
    TARGETS clap
    FILES_DSP src/ScalaTunerPlugin.cpp
              ${CORE}/retuner.cc ${CORE}/resampler.cc ${CORE}/resampler-table.cc
    FILES_UI  src/ScalaTunerUI.cpp
)
target_include_directories(ScalaTuner PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CORE} ${FFTW_INCLUDES})
target_link_libraries(ScalaTuner PUBLIC ${FFTW_LIBS} Threads::Threads)
