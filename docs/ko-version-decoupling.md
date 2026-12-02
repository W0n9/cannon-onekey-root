# KernelSU 版本解耦调研：cannon-onekey 能否像 ghostlock-app 一样免重编

- 状态：调研稿（2026-12-02）；实现记录已回填，见 §10（uapi 5 / 动态加冕已落地，真机验收待 05 票）
- 范围：调研回答「root 能否不跟 KernelSU 版本强绑定」；实现结果回填在 §10
- 结论先行：**不能照搬 ghostlock-app 的零编译路径；但「每版管理器都要重编」也不是必然——真正的绑定是 uapi 版本，不是管理器的版本号。**

---

## 0. TL;DR

1. ghostlock-app（LSPrivilege）之所以「不编译 ko」，是因为它的目标设备全是 **GKI 内核**，管理器 APK 自带各 KMI 的 `kernelsu.ko`，`ksud late-load` 从 APK assets 直接取用并运行时重定位。cannon 是 **4.14 非 GKI**，上游不提供 ko，这条路径物理上不可用。
2. cannon 的 ko 有两层绑定：
   - **硬绑定**：ko ↔ 设备内核（4.14.186 MTK 的结构布局/ABI）。只有 OTA/换内核才必须重编，与 KernelSU 版本无关。
   - **软绑定**：ko ↔ 管理器的 **uapi 版本**（以及最低内核版本常量）。版本号大小只影响提示，不影响 root 功能。
3. 调研时基线：ko 报 `version=32601, uapi=2`，配套管理器 v3.3.0 的 `managerUAPIVersion` 实测也是 **2**（APK 反汇编 `mov w0, #0x2`）。因此配套组合全功能。（2026-12-02 实现后现役 ko 已重建为 uapi 5 / `KSU_VERSION=32680`，见 §10。）
4. 管理器升级时分三种情况：
   - 只变 versionCode、uapi 不变 → **不需要重编**；
   - uapi 抬升 → `isFullFeatured()` 变 false，需要补 supercall 命令并重编。**实测（2026-12-02）：v3.3.0 = uapi 2；最新 release v3.3.1 = uapi 5；main = uapi 6。** 也就是说，从现役 v3.3.0 升到最新 v3.3.1，A 方案（只抬版本号）不够，必须移植 uapi 3→5 的增量；
   - 最低内核版本常量抬到 32601 以上 → 需要抬 ko 的 `KSU_VERSION` 并重编（改动量约 3 字节）。v3.3.1 的 `MINIMAL_SUPPORTED_KERNEL` 仍是 32513，暂未变。
5. 可选方案：**A. 抬常量一次 + 固定配对**（最低成本）；**B. 探针运行时改版本常量**（永久免重编，但动攻击路径）；**C. 完整移植/接 late-load**（不推荐）；**D. 把重编搬进 CI**（消灭「在电脑上手动编」）。

---

## 1. 问题界定：「更新 KernelSU」其实是三件不同的事

| 变化 | 影响面 | 是否必须重编 ko |
|---|---|---|
| 设备 OTA / 换内核 | 内核版本、结构布局、vermagic 全变 | **是**，且探针的 `uname` 硬门会直接拒跑 |
| 管理器 APK 升级（版本号变） | UI、userspace 工具、可能的 uapi | **通常否**；只有 uapi / 最低版本门变化才需要 |
| ko 内核侧源码跟上游 | 超调用实现、hook、SELinux 适配 | **是**（这是主动跟版的选择，不是管理器逼的） |

用户说的「每更新一次 kernelsu 版本就得重编」，落在第二或第三行。要判断是否真的被迫，必须分清是**版本号不等**还是**uapi 不等**。

---

## 2. 两套机制对比

### 2.1 ghostlock-app：ko 由管理器 APK 提供

链路：

1. 漏洞链拿到 root（W1 SELinux / W2 uid 0 / W3 seccomp）；
2. root child 执行 `ksud late-load`：
   - `src/core/attack/ops.cpp:398`：`"$KSUD" late-load $KMI_ARG`
   - `ManagerScanner.kt:23-35`：从已装管理器 APK 的 `nativeLibraryDir` 找 `libksud.so` / `libapd.so`
3. `ksud` 从自己的 APK assets 取 ko：
   - `manager/KernelSU/userspace/ksud/src/late_load.rs:54-57`
     ```rust
     // 3. Get kernelsu.ko from embedded assets
     let ko_name = format!("{kmi}_kernelsu.ko");
     let ko_data = assets::get_asset_data(&ko_name)...
     ```
   - 随后 `ksuinit::load_module` 在内存里做重定位加载（`late_load.rs:59-64`）。

