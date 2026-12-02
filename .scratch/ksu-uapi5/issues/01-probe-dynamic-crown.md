# 01 — 探针动态加冕 UID

Status: ready-for-agent
Blocked by: none
Spec: `.scratch/ksu-uapi5/spec.md` §4.1

## 任务

改 `assets/probe/t37_dryrun.c`：

1. 从 `/data/local/tmp/ksu-manager-uid`（十进制文本）读管理器 UID；缺失时回退 `argv[4]`；都没有则 FATAL 退出。
2. 校验 UID 在 `10000..99999`，拒绝 `0xffffffff`。
3. 把三处硬编码 10239 换成 `want`：扫描过滤（约 :2115）、写入值（约 :2158）、回读校验（约 :2273）。
4. 允许改冠：`cur` 是合理 app uid 且 `!= want` 时，打印 `re-crown old=%u new=%u` 后沿用现有页别名校验写入；`cur` 为其他非 INVALID 值仍中止。
5. 更新相关注释与日志。

## 验证

- NDK 静态编译通过，`file` 显示 ARM aarch64 statically linked。
- 记录新二进制 md5 与大小，交给 04/03 更新资产表。
- 不跑设备、不改 scripts/docs。

## 完成

Commit（不带 Co-Authored-By），merge `feat/ksu-uapi5` 到本分支，报告分支名/commit/md5/大小。
