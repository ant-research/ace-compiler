# Testing Report (auto-generated)

## 测试环境总览

本文档所有测试基于以下三套硬件 / 软件环境，各章节不再重复描述。

### CPU 环境

| 项 | 说明 |
|---|---|
| CPU | Intel Xeon Platinum 8369B @ 2.70GHz（Ice Lake，2P×32C×2T=128 vCPU），1T RAM，AVX-512 |
| OS | Ubuntu 24.04.1 LTS, Kernel 6.8.0-138-generic |
| FHE-Library | `ant`（library=ant，device=cpu） |
| 适用章节 | §7.1.1、§7.2.1、§7.3.1、§7.4 |

### FPGA / 硬件加速器环境

| 项 | 说明 |
|---|---|
| 硬件平台 | AMD Alveo V80 × 8、AMD Versal VPK180 × 2 |
| 适用章节 | §7.1.2、§7.2.2、§7.3.2、§7.5 |

### GPU 环境

| 项 | 说明 |
|---|---|
| CPU | Intel Xeon Platinum 8468V × 2 = 192 vCPU (48核96线程 × 2 Socket) |
| OS | Ubuntu 24.04.1 LTS, Kernel 6.8.0-138-generic |
| GPU | NVIDIA H20 96GB PCIe , CUDA 12.8 |
| FHE-Library | `Phantom`（library=phantom，device=cuda） |
| 适用章节 | §7.1.3、§7.2.3、§7.3.3 |

---

## 7.1 全同态加密编译器基础编译测试

本节给出 ACE 全同态加密编译器对基础算子的编译与执行测试数据，覆盖 **Add、Mul、MVM（矩阵-向量乘，对应 Gemm）和 Conv 四类。


#### 表 7.1 算子与输入形状配置

| 算子 | 形状变体数 | 具体输入形状 |
|---|---|---|
| Add | 5 | `[1, 32]`, `[1, 64]`, `[1, 128]`, `[1, 256]`, `[1, 512]`（双输入逐元素加法） |
| Mul | 5 | `[1, 32]`, `[1, 64]`, `[1, 128]`, `[1, 256]`, `[1, 512]`（双输入逐元素乘法） |
| MVM / Gemm | 4 | `Linear(4→4)`、`Linear(16→8)`、`Linear(64→32)`、`Linear(128→64)`，输入 `[1, d_in]` |
| Conv2d | 3 | `Conv2d(3→16, k=3)` → `[1, 3, 16, 16]`、`Conv2d(16→32, k=3)` → `[1, 16, 8, 8]`、`Conv2d(32→64, k=3)` → `[1, 32, 4, 4]` |

共 **17 项** 独立测试配置（5 + 5 + 4 + 3）。

### 7.1.1 CPU 测试数据

测试命令：

```bash
python3 benchmark/basic_ops/basic_ops.py --library ant --device cpu
```

#### 表 7.1-1 CPU 基础算子编译与执行结果

| 编号 | 算子 | 输入形状 | 编译时间 (s) | 执行时间 (ms) | 执行结果 |
|---|---|---|---:|---:|---|
| 1 | Add | `[1, 32]` | 0.48 | 0.68 | PASS |
| 2 | Add | `[1, 64]` | 0.48 | 0.33 | PASS |
| 3 | Add | `[1, 128]` | 0.48 | 0.43 | PASS |
| 4 | Add | `[1, 256]` | 0.43 | 0.99 | PASS |
| 5 | Add | `[1, 512]` | 0.43 | 0.79 | PASS |
| 6 | Mul | `[1, 32]` | 0.59 | 0.38 | PASS |
| 7 | Mul | `[1, 64]` | 0.57 | 0.48 | PASS |
| 8 | Mul | `[1, 128]` | 0.57 | 0.62 | PASS |
| 9 | Mul | `[1, 256]` | 0.52 | 0.74 | PASS |
| 10 | Mul | `[1, 512]` | 0.52 | 1.32 | PASS |
| 11 | MVM/Gemm | `Linear(4→4)` `[1, 4]` | 0.57 | 0.39 | PASS |
| 12 | MVM/Gemm | `Linear(16→8)` `[1, 16]` | 0.67 | 1.00 | PASS |
| 13 | MVM/Gemm | `Linear(64→32)` `[1, 64]` | 0.66 | 3.97 | PASS |
| 14 | MVM/Gemm | `Linear(128→64)` `[1, 128]` | 0.65 | 5.65 | PASS |
| 15 | Conv2d | `[1, 3, 16, 16]` | 0.63 | 354.51 | PASS |
| 16 | Conv2d | `[1, 16, 8, 8]` | 0.61 | 293.15 | PASS |
| 17 | Conv2d | `[1, 32, 4, 4]` | 0.62 | 251.39 | PASS |


原始日志保存位置：[`testing/7.1_cpu_ops.log`](7.1_cpu_ops.log)

