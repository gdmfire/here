# HERE RISC-V 课程实验 2–7

验证日期为 2026-12-10（北京时间）。基础任务六章均为**实现完成且验证通过**。完整命令输出位于 `logs/course/`。表中的标记来自实际运行。

| 章 | 实际验收结果 | 日志 | 提交与标签 |
|---|---|---|---|
| 2 | 独立 ELF 输出 `PACKED DECODE PASS`，HERE 记录 `Executed PADD8` 和 `Executed PSUB8`。Rust 测试核对指令、R 型操作数与长度。 | `ch2-run.log`、`ch2-emulator.log`、`ch2-full-test.log` | `d9b54c7` · `ch2` |
| 3 | Rust 覆盖满字宽、进借位隔离、源目标重合、x0、寄存器依赖、PC 和退休计数。C 输出 `PACKED GOLDEN PASS (1040 comparisons)`。 | `ch3-test.log`、`ch3-run.log` | `0181a62` · `ch3` |
| 4 | `MONITOR PASS`。实测任务切换 27 次，两个计算任务各获 11 次定时抢占，唤醒 1 次，主动退出 3 次，非法指令恢复和终止各 1 次。 | `ch4-run.log` | `b63ef40` · `ch4` |
| 5 | Linux 驱动 `virtio_rng.0`，从 `/dev/hwrng` 读取 32 字节。PLIC 源 1 在该次运行累计 9 个中断。Rust 测试覆盖正常 DMA、只读描述符、错误访问、ACK 和复位。 | `ch5-linux.log`、`ch5-test.log` | `aa78337` · `ch5` |
| 6 | OpenSBI 1.5.1 启动 Linux 6.18.2 和 BusyBox。内核识别 32 MiB 的 `/dev/vda`，只读挂载 ext4 并执行静态 RV64 ELF。客户程序输出问候语，随后卸载，系统正常关机。 | `ch6-linux.log`、`ch6-disk.log` | `39f5919` · `ch6` |
| 7 | `RVV DOT PASS (75 cases)`、`RVV GEMM PASS (4 matrices, 64 entries)`。课程筛选命令 `cargo test vector_op` 通过 66 项。 | `ch7-run.log`、`ch7-vector-test.log`、`ch7-disassembly.log` | `c03edae` · `ch7` |

