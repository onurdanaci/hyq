fail: 8/10 adversarial opt probes broken (2 hold, 8 broken) on both MacBook Air and laptop-01 GCC 11.4 ASan: unscaled Householder vtv overflow returns HYQ_OK with 85.4% error (P01), underflow/overflow/large-damping failures (P02), rank check rejects SPD damped 1x2 lam=1e-30 (P03), unguarded CSNE diverges Kahan 61x60 to 1.71e-3 HYQ_OK (P04), J^T e overflow destroys valid J~1e200 QR (P05), SPSA best() returns inf with HYQ_OK (P06), ask() emits Inf/ck=0 with HYQ_NEED_DATA (P07), ASan stack-buffer-overflow before byte-overflow check (P08).

Evidence: audit.md (same folder; also records approved Higham backward-error gate for r004b). Reproduce: `sh opt/tests/run_polemos_opt.sh`.
laptop-01 ASan record: runs/20261223T184416Z-laptop-01-polemos-probes-asan-gcc/summary.md.
Re-run gate: 10 hold / 0 broken on Air, laptop-01 ASan, and laptop-02 ASan.
