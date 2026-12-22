cmake_minimum_required(VERSION 3.20)
project(CPUSandbox)

set(CMAKE_CXX_STANDARD 26)

include(FetchContent)

FetchContent_Declare(
    nlohmann_json_single
    # Pinned release asset: the single-header amalgamation. The develop
    # branch URL used to point at the same file, but upstream split
    # json.hpp into many headers, so it no longer compiles standalone.
    # Two URLs for the same file (tried in order): the release CDN now and
    # then answers CI with a transient error; the raw URL is the fallback.
    URL "https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp"
        "https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp"
    URL_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
    DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_MakeAvailable(nlohmann_json_single)

# The single-header download lands as <src>/json.hpp, but the code includes
# <nlohmann/json.hpp>: mirror it into a nlohmann/ subdirectory so the
# include resolves without a system-installed nlohmann/json package.
file(COPY ${nlohmann_json_single_SOURCE_DIR}/json.hpp
     DESTINATION ${nlohmann_json_single_SOURCE_DIR}/nlohmann)

add_library(nlohmann_json INTERFACE)
# SYSTEM: warnings inside the third-party header (e.g. GCC 16 deprecating
# std::is_trivial, used by nlohmann/json 3.12.0) are not ours to fix.
target_include_directories(nlohmann_json SYSTEM INTERFACE ${nlohmann_json_single_SOURCE_DIR})

if(EMSCRIPTEN)
    # Browser build (emcmake cmake -S . -B build-web): Emscripten's SDL2
    # port and WebGL2 stand in for the system SDL2 and OpenGL.
    add_library(SDL2::SDL2 INTERFACE IMPORTED)
    set_target_properties(SDL2::SDL2 PROPERTIES
        INTERFACE_COMPILE_OPTIONS "-sUSE_SDL=2"
        INTERFACE_LINK_OPTIONS "-sUSE_SDL=2")
    set(OPENGL_LIBRARIES "")
    # The UI catches assembler / config errors (throw + catch). Without this
    # Emscripten aborts the whole page on the first thrown exception.
    add_compile_options(-fexceptions)
    add_link_options(-fexceptions)
else()
find_package(SDL2 REQUIRED)
find_package(OpenGL REQUIRED)
endif()

if(NOT TARGET SDL2::SDL2)
    add_library(SDL2::SDL2 INTERFACE IMPORTED)
    if(SDL2_LIBRARIES)
        set_target_properties(SDL2::SDL2 PROPERTIES
            INTERFACE_LINK_LIBRARIES "${SDL2_LIBRARIES}"
            INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIRS}"
        )
    else()
        set_target_properties(SDL2::SDL2 PROPERTIES
            INTERFACE_LINK_LIBRARIES "${SDL2_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIR}"
        )
    endif()
endif()

FetchContent_Declare(
    imgui_src
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.92.8-docking 
)
FetchContent_MakeAvailable(imgui_src)

set(IMGUI_DIR ${imgui_src_SOURCE_DIR})

