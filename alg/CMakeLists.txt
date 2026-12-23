add_library(hyq_alg
    src/vqls.c
    src/vqe.c
    src/skqd.c
    src/alg_stubs.c
)
target_include_directories(hyq_alg PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(hyq_alg PUBLIC hyq_opt hyq_core m)

enable_testing()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vqls.c")
    add_executable(test_vqls tests/test_vqls.c)
    target_link_libraries(test_vqls PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_vqls_kill_gate COMMAND test_vqls)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vqe_skqd.c")
    add_executable(test_vqe_skqd tests/test_vqe_skqd.c)
    target_link_libraries(test_vqe_skqd PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_vqe_skqd_kill_gate COMMAND test_vqe_skqd)
endif()