**关键事实**：管理器 APK 内的 ko 只覆盖 GKI KMI。解包 `KernelSU_v3.3.0_32601-release.apk` 的 `libksud.so`，可见内嵌清单：

```
android12-5.10_kernelsu.ko  android13-5.10_kernelsu.ko
android13-5.15_kernelsu.ko  android14-5.15_kernelsu.ko
android14-6.1_kernelsu.ko   android15-6.6_kernelsu.ko
android16-6.12_kernelsu.ko  android17-6.18_kernelsu.ko
```

其支持设备列表也全是 5.10/5.15/6.1/6.6/6.12（`ghostlock-app/docs/kernel_profiles/SUPPORTED_DEVICES_ZH.md`）。**没有 4.14，也没有非 GKI。**

### 2.2 cannon-onekey：探针载入自编 4.14 ko

- 探针跑完漏洞链后，`finit` 载入 `kernelsu.ko`，再做 de-CFI、ARM、加冕（`docs/oneclick-root-guide.md:56`）。
- ko 是 **4.14 非 GKI 自改版**：
  - `assets/ko/src/Makefile:1`：`External-module build for KernelSU v0.9.5 (table-hook variant, cannon 4.14)`
  - `assets/ko/src/uapi_supercall.h:6-15`：显式说明这是把 tiann/KernelSU v3.3.0 的 supercall UAPI「ported onto the 4.14 cannon sys_call_table hook backend」，因为管理器 userspace 是固定二进制，必须保持 `_IOC` 逐位一致。
  - `assets/ko/src/ksu_supercall.c:5-18`：只实现了 v3.3.0 管理器止红卡所需的 3 个命令（`GET_INFO` / `GET_INFO_LEGACY` / `GRANT_ROOT`），其余 21 个命令返回 `-ENOTTY`（等同「驱动早于该命令」）。
- 上游 KernelSU 对非 GKI 的要求是「自己集成并编译内核」（`manager/KernelSU/docs/README_CN.md:23`、`website/docs/zh_CN/guide/how-to-integrate-for-non-gki.md`），官方不提供成品 ko。

### 2.3 为什么不能直接照搬 ghostlock 的 late-load

三个卡点：

1. **KMI 不存在**：`ksud` 用 `get_current_kmi()` 取 `{kmi}_kernelsu.ko`；4.14 不在其 KMI 命名体系内，取不到 asset。
2. **没有 BTF / kallsyms 数据符号**：cannon 的 4.14 无 BTF，kallsyms 也不给数据符号；ghostlock 的运行时重定位依赖 GKI 的 BTF/kallsyms 路径。
3. **即使 repack 也要 PC**：可以把自编 4.14 ko 塞进管理器 APK assets 再重签名，让 `ksud late-load` 加载；但这是「在 PC 上打包」而不是「零电脑操作」，且 4.14 上 `ksuinit` 的加载器是否可用**未验证**（见 §7）。

结论：ghostlock 的「零编译」是 **GKI 生态的红利**，不是通用架构；cannon 无法获得同一红利。

---

## 3. cannon 真正的绑定层

### 3.1 硬绑定：ko ↔ 设备内核（不可解）

外部模块必须匹配目标内核的：
- vermagic / 符号版本；
- `task_struct`、`cred`、`selinux_state`、`policydb` 等结构布局（MTK 4.14 与 OSS 头文件已有实证差异，见 `docs/resukisu-bringup-notes.md:20-22`）；
- CFI/LTO 构建链（vendor clang-r383902）。

这层绑定与 KernelSU 版本无关。**OTA/换内核后必须重编**，探针的 `uname` 门也会拒跑（`docs/oneclick-root-guide.md:56`）。

### 3.2 软绑定：管理器门控（可解耦）

管理器判定逻辑（随包 v3.3.0 与仓库内 vendored 源码树一致的部分）：

| 门 | 位置 | 语义 |
|---|---|---|
| 最低内核版本 | `manager/.../Natives.kt:27` `MINIMAL_SUPPORTED_KERNEL = 32513` | 驱动版本低于此值被判「过低」 |
| 全功能判定 | `Natives.kt:129-131` `isFullFeatured() = isManager && kernelUAPIVersion == managerUAPIVersion && rootAvailable()` | **uapi 必须相等** |
| 安装 ksud | `ui/MainActivity.kt:132` `if (isManager && kernelUAPIVersion == managerUAPIVersion) install()` | **uapi 必须相等才安装 userspace** |
| 新内核提示 | `ui/viewmodel/HomeViewModel.kt:65` `requiresNewKernel = managerUAPIVersion > kernelUAPIVersion` | 仅 uapi 方向决定 |
| 版本号不等 | 只进 UI 状态（`ksuVersion` 展示），不作为功能门 | 提示性 |

