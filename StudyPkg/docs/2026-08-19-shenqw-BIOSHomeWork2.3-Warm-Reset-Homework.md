# BIOSHomeWork2.3：Warm Reset 作业报告

## 1. 作业题目

### 1.1 BIOS 作业2-3：Warm Reset 系统

在 EDK2 的 `OvmfPkg` 下编写一个小型 UEFI Application，程序名称为 `BIOSHomeWork2.3`。程序在 UEFI Shell 下运行后，通过 8042 键盘控制器触发 Warm Reset，使 QEMU 系统重新进入 OVMF 固件启动过程。

模块文件按照 EDK2 规范编写，并加入 `OvmfPkgX64.dsc`。最终生成：

```text
BIOSHomeWork2.3.efi
```

---

## 2. 思路

### 2.1 设计目标

本作业的功能比较单一，核心目标是在 UEFI Shell 中执行程序后立即触发 Warm Reset。因此程序不需要安装 Protocol、创建 Event、解析命令行参数或设计复杂的数据结构，只需要完成以下流程：

```text
UEFI Shell 启动程序
  -> 打印复位提示
  -> 向 8042 控制器发送复位命令
  -> 系统重新进入 OVMF
```

为了让复位动作单独、清晰地表达，程序将端口操作封装在 `BIOSHomeWork23WarmReset()` 中，由 `UefiMain()` 调用。

### 2.2 Warm Reset 实现原理

在当前 x86 QEMU/OVMF 环境中，可以通过 8042 Keyboard Controller 的命令端口触发系统复位。

程序定义：

```c
#define KEYBOARD_CONTROLLER_COMMAND_PORT  0x64
#define KEYBOARD_CONTROLLER_RESET         0xFE
```

两个常量的含义如下：

| 常量 | 数值 | 含义 |
| --- | --- | --- |
| `KEYBOARD_CONTROLLER_COMMAND_PORT` | `0x64` | 8042 键盘控制器命令端口 |
| `KEYBOARD_CONTROLLER_RESET` | `0xFE` | Pulse Output Port 复位命令 |

执行以下代码时，处理器向 I/O 端口 `0x64` 写入命令 `0xFE`：

```c
IoWrite8 (KEYBOARD_CONTROLLER_COMMAND_PORT, KEYBOARD_CONTROLLER_RESET);
```

QEMU 模拟的 8042 兼容控制器收到该命令后触发系统复位，使处理器重新进入初始状态，并从 OVMF 固件入口重新开始执行。

复位命令之后调用：

```c
CpuDeadLoop ();
```

Warm Reset 正常发生时，处理器不会继续执行到后面的代码。如果平台没有响应复位命令，`CpuDeadLoop()` 可以阻止程序错误地返回 UEFI Shell。

### 2.3 模块文件结构

模块目录为：

```text
OvmfPkg/BIOSHomeWork2.3/
├── BIOSHomeWork2.3.c
└── BIOSHomeWork2.3.inf
```

文件作用如下：

| 文件 | 作用 |
| --- | --- |
| `BIOSHomeWork2.3.c` | 实现 UEFI Application 入口和 Warm Reset 操作 |
| `BIOSHomeWork2.3.inf` | 描述模块类型、入口函数、源码和 Library Class |

当前模块只有一个 C 文件，没有跨文件共享的结构体和函数，因此不需要额外创建头文件。

模块在 `OvmfPkg/OvmfPkgX64.dsc` 中声明：

```ini
OvmfPkg/BIOSHomeWork2.3/BIOSHomeWork2.3.inf
```

### 2.4 INF 依赖设计

模块类型和入口函数为：

```ini
[Defines]
  BASE_NAME   = BIOSHomeWork2.3
  MODULE_TYPE = UEFI_APPLICATION
  ENTRY_POINT = UefiMain
```

使用的 Library Class 如下：

```ini
[LibraryClasses]
  BaseLib
  IoLib
  UefiApplicationEntryPoint
  UefiLib
```

各 Library 的用途如下：

| Library Class | 用途 |
| --- | --- |
| `BaseLib` | 提供 `CpuDeadLoop()` |
| `IoLib` | 提供 `IoWrite8()` |
| `UefiApplicationEntryPoint` | 提供 UEFI Application 入口支持 |
| `UefiLib` | 提供 `Print()` |

这些依赖都直接服务于程序入口、端口写操作和复位提示，没有加入无关的 Library。

### 2.5 函数功能

#### 2.5.1 `BIOSHomeWork23WarmReset()`

该函数负责执行实际的 Warm Reset：

```c
STATIC
VOID
BIOSHomeWork23WarmReset (
  VOID
  )
{
  IoWrite8 (KEYBOARD_CONTROLLER_COMMAND_PORT, KEYBOARD_CONTROLLER_RESET);
  CpuDeadLoop ();
}
```

函数使用 `STATIC`，表示它只在当前 C 文件中使用。函数没有参数，也没有返回值，因为复位端口和复位命令已经确定，而且复位成功后不会返回调用位置。

#### 2.5.2 `UefiMain()`

`UefiMain()` 是程序入口，主要完成两件事：

```c
Print (L"BIOSHomeWork2.3: Performing a warm reset.\n");
BIOSHomeWork23WarmReset ();
```

第一行向使用者提示即将执行 Warm Reset，第二行调用复位函数。

`ImageHandle` 和 `SystemTable` 在本程序中不需要使用，因此通过：

```c
(VOID)ImageHandle;
(VOID)SystemTable;
```

明确避免未使用参数警告。

### 2.6 函数调用关系

程序的函数调用关系如下：

```text
UEFI Shell
  |
  v
UefiMain()
  |
  +-- Print()
  |
  +-- BIOSHomeWork23WarmReset()
        |
        +-- IoWrite8(0x64, 0xFE)
        |
        +-- CpuDeadLoop()
```

完整运行过程如下：

```text
执行 BIOSHomeWork2.3.efi
  -> 显示 Warm Reset 提示
  -> 向 0x64 端口写入 0xFE
  -> QEMU 触发系统复位
  -> CPU 重新进入 Reset 状态
  -> OVMF 重新执行 SEC、PEI、DXE 和 BDS
```

---

## 3. 测试

### 3.1 编译程序

在已经初始化 EDK2 编译环境的 PowerShell 中进入工程根目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

执行单模块编译：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork2.3\BIOSHomeWork2.3.inf `
      -a X64 -b DEBUG -t VS2022
```

编译成功后生成：

```text
Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.3.efi
```

[BIOSHomeWork2.3 编译成功的图片]

### 3.2 在 UEFI Shell 中运行

将程序复制到 QEMU 的 FAT 共享目录：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.3.efi `
  .\uefi_share\BIOSHomeWork2.3.efi `
  -Force
```

启动 QEMU：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

进入 UEFI Shell 后执行：

```text
Shell> map -r
Shell> fs0:
FS0:\> BIOSHomeWork2.3.efi
```

程序会短暂打印：

```text
BIOSHomeWork2.3: Performing a warm reset.
```

[UEFI Shell 下执行 BIOSHomeWork2.3.efi 的图片]

### 3.3 验证 Warm Reset 结果

程序执行后应观察到：

1. 当前 UEFI Shell 画面消失。
2. QEMU 窗口保持运行，没有关闭。
3. 系统重新显示 OVMF 启动画面。
4. 系统可以重新进入 Boot Manager、UEFI Shell 或继续加载操作系统。

以上现象说明 `0x64/0xFE` 复位命令已经生效，系统完成了 Warm Reset。

[Warm Reset 后系统重新进入 OVMF 的图片]

---

## 5. 导师评价指导