课程核对依据为 [第 2 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch2/) · [第 3 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch3/) · [第 4 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch4/) · [第 5 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch5/) · [第 6 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch6/) · [第 7 章](https://heu-cs-dphd.github.io/projects/emu-exp-2026/ch7/)。

## 环境与回归

- WSL2 Ubuntu 24.04.5，Linux `6.6.114.1-microsoft-standard-WSL2`，x86_64。仓库目录为 `/home/guodingmeng/projects/here`。
- Rust 1.101.0-nightly（`92ffebece`），Cargo 1.101.0-nightly（`cad07cf8e`）。仓库没有项目 toolchain 文件，使用已配置的 nightly 和仓库的 `.cargo/config.toml`。交叉工具链是 RISC-V GCC 15.1.0、GNU Binutils 2.45。另用 GNU Make 4.3、DTC 1.7.0 和 e2fsprogs 1.47.0。
- 初始 `master` 为 `7cd34e2`。`ch0` 指向 `82c0c8a`。工作区起始已有 `calculator.c` 和 Makefile 中的 `calculator` 目标，两者均保留在工作区。课程提交只包含实验相关改动。
- `riscv-tests` 子模块为 `b5ba870`，已检测到编译好的 ISA 测试 ELF。新检出如需从源码复现，先 `git submodule update --init --recursive`，并按仓库 `README.md` 构建子模块测试。
- 第 2 章修改前，`cargo test --offline --features custom-instr` 通过 317 个库测试、10 个 CLI 测试、8 个 ISA 测试组，原有自定义显示示例测试忽略 1 项。最终 `cargo test` 通过 319 + 10 + 8，`cargo test --features custom-instr` 通过 321 + 10 + 8，仍有该原有忽略项。两轮零失败。默认构建、release 构建、整仓格式检查及独立输出目录的裸机构建均已执行。
- 全部客户 ELF 使用单独的构建目标。清洁裸机构建证据见 `fresh-make.log`。Git 状态见交付包内的 `git-state.log` 和 `git-push.log`。

## 第 2、3 章

`data/instr_dict_custom.json` 用 `custom-0` R 型编码，opcode 为 `0x0b`，funct7 为 0，两个 funct3 分别为 1、2。对三个指令字典的 mask/match 做了交集检查。此前的示例占据 funct3 为 0 的槽位。现有 `build.rs` 和译码表已经按 feature 加载自定义字典。后端通过 `ExecTrait` 计算并经 `exec_arith` 写回与退休，每种指令每进程记录一次执行日志。

XLEN 内每个 8 位通道独立取模 256。通道数在 RV32 为 4、RV64 为 8。`custom_ops.h` 对应的 C API 用 `uintptr_t` 表达 XLEN。Rust 用固定种子生成 128 对随机输入，裸机程序另测 512 对和 8 对边界输入。R 型编码和 C API 定义了 RV32 语义，实际验收覆盖 RV64。仓库当前的 `custom-instr` feature 选择 RV64，另行检查 RV32-only 时遇到现有 MMU 类型和位宽错误，见 `rv32-check.log`。

```sh
cargo build
cargo build --features custom-instr
cargo test --features custom-instr
make -C test_resources
timeout 30 script -q -e -c 'cargo run --features custom-instr -- test_resources/bin/packed_decode.elf --loglevel=info' /dev/null
rg 'Executed (PADD8|PSUB8)' logs/emulator_rCURRENT.log
timeout 30 script -q -e -c 'cargo run --features custom-instr -- test_resources/bin/packed_golden.elf' /dev/null
```

终端外用 `script` 提供 PTY。通过条件分别是 `PACKED DECODE PASS` 和 `PACKED GOLDEN PASS`。裸机程序通过现有 MMIO 关机，所以自动化验收应检查 UART 的通过标记。

## 第 4 章

`test_resources/src/monitor.c` 和 `monitor_entry.S` 实现 M-mode monitor。独立 M 栈通过 `mscratch` 进入 trap，保存全部 GPR、mstatus 和 mepc。四个 U-mode 测试任务验证字符输出、休眠、启动和退出。CLINT 中断驱动 round-robin，并按照睡眠期限重新编程。两个 U-mode 非法 CSR 指令都验证 `mcause=2` 和 `mtval=0x300022f3`，并分别核对故障点地址后恢复或终止。HERE 当前的 WFI 等价于 NOP，空闲任务用 WFI 等待，模拟器继续推进时钟。课程进阶的优先级 RTOS 调度未实现。

```sh
make -C test_resources
timeout 30 script -q -e -c 'cargo run -- test_resources/bin/monitor.elf --max-cycles 2000000' /dev/null
```

## 第 5、6 章

第 5 章选用 VirtIO-RNG。复用 `VirtIOMMIO` 和 PLIC，Modern MMIO transport 位于 `0x10001000`、IRQ 1。宿主随机源只在设备初始化时为 ChaCha20 取种。Doorbell 后同步完成短请求，先写客户缓冲区和 used ring，再发布 ISR。Linux 使用镜像中的 virtio-rng 驱动。该镜像第一次验证时静态 `/dev` 缺少节点，已根据 sysfs 设备号自动补建后复测通过。

第 6 章在第二个 transport `0x10002000`、IRQ 2 添加 VirtIO-Block，保留 BusyBox initramfs 作为根。宿主通过 `mkfs.ext4 -d` 将静态 ELF 注入新盘。脚本拒绝覆盖现有镜像。客户程序以 Linux 的 write 和 exit 系统调用运行。Alpine Rootfs、apk 与其他发行版属于进阶，未部署。

已有验证用镜像在 `tmp/course/linux-busybox-rv64gc.bin`，SHA-256 为 `edd320d80d5c05175c899b9328ee11809226459271ea76eaef59efd4328c178b`。这是发布版 raw payload。启动时 DTB 由 HERE 放到默认地址 `0x9f000000`。来源为 [HERE Prebuilt Linux kernels](https://github.com/here-emulator/here/releases/tag/prebuilt-kernels)。

```sh
mkdir -p tmp/course
# 已有课程镜像时直接使用仓库内的文件
if [ ! -s tmp/course/linux-busybox-rv64gc.bin ]; then
    curl -fL --connect-timeout 10 --max-time 180 \
      https://github.com/here-emulator/here/releases/download/prebuilt-kernels/linux-busybox-rv64gc.bin \
      -o tmp/course/linux-busybox-rv64gc.bin
fi
DTC=dtc
# 当前工作区也可以使用 DTC=tmp/course/dtc-root/usr/bin/dtc
cargo build --release
cargo test test_virtio_rng
"$DTC" -i dts -I dts -O dtb -o tmp/course/virt-rng.dtb dts/virt-rng.dts
python3 doc/course/linux_console.py --guest-command "$(cat doc/course/check_rng.sh)" -- \
    target/release/here tmp/course/linux-busybox-rv64gc.bin \
    --dtb=tmp/course/virt-rng.dtb --device=virtio-rng

# 如果要重做磁盘，指定一个新文件名
if [ ! -e tmp/course/ch6-disk.img ]; then
    sh doc/course/make_linux_disk.sh tmp/course/ch6-disk.img
fi
"$DTC" -i dts -I dts -O dtb -o tmp/course/virt-rng-block.dtb dts/virt-rng-block.dts
python3 doc/course/linux_console.py --guest-command "$(cat doc/course/check_disk.sh)" -- \
    target/release/here tmp/course/linux-busybox-rv64gc.bin \
    --dtb=tmp/course/virt-rng-block.dtb --device=virtio-rng \
    --device=virtio-block:tmp/course/ch6-disk.img
```

## 第 7 章

`course_rvv.h` 的点积以 `vmul.vv` 产生乘积，再用 `vslidedown.vx` 和 `vadd.vv` 归约。先清零尾部再对动态 vl 的有效通道乘法。矩阵乘用 `vmacc.vx` 同时更新一行的多个列。两个结果都定义为数学整数结果的低 32 位，标量参考以无符号模运算编写。测试构建用 `-O2 -fno-tree-vectorize`，C 中声明了汇编读写的内存和向量寄存器。HERE 当前译码没有 `vredsum.vs` 路由，对 `vsetvli rd,x0` 也缺少 VLMAX 特例。点积通过显式 AVL 获取 VLMAX，复测验证了从 0 到 37 的不同长度。测量环境的 VLEN 是 128 位，未测加速比。

```sh
make -C test_resources
cargo test vector_op
timeout 30 script -q -e -c 'cargo run -- test_resources/bin/course_vector.elf --isa RV64GCV_Zicsr_Zifencei --max-cycles 2000000' /dev/null
riscv64-unknown-elf-objdump -d test_resources/bin/course_vector.elf
```

## 提交材料

课程公开目录及第 2–7 章列出了各章功能验收。未在这些页面内找到统一的报告模板、压缩包命名、视频或出镜条款。本记录可作报告底稿。交付包含源码、测试 ELF、设备树、磁盘镜像、关键日志和 Git 记录。若课程群或教学平台另行要求上传、信息填写、本人讲解或出镜，请按教师给定格式提交。录制可依次演示 packed 日志与 Golden Model、monitor 抢占和 trap、Linux 随机设备和磁盘应用、RVV 比对。
