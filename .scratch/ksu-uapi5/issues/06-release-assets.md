# 06 — 发布侧：m1s APK 重建与 v3.3.1 管理器资产

Status: resolved
Blocked by: 05 (resolved)
Spec: `.scratch/ksu-uapi5/spec.md` §4.3/§6.8

## 背景

A–D 门与双模回归已过（05 resolved）。以下两项属发布侧，不在设备验收范围：

1. **m1s APK 未重建**：源码已改（`M1sService.java` 写 UID 文件、版本串 32680-5），内嵌资产由构建期从仓库 `assets/` 自动同步并实算 md5；但已安装的旧 APK 仍内嵌旧探针（a7e54ec1 时代）与旧 ko，B 形态自愈会把设备上的新探针覆盖回旧版。
2. **`assets/manager-apk/` 仍只有 v3.3.0（uapi 2）**：目标管理器 v3.3.1（32680，uapi 5）需手动安装；仓库未收录其 APK。

## 任务

- `app/m1s` 版本号 +1（versionCode 7→8 / versionName 7.0→7.1），构建 release APK；按 CI 流程打 `v*` 标签发布。
- 用新 APK 实算 md5，回填 `README.md`/`README_ZH.md` 与 `docs/m1s-shizuku-validation.md`。
- 把 KernelSU v3.3.1（32680）APK 收入 `assets/manager-apk/`，更新 md5 表；决定是否保留 v3.3.0（建议保留一份用于回滚，但在文档标注默认 v3.3.1）。
- B 形态真机复验：安装新 APK → Shizuku → 一键 ROOT → 管理器「工作中 32680-5」；确认 APK 内嵌探针 md5 = `a793187c8d2fae4e31c2f508b8e8d5d4`。

## 进展（2026-12-02）

- 版本号已 bump 至 **versionCode 8 / versionName 7.1**；PR #4（`release/v7.1`）合并。
- tag **`v7.1`** 触发 release workflow（run `46896667087`）成功，GitHub Release 已发布：https://github.com/W0n9/cannon-onekey-root/releases/tag/v7.1
- **`m1s-v7.1.apk`**：md5 `0e0802cb5ea4c0e71c2d0a035c58d079`，3,869,709 B；aapt2 实测 `com.ghostlock.m1s` / versionCode 8 / versionName 7.1；release 签名 `CN=cannon-onekey`。
- APK 内嵌资产实测：`t37_dryrun3` = `a793187c8d2fae4e31c2f508b8e8d5d4`、`kernelsu.ko` = `e6d8c7b75b3eea87b91e04bc7439a1aa`、`resukisu.ko` = `96aa20363a9b6e28bad30192f3a4be84`。
- `assets/manager-apk/KernelSU_v3.3.1_32680-release.apk` 已收录（md5 `c8d438ea5948522bfb5911da6ff3d91e`，versionCode 32680 / versionName v3.3.1），保留 v3.3.0 作 uapi 2 回滚件；README 两份与 B 形态 runbook 已回填。
- **B 形态首跑（2026-12-02）**：重启后由 m1s v7.1 一键 ROOT，**用户人工验证通过**（管理器「工作中 32680-5」）。设备随后从 Tailscale 离线，本次未抓取 adb 日志/截图，验证结论以用户确认为准。
- 安装侧记录：`adb install -r m1s-v7.1.apk` 成功；本 boot 已载入 ko 时再次一键 ROOT 会按设计 `REFUSE`（rc=5），保护逻辑正常。

## 完成

`Status: resolved`，附新 APK md5、标签、B 形态验收日志。
