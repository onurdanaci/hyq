# Run Summary — `20261229T000304Z-local-ux-doctor-portal-air-appleclang`

- **Target:** `local` (`localhost`)
- **Round:** `r028a-ux-portal-doctor` · **Commit:** `6420f40`
- **Exit Code:** `0` · **Walltime:** `11.881s`
- **Command:** `set -o pipefail; LOGDIR=/private/tmp/claude-501/s/305095304063/scratchpad sh /private/tmp/claude-501/s/305095304063/scratchpad/r028a_run.sh /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c 0`

## Output Tail (<= 45 lines)

```text
[ux] H10: a child killed by a signal, or one printing no sentinel line, maps to fail; the parent lives. ... ok
[ux] test_bad_flags_exit_2 (test_onboarding_ux.G1DoctorPins.test_bad_flags_exit_2) ... ok
[ux] test_h11_hyq_use_gpu_tokens (test_onboarding_ux.G1DoctorPins.test_h11_hyq_use_gpu_tokens) ... ok
[ux] test_h12_optional_deps_never_imported (test_onboarding_ux.G1DoctorPins.test_h12_optional_deps_never_imported) ... ok
[ux] test_h13_only_snellius_is_forbidden (test_onboarding_ux.G1DoctorPins.test_h13_only_snellius_is_forbidden) ... ok
[ux] test_h15_no_check_out_flag (test_onboarding_ux.G1DoctorPins.test_h15_no_check_out_flag) ... ok
[ux] test_children_are_isolated_and_at_most_four (test_onboarding_ux.G2Isolation.test_children_are_isolated_and_at_most_four) ... ok
[ux] test_build_and_check_with_third_party_imports_blocked (test_onboarding_ux.G3StdlibFirewall.test_build_and_check_with_third_party_imports_blocked) ... ok
[ux] test_full_repo_build_budgets_and_invariants (test_onboarding_ux.G4FullBuild.test_full_repo_build_budgets_and_invariants) ... ok
[ux] test_hostile_site_is_inert (test_onboarding_ux.G5Hostile.test_hostile_site_is_inert) ... ok
[ux] test_math_fallback_is_whole_expression (test_onboarding_ux.G5Hostile.test_math_fallback_is_whole_expression) ... ok
[ux] test_mermaid_directives_ignored (test_onboarding_ux.G5Hostile.test_mermaid_directives_ignored) ... ok
[ux] test_oversized_source_refused (test_onboarding_ux.G5Hostile.test_oversized_source_refused) ... ok
[ux] test_svg_allowlist_and_negative_control (test_onboarding_ux.G5Hostile.test_svg_allowlist_and_negative_control) ... ok
[ux] test_url_allowlist_and_negative_control (test_onboarding_ux.G5Hostile.test_url_allowlist_and_negative_control) ... ok
[ux] test_dns_rebinding_host_refused (test_onboarding_ux.G6Serve.test_dns_rebinding_host_refused) ... ok
[ux] test_host_binding_rules (test_onboarding_ux.G6Serve.test_host_binding_rules) ... ok
[ux] test_jail (test_onboarding_ux.G6Serve.test_jail) ... ok
[ux] test_methods (test_onboarding_ux.G6Serve.test_methods) ... ok
[ux] test_ok_with_headers (test_onboarding_ux.G6Serve.test_ok_with_headers) ... ok
[ux] test_bitwise_identical_builds (test_onboarding_ux.G7Reproducible.test_bitwise_identical_builds) ... ok
[ux] test_a_links_and_schemes (test_onboarding_ux.G8Check.test_a_links_and_schemes) ... ok
[ux] test_b_notebook_execution_gates (test_onboarding_ux.G8Check.test_b_notebook_execution_gates) ... ok
[ux] test_baseline_fixture_passes (test_onboarding_ux.G8Check.test_baseline_fixture_passes) ... ok
[ux] test_c_qising_lesson_never_imports_hyq (test_onboarding_ux.G8Check.test_c_qising_lesson_never_imports_hyq) ... ok
[ux] test_d_banned_word_forms (test_onboarding_ux.G8Check.test_d_banned_word_forms) ... ok
[ux] test_e_stub_lifecycle (test_onboarding_ux.G8Check.test_e_stub_lifecycle) ... ok
[ux] test_real_repository_check_passes_without_require (test_onboarding_ux.G8Check.test_real_repository_check_passes_without_require) ... ok
[ux] test_append_only_phony_block (test_onboarding_ux.MakefileTargets.test_append_only_phony_block) ... ok
[ux] 
[ux] ----------------------------------------------------------------------
[ux] Ran 33 tests in 8.654s
[ux] 
[ux] OK
[brief-literal-cmd] rc=1 FAILED (errors=1)
[docs-build] hyq portal: 79 pages, 90 files -> /Users/odanaci/Dropbox/SURF/qiskit_scaluq_c/build/portal in 0.77 s (search 1143505 B, graph 15905 B, portal.js 15190 B)
[docs-check] pass
[docs-check] 
[docs-check] All library #include boundaries and domain-word firewalls verified clean.
[docs-check] hyq portal check: pass (31 files, 0 errors)
[make-test] ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
[make-test] pass
[make-test] 
[make-test] All library #include boundaries and domain-word firewalls verified clean.
r028a fleet run: all steps passed
```