**uapi 版本的实际值**：

- 随包管理器 v3.3.0：`libkernelsu.so` 反汇编 `getManagerUAPIVersion` 返回 `mov w0, #0x2` → **uapi 2**；`libksud.so` 版本串也是 `3.3.0 (uapi: 2)`。
- cannon ko：`assets/ko/src/uapi_supercall.h:26` `#define KERNEL_SU_UAPI_VERSION 2` → **uapi 2**。
- 仓库内 vendored 的上游源码树：`manager/KernelSU/uapi/supercall.h:12` `KERNEL_SU_UAPI_VERSION = 4`。
- 上游实测（2026-12-02，`git ls-remote` + 原始文件）：

  | 版本 | `KERNEL_SU_UAPI_VERSION` | 说明 |
  |---|---|---|
  | v3.3.0（现役 APK） | **2** | 与 cannon ko 匹配 |
  | v3.3.1（最新 release） | **5** | 新增：3 = scoped su-session driver fd；4 = `KSU_GET_INFO_FLAG_BUNDLED`；5 = `EVENT_SERVICES` 的 start/skip 结果 |
  | main | **6** | 仍在推进 |

  → **升级到最新管理器不是「抬个版本号」就能解决，而是 uapi 2→5 的增量移植。**

### 3.3 版本号 32601 是怎么来的

上游版本公式：`manager/KernelSU/kernel/Kbuild:120` `KSU_VERSION = 30000 + rev-list count`。cannon 的 ko 构建时以 `KSU_VERSION=32601` 覆盖（`ghostlock-app/.scratch/cannon-root/issues/37-tier2-dryrun.md:322-328`）。

37 号票已实证：从 11872 抬到 32601，产物与基线**仅 `.text` 3 字节不同**（`movz w8,#0x2e60` → `movz w8,#0x7f59`），`.rodata`/`.data`/`.init.text` 0 差异（同文件 `:357-358`）。也就是说，「抬版本号」本身几乎零行为风险。

### 3.4 BakaSU 基线事实（2026-12-02）

- BakaSU 是 ReSukiSU 改名后的 KernelSU 下游（`docs/README.md`: “Formerly known as: ReSukiSU”）。
- 最新 release 仍是 **v4.2.0-rc3 → uapi 4**，与现有 `assets/ko/resukisu.ko` 同源；管理器包名仍默认 `com.resukisu.resukisu`，仅 app 名改为 BakaSU。
- main 分支已到 **uapi 6**，但无正式 tag。
- 官方声明支持 non-GKI 3.4+（Manual Hook），但 4.14 仍需自行集成编译。
- 支持多管理器：官方 KernelSU / KOWSU 管理器可配合 BakaSU 内核工作（产品加分项，不作为本轮验收门）。

---

## 4. 升级时会坏在哪：决策表

| 管理器变化 | 现象 | 是否重编 | 处置 |
|---|---|---|---|
| versionCode 变、uapi 仍为 2、MINIMAL ≤ 32601 | 最多版本提示；root/模块正常 | **否** | 直接用 |
| uapi 抬到 3/4/5 | 红卡、`isFullFeatured()` false、`install()` 不执行 | **是** | 补新 supercall 命令 + 改 `KERNEL_SU_UAPI_VERSION`（v3.3.0→v3.3.1 要补 3、4、5 三项） |
| MINIMAL 抬到 > 32601 | 管理器判「内核版本过低」 | **是** | 抬 `KSU_VERSION`（37# 证明仅 3 字节） |
| 设备 OTA/换内核 | 探针 uname 门拒跑 | **是** | 重新适配 4.14 结构布局并重编 |

**结论**：不是「每版强绑定」，而是「**uapi 纪元绑定 + 设备内核绑定**」。版本号只是显示层。

---

## 5. 方案

### A. 抬 `KSU_VERSION` 到高位，重编一次（最低成本）

