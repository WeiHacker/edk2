# BIOSHomeWork4：UEFI Shell 下解析 ACPI XSDT、FACP 和 MCFG 作业报告

## 1. 作业题目

### 1.1 BIOS 作业4：通过 UEFI System Table 解析 ACPI 表

在 EDK2 的 `OvmfPkg` 下编写一个 UEFI Shell Application，程序名称为 `BIOSHomeWork4`。程序在 UEFI Shell 下运行，通过 UEFI System Table 找到 ACPI 2.0 RSDP，再根据 RSDP 中记录的地址找到 XSDT，遍历并打印 XSDT 中的 ACPI Table Entry，最终找到 FACP 和 MCFG，并解析两个表中的主要字段。

程序需要完成以下功能：

1. 通过 `gEfiAcpi20TableGuid` 获取 ACPI 2.0 RSDP。
2. 校验 RSDP 是否支持 XSDT，并取得 XSDT 地址。
3. 打印 XSDT 的地址、签名、长度、版本、Checksum 和 Entry 数量。
4. 遍历 XSDT 中的64位 ACPI Table Address，打印每个 Entry 的地址和签名。
5. 根据签名找到 FACP，即 Fixed ACPI Description Table，并打印其主要电源管理字段。
6. 根据签名找到 MCFG，即 PCI Express Memory Mapped Configuration Space Base Address Description Table，并打印其中的 ECAM Allocation。
7. 代码、目录、INF 和注释风格按照 EDK2/UEFI 模块规范编写。
8. 在能够完成作业的前提下保持实现简单，不重复实现 EDK2 已有的库函数，也不引入动态内存、链表或通用 ACPI 解析框架。

模块目录如下：

```text
OvmfPkg/
├── BIOSHomeWork4/
│   ├── BIOSHomeWork4.c
│   └── BIOSHomeWork4.inf
└── OvmfPkgX64.dsc
```

---

## 2. 思路

### 2.1 总体设计

ACPI 表不是通过普通 UEFI Protocol 枚举得到的。固件会把 RSDP 地址安装到 UEFI System Table 的 Configuration Table 中，并使用 `gEfiAcpi20TableGuid` 标识 ACPI 2.0 或更新版本的表入口。

因此，本程序采用以下标准路径：

```text
UEFI System Table
    │
    └── Configuration Table
            │
            └── gEfiAcpi20TableGuid
                    │
                    └── RSDP
                          │
                          └── XsdtAddress
                                  │
                                  └── XSDT
                                        │
                                        ├── Entry -> FACP
                                        ├── Entry -> MCFG
                                        └── Entry -> 其他 ACPI 表
```

程序不需要修改 ACPI 表，也不需要安装新的 ACPI Table Protocol，因此只读取固件已经安装的表即可。整个程序没有动态内存分配，所有指针都直接指向 ACPI Reclaim Memory 中的固件表。

### 2.2 为什么使用 UEFI Application

本作业要求在 UEFI Shell 中手动执行程序并观察输出，因此模块类型设置为：

```ini
MODULE_TYPE = UEFI_APPLICATION
ENTRY_POINT = UefiMain
```

UEFI Application 执行结束后会返回 Shell，便于重复运行和与 `acpiview` 等工具对比。如果写成 DXE Driver，模块会在固件启动过程中自动执行，不方便进行 Shell 下的交互验证。

程序不需要解析命令行参数，所以使用标准的 `UefiMain()` 入口，不引入 `ShellCEntryLib`。

### 2.3 获取 RSDP 的设计

EDK2 的 `UefiLib` 已提供：

```c
EfiGetSystemConfigurationTable (
  IN  EFI_GUID  *TableGuid,
  OUT VOID      **Table
  );
```

程序直接调用：

```c
Status = EfiGetSystemConfigurationTable (
           &gEfiAcpi20TableGuid,
           (VOID **)&Rsdp
           );
```

该函数内部会在 UEFI System Table 的 Configuration Table 中查找匹配的 GUID，并返回对应的 `VendorTable`。因此没有必要在本程序中再次手写：

```c
for (Index = 0; Index < gST->NumberOfTableEntries; Index++)
```

直接使用 EDK2 已提供的函数，既符合 UEFI System Table 的访问方式，也减少了重复代码。

获取成功后，程序进行三个必要判断：

```c
Rsdp->Signature == RSD PTR 签名
Rsdp->Revision  >= 2
Rsdp->XsdtAddress != 0
```

