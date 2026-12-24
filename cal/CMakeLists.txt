# cal/CMakeLists.txt - libhyq_cal (r015), auto-added by the root foreach loader after sim/
add_library(hyq_cal src/cal_math.c src/cal_parse.c src/cal_cache.c)
target_include_directories(hyq_cal PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(hyq_cal PUBLIC m)

# kill gates: parity against libhyq_sim, so the test links sim + core (C test, C++ linker)
enable_testing()
add_executable(test_cal tests/test_cal.c)
target_link_libraries(test_cal PRIVATE hyq_cal hyq_sim hyq_core m)
set_target_properties(test_cal PROPERTIES LINKER_LANGUAGE CXX)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/cal_tmp)
add_test(NAME cal_kill_gate COMMAND test_cal ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_BINARY_DIR}/cal_tmp)