file(GLOB IMGUI_SOURCES 
    ${IMGUI_DIR}/*.cpp 
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp 
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

add_library(imgui STATIC ${IMGUI_SOURCES})
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL2::SDL2 ${OPENGL_LIBRARIES})

add_library(cpu_core STATIC
    src/core/config.cpp
    src/core/registers/register_file.cpp
    src/core/alu/alu.cpp
    src/core/memory/memory.cpp
    src/core/cpu.cpp
    src/core/execution/decoder.cpp
    src/core/execution/executor.cpp
    src/core/assembly/assembler.cpp
    src/core/peripherals/declarative_peripheral.cpp
)
target_include_directories(cpu_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(cpu_core PUBLIC nlohmann_json)

add_executable(cpu_sim
    src/main.cpp
    src/ui/app_launcher.cpp
)
if(WIN32 AND TARGET SDL2::SDL2main)
    target_link_libraries(cpu_sim SDL2::SDL2main)
endif()
target_link_libraries(cpu_sim cpu_core imgui SDL2::SDL2 ${OPENGL_LIBRARIES} ${CMAKE_DL_LIBS})

add_executable(cpu_configurator
    src/configurator_main.cpp
    src/ui/app_launcher.cpp
)
if(WIN32 AND TARGET SDL2::SDL2main)
    target_link_libraries(cpu_configurator SDL2::SDL2main)
endif()
target_link_libraries(cpu_configurator cpu_core imgui SDL2::SDL2 ${OPENGL_LIBRARIES} ${CMAKE_DL_LIBS})

if(EMSCRIPTEN)
    # <app>.html + .js + .wasm + .data (the configs, mounted at /configs);
    # web/index.html links both apps.
    file(GLOB bundled_configs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/configs/*.json")
    foreach(app cpu_sim cpu_configurator)
        set_target_properties(${app} PROPERTIES SUFFIX ".html")
        target_link_options(${app} PRIVATE
            -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
            -sALLOW_MEMORY_GROWTH=1
            --preload-file ${CMAKE_CURRENT_SOURCE_DIR}/configs@/configs
            --shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
        set_property(TARGET ${app} APPEND PROPERTY LINK_DEPENDS
            ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html
            ${bundled_configs})
    endforeach()
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/web/index.html
                   ${CMAKE_CURRENT_BINARY_DIR}/index.html COPYONLY)
endif()

# Windows: GUI subsystem, so no terminal window appears (SDL2main supplies WinMain).
if(WIN32)
    set_target_properties(cpu_sim cpu_configurator PROPERTIES WIN32_EXECUTABLE ON)
endif()

add_executable(cpu_validate
    src/validation_runner.cpp
)
target_link_libraries(cpu_validate PRIVATE cpu_core)

enable_testing()

# Tests check with assert(); keep it active in Release builds too, otherwise
# NDEBUG turns every check into a no-op and the suite passes vacuously.
# Applies only to targets created below this line (the test executables).
add_compile_options(-UNDEBUG)

set(TEST_WORKING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests")

# 1. Config Parser Test
add_executable(test_config_parser
    tests/test_config_parser.cpp
)
target_link_libraries(test_config_parser PRIVATE cpu_core)
add_test(NAME test_config_parser COMMAND test_config_parser)
set_tests_properties(test_config_parser PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# Pixel formats and display peripheral validation
add_executable(test_pixel_format
    tests/test_pixel_format.cpp
)
target_link_libraries(test_pixel_format PRIVATE cpu_core)
add_test(NAME test_pixel_format COMMAND test_pixel_format)

# 2. ALU Operations Test
add_executable(test_alu_operations
    tests/test_alu_operations.cpp
)
target_link_libraries(test_alu_operations PRIVATE cpu_core)
add_test(NAME test_alu_operations COMMAND test_alu_operations)
set_tests_properties(test_alu_operations PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 3. Register File Test
add_executable(test_register_file
    tests/test_register_file.cpp
)
target_link_libraries(test_register_file PRIVATE cpu_core)
add_test(NAME test_register_file COMMAND test_register_file)

# 4. Memory Protection Test
add_executable(test_memory
    tests/test_memory.cpp
)
target_link_libraries(test_memory PRIVATE cpu_core)
add_test(NAME test_memory COMMAND test_memory)

# 5. Instruction Decoder Test
add_executable(test_decoder
    tests/test_decoder.cpp
)
target_link_libraries(test_decoder PRIVATE cpu_core)
add_test(NAME test_decoder COMMAND test_decoder)
set_tests_properties(test_decoder PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 6. Assembler Test
add_executable(test_assembler
    tests/test_assembler.cpp
)
target_link_libraries(test_assembler PRIVATE cpu_core)
add_test(NAME test_assembler COMMAND test_assembler)
set_tests_properties(test_assembler PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 7. CPU Integration Test
add_executable(test_cpu_integration
    tests/test_cpu_integration.cpp
)
target_link_libraries(test_cpu_integration PRIVATE cpu_core)
add_test(NAME test_cpu_integration COMMAND test_cpu_integration)
set_tests_properties(test_cpu_integration PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 8. Instruction Preview Test (configurator, no GUI needed)
add_executable(test_instruction_preview
    tests/test_instruction_preview.cpp
)
target_link_libraries(test_instruction_preview PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_instruction_preview COMMAND test_instruction_preview)
set_tests_properties(test_instruction_preview PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 9. Config Diagnostics Test
add_executable(test_config_diagnostics
    tests/test_config_diagnostics.cpp
)
target_link_libraries(test_config_diagnostics PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_config_diagnostics COMMAND test_config_diagnostics)
set_tests_properties(test_config_diagnostics PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# 10. Micro-op Editor Test (configurator, no GUI needed)
add_executable(test_microop_editor
    tests/test_microop_editor.cpp
)
target_link_libraries(test_microop_editor PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_microop_editor COMMAND test_microop_editor)
set_tests_properties(test_microop_editor PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_register_layout
    tests/test_register_layout.cpp
)
target_link_libraries(test_register_layout PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_register_layout COMMAND test_register_layout)
set_tests_properties(test_register_layout PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_hook_editor
    tests/test_hook_editor.cpp
)
target_link_libraries(test_hook_editor PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_hook_editor COMMAND test_hook_editor)
set_tests_properties(test_hook_editor PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_undo_history
    tests/test_undo_history.cpp
)
target_link_libraries(test_undo_history PRIVATE cpu_core)
add_test(NAME test_undo_history COMMAND test_undo_history)
set_tests_properties(test_undo_history PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_app_settings
    tests/test_app_settings.cpp
)
target_link_libraries(test_app_settings PRIVATE cpu_core)
add_test(NAME test_app_settings COMMAND test_app_settings)
set_tests_properties(test_app_settings PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_tour_progress
    tests/test_tour_progress.cpp
)
target_link_libraries(test_tour_progress PRIVATE cpu_core)
add_test(NAME test_tour_progress COMMAND test_tour_progress)

add_executable(test_app_launcher
    tests/test_app_launcher.cpp
    src/ui/app_launcher.cpp
)
target_link_libraries(test_app_launcher PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_app_launcher COMMAND test_app_launcher)

add_executable(test_i18n
    tests/test_i18n.cpp
)
target_link_libraries(test_i18n PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_i18n COMMAND test_i18n)

add_executable(test_display_peripherals
    tests/test_display_peripherals.cpp
)
target_link_libraries(test_display_peripherals PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_display_peripherals COMMAND test_display_peripherals)
set_tests_properties(test_display_peripherals PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_duplicate
    tests/test_duplicate.cpp
)
target_link_libraries(test_duplicate PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_duplicate COMMAND test_duplicate)
set_tests_properties(test_duplicate PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_example_items
    tests/test_example_items.cpp
)
target_link_libraries(test_example_items PRIVATE cpu_core)
add_test(NAME test_example_items COMMAND test_example_items)
set_tests_properties(test_example_items PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_tutorial
    tests/test_tutorial.cpp
)
target_link_libraries(test_tutorial PRIVATE cpu_core)
add_test(NAME test_tutorial COMMAND test_tutorial)
set_tests_properties(test_tutorial PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_test(NAME validation_tiny4
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/validation/configs/tiny4_b4.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/tiny4_add.asm
            --expect A=4)
add_test(NAME validation_8bit_von_neumann
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/8bit_arithmetic.asm
            --expect R0=4 --expect FLAGS=2)
add_test(NAME validation_8bit_harvard
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit_harvard.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/8bit_arithmetic.asm
            --expect R0=4 --expect FLAGS=2)
add_test(NAME validation_16bit_multiply
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/16bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/16bit_multiply.asm
            --expect R0=42)
add_test(NAME validation_call_branch_stack
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/call_branch.asm
            --expect R0=0 --expect R2=42 --expect SP=65535)
add_test(NAME validation_declarative_mmio
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/mmio_multiply.asm
            --expect R0=65)

# Trace comparison: the same program on Von Neumann and Harvard must give the
# same instruction-level trace; a different program must be reported.
set(TRACE_DIR ${CMAKE_CURRENT_BINARY_DIR}/trace-compare)
file(MAKE_DIRECTORY ${TRACE_DIR})
add_test(NAME trace_8bit_von_neumann
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/8bit_arithmetic.asm
            --result ${TRACE_DIR}/vn-result.json --trace ${TRACE_DIR}/vn.json)
add_test(NAME trace_8bit_harvard
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit_harvard.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/8bit_arithmetic.asm
            --result ${TRACE_DIR}/harvard-result.json --trace ${TRACE_DIR}/harvard.json)
add_test(NAME trace_8bit_call_branch
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${CMAKE_CURRENT_SOURCE_DIR}/validation/programs/call_branch.asm
            --result ${TRACE_DIR}/call-result.json --trace ${TRACE_DIR}/call.json)
set_tests_properties(trace_8bit_von_neumann trace_8bit_harvard trace_8bit_call_branch
    PROPERTIES FIXTURES_SETUP traces)
add_test(NAME compare_von_neumann_harvard
    COMMAND cpu_validate --compare ${TRACE_DIR}/vn.json ${TRACE_DIR}/harvard.json
            --instructions)
add_test(NAME compare_detects_different_program
    COMMAND cpu_validate --compare ${TRACE_DIR}/vn.json ${TRACE_DIR}/call.json
            --instructions)
set_tests_properties(compare_von_neumann_harvard compare_detects_different_program
    PROPERTIES FIXTURES_REQUIRED traces)
# Benchmarks (benchmarks/run_benchmarks.py builds the tables): every program
# must give its arithmetic result on every configuration it targets.
set(BENCH ${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/programs)
foreach(cfg 8bit 8bit_harvard 16bit)
    foreach(case mul_loop:R0=15 sum_n:R0=210 fib:R0=55)
        string(REPLACE ":" ";" parts ${case})
        list(GET parts 0 prog)
        list(GET parts 1 expect)
        add_test(NAME bench_${cfg}_${prog}
            COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/${cfg}.json
                    ${BENCH}/r/${prog}.asm --expect ${expect})
    endforeach()
endforeach()
add_test(NAME bench_16bit_mul_native
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/16bit.json
            ${BENCH}/r/mul_native.asm --expect R0=15)
add_test(NAME bench_mini8_mul_loop
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/mini8.json
            ${BENCH}/mini8/mul_loop.asm --expect A=15)
add_test(NAME bench_mini8_sum_n
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/mini8.json
            ${BENCH}/mini8/sum_n.asm --expect A=210)
# Strict latency L: each instruction takes fetch + decode + L + done cycles,
# HLT stops after 3; no pipeline, so taken branches add nothing.
# sum_n runs 63 instructions: 62 * (3 + 4) + 3 = 437.
add_test(NAME bench_strict_latency_formula
    COMMAND cpu_validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/8bit.json
            ${BENCH}/r/sum_n.asm --expect R0=210 --latency 4 --latency-mode strict)
set_tests_properties(bench_strict_latency_formula PROPERTIES
    PASS_REGULAR_EXPRESSION "\"cycles\": 437,")

# Match the report, not just a non-zero exit: a missing trace file must not pass.
set_tests_properties(compare_detects_different_program PROPERTIES
    PASS_REGULAR_EXPRESSION "\"match\": false")

# 8. Debug Features Test
add_executable(test_debug_features
    tests/test_debug_features.cpp
)
target_link_libraries(test_debug_features PRIVATE cpu_core)
add_test(NAME test_debug_features COMMAND test_debug_features)
set_tests_properties(test_debug_features PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(cpu_grade
    src/grader.cpp
)
target_link_libraries(cpu_grade PRIVATE cpu_core)

# Autograder example: fixed scores for the five sample submissions.
add_test(NAME grade_multiply_example
    COMMAND cpu_grade ${CMAKE_CURRENT_SOURCE_DIR}/examples/autograder/multiply/assignment.json
            ${CMAKE_CURRENT_SOURCE_DIR}/examples/autograder/multiply/submissions)
set_tests_properties(grade_multiply_example PROPERTIES PASS_REGULAR_EXPRESSION
    "alice: 6 / 6\n  bob: 4 / 6\n.*  carol: 0 / 6\n.*  dave: 0 / 6\n.*  erin: 0 / 6\n")

add_executable(test_learning tests/test_learning.cpp)
target_link_libraries(test_learning PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_learning COMMAND test_learning)
set_tests_properties(test_learning PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_history
    tests/test_history.cpp
)
target_link_libraries(test_history PRIVATE cpu_core)
add_test(NAME test_history COMMAND test_history)
set_tests_properties(test_history PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

add_executable(test_assignment_lock
    tests/test_assignment_lock.cpp
)
target_link_libraries(test_assignment_lock PRIVATE cpu_core)
add_test(NAME test_assignment_lock COMMAND test_assignment_lock)
set_tests_properties(test_assignment_lock PROPERTIES WORKING_DIRECTORY "${TEST_WORKING_DIR}")

# Assignment mode example: student CPUs checked against a locked template.
add_test(NAME grade_mul_instruction_example
    COMMAND cpu_grade ${CMAKE_CURRENT_SOURCE_DIR}/examples/autograder/mul_instruction/assignment.json
            ${CMAKE_CURRENT_SOURCE_DIR}/examples/autograder/mul_instruction/submissions)
set_tests_properties(grade_mul_instruction_example PROPERTIES PASS_REGULAR_EXPRESSION
    "cheater: 0 / 4\n    - 6 x 7: changed a locked part of the CPU: /alu/operations/0/latency\n.*  good: 4 / 4\n  wrong: 0 / 4\n")

# Configurator document recovery and the browser shell can be checked without
# starting either GUI. The JavaScript test is optional when Node is absent.
add_executable(test_configurator_recovery tests/test_configurator_recovery.cpp)
target_link_libraries(test_configurator_recovery PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_configurator_recovery COMMAND test_configurator_recovery)
add_executable(test_configurator_drafts tests/test_configurator_drafts.cpp)
target_link_libraries(test_configurator_drafts PRIVATE cpu_core imgui SDL2::SDL2)
add_test(NAME test_configurator_drafts COMMAND test_configurator_drafts)
find_program(CPU_SANDBOX_NODE NAMES node nodejs)
if(CPU_SANDBOX_NODE AND NOT EMSCRIPTEN)
    add_test(NAME test_web_shell
        COMMAND "${CPU_SANDBOX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_web_shell.cjs")
endif()
