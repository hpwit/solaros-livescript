# livescript.app.elf, as SolarOS builds its Lua module:
#   cmake -S . -B build -DSOLAROS_FIRMWARE_PROJECT_DIR=/path/to/solar_os
#   cmake --build build --target elf
cmake_minimum_required(VERSION 3.16)
project(solaros_livescript NONE)
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
find_program(LIVESCRIPT_CC NAMES xtensa-esp32s3-elf-gcc)
if(NOT LIVESCRIPT_CC)
    message(FATAL_ERROR "xtensa-esp32s3-elf-gcc is required to build livescript")
endif()
if(NOT SOLAROS_FIRMWARE_PROJECT_DIR)
    message(FATAL_ERROR "set SOLAROS_FIRMWARE_PROJECT_DIR to a SolarOS checkout")
endif()
file(GLOB LIVESCRIPT_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/adapter/*" "${CMAKE_CURRENT_SOURCE_DIR}/adapter/idf/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/adapter/idf/*/*" "${CMAKE_CURRENT_SOURCE_DIR}/compiler/src/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/patches/compiler/*.patch"
    "${CMAKE_CURRENT_SOURCE_DIR}/module.toml" "${SOLAROS_FIRMWARE_PROJECT_DIR}/include/solar_os*.h")
add_custom_command(OUTPUT livescript.app.elf
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/build.py"
        --firmware "${SOLAROS_FIRMWARE_PROJECT_DIR}" --cc "${LIVESCRIPT_CC}" --output "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS ${LIVESCRIPT_INPUTS} "${CMAKE_CURRENT_SOURCE_DIR}/build.py"
        "${SOLAROS_FIRMWARE_PROJECT_DIR}/modules/espdl/layout.ld"
        "${SOLAROS_FIRMWARE_PROJECT_DIR}/modules/espdl/verify.py"
        "${SOLAROS_FIRMWARE_PROJECT_DIR}/scripts/native_component_check.c"
        "${SOLAROS_FIRMWARE_PROJECT_DIR}/src/services/solar_os_native_elf.c"
    VERBATIM)
add_custom_target(elf ALL DEPENDS livescript.app.elf)
