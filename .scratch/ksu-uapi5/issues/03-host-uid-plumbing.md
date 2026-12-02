# 03 — Host/App 的 UID 传递

Status: backburner
Blocked by: 01, 02
Spec: `.scratch/ksu-uapi5/spec.md` §4.3

## 任务

1. `scripts/root.sh`：按 mode 选包名（kernelsu→`me.weishu.kernelsu`，resukisu→`com.resukisu.resukisu`），用 `dumpsys package` 取 `userId`，写入 `/data/local/tmp/ksu-manager-uid`；取不到则 die；更新 `MD5_PROBE`。
2. `scripts/install.sh`：更新 `MD5_PROBE`。
3. `app/m1s/.../M1sService.java`：`scriptFor(mode)` 启动探针前按 mode 取 UID 写文件；更新完成提示版本串（32680-5）；若改动内嵌资产则同步 `assets/t37_dryrun3` 与 md5。

## 完成

Commit（不带 Co-Authored-By），merge `feat/ksu-uapi5` 到本分支，报告改动文件与新的 md5。