- 做法：把 ko 构建参数固定为一个足够高且未来不会低于管理器 MINIMAL 的值（建议与当前管理器 versionCode 同步，并留余量），重编一次入库。
- 收益：未来管理器只要 uapi 不变，**不再因版本号重编**。
- 成本：一次 PC 编译（约 3 字节差异，风险极低）。
- **边界：A 只在管理器 uapi 仍为 2 时成立。** 若目标是 v3.3.1（uapi 5），A 不够，必须走 uapi 增量移植。
- 注意：不要盲目虚高到 99999。上游目前不按版本号做功能门，但未来若新增按版本号探测的能力，虚高会让管理器误以为 ko 支持新命令。**建议「跟随管理器版本号」而不是「永远更大」。**

### B. 探针运行时 patch ko 版本常量（永久免重编）

- 做法：探针已有内核读写、模块基址定位、`.text` NOP 写入（de-CFI）能力；在 finit 后定位 ko 内 `movz w8,#<KSU_VERSION>` 指令并改写。
- 收益：无需重编即可跟随管理器版本号。
- 风险：
  - 指令定位必须唯一且稳定（建议特征字节 + 唯一性校验，找不到就跳过、不 fail）；
  - 属于攻击路径改动，按项目纪律需**设计先行 + 真机门禁 + `cmp_disasm`**；
  - 只解决版本号，**不解决 uapi**。
- 适用：只在 A 仍觉得麻烦、且愿意承担探针风险时选。

### C. 完整移植上游 supercall ABI / 接 `ksud late-load`

- **完整移植**：每次 uapi 抬升都要跟，工作量大，且会持续把 4.14 的结构差异带进来。
- **接 `ksud late-load`**：4.14 无对应 KMI，且无 BTF，未验证可用；即使 repack 也仍需 PC 打包。
- 结论：**不推荐**作为解耦手段。

### D. 把重编搬进 CI（把「手动」变「自动」）

- 做法：GitHub Actions 用缓存的 4.14 kernel out tree + vendor clang，按 tag 构建 ko 并产出 artifact。
- 收益：即使 uapi 变化必须重编，也不再需要「在电脑上手动编」。
- 成本：需要把 kernel out tree / 工具链做成 CI 缓存或容器镜像（体积大，但一次性）。
- 这是对用户原话「每更新一次就得在电脑上重新编译一次」最直接的止痛方案。

### 方案对比

| 方案 | 解决版本号重编 | 解决 uapi 重编 | 动攻击路径 | 一次性成本 |
|---|---|---|---|---|
| A 抬常量+固定配对 | ✅ | ❌ | ❌ | 一次重编 |
| B 运行时 patch | ✅ | ❌ | ✅ | 探针开发+门禁 |
| C 完整移植/late-load | ✅(不彻底) | ✅ | ❌ | 大 |
| D CI 自动编译 | ✅ | ✅ | ❌ | 中（缓存/镜像） |

---

## 6. 推荐路径

以下为 2026-12-02 grilling 已拍板的路线（原始选项见 §5）：

1. **主线先修**：目标 tiann/KernelSU **v3.3.1（uapi 5）**，做 uapi 2→5 增量移植；验收以「首页全绿 + 核心功能 + 跨 boot + 连续 3 次 boot 零 panic」为准，双管理器共存为加分项。
2. **改动面**：优先只动 `assets/ko/src/`；若 v3.3.1 的 scoped fd / `EVENT_SERVICES` 绕不开，再评估探针配合。不重建 v0.9.5 表钩基线。
3. **维护策略**：只在 uapi 变化时立项移植；管理器版本号变化不重编。把 `KSU_VERSION` 固化到目标版本并留余量（一次重编）。
4. **BakaSU**：以最新 release **v4.2.0-rc3（uapi 4）** 为第二模基线，现有 `resukisu.ko` 可直接复用；等 BakaSU 打出正式 uapi 6 tag 再立项移植。主线优先。
5. **不做**：完整移植全部上游命令（C 方案）；不以 `ksud late-load` 作为解耦手段。
6. **待补**：uapi 2→5 的具体命令/字段清单与实现顺序，见 §8（取数已完成）。

### 早期可选方案记录

- **A 抬常量**：只在管理器 uapi 仍为 2 时有效；若目标是 v3.3.1（uapi 5），A 不够，必须走 uapi 增量移植。
- **B 探针运行时 patch**：只改版本号，不解决 uapi；本轮不采用。
- **C 完整移植 / late-load**：不采用。
- **D CI 自动编译**：作为后续把「手动重编」自动化的手段，待移植稳定后再评估。

---

## 7. 未验证事项与风险

