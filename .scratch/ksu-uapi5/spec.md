# spec: KernelSU v3.3.1（uapi 5）与动态加冕

- 状态：待用户确认
- 日期：2026-12-02
- 关联调研：`docs/ko-version-decoupling.md`

## 1. 目标

让 cannon（Redmi Note 9 5G，4.14.186 MTK）在安装 **主线 KernelSU v3.3.1（manager 32680，uapi 5）** 后：

1. 管理器首页恢复「工作中」，不再显示「不支持」；
2. `isFullFeatured()` 为真，无 uapi 黄条/红卡；
3. root 授权、模块加载与 service 阶段脚本可用；
4. 管理器装/重装导致 UID 变化时，**无需重编探针**即可重新加冕。

## 2. 已定决策（grilling 2026-12-02）

| 决策 | 结论 |
|---|---|
| 目标管理器 | 主线 v3.3.1（uapi 5）先行；BakaSU 以 release v4.2.0-rc3（uapi 4）为基线，等正式 uapi 6 tag 再立项 |
| 改动面 | 优先只动 ko + 探针；不重建 v0.9.5 表钩基线 |
| 维护策略 | 只在 uapi 变化时移植；版本号变化不重编 |
| 加冕 UID | 外部传入（Q13-A）：host 取当前管理器 UID，探针动态读取 |
| 验收门禁 | 首页全绿 + 核心功能 + 跨 boot + 连续 3 次 boot 零 panic；双管理器共存为加分项 |

## 3. 根因（已实证）

1. `不支持` ⟺ `Natives.isManager == false`；`isManager` 只看 `GET_INFO.flags` bit1（`KSU_GET_INFO_FLAG_MANAGER`），与 uapi 无关。
2. 现场：v3.3.1 → uid **10203**；ko 内 `ksu_manager_uid` 仍为 **10239**（旧 v3.3.0）。
3. 探针加冕目标**硬编码 10239**，`cur == 10239` 时直接 `skip write`（`t37_dryrun.c:2115/2158/2273`），所以重跑链无法改冠。
4. v3.3.1 的 uapi 2→5 **无新 ioctl/struct**：只需 uapi 常量、`EVENT_SERVICES=4` 语义、`KSU_VERSION`；uapi 3 的 su-session fd 可选。

## 4. 改动清单

### 4.1 探针 `assets/probe/t37_dryrun.c`

- 新增管理器 UID 来源：
  - 优先读 `/data/local/tmp/ksu-manager-uid`（十进制文本）；
  - 缺失时可选 `argv[4]`；
  - 两者都没有 → 打 `FATAL: manager uid missing` 并退出，不跑链。
- 校验 UID 为合理 app uid（`10000..99999`），拒绝 `0xffffffff`（探针内命名常量 `KSU_INVALID_UID`，与 ko `manager.h` 同义）。
- 扫描过滤：在模块映射内按 4 字节步长扫描，接受 `KSU_INVALID_UID`、`want` 以及**任意合理 app uid**（`t37_is_app_uid`）。原因：改冠时槽位里是**旧** manager uid，若按 `v != INVALID && v != want` 过滤会永远找不到该槽位。
- 候选判别式：每个候选必须同时满足紧邻的 `root_groups.usage ∈ [2,4096]` 且 `ngroups == 0`；INVALID/`want` 候选优先作为写入槽位。`usage` 下界从 1 收紧到 2：真 `root_groups` 在 boot 时 `usage=2`，而第二次 boot 实测 `0x12014` 是 `usage=1` 的另一个 `group_info`——旧规则把它当成首个候选并误写，真正的 `ksu_manager_uid`（`0x12370`，`usage=2`）仍为 INVALID，管理器因此显示「不支持」。
- 多候选处理：收集**所有**通过判别式的 INVALID/`want` 候选偏移（最多记录 8 个、记录总数）。`n_target > 1` 时打印全部偏移并 `ABORT (zero writes)`，不写任何槽；`n_target == 1` 才写；`n_target == 0` 时才走旧 app-uid 的「唯一 1 个才改冠、多于 1 个打印全部偏移并 ABORT」逻辑。
- 候选选择逻辑抽为纯函数 `assets/probe/t37_crown_select.h`，host 测试 `assets/probe/tests/t37_crown_select_test.c` 固定候选集覆盖：usage=1+usage=2 双 INVALID 选 usage=2、双 usage>=2 INVALID abort、INVALID+旧 uid 选 INVALID、双旧 uid abort、仅 usage=1 INVALID 不命中。
- 写入目标：`want`；回读校验：`v32 == want`。
- 页别名预值校验：模块映射读值 `cur` 与线性别名读值 `w_al` 必须相等（`w_al == cur`）；首次加冕两者均为 `KSU_INVALID_UID`，改冠时两者均为旧 uid。
- 允许**改冠**：当 `cur` 是合理 app uid 且 `!= want` 时，打印 `re-crown old=%u new=%u` 后继续经上述页别名校验写入；`cur` 为其他非 INVALID 值仍按布局漂移中止。
- 日志新增：`P4.5: crown target uid=%u (source=file|argv)`。
- 更新过期注释（含 10239 的说明）。

### 4.2 ko `assets/ko/src/`

- `uapi_supercall.h:26`：`KERNEL_SU_UAPI_VERSION` `2` → `5`。
- `ksu_supercall.c` 的 `do_report_event()`：
  - 增加 `static bool services_started`；
  - `EVENT_POST_FS_DATA(1)` 时复位 `services_started=false`；
  - `EVENT_SERVICES(4)`：首次返回 `1`，重复返回 `0`；
  - 其余事件保持返回 `0`。
