# SYZYGY 0.1.0 release checklist

Done on 2026-11-26: PC tests, both host_sim runs, validate.py, ARM builds with 0 warnings, Tony's approval of
sound and screen, and a local test package (`bash tools/package.sh` -> `dist/syzygy-0.1.0-mpc.zip`).
**Not done: any test on MPC hardware.**

Every step below needs Tony's go-ahead.

1. [ ] Merge `feat/syzygy-0.1` into `main`.
2. [ ] Create the public repo `Luminous-Works/mpc-vst-syzygy` (the URL already in plugin.json) and push.
3. [ ] Clone the catalog repo (`open-mpc/mpc-vst-plugins`) outside this folder with `core.autocrlf=false`.
       Make per-CPU zips with its `tools/sdk_release.py`:
       `python tools/sdk_release.py "<SYZYGY>/build/Lumina Aerospace LLC - VST - SYZYGY" --version 0.1.0 --id syzygy --repo Luminous-Works/mpc-vst-syzygy --license MIT -o "<SYZYGY>/dist"`
4. [ ] Check each zip with `tools/catalog_check.py <zip> --catalog`. Installer scripts must have 0 carriage
       returns. Each zip needs LICENSE and the third-party notices, including the SDK's MIT notice.
5. [ ] Screenshot from `docs/screenshots/`, pinned to a tag or commit.
6. [ ] Publish the GitHub release **and confirm it is not a draft** (`gh release view <tag> --json isDraft`).
       DUST '87 was merged into the catalog with a draft release and showed no download until it was published.
7. [ ] Catalog PR adding `catalog/plugins/syzygy.json`. Say plainly that it is not tested on hardware and that
       no CPU figure exists. Check the id, uid `SyZg` and name are still unused.
8. [ ] After the merge, confirm the live page shows a version and a download.
9. [ ] When a tester has an MPC: load, play every page, save and reload a project, check the preset selector
       lists 24 programs, run the CPU bench if they have SSH access, then add `tested.json`.