Revision 大于等于2表示 RSDP 包含 `XsdtAddress` 字段。如果只能取得 ACPI 1.0 RSDP，就只有32位 RSDT 地址，不能按照本作业要求继续解析 XSDT。

### 2.4 RSDP 与 XSDT 的关系

RSDP 全称为 Root System Description Pointer。它不是普通的 ACPI Description Table，而是 ACPI 表入口。程序使用其中的：

```c
Rsdp->XsdtAddress
```

转换为 XSDT 指针：

```c
Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
```

这里先转换为 `UINTN`，再转换为指针，是 EDK2 中将物理地址字段转换为当前地址空间指针的常见写法。

XSDT 由两部分组成：

```text
+----------------------------------+
| EFI_ACPI_DESCRIPTION_HEADER      | 36 bytes
+----------------------------------+
| UINT64 Table Address[0]          |
+----------------------------------+
| UINT64 Table Address[1]          |
+----------------------------------+
| ...                              |
+----------------------------------+
```

因此 XSDT Entry 数量计算为：

```c
EntryCount =
  (Xsdt->Length - sizeof (EFI_ACPI_DESCRIPTION_HEADER)) /
  sizeof (UINT64);
```

在计算前，程序检查：

1. XSDT Signature 是否正确。
2. XSDT Length 是否至少包含公共表头。
3. 除去公共表头后的长度能否被 `sizeof(UINT64)` 整除。

这些检查直接决定 Entry Count 是否可信，是解析变长 XSDT 所需的最小边界检查。

### 2.5 为什么使用 ReadUnaligned64

`EFI_ACPI_DESCRIPTION_HEADER` 的长度是36字节，不是8的整数倍。XSDT 的第一个64位 Entry 紧跟在表头后面，因此其地址可能不是8字节对齐。

如果直接写成：

```c
TableAddress = *(UINT64 *)Entry;
```

程序会假设 Entry 已经按8字节对齐，在部分架构上可能产生未对齐访问异常。

当前代码使用：

```c
TableAddress = ReadUnaligned64 (
                 (CONST UINT64 *)(Entry + Index * sizeof (UINT64))
                 );
```

这不是额外的复杂处理，而是读取 XSDT Entry 的正确方式。`ReadUnaligned64()` 由 `BaseLib` 提供，因此 INF 中声明了 `BaseLib`。

### 2.6 XSDT Entry 遍历

程序从公共表头结束位置取得第一个 Entry：

```c
Entry = (UINT8 *)Xsdt + sizeof (*Xsdt);
```

然后按照 Entry Count 遍历。每个 Entry 都是一个64位 ACPI Table Address。程序把地址转换为：

```c
EFI_ACPI_DESCRIPTION_HEADER *
```

由于绝大多数 ACPI 表都以 `EFI_ACPI_DESCRIPTION_HEADER` 开头，因此可以统一取得：

```text
Signature
Length
Revision
Checksum
```

程序将32位 Signature 拆成4个字符输出。例如：

```text
FACP
MCFG
APIC
HPET
SSDT
```

遍历期间只保存 FACP 和 MCFG 的地址，其他表只打印 Entry 信息，不做深度解析。这样既展示了 XSDT 的完整内容，又没有把作业扩大为所有 ACPI 表解析器。

### 2.7 公共 ACPI 表头解析

`PrintAcpiHeader()` 用于打印 XSDT、FACP 和 MCFG 共有的字段：

```text
Signature
Address
Length
Revision
Checksum
```

该函数被调用三次。将重复输出集中到一个小函数中，可以避免在三个表的解析函数里重复相同代码，因此属于必要的简单复用，不是过度抽象。

Checksum 字段在当前作业中只打印原始值，没有重新计算整张表的校验和。因为题目要求是找到并解析表，不要求实现 ACPI Table Validator。

### 2.8 FACP 解析

FACP 是 ACPI 表的四字符 Signature。该表在 ACPI 规范中的名称是 Fixed ACPI Description Table，通常也称为 FADT。因此：

```text
表名：FADT
签名：FACP
```

程序根据：

```c
EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE
```

找到该表，然后转换为：

```c
EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE *
```

`PrintFacp()` 打印以下主要字段：

