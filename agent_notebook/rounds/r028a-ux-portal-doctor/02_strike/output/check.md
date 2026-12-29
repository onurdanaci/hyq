pass

- UX suite `G1`–`G8`: 33/33 OK on Air (Py 3.13), laptop-01 (gcc 11.4, Py 3.10, live RTX 3050 Ti `C10` pass) and laptop-02 (Apple clang, Py 3.9). The suite was run via `unittest discover`, because the brief's literal path form cannot import under `-I`; see strike-report §5.1.
- `make doctor` exit 0 and `hyq_doctor.py --json --skip-gpu` exit 0, `healthy`, in 0.38 s cold (< 2.0 s).
- `make docs-build`: 79 pages / 0 `.md` in 0.78–1.25 s (< 10 s). Bitwise reproducible. Asset caps met.
- `make docs-check` exits 0 on Air. On the laptops only its `check-icm` prerequisite fails, because of the pre-existing Air-only absolute link in the non-r028a file `blueprint.md` (§5.3). `hyq_portal.py check --strict` passes on all 3 hosts.
- `make test` passes on all 3 hosts. `check_boundaries.py` exits 0. Zero banned nouns in added/edited files.
- Mutation testing: 19/20 killed; the one survivor is equivalent.
- The `agent_notebook` symlink incident is fixed, has a regression test, and its files were removed on every host (§6).
