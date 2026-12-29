# Run Summary — `20261229T003614Z-laptop-01-ux-doctor-portal-gcc-gpu-v5-polemos-fix`

- **Target:** `laptop-01` (`odanaci@odanaci-creator-m16-a11ud`)
- **Round:** `r028a-ux-portal-doctor` · **Commit:** `959b178`
- **Exit Code:** `0` · **Walltime:** `16.072s`
- **Command:** `set -o pipefail; LOGDIR=/tmp sh /tmp/r028a_run.sh ~/hyq_work/qiskit_scaluq_c 1`

## Output Tail (<= 45 lines)

```text
[ux] test_full_repo_build_budgets_and_invariants (test_onboarding_ux.G4FullBuild) ... ok
[ux] test_hostile_site_is_inert (test_onboarding_ux.G5Hostile) ... ok
[ux] test_math_fallback_is_whole_expression (test_onboarding_ux.G5Hostile) ... ok
[ux] test_mermaid_directives_ignored (test_onboarding_ux.G5Hostile) ... ok
[ux] test_oversized_source_refused (test_onboarding_ux.G5Hostile) ... ok
[ux] test_svg_allowlist_and_negative_control (test_onboarding_ux.G5Hostile) ... ok
[ux] test_url_allowlist_and_negative_control (test_onboarding_ux.G5Hostile) ... ok
[ux] test_dns_rebinding_host_refused (test_onboarding_ux.G6Serve) ... ok
[ux] test_duplicate_host_headers_refused (test_onboarding_ux.G6Serve) ... ok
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
[ux] test_f1_absolute_and_escaping_images_never_copied (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f1_check_rejects_links_leaving_the_workspace (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f2_four_backtick_fence_does_not_blind_check (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f2_heading_slugs_keep_inline_code_and_match_build (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f2_same_page_anchor_is_checked (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f3_code_and_math_survive_inside_link_labels (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f4_lone_surrogate_svg_is_refused_not_a_crash (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f5a_css_escape_in_svg_attribute_dropped (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] test_f5d_doctor_disk_probe_never_writes_inside_agent_notebook (test_onboarding_ux.R028aPolemosRegressions) ... ok
[ux] 
[ux] ----------------------------------------------------------------------
[ux] Ran 43 tests in 11.455s
[ux] 
[ux] OK
[brief-literal-cmd] rc=1 FAILED (errors=1)
[docs-build] hyq portal: 79 pages, 90 files -> /home/odanaci/hyq_work/qiskit_scaluq_c/build/portal in 0.97 s (search 1144693 B, graph 15905 B, portal.js 15461 B)
[check-icm] rc=2 blueprint.md: /Users/odanaci/.gemini/antigravity/brain/6e9004ab-4024-4fd7-9100-a5b01e384916/architecture_loop.png 2128 files, 4373 links and inputs checked, 1 broken 
[portal-check] hyq portal check: pass (31 files, 0 errors)
[make-test] ctypes parity: BITWISE EQUAL across all 8 steps (2048 shots/step).
[make-test] pass
[make-test] 
[make-test] All library #include boundaries and domain-word firewalls verified clean.
r028a fleet run: all steps passed
```
