# 05 — 真机验收

Status: ready-for-human
Blocked by: 01, 02, 03, 04
Spec: `.scratch/ksu-uapi5/spec.md` §6

## 任务

由主会话执行，不由并行 implementer 执行（设备独占）：

0. `adb reboot` 清场。
1. 推资产 + 跑链（kernelsu 模）。
2. A 门：首页「工作中」、`isFullFeatured` 真、无「不支持」/uapi 黄条；日志 `crown target uid=10203` + `MANAGER CROWNED`。
3. B 门：授权测试 app、模块 service.sh 执行、应用信息页不崩、超级用户列表可见。
4. C 门：重启后重跑链，授权/模块留存。
5. D 门：连续 3 次 boot/跑链零 panic。
6. 回归：BakaSU release（resukisu 模，uid 10208）跑一次。
7. 回填证据到本票与 `docs/ko-version-decoupling.md`。

## 完成

`Status: resolved`，附日志关键行与结论。

## Comments

- 2026-12-02 第二次 boot 实测（`/data/local/tmp/t37-last.log`），扫描出现两个 INVALID 候选：
  - `P4.5: candidate #0 @...c26014 (off 0x12014) value=4294967295 usage=1 ngroups=0`
  - `P4.5: candidate #1 @...c26370 (off 0x12370) value=4294967295 usage=2 ngroups=0`
  - `P4.5: ksu_manager_uid located by scan @...c26014 (image off 0x12014)`
  旧判据 `usage>=1` + 「取第一个候选」把 10203 写进 `0x12014`（usage=1 的另一个 `group_info`）；真正的 `ksu_manager_uid`（`0x12370`，usage=2）仍是 `INVALID`，管理器显示「不支持」。第一次 boot 只出现一个候选，因此侥幸通过。
- 修复（待复验）：候选 `usage` 下界 1→2；收集全部 INVALID/`want` 候选偏移（最多 8 个、另记总数），`n_target>1` 时打印全部偏移并 `ABORT (zero writes)`，`n_target==1` 才写，`n_target==0` 才走旧 app-uid 唯一/多候选逻辑；判据抽为 host 测试纯函数（`t37_crown_select.h` + `tests/t37_crown_select_test.c`，5 条断言全绿）。探针重编 md5 `a793187c8d2fae4e31c2f508b8e8d5d4`（809096 B）。
- 待复验：清场 reboot 后重跑链，日志应只有 usage=2 的 `0x12370` 被选中并 `MANAGER CROWNED`；若再出现多个 usage>=2 的 INVALID 候选，应看到 `ambiguous, ABORT (zero writes)` 而不是写入。
