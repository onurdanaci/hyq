# Run Summary — `20261229T000245Z-laptop-01-ux-doctor-portal-gcc-gpu-v3`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r028a-ux-portal-doctor` · **Commit:** `6420f40`
- **Exit Code:** `2` · **Walltime:** `15.294s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh /tmp/r028a_run.sh ~/hyq_work/qiskit_scaluq_c 1`

## Output Tail (<= 45 lines)

```text
[ux] test_d_truncated_lib_fails_cleanly (test_onboarding_ux.G1DoctorLive) ... ok
[ux] test_e_crashing_or_silent_probe_is_a_failed_check (test_onboarding_ux.G1DoctorLive)
[ux] H10: a child killed by a signal, or one printing no sentinel line, maps to fail; the parent lives. ... ok
[ux] test_bad_flags_exit_2 (test_onboarding_ux.G1DoctorPins) ... ok
[ux] test_h11_hyq_use_gpu_tokens (test_onboarding_ux.G1DoctorPins) ... ok
[ux] test_h12_optional_deps_never_imported (test_onboarding_ux.G1DoctorPins) ... ok
[ux] test_h13_only_snellius_is_forbidden (test_onboarding_ux.G1DoctorPins) ... ok
[ux] test_h15_no_check_out_flag (test_onboarding_ux.G1DoctorPins) ... ok
[ux] test_children_are_isolated_and_at_most_four (test_onboarding_ux.G2Isolation) ... ok
[ux] test_build_and_check_with_third_party_imports_blocked (test_onboarding_ux.G3StdlibFirewall) ... ok
[ux] test_full_repo_build_budgets_and_invariants (test_onboarding_ux.G4FullBuild) ... ok
[ux] test_hostile_site_is_inert (test_onboarding_ux.G5Hostile) ... ok
[ux] test_math_fallback_is_whole_expression (test_onboarding_ux.G5Hostile) ... ok
[ux] test_mermaid_directives_ignored (test_onboarding_ux.G5Hostile) ... ok
[ux] test_oversized_source_refused (test_onboarding_ux.G5Hostile) ... ok
[ux] test_svg_allowlist_and_negative_control (test_onboarding_ux.G5Hostile) ... ok
[ux] test_url_allowlist_and_negative_control (test_onboarding_ux.G5Hostile) ... ok
[ux] test_dns_rebinding_host_refused (test_onboarding_ux.G6Serve) ... ok
[ux] test_host_binding_rules (test_onboarding_ux.G6Serve) ... ok
[ux] test_jail (test_onboarding_ux.G6Serve) ... ok
[ux] test_methods (test_onboarding_ux.G6Serve) ... ok
[ux] test_ok_with_headers (test_onboarding_ux.G6Serve) ... ok
[ux] test_bitwise_identical_builds (test_onboarding_ux.G7Reproducible) ... ok
[ux] test_a_links_and_schemes (test_onboarding_ux.G8Check) ... ok
[ux] test_b_notebook_execution_gates (test_onboarding_ux.G8Check) ... ok
[ux] test_baseline_fixture_passes (test_onboarding_ux.G8Check) ... ok
[ux] test_c_qising_lesson_never_imports_hyq (test_onboarding_ux.G8Check) ... ok
[ux] test_d_banned_word_forms (test_onboarding_ux.G8Check) ... ok
[ux] test_e_stub_lifecycle (test_onboarding_ux.G8Check) ... ok
[ux] test_real_repository_check_passes_without_require (test_onboarding_ux.G8Check) ... ok
[ux] test_append_only_phony_block (test_onboarding_ux.MakefileTargets) ... ok
[ux] 
[ux] ----------------------------------------------------------------------
[ux] Ran 33 tests in 11.102s
[ux] 
[ux] OK
[brief-literal-cmd] rc=1 FAILED (errors=1)
[docs-build] hyq portal: 79 pages, 90 files -> /home/odanaci/hyq_work/qiskit_scaluq_c/build/portal in 0.93 s (search 1143505 B, graph 15905 B, portal.js 15190 B)
[docs-check] blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
[docs-check] 2101 files, 4351 links and inputs checked, 1 broken
[docs-check] make: *** [Makefile:226: check-icm] Error 1
[docs-check] FAILED rc=2
blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png
2101 files, 4351 links and inputs checked, 1 broken
make: *** [Makefile:226: check-icm] Error 1
```