- `Makefile`：`KSU_VERSION` 默认改为 `32680`（与 v3.3.1 管理器的 versionCode 精确匹配；uapi 不变时版本号变化不触发重编）。构建命令仍可覆盖。
- 更新 `ksu_supercall.c:5-18` 的过期「只实现 3 个命令」注释。
- 产物：`assets/ko/kernelsu.ko`。

### 4.3 Host 脚本

- `scripts/root.sh`：
  - 按 mode 选包名：`kernelsu → me.weishu.kernelsu`，`resukisu → com.resukisu.resukisu`；
  - `dumpsys package <pkg> | grep -oE 'userId=[0-9]+' | cut -d= -f2 | awk '$1>=10000 && $1<=99999' | head -1` 取 UID（跳过 sharedUser 的 `userId=1000` 等非 app uid）；
  - 取不到 → `die`；
  - 写入 `/data/local/tmp/ksu-manager-uid`；
  - 更新 `MD5_PROBE`。
- `scripts/install.sh`：更新 `MD5_PROBE`；可选：install 时提示由 root.sh 写 UID。
- `app/m1s/app/src/main/java/com/ghostlock/m1s/M1sService.java`：
  - `scriptFor(mode)` 在启动探针前，按 mode 取当前管理器 UID 并写文件；
  - 更新完成提示的版本串（32680-5）；
  - 内嵌资产 `assets/t37_dryrun3` 与 md5 同步更新（若改 APK）。

### 4.4 文档与资产表

- `README.md` / `README_ZH.md` 的 md5 表（探针、ko）。
- `docs/oneclick-root-guide.md`（TL;DR 增加 UID 文件要求）。
- `docs/resukisu-bringup-notes.md`（加冕 UID 动态化）。
- `docs/m1s-shizuku-validation.md`。
- `docs/ko-version-decoupling.md`（实现结果回填）。
- `GLOSSARY.md`（如新增术语）。

## 5. 构建

### 5.1 探针（静态 aarch64）

```sh
cd assets/probe
/home/w0n9/Android/Sdk/ndk/29.0.14033849/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android21-clang \
  -Os -static -pthread -s -o /tmp/t37_dryrun3.new t37_dryrun.c
file /tmp/t37_dryrun3.new   # 期望：ARM aarch64, statically linked
```

已用同一命令验证可编译（未加 `-Os -s` 时 2.57MB；加后应更小）。

### 5.2 ko（厂商 clang + 现有 out tree）

已知可用链（37 号票 r71）：

```sh
make -C /home/w0n9/kernel-src/cannon-out-lto \
  M=<ko-src> ARCH=arm64 \
  CROSS_COMPILE=<aarch64-linux-gnu-> \
  CC=/home/w0n9/kernel-src/clang-383902/clang-r383902/bin/clang \
  CLANG_TRIPLE=<aarch64-linux-gnu-> \
  LD=/home/w0n9/kernel-src/clang-383902/clang-r383902/bin/ld.lld \
  HOSTCC="cc -B/usr/bin/" KSU_VERSION=32680 modules
```

- `<ko-src>` 优先用已知工作树 `/home/w0n9/kernel-src/ksu095-cfi`；把 4.2 的三处改动同步进去，构建后把 `kernelsu.ko` 拷回 `assets/ko/`，再把同一改动镜像回 `assets/ko/src/`。
- 构建后校验：`modinfo`、md5、尺寸；与旧 ko 做 section 级 diff，确认 `.text` 差异只来自新增代码/常量。

## 6. 验证顺序

0. **清场**：`adb reboot`（清 parked 探针、卸载已驻留 ko）；确认设备在线。
1. **构建自证**：探针 `file`/md5；ko `modinfo`/md5；源与构建树三文件逐字一致。
2. **推送与跑链**：`./scripts/install.sh` → `./scripts/root.sh`（kernelsu）。
3. **A 门**：管理器首页「工作中」、`isFullFeatured` 真、无「不支持」/无 uapi 黄条；日志有 `crown target uid=10203` + `MANAGER CROWNED`。
4. **B 门**：授权一个测试 app；安装模块并确认加载；应用信息页不崩；超级用户列表可见。注：当前 late-load 流程没有 `ksud services` 调用者，`service.sh` 执行不作为本轮门禁（`EVENT_SERVICES` 语义已实现，待未来调用方）。
5. **C 门**：重启 → 重跑链 → 授权与模块仍留存；新 UID 文件生效。
6. **D 门**：连续 3 次 boot/跑链零 panic；pstore 无新内核 panic。
7. **回归**：切 `resukisu` 模（BakaSU release v4.2.0-rc3，uid 10208）跑一次，确认动态 UID 对两模都有效、绿标记不退化。
8. **收尾**：更新 md5 表/文档；如需发布，m1s 版本号 +1 并打 tag 走 CI。

## 7. 风险与边界

- 探针改冠写入必须保留现有三重校验（页别名逐字节相等）；`cur` 为非 app uid 时仍中止。
- `do_report_event` 的 `services_started` 是模块内静态量；`EVENT_POST_FS_DATA` 必须复位，否则软重启后 service 阶段被跳过。
- `KSU_VERSION=32680` 精确匹配；未来同 uapi 的更高版本管理器可能显示版本提示，但不影响功能门（门是 uapi）。
- uapi 3 的 su-session fd 不做：只影响 `su` 的 tty 包装，有降级路径。
- BakaSU main（uapi 6）不在本次范围；等正式 tag。
- 本次不承诺「永远不重编」：uapi 变化仍需移植；承诺的是「管理器版本号/UID 变化不再触发重编」。