| 字段 | 作用 |
| --- | --- |
| `FirmwareCtrl` | 32位 FACS 地址 |
| `Dsdt` | 32位 DSDT 地址 |
| `XFirmwareCtrl` | 64位扩展 FACS 地址 |
| `XDsdt` | 64位扩展 DSDT 地址 |
| `PreferredPmProfile` | 平台首选电源管理类型 |
| `SciInt` | SCI 中断号 |
| `SmiCmd` | SMI Command Port |
| `AcpiEnable` | 启用 ACPI 模式时写入 SMI_CMD 的值 |
| `AcpiDisable` | 禁用 ACPI 模式时写入 SMI_CMD 的值 |
| `Pm1aEvtBlk` | PM1a Event Register Block 地址 |
| `Pm1aCntBlk` | PM1a Control Register Block 地址 |
| `PmTmrBlk` | ACPI PM Timer 地址 |
| `Gpe0Blk` | GPE0 Register Block 地址 |
| `ResetReg.Address` | ACPI Reset Register 地址 |
| `ResetValue` | 触发 Reset 时写入的值 |
| `Flags` | Fixed Feature Flags |

在访问扩展地址前，程序检查 FACP Length 是否已经包含 `XDsdt` 字段，避免把长度不足的旧表当成完整结构解析。

### 2.9 MCFG 解析

MCFG 用于描述 PCI Express Enhanced Configuration Access Mechanism，即 ECAM 的内存映射范围。它由固定表头和数量可变的 Allocation Structure 组成：

```text
+----------------------------------+
| EFI_ACPI_DESCRIPTION_HEADER      |
+----------------------------------+
| Reserved                         |
+----------------------------------+
| Allocation[0]                    |
+----------------------------------+
| Allocation[1]                    |
+----------------------------------+
| ...                              |
+----------------------------------+
```

固定部分使用：

```c
EFI_ACPI_MEMORY_MAPPED_CONFIGURATION_BASE_ADDRESS_TABLE_HEADER
```

Allocation 使用：

```c
EFI_ACPI_MEMORY_MAPPED_ENHANCED_CONFIGURATION_SPACE_BASE_ADDRESS_ALLOCATION_STRUCTURE
```

程序根据表长度计算 Allocation 数量：

```c
Count = (Mcfg->Header.Length - sizeof (*Mcfg)) /
        sizeof (*Allocation);
```

每个 Allocation 输出：

| 字段 | 含义 |
| --- | --- |
| `BaseAddress` | PCIe ECAM 物理基地址 |
| `PciSegmentGroupNumber` | PCI Segment Group 编号 |
| `StartBusNumber` | 该 ECAM 范围覆盖的起始 Bus |
| `EndBusNumber` | 该 ECAM 范围覆盖的结束 Bus |

MCFG 可以包含多个 Segment 或多段 Bus 范围，因此不能固定只解析第一个 Allocation。使用一个简单循环即可覆盖规范允许的全部 Entry，不需要链表或额外动态数组。

### 2.10 模块文件设计

#### 2.10.1 BIOSHomeWork4.c

源文件只包含4个函数：

| 函数 | 功能 |
| --- | --- |
| `PrintAcpiHeader()` | 打印公共 ACPI Description Header |
| `PrintFacp()` | 打印 FACP 的关键电源管理字段 |
| `PrintMcfg()` | 打印 MCFG 中所有 ECAM Allocation |
| `UefiMain()` | 获取 RSDP、解析 XSDT并组织完整流程 |

程序没有自定义 ACPI 表结构，直接使用 `MdePkg/Include/IndustryStandard` 中的标准结构定义。

#### 2.10.2 BIOSHomeWork4.inf

INF 中只声明实际使用的 Library Class：

| Library Class | 用途 |
| --- | --- |
| `BaseLib` | 使用 `ReadUnaligned64()` |
| `UefiApplicationEntryPoint` | 提供 UEFI Application 入口支持 |
| `UefiLib` | 使用 `Print()` 和 `EfiGetSystemConfigurationTable()` |

GUID 声明：

```ini
[Guids]
  gEfiAcpi20TableGuid    ## CONSUMES ## SystemTable
```

它说明本模块从 UEFI System Table 消费 ACPI 2.0 Configuration Table。

#### 2.10.3 OvmfPkgX64.dsc

在 Components 中加入：

```ini
OvmfPkg/BIOSHomeWork4/BIOSHomeWork4.inf
```

这样 EDK2 Build System 能够解析本模块的 Library Class 和 Package 依赖。

### 2.11 函数调用关系

程序调用关系如下：