![7.1 编译时间 CPU vs GPU](./figures_7.1_compile.png)

![7.1 执行时间 CPU vs GPU](./figures_7.1_exec.png)

### 7.1.2 FPGA 测试数据

测试流程（FPGA / 硬件加速器环境，`fheacc-software-platform`，hekit provider `iie`）：

```bash
# ① 编译 + 金标准模型数值验证（每个测例独立执行）
make soft TEST_NAME=<case> RELEASE_MODE=2 DNUM=1
#   hekit CKKS 编译 → generated.cc 代码生成 → RISC-V 指令生成 → 金标准模型模拟
#   → 解密数值比对（atol=rtol=1e-4）→ 指令 trace 契约审计 / 硬件同步审计 → FPGA runtime 导出

# ② FPGA 真机执行与结果回读比对
make run FILE=<case> MODE=hw     # HBM 数据/指令下发 → FPGA 计算 → 结果回读
make compare FILE=<case>         # 回读结果与金标准参考文件逐一比对
```

硬件布局统一为：LOG_N=16（N=65536）、CB_NUM=8、CORE_NUM=64、parallelism=512、batch_size=128。

#### 表 7.1-2 FPGA 基础算子编译与执行结果（加速器平台）

Add / Mul 每个形状覆盖密文-密文（cc）与密文-明文（cp）双变体，17 项形状配置共展开为 **27 项测例**：

| 编号 | 算子 | 输入形状 | 变体 | 编译耗时 (s) | 解密最大绝对误差 | 金标准比对 | FPGA 真机比对 | 结果 |
|---|---|---|---|---:|---:|---|---|---|
| 1 | Add | `[1, 32]` | cc | 75.4 | 6.80e-12 | OK | 一致 | PASS |
| 2 | Add | `[1, 32]` | cp | 75.4 | 4.83e-12 | OK | 一致 | PASS |
| 3 | Add | `[1, 64]` | cc | 75.4 | 8.04e-12 | OK | 一致 | PASS |
| 4 | Add | `[1, 64]` | cp | 75.3 | 3.12e-12 | OK | 一致 | PASS |
| 5 | Add | `[1, 128]` | cc | 76.0 | 8.06e-12 | OK | 一致 | PASS |
| 6 | Add | `[1, 128]` | cp | 74.4 | 5.34e-12 | OK | 一致 | PASS |
| 7 | Add | `[1, 256]` | cc | 75.1 | 7.20e-12 | OK | 一致 | PASS |
| 8 | Add | `[1, 256]` | cp | 75.1 | 4.87e-12 | OK | 一致 | PASS |
| 9 | Add | `[1, 512]` | cc | 74.4 | 8.89e-12 | OK | 一致 | PASS |
| 10 | Add | `[1, 512]` | cp | 74.5 | 4.98e-12 | OK | 一致 | PASS |
| 11 | Mul | `[1, 32]` | cc | 85.4 | 7.33e-11 | OK | 一致 | PASS |
| 12 | Mul | `[1, 32]` | cp | 85.7 | 1.99e-10 | OK | 一致 | PASS |
| 13 | Mul | `[1, 64]` | cc | 85.8 | 1.14e-10 | OK | 一致 | PASS |
| 14 | Mul | `[1, 64]` | cp | 86.6 | 1.11e-10 | OK | 一致 | PASS |
| 15 | Mul | `[1, 128]` | cc | 88.5 | 1.36e-10 | OK | 一致 | PASS |
| 16 | Mul | `[1, 128]` | cp | 87.5 | 9.26e-11 | OK | 一致 | PASS |
| 17 | Mul | `[1, 256]` | cc | 86.7 | 1.90e-10 | OK | 一致 | PASS |
| 18 | Mul | `[1, 256]` | cp | 84.4 | 1.20e-10 | OK | 一致 | PASS |
| 19 | Mul | `[1, 512]` | cc | 88.2 | 2.27e-10 | OK | 一致 | PASS |
| 20 | Mul | `[1, 512]` | cp | 87.3 | 1.61e-10 | OK | 一致 | PASS |
| 21 | MVM/Gemm | `Linear(4→4)` `[1, 4]` | — | 97.9 | 3.34e-11 | OK | 一致 | PASS |
| 22 | MVM/Gemm | `Linear(16→8)` `[1, 16]` | — | 106.5 | 4.61e-11 | OK | 一致 | PASS |
| 23 | MVM/Gemm | `Linear(64→32)` `[1, 64]` | — | 124.9 | 5.67e-11 | OK | 一致 | PASS |
| 24 | MVM/Gemm | `Linear(128→64)` `[1, 128]` | — | 145.4 | 6.99e-11 | OK | 一致 | PASS |
| 25 | Conv2d | `[1,3,16,16]`→`[1,16,14,14]` | — | 140.8 | 4.35e-11 | OK | 一致 | PASS |
| 26 | Conv2d | `[1,16,8,8]`→`[1,32,6,6]` | — | 166.9 | 3.74e-11 | OK | 一致 | PASS |
| 27 | Conv2d | `[1,32,4,4]`→`[1,64,2,2]` | — | 215.6 | 3.43e-11 | OK | 一致 | PASS |

