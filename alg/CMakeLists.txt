add_library(hyq_alg
    src/vqls.c
    src/vqe.c
    src/skqd.c
    src/rtqkls.c
    src/hhl.c
    src/qkernel.c
    src/qaoa.c
    src/shadows.c
    src/primitives.c
    src/ansatz.c
    src/qkernel_ext.c
    src/qse.c
    src/vqd.c
    src/qng_varqite.c
    src/shadow_adapt.c
    src/psr_grad.c
    src/qnspsa_rotosolve.c
    src/dqe.c
    src/cut.c
    src/forge.c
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

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rtqkls.c")
    add_executable(test_rtqkls tests/test_rtqkls.c)
    target_link_libraries(test_rtqkls PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_rtqkls_kill_gate COMMAND test_rtqkls)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_hhl.c")
    add_executable(test_hhl tests/test_hhl.c)
    target_link_libraries(test_hhl PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_hhl_kill_gate COMMAND test_hhl)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qkernel.c")
    add_executable(test_qkernel tests/test_qkernel.c)
    target_link_libraries(test_qkernel PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_qkernel_kill_gate COMMAND test_qkernel)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qaoa.c")
    add_executable(test_qaoa tests/test_qaoa.c)
    target_link_libraries(test_qaoa PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_qaoa_kill_gate COMMAND test_qaoa)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_shadows.c")
    add_executable(test_shadows tests/test_shadows.c)
    target_link_libraries(test_shadows PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_shadows_kill_gate COMMAND test_shadows)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_primitives.c")
    add_executable(test_primitives tests/test_primitives.c)
    target_link_libraries(test_primitives PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_primitives_kill_gate COMMAND test_primitives)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ansatz.c")
    add_executable(test_ansatz tests/test_ansatz.c)
    target_link_libraries(test_ansatz PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_ansatz_kill_gate COMMAND test_ansatz)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_excited.c")
    add_executable(test_excited tests/test_excited.c)
    target_link_libraries(test_excited PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_excited_kill_gate COMMAND test_excited)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_adaptive.c")
    add_executable(test_adaptive tests/test_adaptive.c)
    target_link_libraries(test_adaptive PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_adaptive_kill_gate COMMAND test_adaptive)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_grad.c")
    add_executable(test_grad tests/test_grad.c)
    target_link_libraries(test_grad PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_grad_kill_gate COMMAND test_grad)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dqe.c")
    add_executable(test_dqe tests/test_dqe.c)
    target_link_libraries(test_dqe PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_dqe_kill_gate COMMAND test_dqe)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cut.c")
    add_executable(test_cut tests/test_cut.c)
    target_link_libraries(test_cut PRIVATE hyq_alg hyq_opt hyq_core m)
    add_test(NAME alg_cut_kill_gate COMMAND test_cut)
endif()