```text
UefiMain()
    │
    ├── EfiGetSystemConfigurationTable()
    │     └── 通过 gEfiAcpi20TableGuid 获取 RSDP
    │
    ├── Rsdp->XsdtAddress
    │     └── 转换为 XSDT 指针
    │
    ├── PrintAcpiHeader(XSDT)
    │
    ├── 遍历 XSDT Entry
    │     │
    │     ├── ReadUnaligned64()
    │     ├── 打印 Table Address 和 Signature
    │     ├── Signature == FACP -> 保存 Facp
    │     └── Signature == MCFG -> 保存 Mcfg
    │
    ├── PrintFacp()
    │     └── PrintAcpiHeader(FACP)
    │
    └── PrintMcfg()
          ├── PrintAcpiHeader(MCFG)
          └── 遍历并打印 Allocation[]
```

整个过程只进行读取和打印，不修改任何 ACPI 表，也不改变 OVMF 或操作系统行为。

---

## 3. 测试

### 3.1 编译 BIOSHomeWork4

1) 打开 PowerShell并进入 EDK2 根目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 初始化 EDK2 环境并编译模块：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork4\BIOSHomeWork4.inf -a X64 -b DEBUG -t VS2022"
```

如果当前终端已经完成环境初始化，也可以直接执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork4\BIOSHomeWork4.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 检查生成的 EFI 文件：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork4.efi
```

[BIOSHomeWork4 模块编译成功及 EFI 文件生成的图片]

### 3.2 准备 UEFI Shell 共享目录

1) 创建共享目录：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force
```

2) 复制 EFI 程序：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork4.efi `
  .\uefi_share\BIOSHomeWork4.efi `
  -Force
```

3) 使用现有脚本启动 QEMU：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

当前脚本使用 Q35 Machine，因此正常情况下会生成 MCFG：

```text
-machine q35,smm=on
```

### 3.3 在 UEFI Shell 中执行

进入 UEFI Shell 后刷新文件系统映射：

```text
Shell> map -r
Shell> fs0:
FS0:\> ls
```

如果 `fs0:` 中没有程序，继续检查 `fs1:` 或 `fs2:`。

执行程序：

```text
FS0:\> BIOSHomeWork4.efi
```

程序应先显示：

```text
RSDP Address: 0x...
RSDP Revision: 2
XSDT Address: 0x...
```

随后显示 XSDT 公共表头和 Entry，例如：

```text
XSDT Table
  Signature: XSDT
  Address:   0x...
  Length:    ... bytes
  Revision:  1
  Checksum:  0x...
  Entry Count: ...
  [00] 0x... FACP
  [01] 0x... APIC
  [02] 0x... MCFG
```

实际地址和 Entry 顺序由当前 OVMF、QEMU 参数和 ACPI 表内容决定，不要求与示例一致。

[UEFI Shell 下 RSDP、XSDT表头和全部 XSDT Entries 的图片]

### 3.4 验证 FACP 解析结果

在程序输出中找到：

```text
FACP Table
```

确认以下内容已经显示：

```text
Signature: FACP
Firmware Control
DSDT Address
X DSDT Address
SCI Interrupt
SMI Command Port
PM1a Event Block
PM1a Control
PM Timer
Reset Register
Reset Value
Flags
```

如果 UEFI Shell 中带有 `acpiview` 命令，可以执行：

```text
FS0:\> acpiview -s FACP
```

将相同字段与 BIOSHomeWork4 的结果进行对比，地址和寄存器值应一致。

[BIOSHomeWork4 的 FACP 解析结果与 acpiview FACP结果对比的图片]

### 3.5 验证 MCFG 解析结果

在程序输出中找到：

```text
MCFG Table
```

确认程序打印：

```text
Allocation Count
ECAM Base
Segment Group
Start Bus
End Bus
```

在当前 QEMU Q35 环境中，通常至少存在一个 Segment Group 0 的 Allocation。具体 ECAM 地址和 Bus 范围以实际输出为准。

如果 Shell 中存在 `acpiview`，执行：

```text
FS0:\> acpiview -s MCFG
```

对比 ECAM Base Address、Segment Group 和 Bus 范围。

[BIOSHomeWork4 的 MCFG Allocation 与 acpiview MCFG结果对比的图片]

### 3.6 在 Ubuntu 中交叉验证

启动同一台 QEMU 虚拟机中的 Ubuntu，安装 ACPI 工具：

```bash
sudo apt install acpica-tools
```

确认两个表存在：

```bash
sudo ls -l /sys/firmware/acpi/tables/FACP
sudo ls -l /sys/firmware/acpi/tables/MCFG
```

查看表内容：

```bash
sudo acpidump -n FACP
sudo acpidump -n MCFG
```

重点对比：

