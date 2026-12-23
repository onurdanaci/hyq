# Run Summary — `20261223T180635Z-laptop-01-strike-test-asan-gcc-omp`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r003-sim-pauli-engine` · **Commit:** `3e448db`
- **Exit Code:** `2` · **Walltime:** `16.771s`
- **Command:** `make all >/dev/null 2>&1; make -C sim clean >/dev/null; CC=gcc CXX=g++ make -C sim test && CC=gcc CXX=g++ make -C sim test-asan && CC=gcc CXX=g++ make -C sim bench && for t in 1 2 4 8; do ../hyq_work/qiskit_scaluq_c/build/bench_sim 12 8 $t 2>/dev/null || ./build/bench_sim 12 8 $t; done`

## Output Tail (<= 45 lines)

```text
    #12 0x5ac11e2fcbbf in v_run src/hyq_sim.cpp:1181
    #13 0x5ac11e34bd4d in ro_run ../core/src/wrappers.c:1342
    #14 0x5ac11e32d7f2 in run_avg tests/test_sim.c:193
    #15 0x5ac11e33d956 in test_readout_fix tests/test_sim.c:391
    #16 0x5ac11e3417b2 in main tests/test_sim.c:496
    #17 0x744ac7229d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

Indirect leak of 32 byte(s) in 2 object(s) allocated from:
    #0 0x744ac82b61e7 in operator new(unsigned long) ../../../../src/libsanitizer/asan/asan_new_delete.cpp:99
    #1 0x5ac11e30fdff in __gnu_cxx::new_allocator<int>::allocate(unsigned long, void const*) /usr/include/c++/11/ext/new_allocator.h:127
    #2 0x5ac11e30fdff in std::allocator_traits<std::allocator<int> >::allocate(std::allocator<int>&, unsigned long) /usr/include/c++/11/bits/alloc_traits.h:464
    #3 0x5ac11e30fdff in std::_Vector_base<int, std::allocator<int> >::_M_allocate(unsigned long) /usr/include/c++/11/bits/stl_vector.h:346
    #4 0x5ac11e30fdff in void std::vector<int, std::allocator<int> >::_M_realloc_insert<int const&>(__gnu_cxx::__normal_iterator<int*, std::vector<int, std::allocator<int> > >, int const&) /usr/include/c++/11/bits/vector.tcc:440
    #5 0x5ac11e2e658b in std::vector<int, std::allocator<int> >::push_back(int const&) /usr/include/c++/11/bits/stl_vector.h:1198
    #6 0x5ac11e2e658b in get_plan src/hyq_sim.cpp:967
    #7 0x5ac11e2f6b82 in cost_of src/hyq_sim.cpp:1071
    #8 0x5ac11e2fcbbf in do_run src/hyq_sim.cpp:1087
    #9 0x5ac11e2fcbbf in v_run src/hyq_sim.cpp:1181
    #10 0x5ac11e34bd4d in ro_run ../core/src/wrappers.c:1342
    #11 0x5ac11e32d7f2 in run_avg tests/test_sim.c:193
    #12 0x5ac11e33d956 in test_readout_fix tests/test_sim.c:391
    #13 0x5ac11e3417b2 in main tests/test_sim.c:496
    #14 0x744ac7229d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

Indirect leak of 32 byte(s) in 2 object(s) allocated from:
    #0 0x744ac82b61e7 in operator new(unsigned long) ../../../../src/libsanitizer/asan/asan_new_delete.cpp:99
    #1 0x5ac11e318bcd in __gnu_cxx::new_allocator<int>::allocate(unsigned long, void const*) /usr/include/c++/11/ext/new_allocator.h:127
    #2 0x5ac11e318bcd in std::allocator_traits<std::allocator<int> >::allocate(std::allocator<int>&, unsigned long) /usr/include/c++/11/bits/alloc_traits.h:464
    #3 0x5ac11e318bcd in std::_Vector_base<int, std::allocator<int> >::_M_allocate(unsigned long) /usr/include/c++/11/bits/stl_vector.h:346
    #4 0x5ac11e318bcd in int* std::vector<int, std::allocator<int> >::_M_allocate_and_copy<int const*>(unsigned long, int const*, int const*) /usr/include/c++/11/bits/stl_vector.h:1511
    #5 0x5ac11e318bcd in void std::vector<int, std::allocator<int> >::_M_assign_aux<int const*>(int const*, int const*, std::forward_iterator_tag) /usr/include/c++/11/bits/vector.tcc:309
    #6 0x5ac11e2e4d90 in void std::vector<int, std::allocator<int> >::_M_assign_dispatch<int const*>(int const*, int const*, std::__false_type) /usr/include/c++/11/bits/stl_vector.h:1628
    #7 0x5ac11e2e4d90 in void std::vector<int, std::allocator<int> >::assign<int const*, void>(int const*, int const*) /usr/include/c++/11/bits/stl_vector.h:769
    #8 0x5ac11e2e4d90 in get_plan src/hyq_sim.cpp:947
    #9 0x5ac11e2f6b82 in cost_of src/hyq_sim.cpp:1071
    #10 0x5ac11e2fcbbf in do_run src/hyq_sim.cpp:1087
    #11 0x5ac11e2fcbbf in v_run src/hyq_sim.cpp:1181
    #12 0x5ac11e34bd4d in ro_run ../core/src/wrappers.c:1342
    #13 0x5ac11e32d7f2 in run_avg tests/test_sim.c:193
    #14 0x5ac11e33d956 in test_readout_fix tests/test_sim.c:391
    #15 0x5ac11e3417b2 in main tests/test_sim.c:496
    #16 0x744ac7229d8f in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58

SUMMARY: AddressSanitizer: 56744 byte(s) leaked in 88 allocation(s).
make: *** [Makefile:50: test-asan] Error 1
```