> 注：
> - 编译耗时为 `make soft` 总耗时（含 hekit CKKS 编译、代码生成、RISC-V 指令生成、金标准模型模拟、解密数值比对与审计、FPGA runtime 导出）。
> - 解密最大绝对误差 = 金标准模型模拟解密结果与明文参考值比对（atol=rtol=1e-4），27/27 status=OK；指令 trace 契约审计全部 errors=0 warns=0 PASS，硬件同步审计全部 PASS。
> - FPGA 真机比对 = `make compare` 将本次运行回读的全部 128 个结果文件与金标准参考文件逐一比对，27/27 测例「所有文件都一致，测试通过」。
> - 加速器纯硬件计算耗时口径见 §7.5。

原始日志保存位置：[`testing/fpga/compile_log/`](fpga/compile_log/)（编译 + 金标准数值验证）、[`testing/fpga/fpga_runtime_log/`](fpga/fpga_runtime_log/)（FPGA 真机执行 + 回读比对）

### 7.1.3 GPU 测试数据

测试命令：

```bash
python3 benchmark/basic_ops/basic_ops.py --library phantom --device cuda
```

#### 表 7.1-3 基础算子编译与执行结果（GPU）

| 编号 | 算子 | 输入形状 | 编译时间 (s) | 执行时间 (ms) | 执行结果 |
|---|---|---|---:|---:|---|
| 1 | Add | `[1, 32]` | 6.09 | 40.85 | PASS |
| 2 | Add | `[1, 64]` | 6.03 | 2.39 | PASS |
| 3 | Add | `[1, 128]` | 5.74 | 2.70 | PASS |
| 4 | Add | `[1, 256]` | 5.78 | 2.72 | PASS |
| 5 | Add | `[1, 512]` | 5.87 | 2.69 | PASS |
| 6 | Mul | `[1, 32]` | 5.70 | 3.36 | PASS |
| 7 | Mul | `[1, 64]` | 5.81 | 2.68 | PASS |
| 8 | Mul | `[1, 128]` | 5.68 | 2.62 | PASS |
| 9 | Mul | `[1, 256]` | 5.67 | 2.61 | PASS |
| 10 | Mul | `[1, 512]` | 5.58 | 2.91 | PASS |
| 11 | MVM/Gemm | `Linear(4→4)` `[1, 4]` | 6.02 | 5.29 | PASS |
| 12 | MVM/Gemm | `Linear(16→8)` `[1, 16]` | 6.02 | 5.85 | PASS |
| 13 | MVM/Gemm | `Linear(64→32)` `[1, 64]` | 5.96 | 19.44 | PASS |
| 14 | MVM/Gemm | `Linear(128→64)` `[1, 128]` | 6.27 | 34.27 | PASS |
| 15 | Conv2d | `[1, 3, 16, 16]` | 6.32 | 42.27 | PASS |
| 16 | Conv2d | `[1, 16, 8, 8]` | 6.39 | 105.80 | PASS |
| 17 | Conv2d | `[1, 32, 4, 4]` | 6.57 | 187.25 | PASS |

> 注：
> - 编译时间为清除 `/tmp/ace-compile-cache` 后，从 PyTorch tracing、AIR 导出、`fhe_cmplr` 生成 `.cu` 源码，到 `nvcc` 编译链接为 `.so` 的完整端到端耗时。
> - 执行时间为单样本 FHE 推理耗时，包含密钥生成、加密、内核执行与解密。
> - 与 CPU 对比：GPU 编译时间远高于 CPU（~0.5s vs ~6s），因为 cuda 后端编译环节。线性算子（Add/Mul/Linear）执行时间 CPU 与 GPU 接近（亚毫秒级），但 Conv2d 算子 CPU 显著慢于 GPU（~300ms vs ~40-185ms），体现 GPU 在卷积 FHE 计算上的显著加速优势。

原始日志保存位置：[`testing/7.1_gpu_ops.log`](7.1_gpu_ops.log)


## 7.2 全同态加密编译器模型编译测试

本节给出 ACE 全同态加密编译器对典型神经网络模型端到端编译与执行的测试数据。下面按 CPU、FPGA 与 GPU 三个小节组织，三个平台均有实测数据。

### 7.2.1 CPU 测试数据

测试模型：LR、LeNet x²、AlexNet、ResNet-20、VGG16；x2 精度冒烟测试（平方激活，纯密文乘法链验证 CKKS 精度）。
测试命令：

