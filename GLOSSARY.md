# 术语表

本仓库的单上下文领域词汇。只收概念，不收实现细节与决策过程；决策记录在 `docs/adr/`。

- **ko** — 内核侧模块。cannon 的 ko 是为本机 4.14 内核自行编译的 KernelSU 系内核驱动，由探针在运行时载入。
- **管理器** — 用户空间的 KernelSU 系 App（主线 KernelSU、BakaSU 等），负责授权、模块管理与界面。
- **管理器版本号** — 管理器 App 的 `versionCode`。只用于展示与更新提示，**不是**内核侧功能的门控条件。
- **uapi 版本** — 内核模块与管理器用户空间之间的接口契约版本（`KERNEL_SU_UAPI_VERSION`）。管理器要求内核侧与自己 **uapi 相等**才进入全功能状态；这是真正的版本门。
- **硬绑定** — ko 与设备内核之间的绑定（ABI、结构布局、构建链）。只有 OTA/换内核才需要重编，与 KernelSU 版本无关。
- **软绑定** — ko 与管理器之间的绑定（uapi 版本、最低内核版本常量）。可通过移植/固定配对来解耦。
- **BakaSU** — 由 ReSukiSU 改名而来的 KernelSU 下游；包名仍沿用 `com.resukisu.resukisu`。
- **探针** — 本项目的运行时漏洞链二进制，负责取得内核读写、载入 ko、de-CFI 与加冕管理器。
- **加冕** — 探针把管理器的 app uid 写入已载入 ko 的 `ksu_manager_uid`，使管理器经 `GET_INFO` 获得 manager 标志、进入全功能状态。
- **加冕 UID** — 当前所选管理器的十进制 app uid，由 host 经 `/data/local/tmp/ksu-manager-uid` 传给探针（`root.sh` / m1s 自动写；手工跑链须自写）。管理器重装导致 uid 变化时，重写该文件并重跑链即可改冠（re-crown），无需重编探针。