1. **v3.3.1（uapi 5）的具体行为未在 cannon 上实测**。本文的 uapi 值来自上游 tag 原始文件；最小版本常量 v3.3.1 仍为 32513。升级前需以目标 APK 的 `libkernelsu.so` 反汇编复核。
2. **uapi 2→5 增量移植的难度未评估**。3（scoped fd）、4（BUNDLED 标志）、5（EVENT_SERVICES）在 4.14 上的实现路径需要单独设计，可能牵动 fd 通道与 init 事件，不是纯常量改动。
2. **`Natives.kt` 的 `MINIMAL_SUPPORTED_KERNEL` 在 vendored 树中已无引用**，可能已被新逻辑取代；v3.3.0 时代它参与 `requiresNewKernel()`（37# 源码级分析）。升级前要按目标版本重新确认。
3. **B 的指令定位**：4.14 ko 是 LTO+CFI 构建，`movz` 可能被合并/重排；需要唯一性校验与失败降级。
4. ~~**探针加冕目标硬编码**：`t37_dryrun.c` 把管理器 uid 写死为 10239，管理器重装换 UID 后无法重冠；需改为动态取值。~~ **已修复（2026-12-02，见 §10）**：改为读 `/data/local/tmp/ksu-manager-uid`（`argv[4]` 回退），支持 re-crown。
4. **repack + `ksud late-load` 在 4.14 上未验证**：`ksuinit::load_module` 依赖 GKI 的 load_info/BTF 路径，4.14 是否可用无证据。
5. **虚高版本号的副作用**：当前上游不按版本号做功能门，但未来版本可能；建议跟版而非虚高。

---

## 8. v3.3.1 取数结果（2026-12-02）

来源：tiann/KernelSU tag **v3.3.1**（commit `0c0fdb96`），与本地 vendored uapi=4 树区分。

### 8.1 「不支持」的真实触发条件

- 文案：`manager/app/src/main/res/values-zh-rCN/strings.xml:10` `home_unsupported = 不支持`。
- 显示分支：`HomeMaterial.kt:215-218` / `HomeMiuix.kt:408-420`：
  `ksuActive = state.ksuVersion != null`；`ksuVersion = if (isManager) Natives.version else null`（`HomeViewModel.kt:49-51`）。
- **所以「不支持」⟺ `Natives.isManager == false`**，与 uapi 是否相等无关；uapi 不等只产生黄条（`HomeViewModel.kt:65`、`HomeMaterial.kt:107-114`）并让 `isFullFeatured()` 为 false。
- `is_manager()`（`manager/app/src/main/cpp/ksu.cc:136-142`）：GET_INFO 成功且 `version > 0` 时，**只看 `flags` bit1 `KSU_GET_INFO_FLAG_MANAGER`**；GET_INFO 失败才回退 legacy prctl。
- cannon ko 的 bit1 由 `is_manager()` 决定（`assets/ko/src/ksu_supercall.c:464-485`、`manager.h:16-19`：`ksu_manager_uid == current_uid`）。
- **推论：v3.3.1 显示「不支持」的首要嫌疑不是 uapi，而是加冕/UID 时序**——装/重装管理器后没有重启并重跑探针，`ksu_manager_uid` 仍是旧值。这必须先复现确认，再谈移植。
- **现场实证（2026-12-02，设备在线）**：
  - `me.weishu.kernelsu` v3.3.1 → uid **10203**
  - `com.resukisu.resukisu` v4.2.0-rc3 → uid **10208**
  - `/data/local/tmp/t37-last.log` 的上次加冕：`ksu_manager_uid == 10239 VERIFIED`（旧 v3.3.0 的 uid）
  - `/proc/modules` 已有 `kernelsu` 驻留
  → 「不支持」= `isManager=false`，直接原因是 ko 里的 `ksu_manager_uid` 仍是 10239，与新管理器的 10203 不匹配。
- **重跑链也无法自动改冠（2026-12-02 实测）**：探针的加冕目标是**硬编码 10239**（`t37_dryrun.c:2115` 扫描过滤、`:2158` 写入值、`:2273` 回读校验）。当 `cur == 10239` 时直接 `already crowned — skip write`，不会改写成 10203。这是与 uapi 并列的**第二处硬编码耦合**：管理器重装换 UID 后，必须重编探针（或改成动态取值）才能重冠。本次 `./scripts/root.sh` 实跑日志：`P4.5: cur=10239` → `already crowned — skip write` → 管理器仍「不支持」。

### 8.2 uapi 2→5 的真实增量

**没有任何新 `KSU_IOCTL_*` 编号或 struct 布局变化。** `git diff v3.3.0 v3.3.1 -- uapi/supercall.h` 只有注释、flag、event：