1. FACP 和 MCFG 的 Signature、Length、Revision 和 Checksum。
2. FACP 中的 DSDT、SCI、SMI_CMD、PM1、PM Timer、Reset Register 和 Flags。
3. MCFG 中的 ECAM Base、Segment Group、Start Bus 和 End Bus。

UEFI 和 Ubuntu 读取的是同一次启动中固件提供的 ACPI 表，因此主要字段应一致。

[Ubuntu 下 acpidump 查看 FACP 和 MCFG并与 UEFI 输出对比的图片]

### 3.7 异常结果检查

如果程序显示：

```text
ACPI 2.0 RSDP was not found.
```

说明 System Table 中没有安装 `gEfiAcpi20TableGuid` 对应的表。

如果显示：

```text
RSDP does not provide a valid XSDT.
```

说明 RSDP Signature、Revision 或 XSDT Address 不符合要求。

如果显示：

```text
MCFG was not found.
```

应确认 QEMU 是否使用 Q35。当前脚本应包含：

```text
-machine q35,smm=on
```

如果使用传统 `pc`、`i440fx` 或关闭 PCIe ECAM，平台可能不提供 MCFG。

### 3.8 测试结论

完成以上步骤后，应确认：

1. `BIOSHomeWork4.efi` 能够在 UEFI Shell 中正常运行并返回 Shell。
2. 程序通过 ACPI 2.0 Configuration Table 取得 RSDP。
3. 能够从 RSDP 中取得并解析 XSDT。
4. XSDT Entry 地址和签名能够完整输出。
5. 能够找到并解析 FACP 的主要字段。
6. 能够找到并解析 MCFG 中全部 ECAM Allocation。
7. 程序输出与 `acpiview` 或 Ubuntu `acpidump` 的结果一致。

---

## 4. 遇到问题

### 4.1 最初手动遍历 UEFI Configuration Table，代码不够简洁

最初实现了一个 `FindRsdp()`，手动遍历：

```c
gST->ConfigurationTable[Index]
```

并通过 `CompareGuid()` 查找 `gEfiAcpi20TableGuid`。这种方式原理上没有错误，但 EDK2 已经提供 `EfiGetSystemConfigurationTable()` 完成相同工作，继续手写属于重复实现。

最终删除 `FindRsdp()`，在 `UefiMain()` 中直接调用：

```c
EfiGetSystemConfigurationTable (
  &gEfiAcpi20TableGuid,
  (VOID **)&Rsdp
  );
```

同时删除不再需要的 `BaseMemoryLib` 和 `UefiBootServicesTableLib`，使 RSDP 获取逻辑更直接。

### 4.2 XSDT Entry 不能假设按8字节对齐

XSDT Header 长度为36字节，第一个 `UINT64` Entry 可能位于未按8字节对齐的地址。直接转换为 `UINT64 *` 后解引用虽然在部分 X64 环境中可能运行，但不符合可移植的底层访问要求。

解决方法是保留字节指针，并使用 `ReadUnaligned64()` 读取每个 Entry。该函数正是 EDK2 为此类场景提供的基础接口。

### 4.3 FADT 名称与 FACP Signature 容易混淆

ACPI 规范将该表称为 Fixed ACPI Description Table，缩写通常写作 FADT，但表头中的四字符 Signature 是：

```text
FACP
```

因此程序查找时必须比较 `FACP` 的标准 Signature，输出标题也使用 `FACP Table`。不能使用 `FADT` 作为 XSDT Entry Signature。

### 4.4 MCFG 不能固定只解析一个 Allocation

MCFG 固定表头后面是数量可变的 Allocation Structure。不同平台可以为多个 PCI Segment 或不同 Bus 范围提供多条 ECAM 描述。如果只把表头后面的内容强制当成一个结构，就可能遗漏后续 Segment。

最终根据 `Header.Length` 计算 Allocation Count，并使用一个简单循环逐项打印。这样既符合 MCFG 规范，也没有引入不必要的动态数组。

### 4.5 非 Q35 平台可能没有 MCFG

MCFG 描述 PCI Express ECAM。传统 QEMU `i440fx` 平台不一定提供 MCFG，因此程序可能只能找到 FACP。

测试时使用现有脚本中的：

```text
-machine q35,smm=on
```

Q35 平台提供 PCI Express 配置空间，适合验证 MCFG 解析。本程序不会为了缺少 MCFG 的平台伪造表内容，而是明确打印 `MCFG was not found`。

---

## 5. 导师评价指导
