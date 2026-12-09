cmake_minimum_required(VERSION 3.25)

project(FAULTMINE VERSION 1.0.0 LANGUAGES CXX)

option(FAULTMINE_CORE_ONLY "Build portable CPU qualification tools; no Windows UI or WIC" OFF)

if(NOT WIN32 AND NOT FAULTMINE_CORE_ONLY)
    message(FATAL_ERROR "FAULTMINE supports Windows x64 only.")
endif()

if(NOT MSVC AND NOT FAULTMINE_CORE_ONLY)
    message(FATAL_ERROR "FAULTMINE requires MSVC.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "FAULTMINE requires a 64-bit build.")
endif()

if(WIN32 AND NOT FAULTMINE_CORE_ONLY)
    enable_language(RC)
endif()

# Portable v1 builds statically link the MSVC runtime. The package therefore
# depends only on supported Windows system components used by the project.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(CTest)

set(FAULTMINE_VERSION_RESOURCE src/platform/win32/version.rc)

function(faultmine_project_defaults target_name)
    target_compile_features(${target_name} PUBLIC cxx_std_20)
    set_target_properties(${target_name} PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_definitions(${target_name} PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )

    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4 /WX /permissive- /Zc:preprocessor /Zc:__cplusplus /EHsc /utf-8)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

add_library(faultmine_core STATIC
    src/core/batch.cpp
    src/core/colour.cpp
    src/core/colour_operators.cpp
    src/core/core.cpp
    src/core/crossover.cpp
    src/core/determinism.cpp
    src/core/fault_catalogue.cpp
    src/core/genome.cpp
    src/core/genome_registry_access.cpp
    src/core/image.cpp
    src/core/json.cpp
    src/core/json.hpp
    src/core/laboratory.cpp
    src/core/logical_address.cpp
    src/core/memory_addressing_operators.cpp
    src/core/mutation.cpp
    src/core/pipeline.cpp
    src/core/proxy.cpp
    src/core/renaissance_structural.cpp
    src/core/renaissance_temporal.cpp
    src/core/renaissance_wave2_structural.cpp
    src/core/renaissance.cpp
    src/core/research_recipes.cpp
    src/core/exploration.cpp
    src/core/exploration_campaign.cpp
    src/core/representation_bit_operators.cpp
    src/core/source_lab.cpp
    src/core/score.cpp
    src/core/score_trajectory.cpp
    src/core/sha256.cpp
    src/core/starter_operators.cpp
    src/core/temporal.cpp
    src/core/temporal_analysis.cpp
    src/core/temporal_corruption_curation.cpp
    src/core/temporal_corruption_recipes.cpp
    src/core/temporal_corruption_sources.cpp
    src/core/temporal_corruption_structural.cpp
    src/core/temporal_corruption_temporal.cpp
    src/core/temporal_timeline.cpp
)

target_include_directories(faultmine_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

faultmine_project_defaults(faultmine_core)

add_library(faultmine_session STATIC
    src/app/editor.cpp
    src/app/lineage.cpp
    src/app/project_fm013.cpp
    src/app/session_fm013.cpp
    src/app/session_exploration.cpp
    src/app/score_authoring.cpp
    src/app/specimen_tray.cpp
    src/app/specimen_tray_lineage.cpp
)

target_include_directories(faultmine_session
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(faultmine_session
    PUBLIC
        faultmine_core
)

faultmine_project_defaults(faultmine_session)

add_library(faultmine_research_io STATIC src/io/research_io.cpp src/io/score_review.cpp src/io/source_provenance.cpp)
target_link_libraries(faultmine_research_io PUBLIC faultmine_core)
target_include_directories(faultmine_research_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
faultmine_project_defaults(faultmine_research_io)


if(BUILD_TESTING)
    foreach(suite IN ITEMS temporal_analysis temporal_corruption_structural temporal_corruption_temporal temporal_corruption_curation)
        add_executable(faultmine_${suite}_tests tests/${suite}_tests.cpp)
        target_link_libraries(faultmine_${suite}_tests PRIVATE faultmine_core faultmine_session)
        faultmine_project_defaults(faultmine_${suite}_tests)
        add_test(NAME ${suite}_contracts COMMAND faultmine_${suite}_tests)
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(faultmine_renaissance_integration_tests tests/renaissance_integration_tests.cpp)
    target_link_libraries(faultmine_renaissance_integration_tests PRIVATE faultmine_core faultmine_session)
    faultmine_project_defaults(faultmine_renaissance_integration_tests)
    add_test(NAME renaissance_integration_contracts COMMAND faultmine_renaissance_integration_tests)
endif()

if(BUILD_TESTING)
    foreach(suite IN ITEMS structural temporal exploration end_to_end campaign wave2_structural wave2_macro)
        add_executable(faultmine_renaissance_${suite}_tests tests/renaissance_${suite}_tests.cpp)
        target_link_libraries(faultmine_renaissance_${suite}_tests PRIVATE faultmine_core faultmine_session)
        faultmine_project_defaults(faultmine_renaissance_${suite}_tests)
        add_test(NAME renaissance_${suite}_contracts COMMAND faultmine_renaissance_${suite}_tests)
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(faultmine_score_tests tests/score_tests.cpp)
    target_link_libraries(faultmine_score_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_score_tests)
    add_test(NAME authored_score_contracts COMMAND faultmine_score_tests)
    add_executable(faultmine_research_io_tests tests/research_io_tests.cpp)
    target_include_directories(faultmine_research_io_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(faultmine_research_io_tests PRIVATE faultmine_research_io)
    faultmine_project_defaults(faultmine_research_io_tests)
    add_test(NAME research_bundle_contracts COMMAND faultmine_research_io_tests)
    add_executable(faultmine_source_provenance_tests tests/source_provenance_tests.cpp)
    target_link_libraries(faultmine_source_provenance_tests PRIVATE faultmine_research_io)
    faultmine_project_defaults(faultmine_source_provenance_tests)
    add_test(NAME generated_source_provenance_contracts COMMAND faultmine_source_provenance_tests)
    add_executable(faultmine_score_authoring_tests tests/score_authoring_tests.cpp)
    target_link_libraries(faultmine_score_authoring_tests PRIVATE faultmine_session)
    faultmine_project_defaults(faultmine_score_authoring_tests)
    add_test(NAME score_authoring_contracts COMMAND faultmine_score_authoring_tests)
    add_executable(faultmine_score_trajectory_tests tests/score_trajectory_tests.cpp)
    target_link_libraries(faultmine_score_trajectory_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_score_trajectory_tests)
    add_test(NAME score_trajectory_contracts COMMAND faultmine_score_trajectory_tests)
    add_executable(faultmine_score_review_tests tests/score_review_tests.cpp)
    target_link_libraries(faultmine_score_review_tests PRIVATE faultmine_research_io)
    faultmine_project_defaults(faultmine_score_review_tests)
    add_test(NAME score_review_contracts COMMAND faultmine_score_review_tests)
    add_executable(faultmine_sha256_segments_tests tests/sha256_segments_tests.cpp)
    target_link_libraries(faultmine_sha256_segments_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_sha256_segments_tests)
    add_test(NAME segmented_source_identity_contracts COMMAND faultmine_sha256_segments_tests)
endif()

add_executable(faultmine_foundry src/tools/foundry_cli.cpp)
set_target_properties(faultmine_foundry PROPERTIES OUTPUT_NAME "FAULTMINE-foundry")
target_include_directories(faultmine_foundry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(faultmine_foundry PRIVATE faultmine_core faultmine_session faultmine_research_io)
faultmine_project_defaults(faultmine_foundry)

add_executable(faultmine_score src/tools/score_cli.cpp)
set_target_properties(faultmine_score PROPERTIES OUTPUT_NAME "FAULTMINE-score")
target_include_directories(faultmine_score PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(faultmine_score PRIVATE faultmine_research_io)
faultmine_project_defaults(faultmine_score)

add_executable(faultmine_temporal src/tools/temporal_cli.cpp)
set_target_properties(faultmine_temporal PROPERTIES OUTPUT_NAME "FAULTMINE-temporal")
target_include_directories(faultmine_temporal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(faultmine_temporal PRIVATE faultmine_research_io faultmine_session)
faultmine_project_defaults(faultmine_temporal)

add_executable(faultmine_temporal_exhibition src/tools/temporal_exhibition_cli.cpp)
set_target_properties(faultmine_temporal_exhibition PROPERTIES OUTPUT_NAME "FAULTMINE-temporal-exhibition")
target_include_directories(faultmine_temporal_exhibition PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(faultmine_temporal_exhibition PRIVATE faultmine_research_io faultmine_session)
faultmine_project_defaults(faultmine_temporal_exhibition)

add_executable(faultmine_explore src/tools/explore_cli.cpp)
set_target_properties(faultmine_explore PROPERTIES OUTPUT_NAME "FAULTMINE-explore")
target_include_directories(faultmine_explore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(faultmine_explore PRIVATE faultmine_research_io faultmine_session)
faultmine_project_defaults(faultmine_explore)

# The supported application remains Windows/MSVC. This explicit target executes
# the identical CPU core and model tests in cloud Linux without replacing WIC.
if(FAULTMINE_CORE_ONLY)
    if(BUILD_TESTING)
        foreach(suite IN ITEMS core_smoke session_model memory_addressing representation_bit colour editor_project mutation lineage_crossover temporal batch)
            if(suite STREQUAL "core_smoke")
                set(suite_source tests/core_smoke.cpp)
            else()
                set(suite_source tests/${suite}_tests.cpp)
            endif()
            add_executable(faultmine_${suite}_portable ${suite_source})
            target_link_libraries(faultmine_${suite}_portable PRIVATE faultmine_core faultmine_session)
            faultmine_project_defaults(faultmine_${suite}_portable)
            add_test(NAME portable_${suite} COMMAND faultmine_${suite}_portable)
        endforeach()
    endif()
    return()
endif()

add_library(faultmine_wic STATIC
    src/io/wic_io.cpp
)

target_include_directories(faultmine_wic
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(faultmine_wic
    PUBLIC
        faultmine_core
    PRIVATE
        faultmine_research_io
        ole32
        windowscodecs
)

faultmine_project_defaults(faultmine_wic)

target_compile_definitions(faultmine_score PRIVATE FAULTMINE_NATIVE_WIC=1)
target_link_libraries(faultmine_score PRIVATE faultmine_wic)
target_compile_definitions(faultmine_explore PRIVATE FAULTMINE_NATIVE_WIC=1)
target_link_libraries(faultmine_explore PRIVATE faultmine_wic)

add_library(faultmine_laboratory_host STATIC
    src/platform/win32/laboratory_worker_host.cpp
)

target_include_directories(faultmine_laboratory_host
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(faultmine_laboratory_host
    PUBLIC
        faultmine_core
)

faultmine_project_defaults(faultmine_laboratory_host)


add_library(faultmine_export STATIC
    src/io/export_fm013.cpp
)

target_include_directories(faultmine_export
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(faultmine_export
    PUBLIC
        faultmine_core
        faultmine_session
        faultmine_wic
)

faultmine_project_defaults(faultmine_export)

add_library(faultmine_d3d11 STATIC
    src/render/d3d11/canvas_renderer.cpp
    src/render/d3d11/canvas_renderer.hpp
)

target_include_directories(faultmine_d3d11
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(faultmine_d3d11
    PUBLIC
        faultmine_core
        faultmine_session
    PRIVATE
        d3d11
        dxgi
        d3dcompiler
)

faultmine_project_defaults(faultmine_d3d11)

add_executable(faultmine WIN32
    src/app/main.cpp
    src/app/release_self_test.cpp
    src/platform/win32/main_window_fm012.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine PROPERTIES OUTPUT_NAME "FAULTMINE")

target_include_directories(faultmine
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(faultmine
    PRIVATE
        faultmine_core
        faultmine_wic
        faultmine_session
        faultmine_export
        faultmine_d3d11
        faultmine_research_io
        user32
        gdi32
        comdlg32
        shell32
)

faultmine_project_defaults(faultmine)

add_executable(faultmine_render
    src/tools/render_cli.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine_render PROPERTIES OUTPUT_NAME "FAULTMINE-render")

target_link_libraries(faultmine_render
    PRIVATE
        faultmine_core
        faultmine_wic
)

faultmine_project_defaults(faultmine_render)

add_executable(faultmine_batch
    src/tools/batch_cli.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine_batch PROPERTIES OUTPUT_NAME "FAULTMINE-batch")

target_link_libraries(faultmine_batch
    PRIVATE
        faultmine_core
        faultmine_wic
        faultmine_session
        faultmine_export
)

faultmine_project_defaults(faultmine_batch)

add_executable(faultmine_lab_worker
    src/worker/laboratory_worker_main.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine_lab_worker PROPERTIES OUTPUT_NAME "FAULTMINE-lab-worker")

target_link_libraries(faultmine_lab_worker
    PRIVATE
        faultmine_core
        faultmine_wic
)

faultmine_project_defaults(faultmine_lab_worker)

add_executable(faultmine_lab
    src/tools/laboratory_cli.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine_lab PROPERTIES OUTPUT_NAME "FAULTMINE-lab")

target_link_libraries(faultmine_lab
    PRIVATE
        faultmine_core
        faultmine_wic
        faultmine_laboratory_host
        faultmine_session
)

faultmine_project_defaults(faultmine_lab)

add_executable(faultmine_perf
    src/tools/perf_cli.cpp
    ${FAULTMINE_VERSION_RESOURCE}
)

set_target_properties(faultmine_perf PROPERTIES OUTPUT_NAME "FAULTMINE-perf")

target_include_directories(faultmine_perf
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(faultmine_perf
    PRIVATE
        faultmine_core
        faultmine_session
        faultmine_d3d11
        user32
)

faultmine_project_defaults(faultmine_perf)

install(TARGETS
    faultmine
    faultmine_render
    faultmine_batch
    faultmine_lab
    faultmine_lab_worker
    faultmine_foundry
    faultmine_score
    faultmine_explore
    faultmine_temporal
    faultmine_temporal_exhibition
    RUNTIME DESTINATION .
)
install(FILES README.md DESTINATION .)
install(DIRECTORY docs/ DESTINATION docs FILES_MATCHING PATTERN "*.md")

if(BUILD_TESTING)
    add_executable(faultmine_tests
        tests/core_smoke.cpp
    )

    target_link_libraries(faultmine_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_tests)
    add_test(NAME deterministic_core_contracts COMMAND faultmine_tests)

    add_executable(faultmine_image_tests
        tests/image_pipeline_main.cpp
        tests/image_pipeline_tests.cpp
    )

    target_link_libraries(faultmine_image_tests
        PRIVATE
            faultmine_core
            faultmine_wic
    )
    faultmine_project_defaults(faultmine_image_tests)
    add_test(NAME canonical_image_pipeline_contracts COMMAND faultmine_image_tests)

    add_executable(faultmine_session_tests
        tests/session_model_tests.cpp
    )

    target_link_libraries(faultmine_session_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_session_tests)
    add_test(NAME session_proxy_contracts COMMAND faultmine_session_tests)

    add_executable(faultmine_addressing_tests
        tests/memory_addressing_tests.cpp
    )

    target_link_libraries(faultmine_addressing_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_addressing_tests)
    add_test(NAME memory_addressing_contracts COMMAND faultmine_addressing_tests)

    add_executable(faultmine_representation_tests
        tests/representation_bit_tests.cpp
    )

    target_link_libraries(faultmine_representation_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_representation_tests)
    add_test(NAME representation_bit_contracts COMMAND faultmine_representation_tests)

    add_executable(faultmine_colour_tests
        tests/colour_tests.cpp
    )

    target_link_libraries(faultmine_colour_tests PRIVATE faultmine_core)
    faultmine_project_defaults(faultmine_colour_tests)
    add_test(NAME colour_lut_contracts COMMAND faultmine_colour_tests)

    add_executable(faultmine_editor_project_tests
        tests/editor_project_tests.cpp
    )

    target_link_libraries(faultmine_editor_project_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_editor_project_tests)
    add_test(NAME editor_project_contracts COMMAND faultmine_editor_project_tests)

    add_executable(faultmine_mutation_tests
        tests/mutation_tests.cpp
    )

    target_link_libraries(faultmine_mutation_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_mutation_tests)
    add_test(NAME deterministic_mutation_tray_contracts COMMAND faultmine_mutation_tests)

    add_executable(faultmine_lineage_tests
        tests/lineage_crossover_tests.cpp
    )

    target_link_libraries(faultmine_lineage_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_lineage_tests)
    add_test(NAME deterministic_crossover_lineage_contracts COMMAND faultmine_lineage_tests)

    add_executable(faultmine_temporal_tests
        tests/temporal_tests.cpp
    )

    target_link_libraries(faultmine_temporal_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_temporal_tests)
    add_test(NAME deterministic_temporal_contracts COMMAND faultmine_temporal_tests)

    add_executable(faultmine_export_tests
        tests/export_tests.cpp
    )

    target_link_libraries(faultmine_export_tests
        PRIVATE
            faultmine_core
            faultmine_session
            faultmine_wic
            faultmine_export
    )
    faultmine_project_defaults(faultmine_export_tests)
    add_test(NAME canonical_export_contracts COMMAND faultmine_export_tests)

    add_executable(faultmine_laboratory_tests
        tests/laboratory_tests.cpp
    )

    target_include_directories(faultmine_laboratory_tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    target_link_libraries(faultmine_laboratory_tests
        PRIVATE
            faultmine_core
            faultmine_wic
            faultmine_laboratory_host
            faultmine_session
            faultmine_export
    )
    faultmine_project_defaults(faultmine_laboratory_tests)
    add_dependencies(faultmine_laboratory_tests faultmine_lab_worker)
    add_test(NAME isolated_laboratory_contracts COMMAND faultmine_laboratory_tests)

    add_executable(faultmine_batch_tests
        tests/batch_tests.cpp
    )

    target_link_libraries(faultmine_batch_tests
        PRIVATE
            faultmine_core
            faultmine_session
    )
    faultmine_project_defaults(faultmine_batch_tests)
    add_test(NAME deterministic_batch_mining_contracts COMMAND faultmine_batch_tests)

    add_executable(faultmine_release_tests
        tests/release_hardening_tests.cpp
    )

    target_link_libraries(faultmine_release_tests
        PRIVATE
            faultmine_core
            faultmine_session
            faultmine_export
            faultmine_laboratory_host
    )
    faultmine_project_defaults(faultmine_release_tests)
    add_test(NAME v1_release_hardening_contracts COMMAND faultmine_release_tests)
endif()