| uapi | 增量 | 是否需要新命令 |
|---|---|---|
| 3 | scoped su-session driver fd：`[ksu_driver_su]` + `KSU_DRIVER_PERMISSION_SU_SESSION`；既有 `GET_WRAPPER_FD` / `DISABLE_ESCAPE_TO_ROOT` 放行 | 否，改既有命令的权限语义 |
| 4 | `KSU_GET_INFO_FLAG_BUNDLED`（bit4），仅内置 LKM 置位；4.14 上 `lkmMode` 为 null，管理器根本不读 | 否 |
| 5 | `EVENT_SERVICES = 4`：`REPORT_EVENT` 首次返回 1（start）、重复返回 0（skip）；`EVENT_POST_FS_DATA` 复位 | 否，复用既有 `REPORT_EVENT` |

- `ksu_get_info_cmd` 字段/大小与 uapi 2 完全一致（4×`__u32`），**不存在误读风险**。
- ksud 的 `ensure_uapi_version_matched()`（`userspace/ksud/src/ksucalls.rs:202-211`）是**严格相等**：uapi 不等时，模块安装/action、post-fs-data、services、boot-completed 全部提前 bail/skip。这是「升管理器后模块不工作」的直接原因。
- 若 ko 谎报 uapi=5 但不实现 `EVENT_SERVICES`：ksud 不再提前退出，模块安装/action 可继续；service 阶段会因 `REPORT_EVENT` 返回 0 被跳过；`GET_WRAPPER_FD` 缺失只影响 su 的 tty 包装，不致命。
- `MINIMAL_SUPPORTED_KERNEL` 在 v3.3.1 全树已无任何引用（仅声明于 `Natives.kt:27`）；旧 `requireNewKernel()` 已删除。

### 8.3 最小实现清单（按对验收门禁的必要性排序）

1. **修 `isManager` 的加冕来源**：把探针的硬编码 10239 改为动态目标（argv/配置文件/从 `packages.list` 读取当前管理器 uid）；确保 v3.3.1 管理器（10203）能被加冕，GET_INFO/LEGACY 置 bit1。
2. **uapi 常量 5**：`assets/ko/src/uapi_supercall.h:26` 改 5；GET_INFO 应答 `uapi_version=5`。
3. **`REPORT_EVENT` 的 `EVENT_SERVICES=4`**：首次 1、重复 0；`EVENT_POST_FS_DATA` 复位 `services_started`。否则 service 阶段被跳过。
4. **`KSU_VERSION` 固化**：匹配 v3.3.1（32680）并留余量，避免版本号提示；一次重编。
5. 可选：uapi 3 的 su-session fd / `GET_WRAPPER_FD` / `DISABLE_ESCAPE_TO_ROOT`（只影响 su 的 tty 包装）；uapi 4 BUNDLED（4.14 不读，可不做）。
6. **已实现、无需补**：cannon ko 的 ioctl 分发表（`assets/ko/src/ksu_supercall.c:563-625`）已覆盖 uapi 2 的 `CHECK_SAFEMODE`、`GET/NEW_GET_ALLOW_LIST`、`UID_GRANTED_ROOT`、`UID_SHOULD_UMOUNT`、`GET_MANAGER_APPID`、`GET/SET_APP_PROFILE`、`GET/SET_FEATURE`；`ksu_supercall.c:8-18` 的「只实现 3 个命令」是过期注释。分发表仅缺 uapi 3 的 `GET_WRAPPER_FD` / `DISABLE_ESCAPE_TO_ROOT`（`default` 返回 `-ENOTTY`）。



## 9. 参考与证据

### cannon-onekey

- `assets/ko/src/Makefile:1` — ko 是 v0.9.5 表钩变体，面向 cannon 4.14
- `assets/ko/src/uapi_supercall.h:6-26` — v3.3.0 UAPI 移植、`KERNEL_SU_UAPI_VERSION 2`
- `assets/ko/src/ksu_supercall.c:5-18` — 只实现 3 个 supercall 命令
- `docs/oneclick-root-guide.md:56,67` — 探针全链与验收版本
- `docs/resukisu-bringup-notes.md:20-32` — 4.14 MTK 结构布局差异、双管理器矩阵
- `manager/KernelSU/uapi/supercall.h:12` — 仓库内 vendored 树 uapi = 4
- 上游 tag 实测（2026-12-02）：v3.3.0 = 2、v3.3.1 = 5、main = 6
- `manager/KernelSU/kernel/Kbuild:120` — `KSU_VERSION = 30000 + rev-list count`
- `manager/KernelSU/docs/README_CN.md:23` — 非 GKI 需自行编译

