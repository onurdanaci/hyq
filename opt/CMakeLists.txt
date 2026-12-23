# opt/CMakeLists.txt - libhyq_opt (pure C99, no BLAS); auto-loaded by the root CMakeLists.txt.
add_library(hyq_opt src/hyq_opt.c)
target_include_directories(hyq_opt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
set_target_properties(hyq_opt PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
find_library(HYQ_OPT_LIBM m)
if(HYQ_OPT_LIBM)
  target_link_libraries(hyq_opt PUBLIC ${HYQ_OPT_LIBM})
endif()

enable_testing()
add_executable(test_opt tests/test_opt.c)
set_target_properties(test_opt PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(test_opt PRIVATE hyq_opt)
add_test(NAME opt_kill_gate COMMAND test_opt)