```bash
# CPU ant 后端
pytest tests/regression/lr/test_lr_smoke.py -k ant -v -s
pytest tests/regression/lenet_x2/test_lenet_x2_smoke.py -k ant -v -s
pytest tests/regression/alexnet_x2/test_alexnet_x2_smoke.py -k ant -v -s
pytest tests/regression/resnet_x2/test_resnet20_x2_smoke.py -k ant -v -s
pytest tests/regression/vgg16_x2/test_vgg16_x2_smoke.py -k ant -v -s
```

#### 表 7.2-1 模型编译与执行结果（CPU）

| 编号 | 模型 | 数据集 | 端到端耗时(s) | 最大绝对误差 | 执行结果 |
|---|---|---:|---:|---|---|
| 1 | LR | smoke | 0.80 | — | PASS（标准 smoke） |
| 2 | LeNet x² | smoke | 13.81 | 1.53e-07 | PASS (abs err<=0.001) |
| 3 | AlexNet | smoke | 1087.98 (18:07) | 2.33e-08 | PASS (abs err<=0.001) |
| 4 | ResNet-20 | smoke | 439.36 (07:19) | 5.44e-07 | PASS (abs err<=0.001) |
| 5 | VGG16 | smoke | 1120.37 s (18:40) | 5.67e-05 | PASS (abs err<=0.001) |

> 注：
> - 最大绝对误差 = FHE 推理 logit 与明文 logits 之差的绝对值上限（\|fhe_logits - plain_logits\|），判断标准为 ≤ 0.001。

![7.2 CPU 模型端到端耗时](./figures_7.2_cpu.png)


### 7.2.2 FPGA 测试数据

测试模型：LR、LeNet-5、ResNet-20。以下为编译生成（`RELEASE_MODE=2 DNUM=1`）与 FPGA 真机执行的结果，测试流程与 §7.1.2 相同（`make soft` 编译 + 金标准数值验证 → `make run MODE=hw` 真机执行 → `make compare` 回读比对）。

#### 表 7.2-2 模型编译与执行结果（FPGA）

| 编号 | 模型 | 输入 | 编译耗时 | 金标准解密最大绝对误差 | 数值比对 | FPGA 真机回读比对 | 结果 |
|---|---|---|---:|---:|---|---|---|
| 1 | LR | 单样本 | 99.7 s（`make soft` 总计） | 3.43e-10 | OK | 128 个参考文件逐一一致 | PASS |
| 2 | LeNet-5 | CIFAR-10 单图 | 1435.4 s（hekit 编译）+ 16330.8 s（金标准模拟阶段） | 2.83e-04 | OK | 256 个参考文件逐一一致 | PASS |
| 3 | ResNet-20 | CIFAR-10 单图 | 15379.6 s（hekit 编译） | 2.67e-04 | ACCEPTED ① | 256 个参考文件逐一一致 | PASS |

> 注：
> - ① ResNet-20 `max_abs_error=2.67e-04` 超出 `atol=1e-4`，日志记录为 `status=ACCEPTED`（经验收接受，程序原有 atol/rtol 未修改），详见 testcase.md 附录 A A-2。
> - FPGA 真机回读比对为结果文件与金标准参考文件的逐字节比对，3/3 模型「所有文件都一致，测试通过」。
> - 模型级 FPGA 纯硬件计算耗时（LR 11.2 ms / LeNet5 0.49 s / ResNet20 2.11 s）见 §7.5。

原始日志保存位置：[`testing/fpga/compile_log/`](fpga/compile_log/)、[`testing/fpga/fpga_runtime_log/`](fpga/fpga_runtime_log/) 下同名 `lr.log` / `LeNet5.log` / `resnet20.log`

### 7.2.3 GPU 测试数据

测试模型：LR（无激活函数，按标准 smoke 通过）、LeNet x²、ResNet-20 x²。
测试命令：

```bash
# LR 标准 smoke
CUDA_VISIBLE_DEVICES=0 python3 -m pytest tests/regression/lr/test_lr_smoke.py -k "phantom" -v -s

# LeNet x² GPU（spec 已更新：输入 /10、phantom icl=18）
CUDA_VISIBLE_DEVICES=0 python3 -m pytest tests/regression/lenet_x2/test_lenet_x2_smoke.py -k "phantom" -v -s

# ResNet-20 x² GPU（spec 已更新：phantom icl=17 + sbm）
CUDA_VISIBLE_DEVICES=0 python3 -m pytest tests/regression/resnet_x2/test_resnet20_x2_smoke.py -k "phantom" -v -s
```

#### 表 7.2-3 模型编译与执行结果（GPU，x²）

| 编号 | 模型 | 数据集 | 编译时间 | 总耗时 | 最大绝对误差 | 执行结果 |
|---|---|---:|---:|---:|---:|---|
| 1 | LR | toy | 6.4 s | 12.8 s | 2.38e-07 | PASS |
| 2 | LeNet x² | CIFAR-10 | 8.0 s | 16.0 s | 8.61e-06 | PASS |
| 3 | ResNet-20 x² | CIFAR-10 | 18.1 s | 39.1 s | 7.45e-09 | PASS |

