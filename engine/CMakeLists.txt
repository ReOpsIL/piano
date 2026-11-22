# PianoEngine: portable C++20 physical-modelling piano engine.
file(GLOB_RECURSE HK_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_library(pianoengine STATIC ${HK_ENGINE_SOURCES})
target_include_directories(pianoengine
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(pianoengine PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter
  $<$<CONFIG:Release>:-O3 -fno-math-errno -ffp-contract=fast>)
find_package(Threads REQUIRED)
target_link_libraries(pianoengine PUBLIC Threads::Threads)

# Internal headers are needed by tools/tests that exercise individual modules.
add_library(pianoengine_internal INTERFACE)
target_include_directories(pianoengine_internal INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pianoengine_internal INTERFACE pianoengine)

add_executable(hk_render tools/render/main.cpp tools/render/WavWriter.cpp)
target_link_libraries(hk_render PRIVATE pianoengine_internal)

add_executable(hk_bench tools/bench/main.cpp)
target_link_libraries(hk_bench PRIVATE pianoengine_internal "-framework AudioToolbox")

add_executable(hk_param_audit tools/audit/main.cpp tools/audit/Sweep.cpp)
target_include_directories(hk_param_audit PRIVATE tools/audit)
target_link_libraries(hk_param_audit PRIVATE pianoengine_internal)

add_executable(hk_audibility tools/audit/audibility.cpp tools/audit/Sweep.cpp tools/audit/Perception.cpp tools/render/WavWriter.cpp)
target_include_directories(hk_audibility PRIVATE tools/audit)
target_link_libraries(hk_audibility PRIVATE pianoengine_internal)

enable_testing()
add_executable(hk_tests tests/main.cpp tests/TestDsp.cpp tests/TestModel.cpp tests/TestEngine.cpp tests/TestParameters.cpp tests/TestSynth.cpp tests/TestPlaying.cpp tests/TestBand.cpp tests/TestDream.cpp tests/TestComp.cpp tests/TestLead.cpp tests/TestInstruments.cpp tests/TestVoicing.cpp)
target_link_libraries(hk_tests PRIVATE pianoengine_internal)
add_test(NAME hk_tests COMMAND hk_tests)