### 管理器门控（仓库内 vendored 源码树）

- `manager/KernelSU/manager/app/src/main/java/me/weishu/kernelsu/Natives.kt:27,129-131`
- `manager/KernelSU/manager/app/src/main/java/me/weishu/kernelsu/ui/MainActivity.kt:132`
- `manager/KernelSU/manager/app/src/main/java/me/weishu/kernelsu/ui/viewmodel/HomeViewModel.kt:65`

### ghostlock-app（对照）

- `app/src/main/kotlin/org/lsposed/lsprivilege/data/ManagerScanner.kt:23-35`
- `src/core/attack/ops.cpp:398`
- `manager/KernelSU/userspace/ksud/src/late_load.rs:54-64`
- `docs/kernel_profiles/SUPPORTED_DEVICES_ZH.md` — 支持设备均为 GKI
- 解包 APK：`KernelSU_v3.3.0_32601-release.apk` 的 `lib/arm64-v8a/libksud.so` 内嵌 KMI 清单

### 历史实证

- `ghostlock-app/.scratch/cannon-root/issues/37-tier2-dryrun.md:317-358` — 版本号 11872→32601 仅 3 字节差异；红卡分类与 uapi 定谳
- 同文件 `:428-430` — `GET_INFO` 实测 `version=32601 flags=0x1 uapi_version=2`

### 可复现命令

```sh
# 管理器 uapi 常量（随包 APK）
unzip -o KernelSU_v3.3.0_32601-release.apk 'lib/arm64-v8a/*' -d /tmp/ksuapk
llvm-objdump -d /tmp/ksuapk/lib/arm64-v8a/libkernelsu.so | grep -A2 getManagerUAPIVersion
# -> mov w0, #0x2

# 内嵌 KMI 清单
strings /tmp/ksuapk/lib/arm64-v8a/libksud.so | grep '_kernelsu\.ko'

# 上游各 tag 的 uapi（2026-12-02 实测）
for t in v3.3.0 v3.3.1 main; do
  echo -n "$t: "
  curl -s "https://raw.githubusercontent.com/tiann/KernelSU/$t/uapi/supercall.h" \
    | grep -oP 'KERNEL_SU_UAPI_VERSION = \K\d+' | head -1
done
# -> v3.3.0: 2, v3.3.1: 5, main: 6
```

---

## 10. 实现记录（2026-12-02）

主线 v3.3.1（uapi 5）与动态加冕已落地，分支 `feat/ksu-uapi5`。**真机验收（05 票）尚待执行；在此之前本节只是源码/构建状态，不是设备验证结论。**

### 10.1 commits

| commit | 内容 |
|---|---|
| `8add99f` | 探针加冕 UID 动态化：读 `/data/local/tmp/ksu-manager-uid`（十进制 app uid，`argv[4]` 回退），校验 10000–99999，缺失/非法打 `FATAL: manager uid missing` 拒跑；支持 `re-crown old=<旧> new=<新>` |
| `1e0703d` | ko uapi 5 适配：`KERNEL_SU_UAPI_VERSION` 2→5；`EVENT_SERVICES=4` 一次性语义（`POST_FS_DATA` 复位）；默认 `KSU_VERSION=32680`；重建 `kernelsu.ko` |
| `febf712` | host/app UID 传递：`root.sh` 按 mode 取 `dumpsys package` 的 `userId` 写文件、取不到即 die；m1s 跑链前同样写；同步 `MD5_PROBE` 与完成提示版本串（32680-5） |

### 10.2 新资产

| 文件 | md5 | 大小 |
|---|---|---|
| `assets/probe/bin/t37_dryrun3` | `a793187c8d2fae4e31c2f508b8e8d5d4` | 809096 B |
| `assets/ko/kernelsu.ko` | `e6d8c7b75b3eea87b91e04bc7439a1aa` | 3697688 B |

- ko 报 uapi 5、`KSU_VERSION=32680`；vermagic 保持 `4.14.186-perf-00243-g9a0d96109bda`。
- `assets/ko/resukisu.ko`（`96aa20363a9b6e28bad30192f3a4be84`）与 `ksu-hook-set`（`0x1F`）未变。

### 10.3 探针加冕实现细节

spec §4.1 已按实际实现回填；关键事实：

