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