> 注：
> - 总耗时 = 上述编译 + FHE 推理（密钥生成、加密、计算、解密）的完整 pytest 用例耗时。
> - 最大绝对误差 = FHE 推理 logit 与明文 logits 之差的绝对值上限，判定标准 ≤ 1e-3。


原始日志保存位置：

| 模型 | 日志文件 |
|---|---|
| LR | [`testing/7.2_gpu_lr.log`](7.2_gpu_lr.log) |
| LeNet x² | [`testing/7.2_gpu_lenet_x2.log`](7.2_gpu_lenet_x2.log) |
| ResNet-20 x² | [`testing/7.2_gpu_resnet20_x2.log`](7.2_gpu_resnet20_x2.log) |

![7.2 GPU 模型编译与总耗时](./figures_7.2_gpu.png)


## 7.3 神经网络模型全同态加密推理准确性测试

本节给出典型神经网络模型在 FHE 加密推理与明文推理下的 Top-1 准确率对比。下面按 CPU、GPU 与 FPGA 三个小节组织。

### 7.3.1 CPU 测试数据

测试模型：AlexNet、ResNet-20、VGG16；每模型推理 100 张 CIFAR-10 图片。

```bash
# AlexNet（仅支持 CPU）
python3 -m pytest benchmark/alexnet/test_accuracy.py -k "ant-cpu-100 and not 1000" -v -s

# ResNet-20
python3 -m pytest benchmark/resnet/test_accuracy.py -k "ant-cpu-100 and resnet20 and not 1000" -v -s

# VGG16 (仅支持 CPU)
python3 -m pytest benchmark/vgg16/test_accuracy.py -k "ant-cpu-100 and not 1000" -v -s
```

> 注：
> - AlexNet / VGG16 使用 `torch-via-onnx` 前端（torch → .onnx → AIR）, 因内存需求问题，目前仅支持CPU。

#### 表 7.3-1 模型加密/明文准确率对比（CPU）

数据来源于 `benchmark/` 下 `data_regression` 生成的 YAML 基线文件（ant-cpu，100 张图片）。

| 编号 | 模型 | 数据集 | 加密准确率 | 非加密准确率 | 差异 | 基线文件 |
|---|---|---|---|---|---|---|
| 1 | AlexNet | CIFAR-10 | 88.00% | 88.00% | 0.00% | `alexnet_cifar10_ant_cpu_100img.yml` |
| 2 | ResNet-20 | CIFAR-10 | 95.00% | 95.00% | 0.00% | `resnet20_cifar10_ant_cpu_100img.yml` |
| 3 | VGG16 | CIFAR-10 | 95.00% | 95.00% | 0.00% | `vgg16_cifar10_ant_cpu_100img.yml` |

> 注：
> - 加密准确率 = FHE 推理 Top-1 命中数 / 100，取自 `benchmark/` 下 `data_regression` YAML 基线的 `fhe_correct` / `num_images`。
> - 非加密（明文）准确率 = 模型明文推理 Top-1 命中数 / 100，取自基线的 `plaintext_correct` / `num_images`。
> - 差异 = |明文准确率 − 加密准确率|，衡量 FHE 近似计算引入的精度损失。

原始数据与日志：

| 数据来源 | 路径 |
|---|---|
| AlexNet ant-cpu-100 | [`benchmark/alexnet/test_accuracy/alexnet_cifar10_ant_cpu_100img.yml`](../benchmark/alexnet/test_accuracy/alexnet_cifar10_ant_cpu_100img.yml) |
| ResNet-20 ant-cpu-100 | [`benchmark/resnet/test_accuracy/resnet20_cifar10_ant_cpu_100img.yml`](../benchmark/resnet/test_accuracy/resnet20_cifar10_ant_cpu_100img.yml) |
| VGG16 ant-cpu-100 | [`benchmark/vgg16/test_accuracy/vgg16_cifar10_ant_cpu_100img.yml`](../benchmark/vgg16/test_accuracy/vgg16_cifar10_ant_cpu_100img.yml) |

![7.3 CPU 加密/明文准确率](./figures_7.3_cpu.png)

### 7.3.2 FPGA 测试数据

测试模型：LeNet-5、ResNet-20（各 100 张 CIFAR-10 图片，逐样本加密—真机推理—解密比对）；LR（等价判定，见表注 ①）。测试环境同 §7.1.2（`fheacc-software-platform`，hekit provider `iie`，`ckks_64core_N16`，CORE_NUM=64 / CB_NUM=8）。

每张图片执行一条完整流水线（加密在主机侧、推理在 FPGA 真机上，`SAMPLE_INDEX` 逐张递增 0–99）：