1. **扫描过滤放宽**：接受任意合理 app uid（`t37_is_app_uid(v)`），优先 `KSU_INVALID_UID`/`want`，旧 app uid 候选单独计数。原因：改冠时槽位里是**旧** uid，按字面 `v != INVALID && v != want` 过滤会永远找不到该槽，无法执行 re-crown；`usage`/`ngroups` 判别式继续负责排除近似值。
2. **`usage` 判据收紧为 `>=2`**：真 `root_groups` 在 boot 时 `usage=2`；第二次 boot 实测 `0x12014` 是 `usage=1` 的另一个 `group_info`，旧规则 `usage>=1` 把它当成首个 INVALID 候选并写入 10203，而真正的槽（`0x12370`，`usage=2`）仍是 `KSU_INVALID_UID`，管理器继续「不支持」。现在 `usage < 2`、`usage > 4096`、`ngroups != 0`、`usage` 读取失败均跳过。
3. **多目标 abort**：不再「取第一个」INVALID/`want` 候选。收集所有通过判据的 INVALID/`want` 偏移（最多 8 个、另记总数）；`n_target > 1` 时打印全部偏移并 `ABORT (zero writes)`，不写任何槽；`n_target == 1` 才写。`n_target == 0` 时才走旧 app-uid 路径：恰好 **1 个**才改冠，多于 1 个打印全部偏移并 `ABORT (zero writes)`。
4. **纯函数 + host 测试**：候选判据/选择抽为 `assets/probe/t37_crown_select.h`（不依赖设备 syscall），`assets/probe/tests/t37_crown_select_test.c` 用固定候选集覆盖五条回归断言（含双 INVALID usage=1+2 选 usage=2、双 usage>=2 INVALID abort）。
5. **页别名预值校验为 `w_al == cur`**：首次加冕两通道均为 `KSU_INVALID_UID`，改冠时为旧 app uid；实现比较两通道与**当前值 `cur`** 相等，保持「写入前双通道一致」的原有安全语义。
6. **命名常量**：探针以 `KSU_INVALID_UID`（`0xffffffffu`）表示未加冕，与 ko `manager.h` 同义；内部变量 `mu_old_uid` / `uid_res` 明确语义。

### 10.4 ko 构建的 vermagic 修复

ko 用厂商 clang-r383902 + 现有 4.14 out tree 重建后，vermagic 与目标内核串不一致；用 `fix_vermagic.py` 做**等长替换**修正，最终 `modinfo` 为 `vermagic: 4.14.186-perf-00243-g9a0d96109bda preempt mod_unload modversions aarch64`（见 `1e0703d` 提交说明）。

### 10.5 真机验收（2026-12-02，A–D 已过）

- **boot 1**（首次修复后）：候选 `0x12370` 唯一，`crown target uid=10203 (source=file)` → `MANAGER CROWNED`；管理器「工作中 32680-5」；超级用户列表（GKD ROOT、UMOUNT 项）留存；模块安装成功；应用信息页正常。
- **boot 2**：探针扫描出现两个 INVALID 候选（`0x12014 usage=1`、`0x12370 usage=2`），旧判据取第一个导致管理器「不支持」。已由 `b0ca7c6` 修复（`usage>=2` + 多目标 abort）。
- **boot 3**（修复后）：`0x11160/0x11180 value=32680 usage=0` 被排除，`0x12370 INVALID usage=2` 唯一命中；`MANAGER CROWNED`、`ARMED`、`ROUND OK`；管理器「工作中 32680-5」；超级用户列表与授权留存；应用信息页正常。
- **零 panic**：boot 1/2/3 均无内核 panic；驻留探针进程 0% CPU（S 状态）。
- **已知边界**：`service.sh` 在当前 late-load 流程中无 `ksud services` 调用者，`EVENT_SERVICES` 已实现但未被执行；模块安装/加载正常。
- **BakaSU/reSukiSU 回归（2026-12-02）**：`root.sh resukisu` 写入 uid 10208；第二模 `.data` 仅 1 个 INVALID 候选（`off 0x1e9b0 usage=63`），`MANAGER CROWNED`、`ROUND OK`；ReSukiSU 管理器「工作中 / Built-in / 越狱模式」，驱动 `35186/4`。随后切回 kernelsu，`0x12370 usage=2` 唯一命中，管理器恢复「工作中 32680-5」。
- **发布侧（2026-12-02）**：m1s v7.1 已由 CI 发布（`m1s-v7.1.apk`，md5 `0e0802cb5ea4c0e71c2d0a035c58d079`，3,869,709 B）；`assets/manager-apk/` 已补 KernelSU v3.3.1 APK（`c8d438ea5948522bfb5911da6ff3d91e`）。B 形态真机复验由用户人工验证通过（06 票 resolved）。
