cmake_minimum_required(VERSION 3.20)
project(IpAddressChanger VERSION 1.0.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "IP地址修改器仅支持 Windows。")
endif()

add_executable(IpAddressChanger WIN32
    src/main.cpp
    src/network.cpp
    src/network.h
    src/settings.cpp
    src/settings.h
    src/logger.cpp
    src/logger.h
    src/app_version.h
    src/resource.h
    src/app.rc
)

set_source_files_properties(src/app.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.ico")

target_compile_features(IpAddressChanger PRIVATE cxx_std_17)
target_compile_definitions(IpAddressChanger PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0601
    WINVER=0x0601
)

if(MSVC)
    target_compile_options(IpAddressChanger PRIVATE /W4 /permissive- /utf-8 /EHsc)
    set_property(TARGET IpAddressChanger PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_link_options(IpAddressChanger PRIVATE
        "/SUBSYSTEM:WINDOWS,6.01"
        "/MANIFESTUAC:level='asInvoker' uiAccess='false'")
endif()

target_link_libraries(IpAddressChanger PRIVATE
    comctl32
    iphlpapi
    ws2_32
    shell32
    shlwapi
    setupapi
)

set_target_properties(IpAddressChanger PROPERTIES
    OUTPUT_NAME "IpAddressChanger"
)

include(CTest)
if(BUILD_TESTING)
    add_executable(IpAddressChangerTests
        tests/core_tests.cpp
        src/network.cpp
        src/network.h
    )
    target_compile_features(IpAddressChangerTests PRIVATE cxx_std_17)
    target_compile_definitions(IpAddressChangerTests PRIVATE
        UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
        _WIN32_WINNT=0x0601 WINVER=0x0601)
    if(MSVC)
        target_compile_options(IpAddressChangerTests PRIVATE
            /W4 /permissive- /utf-8 /EHsc)
        set_property(TARGET IpAddressChangerTests PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_link_options(IpAddressChangerTests PRIVATE
            "/SUBSYSTEM:CONSOLE,6.01")
    endif()
    target_include_directories(IpAddressChangerTests PRIVATE src)
    target_link_libraries(IpAddressChangerTests PRIVATE
        iphlpapi ws2_32 shell32 setupapi)
    add_test(NAME CoreValidation COMMAND IpAddressChangerTests)
endif()