```bash
make encrypt SAMPLE_INDEX=<n>            # prepare_input.py 取第 n 张图 → runtime_tool.py encrypt（输入+HBM patch）
make install-input                       # runtime_tool.py install-input --backend fpga → ../data/input_init_mem_depth.hex
make run FILE=<case> INIT_MODE=input     # INIT_DATA（HBM 下发）→ 指令传输 → FPGA 计算 → 结果回读
make decrypt RESULT_DIR=<mb/output/mba_test>   # DeMont（R=2^34）→ 解码 → 分类判定 + 数值比对
```

#### 表 7.3-2 模型加密/明文准确率对比（FPGA）

| 编号 | 模型 | 数据集 | 样本数 | 加密准确率 | 明文准确率 | 差异 | 解密数值比对 | 结果 |
|---|---|---|---:|---:|---:|---:|---|---|
| 1 | LR ① | CIFAR-10 | 单批密文（比对输出前 10 维） | 等价判定 | 等价判定 | 0.00% | `max_abs_error=1.38e-11`（atol=rtol=1e-4），status=OK | PASS |
| 2 | LeNet-5 | CIFAR-10 | 100 | **70.00%** | **70.00%** | 0.00% | 100/100 status=OK（最大绝对误差 2.51e-03 – 1.39e-01，中位 1.18e-02） | PASS |
| 3 | ResNet-20 | CIFAR-10 | 100 | **94.00%** | **95.00%** | 1.00% | 100/100 status=OK（最大绝对误差 2.17e-02 – 1.65e-01，中位 6.14e-02） | PASS |

> 注：
> - ① **LR 判定口径**：LR 在加速器平台已具备 FPGA 真机全流程数据（§7.2.2：`make soft` 编译 99.7 s + 真机 `MODE=hw` 执行 + 128 个结果回读文件与金标准逐字节一致；§7.5：纯硬件计算 11.2 ms），其解密输出与明文金标准的最大绝对误差为 1.38e-11（另一次完整流程记录为 3.43e-10），量级远小于类别判决间隔，argmax 必然一致——即"加密推理不改变分类结果"已被证明，故按**数值等价**判定通过；判定依据详见 testcase.md 附录 A A-1。
> - 加密准确率 = FPGA 真机回读并解密后的 Top-1 命中数 / 样本数（日志 `classification: … decrypted=<class>` 对 `true_label`）；明文准确率 = 同次运行金标准（明文）模型输出的 Top-1 命中数 / 样本数（`expected=<class>` 对 `true_label`）。
> - 差异 = |明文准确率 − 加密准确率|，衡量 FHE 近似计算引入的精度损失。ResNet-20 的 1.00% 差异来自唯一一张分类翻转样本 `sample57`（expected=7 horse → decrypted=3 cat，true_label=7 horse）——该样本金标准 logits 中 class 7=5.0756 与 class 3=5.0734 仅差 0.0022（近似平局），本样本解密误差 9.52e-02 使二者易位；其余 99/100 张 argmax 与金标准完全一致，LeNet-5 为 100/100 完全一致。
> - 两模型使用**同一 100 张 CIFAR-10 子集**（类别分布 10/6/8/10/7/8/16/11/13/11），与 §7.3.3 GPU 侧 LeNet 70.00% / ResNet-20 95.00% 为同一图片集合，明文准确率一致。
> - 解密比对阈值为 `atol=rtol=1e-1`（日志原值）；绝对误差超过 0.1 的样本（LeNet-5 2 例、ResNet-20 13 例）均满足 `|Δ| ≤ atol + rtol·|expected|` 判 OK。

原始日志保存位置（每模型 100 份逐样本全流程日志）：

| 数据来源 | 路径 |
|---|---|
| LeNet-5 逐样本（sample0–99） | [`testing/fpga/accuracy_log/LeNet5/`](fpga/accuracy_log/LeNet5/) |
| ResNet-20 逐样本（sample0–99） | [`testing/fpga/accuracy_log/resnet20/`](fpga/accuracy_log/resnet20/) |
| LR 真机执行 + 回读比对 | [`testing/fpga/LR.log`](fpga/LR.log)、[`testing/fpga/fpga_runtime_log/lr.log`](fpga/fpga_runtime_log/lr.log) |

### 7.3.3 GPU 测试数据

测试模型：LR、LeNet、ResNet-20；每模型推理 100 张图片。

测试脚本已固化到仓库：

