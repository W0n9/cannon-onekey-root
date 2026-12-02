# cannon-onekey

[English](README.md) | [简体中文](README_ZH.md)

One-click root for the **Redmi Note 9 5G (cannon)** via a runtime kernel exploit chain — no bootloader unlock, zero partition writes. Targets kernel `4.14.186-perf-00243-g9a0d96109bda`; the exploit binary hard-refuses any other kernel build, which naturally bounds the device scope. Root does not persist across reboots — re-run the chain after every boot.

## Quick start (adb shell, form A)

```sh
./scripts/install.sh            # push assets (both ko variants) + md5 self-check (no partition writes)
./scripts/root.sh               # kernelsu mode (default), ~10 s
./scripts/root.sh resukisu      # ReSukiSU ko mode (takes effect on the first run after a reboot)
```

Manager selection (kernelsu / resukisu) and the support matrix: [docs/resukisu-bringup-notes.md](docs/resukisu-bringup-notes.md).

Success marks in the device log `/data/local/tmp/t37-last.log`: `ASHMEM LIVE AGAIN` / `UID 0 ACHIEVED` / `ARMED` / `MANAGER CROWNED` / `ROUND OK`. The KernelSU manager app should then report **working (v3.3.1, 32680-5)**. `root.sh` resolves the installed manager's app uid and writes `/data/local/tmp/ksu-manager-uid` before the probe; a manual probe run must write that file itself, otherwise the probe refuses to run.

## Quick start (form B, standalone app, no PC)

Install the m1s release APK (checksum table below) → launch Shizuku via the in-app guide (wireless-debugging deep link + pairing steps) → pick the mode (**KernelSU** mainline / **ReSukiSU**) → tap **one-click ROOT**. The assets (probe / both ko variants / hook mask) are **embedded in the APK**: before every run the app writes the selected manager's app uid to `/data/local/tmp/ksu-manager-uid`, verifies the md5 of the copies in `/data/local/tmp`, and re-extracts them from the APK over the Shizuku shell domain on mismatch (self-healing) — **no adb pre-provisioning needed**. The selected mode is copied onto the active slot (`kernelsu.ko`) exactly like `root.sh` does; switching modes takes effect on the first run after a reboot (finit EEXIST). The old m1s (v4, debug-signed) differs from the new release signature: first install requires uninstall + reinstall + re-granting Shizuku (paid once).

## Asset checksums

| File | md5 / content |
|---|---|
| `assets/probe/bin/t37_dryrun3` (dynamic crown, uapi 5) | `a793187c8d2fae4e31c2f508b8e8d5d4` |
| `assets/ko/kernelsu.ko` (uapi 5, KSU_VERSION 32680) | `e6d8c7b75b3eea87b91e04bc7439a1aa` |
| `assets/ko/ksu-hook-set` | content `0x1F` |
| `assets/ko/resukisu.ko`(ReSukiSU @ ee1cdc53) | `96aa20363a9b6e28bad30192f3a4be84` |
| `assets/manager-apk/ReSukiSU_v4.2.0-rc3_35171-arm64-v8a-release.apk` | `bc324b81f47f9087317582657e4e922f` |
| `assets/manager-apk/KernelSU_v3.3.0_32601-release.apk` (rollback, uapi 2) | `b1b4b931209c2b1215914f85d9741aba` |
| `assets/manager-apk/KernelSU_v3.3.1_32680-release.apk` (default, uapi 5) | `c8d438ea5948522bfb5911da6ff3d91e` |
| `hello.ko` (probe self-test module; no host copy, device-side conditional check) | `f1e1233d` (first 8 hex) |
| m1s release APK (form B, dual-mode, `com.ghostlock.m1s`) | v7.1 release in progress; md5 computed from the CI artifact |

> `assets/manager-apk/` now bundles KernelSU **v3.3.1 (32680-5, default)** and **v3.3.0 (32601, uapi 2, rollback)**. The uapi 5 ko requires the v3.3.1 manager; pairing it with the old manager shows a uapi mismatch. Rolling back to uapi 2 also requires rolling back the ko.

## Safety rules (must read)

- Always stop the manager apps (`me.weishu.kernelsu` + `com.resukisu.resukisu` + `com.miui.securitycenter`) before running the probe; both scripts do this for you.
- The uptime gate was lifted by decision (2026-09-30): the chain may run right after boot. The one remaining failure-driven guard: after ≥ 2 consecutive panics, cool down for 70 minutes (uptime ≥ 4200 s) and retry once; if it still panics, read the pstore forensics before trying again.
- Never use `t37_dryrun2` as the daily driver (it lacks the ashmem blob fix; app-info crashes resurface). Do not touch any `*.bak` files; never delete or edit `ksu-hook-set`.
- Do not open the manager app while the module is not loaded (a historic trigger of MIUI rescueparty crash loops).
- Root is not persistent: re-run after every reboot. After an OTA or kernel change the uname gate refuses to run (by design).

## Directory layout

```
assets/probe/        exploit probe sources + daily binary t37_dryrun3
assets/ko/           kernelsu.ko (uapi 5) + module sources (4.14 non-GKI variant) + hook mask
assets/manager-apk/  KernelSU manager v3.3.1 (default) + v3.3.0 (rollback)
assets/m0a/          M0a capability probe (optional diagnostic tool)
app/m1s/             form-B shell app (Gradle project; embedded self-healing assets; Shizuku)
manager/KernelSU/    upstream manager source tree (license / provenance reference)
scripts/             install.sh / root.sh
docs/                oneclick-root-guide.md (form-A manual) / m1s-shizuku-validation.md (form-B runbook)
```

## Licensing

- `assets/ko/`: **GPL-2.0**, inherited from the upstream KernelSU kernel-side license; the module is a self-maintained 4.14 non-GKI variant (allowlist persistence, etc.).
- `manager/KernelSU/`: **GPL-3.0**, upstream tree, provenance: [tiann/KernelSU](https://github.com/tiann/KernelSU).
- `assets/probe/`, `app/m1s/`, `scripts/`: original work of this project.

## Research archive

The research tickets, issues and handoffs of the cannon-root engineering effort stay in the original private workspace and are **not** published in this repo; product assets only. The ticket indexes inside the two `docs/` manuals still point there.

## Roadmap (not in this release)

- Auto-remind / auto-root after reboot (deferred by decision, 2026-09-30).
