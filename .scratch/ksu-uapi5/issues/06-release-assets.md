# 06 — 发布侧：m1s APK 重建与 v3.3.1 管理器资产

Status: ready-for-human
Blocked by: 05 (resolved)
Spec: `.scratch/ksu-uapi5/spec.md` §4.3/§6.8

## 背景

A–D 门与双模回归已过（05 resolved）。以下两项属发布侧，不在设备验收范围：

1. **m1s APK 未重建**：源码已改（`M1sService.java` 写 UID 文件、版本串 32680-5），内嵌资产由构建期从仓库 `assets/` 自动同步并实算 md5；但已安装的旧 APK 仍内嵌旧探针（a7e54ec1 时代）与旧 ko，B 形态自愈会把设备上的新探针覆盖回旧版。
2. **`assets/manager-apk/` 仍只有 v3.3.0（uapi 2）**：目标管理器 v3.3.1（32680，uapi 5）需手动安装；仓库未收录其 APK。

## 任务

- `app/m1s` 版本号 +1（当前 versionCode 7 / versionName 7.0），构建 release APK；按 CI 流程打 `v*` 标签发布。
- 用新 APK 实算 md5，回填 `README.md`/`README_ZH.md` 与 `docs/m1s-shizuku-validation.md`。
- 把 KernelSU v3.3.1（32680）APK 收入 `assets/manager-apk/`，更新 md5 表；决定是否保留 v3.3.0（建议保留一份用于回滚，但在文档标注默认 v3.3.1）。
- B 形态真机复验：安装新 APK → Shizuku → 一键 ROOT → 管理器「工作中 32680-5」；确认 APK 内嵌探针 md5 = `a793187c8d2fae4e31c2f508b8e8d5d4`。

## 完成

`Status: resolved`，附新 APK md5、标签、B 形态验收日志。