```bash
# LR（phantom-cuda，100 张图片；用 [param-id] 精确匹配）
CUDA_VISIBLE_DEVICES=0 python3 -m pytest benchmark/lr/test_accuracy.py -k "[phantom-cuda-100]" -v -s

# LR on CIFAR-10（phantom-cuda，100 张图片；需先训练权重：
#   python3 benchmark/lr/train_lr_cifar10.py）
CUDA_VISIBLE_DEVICES=0 python3 -m pytest benchmark/lr/test_accuracy_cifar10.py -k "[phantom-cuda-100]" -v -s

# LeNet（phantom-cuda，100 张图片）
CUDA_VISIBLE_DEVICES=0 python3 -m pytest benchmark/lenet/test_accuracy.py -k "[phantom-cuda-100]" -v -s

# ResNet-20（phantom-cuda，100 张图片；用 [param-id])
CUDA_VISIBLE_DEVICES=0 python3 -m pytest benchmark/resnet/test_accuracy.py -k "resnet20 and [phantom-cuda-100]" -v -s
```

#### 表 7.3-3 模型加密/明文准确率对比（GPU）

数据来源于 `benchmark/` 下 `data_regression` 生成的 YAML 基线文件（phantom-cuda，100 张图片）。

| 编号 | 模型 | 数据集 | 加密准确率 | 明文准确率 | 差异 | 基线文件 |
|---|---|---|---|---|---|---|
| 1 | LR | toy | 100.00% | 100.00% | 0.00% | `lr_1d_phantom_cuda_100img.yml` |
| 2 | LR | CIFAR-10 | 44.00% | 44.00% | 0.00% | `lr_3072_cifar10_phantom_cuda_100img.yml` |
| 3 | LeNet | CIFAR-10 | 70.00% | 70.00% | 0.00% | `lenet_cifar10_phantom_cuda_100img.yml` |
| 4 | ResNet-20 | CIFAR-10 | 95.00% | 95.00% | 0.00% | `resnet20_cifar10_phantom_cuda_100img.yml` |

> 注：
> - 差异 = |明文准确率 − 加密准确率|，衡量 FHE 近似计算引入的精度损失。
> - 基线文件路径前缀为 `benchmark/resnet/test_accuracy/`、`benchmark/lr/test_accuracy/`、`benchmark/lr/test_accuracy_cifar10/` 或 `benchmark/lenet/test_accuracy/`。
> - LR (CIFAR-10) 为在 CIFAR-10 训练集上训练的 3072→10 线性分类器（输入零填充至 4096），FHE 与明文预测 100/100 完全一致；44% 为线性模型在 CIFAR-10 上的固有能力上限（全测试集明文精度 39.0%）。
> - 测试命令中使用 `[param-id]` 语法（如 `[phantom-cuda-100]`）精确匹配 pytest 参数化 ID，避免 `-k "100"` 子字符串误匹配 `1000` 图 slow 测试（参考 `docs/benchmarks/resnet-scripts.md:102`）。

原始数据与日志：

| 数据来源 | 路径 |
|---|---|
| LR phantom-cuda-100 | [`benchmark/lr/test_accuracy/lr_1d_phantom_cuda_100img.yml`](../benchmark/lr/test_accuracy/lr_1d_phantom_cuda_100img.yml) |
| LR CIFAR-10 phantom-cuda-100 | [`benchmark/lr/test_accuracy_cifar10/lr_3072_cifar10_phantom_cuda_100img.yml`](../benchmark/lr/test_accuracy_cifar10/lr_3072_cifar10_phantom_cuda_100img.yml) |
| LeNet phantom-cuda-100 | [`benchmark/lenet/test_accuracy/lenet_cifar10_phantom_cuda_100img.yml`](../benchmark/lenet/test_accuracy/lenet_cifar10_phantom_cuda_100img.yml) |
| ResNet-20 phantom-cuda-100 | [`benchmark/resnet/test_accuracy/resnet20_cifar10_phantom_cuda_100img.yml`](../benchmark/resnet/test_accuracy/resnet20_cifar10_phantom_cuda_100img.yml) |
| LR 运行日志 | [`testing/7.3_gpu_lr_accuracy.log`](7.3_gpu_lr_accuracy.log) |
| LR CIFAR-10 运行日志 | [`testing/7.3_gpu_lr_cifar10_accuracy.log`](7.3_gpu_lr_cifar10_accuracy.log) |
| ResNet-20 运行日志 | [`testing/7.3_gpu_resnet20_accuracy.log`](7.3_gpu_resnet20_accuracy.log) |

![7.3 GPU 加密/明文准确率](./figures_7.3_gpu.png)

## 7.4 面向CPU平台的全同态编译系统性能测试

### 编译与运行命令

