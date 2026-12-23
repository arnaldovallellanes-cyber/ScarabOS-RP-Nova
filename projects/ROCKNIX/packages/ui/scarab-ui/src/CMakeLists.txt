cmake_minimum_required(VERSION 3.16)
project(scarab-ui VERSION 2.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SCARAB_STATIC_STDLIB "Statically link libstdc++/libgcc for cross-distro compatibility" OFF)

# Allow passing explicit SDL2 include/lib paths when cross-compiling against a ROCKNIX SquashFS sysroot
set(SCARAB_SDL2_INCLUDE_DIR "" CACHE PATH "Override SDL2 include directory")
set(SCARAB_SDL2_LIBRARY "" CACHE FILEPATH "Override libSDL2 shared library path")

add_executable(scarab-ui
    src/main.cpp
    src/systems_catalog.cpp
    src/scanner.cpp
    src/hw_control.cpp
    src/launcher.cpp
    src/renderer.cpp
)

target_include_directories(scarab-ui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

if(SCARAB_SDL2_INCLUDE_DIR AND SCARAB_SDL2_LIBRARY)
    target_include_directories(scarab-ui PRIVATE ${SCARAB_SDL2_INCLUDE_DIR})
    target_link_libraries(scarab-ui PRIVATE ${SCARAB_SDL2_LIBRARY} m pthread dl)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
    target_include_directories(scarab-ui PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(scarab-ui PRIVATE ${SDL2_LIBRARIES} m pthread dl)
endif()

target_compile_options(scarab-ui PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)

if(SCARAB_STATIC_STDLIB)
    target_link_options(scarab-ui PRIVATE -static-libstdc++ -static-libgcc)
endif()

install(TARGETS scarab-ui RUNTIME DESTINATION bin)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/scarab-logo.png")
    install(FILES assets/scarab-logo.png assets/scarab-splash.png DESTINATION share/scarab)
endif()
