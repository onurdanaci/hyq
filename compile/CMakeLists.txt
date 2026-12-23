# compile/CMakeLists.txt - libhyq_compile (auto-added by the root foreach loader)
add_library(hyq_compile src/hyq_compile.c)
target_include_directories(hyq_compile PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_link_libraries(hyq_compile PUBLIC hyq_core m)
if(DEFINED ENV{QISKIT_C_ROOT} AND EXISTS "$ENV{QISKIT_C_ROOT}/include/qiskit.h")
    target_compile_definitions(hyq_compile PRIVATE HYQ_HAVE_QISKIT_C=1)
    target_include_directories(hyq_compile PRIVATE "$ENV{QISKIT_C_ROOT}/include")
    target_link_directories(hyq_compile PUBLIC "$ENV{QISKIT_C_ROOT}/lib")
    target_link_libraries(hyq_compile PUBLIC qiskit)
endif()

# root enables testing only after the subdirectory loader; register ours explicitly
enable_testing()
add_executable(test_compile tests/test_compile.c)
target_link_libraries(test_compile PRIVATE hyq_compile hyq_core m)
if(DEFINED ENV{QISKIT_C_ROOT} AND EXISTS "$ENV{QISKIT_C_ROOT}/include/qiskit.h")
    target_compile_definitions(test_compile PRIVATE HYQ_HAVE_QISKIT_C=1)  # test banner/paths match the library
endif()
add_test(NAME compile_kill_gate COMMAND test_compile)