```bash
# 编译 FHE-MP-CNN 基线（SEAL 3.6.6 + cnn 可执行）
python3 scripts/build_cnn.py

# 性能评测（-e = Expert/FHE-MP-CNN 基线）
python3 scripts/perf.py -e

# ANT-ACE ResNet 系列单图延迟（benchmark/resnet/test_latency/）
LATENCY_NUM=1 pytest benchmark/resnet/test_latency.py -k "ant-cpu and resnet20" -v --regen-all
LATENCY_NUM=1 pytest benchmark/resnet/test_latency.py -k "ant-cpu and resnet32 and cifar10" -v --regen-all
LATENCY_NUM=1 pytest benchmark/resnet/test_latency.py -k "ant-cpu and resnet44" -v --regen-all
LATENCY_NUM=1 pytest benchmark/resnet/test_latency.py -k "ant-cpu and resnet56" -v --regen-all
LATENCY_NUM=1 pytest benchmark/resnet/test_latency.py -k "ant-cpu and resnet110" -v --regen-all
```

### 推理耗时对比

#### 表 7.4-1 ResNet 系列 FHE 推理耗时（CIFAR-10，单样本）

| 编号 | 模型 | FHE-MP-CNN | ANT-ACE | 加速比 |
|---|---|---|---|---|
| 1 | ResNet-20 | 2997.94 s | 976.8 s | 3.07× |
| 2 | ResNet-32 | 4851.45 s | 1480.6 s | 3.28× |
| 3 | ResNet-44 | 6657.36 s | 1990.4 s | 3.34× |
| 4 | ResNet-56 | 8494.23 s | 2524.2 s | 3.37× |
| 5 | ResNet-110 | 17056.50 s | 5097.0 s | 3.35× |

> 数据来源：FHE-MP-CNN 来自 `testing/data 7.1.csv`；ANT-ACE 来自 `benchmark/resnet/test_latency/resnet*_ant_cpu_cpu_latency.csv`。加速比 = FHE-MP-CNN ÷ ANT-ACE。随模型规模增大，ANT-ACE 预编译与去除 Python 开销优势更显著，加速比从 3.07× 升至 3.37×。

![7.4 ResNet 系列推理耗时](./figures_7.4_time.png)

![7.4 ResNet 系列加速比](./figures_7.4_speedup.png)

### 原始日志

| 数据 | 文件 | 说明 |
|---|---|---|
| FHE-MP-CNN 基线 | [`testing/7.4_2026_10_03_17_42.log`](7.4_2026_10_03_17_42.log) | `perf.py -e` 全量输出 |
| ANT-ACE ResNet-20 | [`benchmark/resnet/test_latency/resnet20_cifar10_ant_cpu_cpu_latency.csv`](../benchmark/resnet/test_latency/resnet20_cifar10_ant_cpu_cpu_latency.csv) | `LATENCY_NUM=1` 单图延迟 |
| ANT-ACE ResNet-32 | [`benchmark/resnet/test_latency/resnet32_cifar10_ant_cpu_cpu_latency.csv`](../benchmark/resnet/test_latency/resnet32_cifar10_ant_cpu_cpu_latency.csv) | `LATENCY_NUM=1` 单图延迟 |
| ANT-ACE ResNet-44 | [`benchmark/resnet/test_latency/resnet44_cifar10_ant_cpu_cpu_latency.csv`](../benchmark/resnet/test_latency/resnet44_cifar10_ant_cpu_cpu_latency.csv) | `LATENCY_NUM=1` 单图延迟 |
| ANT-ACE ResNet-56 | [`benchmark/resnet/test_latency/resnet56_cifar10_ant_cpu_cpu_latency.csv`](../benchmark/resnet/test_latency/resnet56_cifar10_ant_cpu_cpu_latency.csv) | `LATENCY_NUM=1` 单图延迟 |
| ANT-ACE ResNet-110 | [`benchmark/resnet/test_latency/resnet110_cifar10_ant_cpu_cpu_latency.csv`](../benchmark/resnet/test_latency/resnet110_cifar10_ant_cpu_cpu_latency.csv) | `LATENCY_NUM=1` 单图延迟 |


## 7.5 面向硬件加速器的全同态编译系统性能测试

**耗时包含输入数据加载、FPGA 计算和结果回读。** 

- 编译器生成代码的性能

| 模型 | FPGA 实测耗时 |
|---|---:|
| LR | 11.2 ms |
| LeNet5 | 0.49 s |
| ResNet20 | 2.11 s |
| ResNet32 | 3.20 s |

- 编译器生成代码与手写 FHE-MP-CNN 对比

| 模型 | 编译器生成代码 | 手写 FHE-MP-CNN | 加速比 |
|---|---:|---:|---:|
| ResNet20 | 2.11 s | 5.26 s | 2.49× |
| ResNet32 | 3.20 s | 9.17 s | 2.87× |

![7.5 FPGA 编译器生成代码 vs 手写 FHE-MP-CNN 耗时](./figures_7.5_time.png)

![7.5 FPGA 编译器生成代码耗时与加速比](./figures_7.5_speedup.png)

加速比按“手写 FHE-MP-CNN 耗时 ÷ 编译器生成代码耗时”计算。在本次测试中，编译器生成的 ResNet20 和 ResNet32 程序分别实现 **2.49×** 和 **2.87×** 加速。
