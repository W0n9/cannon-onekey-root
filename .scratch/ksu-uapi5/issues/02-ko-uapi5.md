# 02 — ko uapi 5 适配

Status: ready-for-agent
Blocked by: none
Spec: `.scratch/ksu-uapi5/spec.md` §4.2

## 任务

改 `assets/ko/src/`：

1. `uapi_supercall.h:26` `KERNEL_SU_UAPI_VERSION` 2 → 5。
2. `ksu_supercall.c` 的 `do_report_event()`：
   - `EVENT_POST_FS_DATA(1)` 复位 `services_started`；
   - `EVENT_SERVICES(4)` 首次返回 1、重复返回 0；
   - 其余返回 0。
3. `Makefile` 的默认 `KSU_VERSION` 改为 32680。
4. 更新 `ksu_supercall.c:5-18` 的过期「只实现 3 个命令」注释。

## 构建

用已知工作树 `/home/w0n9/kernel-src/ksu095-cfi` + `/home/w0n9/kernel-src/cannon-out-lto` + 厂商 clang-r383902（命令见 spec §5.2）。把改动同步进工作树，构建后把 `kernelsu.ko` 拷回 `assets/ko/kernelsu.ko`，并把同一改动镜像回 `assets/ko/src/`。

## 验证

- `modinfo` 可读；记录新 ko md5 与大小。
- 与旧 ko 做 section 级 diff，报告中说明 `.text` 差异来源。
- 不跑设备、不改 scripts/docs。

## 完成

Commit（不带 Co-Authored-By），merge `feat/ksu-uapi5` 到本分支，报告分支名/commit/md5/大小/差异结论。
