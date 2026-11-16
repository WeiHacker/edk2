# BIOSHomeWork5：UEFI Shell 下定位 SMBIOS Table 并解析 Type 0～3 作业报告

## 1. 作业题目

### 1.1 BIOS 作业5：通过 UEFI System Table 解析 SMBIOS Type 0～3

在 EDK2 的 `OvmfPkg` 下编写一个 UEFI Shell Application，程序名称为 `BIOSHomeWork5`。程序在 UEFI Shell 下运行，通过 UEFI System Table 找到 SMBIOS Entry Point Structure，根据 Entry Point 中记录的地址和长度遍历 SMBIOS Table，并手动解析 Type 0、Type 1、Type 2 和 Type 3。

程序需要完成以下功能：

1. 通过 UEFI System Table 获取 SMBIOS 2.x Entry Point Structure。
2. 打印 Entry Point 的 Anchor、版本、校验和、表地址、表长度和结构数量等信息。
3. 根据 `TableAddress` 和 `TableLength` 遍历 SMBIOS Table。
4. 识别 SMBIOS Structure 的固定格式区、字符串区和双 `0x00` 结束标志。
5. 打印每条 Type 0～3 Structure 的地址、长度、Handle 和原始 HEX/ASCII 数据。
6. 手动解析 Type 0 BIOS Information。
7. 手动解析 Type 1 System Information。
8. 手动解析 Type 2 Base Board Information。
9. 手动解析 Type 3 System Enclosure。
10. 对 SMBIOS 中的枚举值和位字段给出对应的文字说明，使输出内容可以与 `smbiosview` 对照。
11. 不通过程序调用 `smbiosview` 完成解析，保证字段内容由本程序直接从 SMBIOS Table 中取得。
12. 代码、INF 文件和目录结构按照 EDK2/UEFI 模块规范编写，同时保持实现直接、清晰，不引入无关框架。

模块目录如下：

```text
OvmfPkg/
├── BIOSHomeWork5/
│   ├── BIOSHomeWork5.c
│   └── BIOSHomeWork5.inf
└── OvmfPkgX64.dsc
```

---

## 2. 思路

### 2.1 总体设计

SMBIOS 用于描述固件向操作系统或管理工具提供的系统硬件信息。SMBIOS Table 不是通过普通文件读取，也不需要扫描某个固定物理地址。在 UEFI 环境中，固件会把 SMBIOS Entry Point 注册到 System Table 的 Configuration Table 中，并使用 `gEfiSmbiosTableGuid` 标识 SMBIOS 2.x 表入口。

因此，本程序采用以下标准访问路径：

```text
UEFI System Table
    │
    └── Configuration Table
            │
            └── gEfiSmbiosTableGuid
                    │
                    └── SMBIOS Entry Point Structure
                            │
                            ├── TableAddress
                            ├── TableLength
                            └── NumberOfSmbiosStructures
                                    │
                                    └── SMBIOS Table
                                          ├── Type 1
                                          ├── Type 3
                                          ├── 其他 Type
                                          ├── Type 0
                                          └── Type 127
```

程序只读取固件已经建立的 SMBIOS Table，不修改表内容，也不安装新的 SMBIOS Structure。取得 Entry Point 后，直接使用 `TableAddress` 作为第一条 Structure 的地址，使用 `TableLength` 计算表尾地址，然后逐条向后遍历。

当前 OVMF 的 SMBIOS 版本配置为 2.8，因此程序使用：

```c
gEfiSmbiosTableGuid
```

取得 `SMBIOS_TABLE_ENTRY_POINT`。本作业运行环境不需要增加 SMBIOS 3.x Entry Point 的分支，避免为当前平台不存在的路径增加额外代码。

### 2.2 为什么使用 UEFI Application

本作业要求在 UEFI Shell 中手动运行程序并观察输出，因此模块类型设置为：

```ini
MODULE_TYPE = UEFI_APPLICATION
ENTRY_POINT = UefiMain
```

UEFI Application 适合这种只读检查工具：程序被执行后获取 SMBIOS 数据、打印结果，然后返回 Shell。与 DXE Driver 相比，它不需要在固件启动阶段自动加载，也不会让调试信息混入大量 DXE 日志中。

程序没有命令行参数，所以入口使用 `UefiApplicationEntryPoint` 提供的标准 `UefiMain()`，不引入 `ShellCEntryLib` 和命令行解析逻辑。

### 2.3 获取 SMBIOS Entry Point

EDK2 的 `UefiLib` 已经提供：

```c
EfiGetSystemConfigurationTable (
  IN  EFI_GUID  *TableGuid,
  OUT VOID      **Table
  );
```

程序调用：

```c
Status = EfiGetSystemConfigurationTable (
           &gEfiSmbiosTableGuid,
           (VOID **)&EntryPoint
           );
```

该函数会遍历 UEFI System Table 的 Configuration Table，并返回 `gEfiSmbiosTableGuid` 对应的 `VendorTable`。因此本程序不需要再次手写 `gST->ConfigurationTable` 遍历代码。

获取成功后，程序打印 Entry Point 中的主要字段：

| 字段 | 含义 |
| --- | --- |
| `AnchorString` | SMBIOS 2.x Entry Point 标志，正常为 `_SM_` |
| `EntryPointStructureChecksum` | Entry Point 校验和 |
| `EntryPointLength` | Entry Point Structure 长度 |
| `MajorVersion`、`MinorVersion` | SMBIOS 版本 |
| `MaxStructureSize` | 最大 SMBIOS Structure 长度 |
| `TableAddress` | SMBIOS Table 的32位地址 |
| `TableLength` | SMBIOS Table 总长度 |
| `NumberOfSmbiosStructures` | 表中 Structure 数量 |
| `EntryPointRevision` | Entry Point 格式版本 |
| `SmbiosBcdRevision` | BCD 格式的 SMBIOS 版本 |
| `IntermediateAnchorString` | 中间 Anchor，正常为 `_DMI_` |
| `IntermediateChecksum` | Intermediate Entry Point 校验和 |
| `FormattedArea` | Entry Point 中保留的格式区 |

`TableAddress` 决定从哪里开始读取第一条 SMBIOS Structure，`TableLength` 决定最多能够读取到哪里。这两个字段组合后可以得到安全的遍历范围：

```c
Structure = (SMBIOS_STRUCTURE *)(UINTN)EntryPoint->TableAddress;
TableEnd  = (UINT8 *)Structure + EntryPoint->TableLength;
```

### 2.4 SMBIOS Structure 的组成

每条 SMBIOS Structure 由固定格式区和非固定字符串区组成：

```text
+----------------------------------+
| Type                             | 1 byte
+----------------------------------+
| Length                           | 1 byte
+----------------------------------+
| Handle                           | 2 bytes
+----------------------------------+
| Type 对应的 Formatted Section    | Length 指定范围
+----------------------------------+
| String 1                         |
| 00                               |
+----------------------------------+
| String 2                         |
| 00                               |
+----------------------------------+
| 00                               | 整个字符串区结束
+----------------------------------+
| 下一条 SMBIOS Structure          |
+----------------------------------+
```

`Length` 只表示 Header 和 Formatted Section 的长度，不包含后面的字符串。字符串之间用单个 `0x00` 分隔，整个字符串区域使用连续两个 `0x00` 结束。

例如：

```text
QEMU\0Standard PC\0\0
```

第一个字符串后的 `0x00` 只表示 `QEMU` 结束，第二个字符串后的第一个 `0x00` 表示 `Standard PC` 结束，紧接着的第二个 `0x00` 表示整条 Structure 的字符串集合结束。

### 2.5 查找下一条 Structure

`GetNextStructure()` 首先跳过当前 Structure 的固定格式区：

```c
Current = (UINT8 *)Structure + Structure->Length;
```

此时 `Current` 指向第一个字符串。如果当前 Structure 没有字符串，则该位置会直接出现 `0x00 0x00`。

函数随后逐字节检查：

```c
if ((Current[0] == 0) && (Current[1] == 0)) {
  return (SMBIOS_STRUCTURE *)(Current + 2);
}
```

其中：

```text
Current[0] == *Current
Current[1] == *(Current + 1)
```

只有发现连续两个 `0x00`，才能确认当前 Structure 的字符串集合已经结束。`Current + 2` 越过这两个结束字节，正好指向下一条 Structure Header。

不能只判断单个 `0x00`，因为单个 `0x00` 也可能只是某一个字符串的结束符，后面仍然有其他字符串。

遍历过程中始终使用 `TableEnd` 进行边界限制：

```c
while ((Current + 1) < TableEnd)
```

这样在表内容异常时不会为了寻找第二个 `0x00` 而访问 SMBIOS Table 之外的内存。

### 2.6 获取 SMBIOS 字符串

SMBIOS Structure 的字符串字段并不是指针，而是从1开始的字符串编号。例如 Type 1 的 `Manufacturer` 如果等于1，表示使用该 Structure 字符串区中的第一个字符串；等于2则表示第二个字符串；等于0表示该字段没有字符串。

`GetSmbiosString()` 的处理步骤为：

1. `StringNumber == 0` 时返回空字符串。
2. 使用 `Structure + Structure->Length` 找到字符串区起点。
3. 根据字符串编号跳过前面的字符串和结束符。
4. 返回目标字符串地址。

主要关系如下：

```text
Formatted Section 中的字符串编号
              │
              └── GetSmbiosString()
                       │
                       ├── 跳过 Length 指定的固定格式区
                       ├── 跳过前面的 String\0
                       └── 返回目标 CHAR8 字符串
```

这种方式符合 SMBIOS 的字符串存储格式，也不需要为每个字符串分配新的缓冲区。

### 2.7 原始 HEX/ASCII 输出设计

为了能够与 UEFI Shell 原生 `smbiosview` 的输出对照，程序在解析字段之前先打印每条 Structure 的原始数据，包括：

```text
Type
Handle
Index
Length
Address
HEX bytes
ASCII text
```

`DumpBytes()` 每行输出16字节。可打印 ASCII 字符直接显示，不可打印字节用 `.` 表示。例如：

```text
00000000: 01 1B 00 01 01 02 03 00 ... *................*
```

这里打印的 Structure Length 不是 Header 中的 `Hdr.Length`，而是从当前 Structure 起始位置到下一条 Structure 起始位置之间的总长度，因此同时包含：

```text
Header + Formatted Section + String-set + 双 0x00
```

而字段解析中的 `Length` 使用 `Hdr.Length`，只表示格式区长度。区分这两个长度，能够解释为什么 dump 的总长度通常大于结构内部打印的 `Length`。

### 2.8 Type 0：BIOS Information 解析

Type 0 描述 BIOS 固件信息。程序将当前 Structure 转换为：

```c
SMBIOS_TABLE_TYPE0 *
```

并解析：

| 字段 | 输出内容 |
| --- | --- |
| `Vendor` | BIOS 厂商字符串 |
| `BiosVersion` | BIOS 版本字符串 |
| `BiosSegment` | BIOS 起始地址段 |
| `BiosReleaseDate` | BIOS 发布日期 |
| `BiosSize` | BIOS ROM 容量 |
| `BiosCharacteristics` | BIOS 支持能力位图 |
| `BIOSCharacteristicsExtensionBytes[0]` | Characteristics Extension Byte 1 |
| `BIOSCharacteristicsExtensionBytes[1]` | Characteristics Extension Byte 2 |
| `SystemBiosMajorRelease` | System BIOS 主版本 |
| `SystemBiosMinorRelease` | System BIOS 次版本 |
| `EmbeddedControllerFirmwareMajorRelease` | EC 固件主版本 |
| `EmbeddedControllerFirmwareMinorRelease` | EC 固件次版本 |

当 `BiosSize != 0xFF` 时，容量计算为：

```c
(BiosSize + 1) * 64 KB
```

当 `BiosSize == 0xFF` 且结构长度包含 `ExtendedBiosSize` 时，改为读取扩展容量字段。

`BiosCharacteristics` 是64位位图。程序逐位检查前32位，根据 SMBIOS 定义输出 `PCI is supported`、`BIOS is upgradeable` 等文字，并说明 Bit 32～47 和 Bit 48～63 分别保留给 BIOS Vendor 和 System Vendor。

两个 Characteristics Extension Byte 也使用相同的按位检查方式，输出 ACPI、UEFI、Virtual Machine 等能力。读取这些可选字段前会检查 `Hdr.Length`，避免旧版短结构发生越界访问。

### 2.9 Type 1：System Information 解析

Type 1 描述整机系统信息。程序解析：

```text
Manufacturer
ProductName
Version
SerialNumber
UUID
WakeUpType
SKUNumber
Family
```

UUID 是16字节二进制字段。为了与 `smbiosview` 的详细模式一致，程序通过 `DumpBytes()` 输出原始16字节，而不是只把它格式化为 GUID 字符串。

`WakeUpType` 是枚举值，程序使用 SMBIOS 定义的文字表将数值转换为 `Power Switch` 等可读说明。枚举表只是规范中固定的“数值到含义”对应关系，不参与 SMBIOS Table 的定位或遍历。

`SKUNumber` 和 `Family` 是 SMBIOS 2.4 增加的可选字段，只有 `Hdr.Length` 覆盖到相应位置时才读取。

### 2.10 Type 2：Base Board Information 解析

Type 2 描述主板或系统模块。程序解析：

```text
Manufacturer
ProductName
Version
SerialNumber
AssetTag
FeatureFlag
LocationInChassis
ChassisHandle
BoardType
NumberOfContainedObjectHandles
ContainedObjectHandles[]
```

`FeatureFlag` 是位字段，程序分别解释 Hosting Board、Removable、Replaceable 和 Hot Swappable 等属性。

`BoardType` 是枚举字段，程序将其转换为 Motherboard、Processor Module 等规范文字。

`ContainedObjectHandles` 是变长数组，因此遍历时同时检查：

1. 当前索引是否小于 `NumberOfContainedObjectHandles`。
2. 当前 Handle 是否仍位于 `Hdr.Length` 指定的固定格式区内。

当前 QEMU/OVMF 生成的 SMBIOS Table 中没有 Type 2。程序不会自行构造一条 Type 2，也不会把 Type 2 缺失当作遍历失败，而是只解析固件实际提供的 Structure。这一点与 `smbiosview` 的实际输出一致。

### 2.11 Type 3：System Enclosure 解析

Type 3 描述机箱或系统外壳信息。程序解析：

```text
Manufacturer
Type
Chassis Lock
Version
SerialNumber
AssetTag
BootupState
PowerSupplyState
ThermalState
SecurityStatus
OemDefined
Height
NumberofPowerCords
ContainedElementCount
ContainedElementRecordLength
ContainedElements[]
SKUNumber
```

`Type` 的 Bit 7 表示是否存在 Chassis Lock，低7位表示机箱类型，因此查询文字说明时使用：

```c
Type3->Type & 0x7F
```

`BootupState`、`PowerSupplyState` 和 `ThermalState` 使用同一组 System Enclosure State 枚举，常见值包括 `Safe`、`Warning` 和 `Critical`。`SecurityStatus` 使用独立的安全状态枚举。

`OemDefined` 是4字节原始字段，程序直接进行 HEX/ASCII dump。

Type 3 的 `ContainedElements` 是可变长度区域，`SKUNumber` 位于该区域之后，不能使用固定结构体成员直接访问。它的偏移计算为：

```c
SkuOffset = OFFSET_OF (SMBIOS_TABLE_TYPE3, ContainedElements) +
            ContainedElementCount * ContainedElementRecordLength;
```

只有 `Hdr.Length > SkuOffset` 时，才从该位置取出 SKU 的字符串编号。这个计算看起来比普通字段访问稍复杂，但它由 SMBIOS Type 3 的变长结构布局决定，不能把 SKU 偏移写成固定数值。

### 2.12 表遍历和终止条件

`UefiMain()` 使用如下循环遍历整个 SMBIOS Table：

```text
当前 Structure
      │
      ├── 检查 Header 和 Length 是否位于 TableEnd 以内
      ├── Type 127？是 -> 遍历结束
      ├── GetNextStructure() 找到下一条结构
      ├── Type 0～3？是 -> dump 并解析
      └── Structure = Next，继续循环
```

程序不会假设 Type 0、1、2、3 按数字顺序排列。SMBIOS Table 的 Structure 顺序由固件决定。当前 OVMF 中常见顺序是 Type 1、Type 3、其他 Type、Type 0，因此程序输出顺序可能是：

```text
Type 1
Type 3
Type 0
```

这不是排序错误。程序中的 `Index` 表示 Structure 在整张 SMBIOS Table 中的实际序号，所以即使只打印 Type 0～3，Type 0 的 Index 也可能是8，而不是2。

Type 127 表示 End-of-Table，遇到后立即结束遍历。

### 2.13 枚举说明表的设计依据

`mWakeUpType`、`mBoardType`、`mBoardFeature`、`mChassisType`、`mChassisState`、`mSecurityState`、`mBiosCharacteristics` 和两个 Extension 表中的字符串来自 SMBIOS 规范及 EDK2 原生 `SmbiosView` 对应定义。

这些数组不是从 Entry Point 中读取的，因为 Entry Point 只保存版本、地址、长度和数量等表入口信息，不包含枚举值的英文解释。

例如 Type 1 中只保存：

```text
WakeUpType = 0x06
```

`Power Switch` 是 SMBIOS 规范对 `0x06` 的定义。程序必须在代码中保存这组固定映射，才能把原始数值转换为与 `smbiosview` 一致的文字说明。

这种固定数据不会改变遍历流程。真正从 SMBIOS Table 中读取的是枚举数值，文字数组只负责显示含义。

### 2.14 模块和 INF 设计

`BIOSHomeWork5.inf` 声明：

```ini
[Defines]
  BASE_NAME   = BIOSHomeWork5
  MODULE_TYPE = UEFI_APPLICATION
  ENTRY_POINT = UefiMain

[Sources]
  BIOSHomeWork5.c

[Packages]
  MdePkg/MdePkg.dec

[LibraryClasses]
  UefiApplicationEntryPoint
  UefiLib

[Guids]
  gEfiSmbiosTableGuid
```

模块只依赖 `MdePkg`、标准应用入口和 `UefiLib`。没有动态内存、链表、Shell 命令执行接口或额外 Protocol，依赖范围与作业功能一致。

`OvmfPkgX64.dsc` 的 `[Components]` 中加入：

```text
OvmfPkg/BIOSHomeWork5/BIOSHomeWork5.inf
```

因此可以单独编译该模块，也可以随整个 OVMF 平台构建。

### 2.15 函数功能与调用关系

#### 2.15.1 `UefiMain()`

程序入口，负责：

1. 调用 `EfiGetSystemConfigurationTable()` 获取 SMBIOS Entry Point。
2. 打印 Entry Point Structure。
3. 根据 `TableAddress` 和 `TableLength` 建立遍历范围。
4. 检查每条 Structure 的基本长度。
5. 调用 `GetNextStructure()` 定位下一条 Structure。
6. 对 Type 0～3 调用 `DumpBytes()` 和 `PrintSmbiosStructure()`。
7. 遇到 Type 127 后结束。

#### 2.15.2 `GetNextStructure()`

从当前 Structure 的字符串区开始寻找连续两个 `0x00`，返回下一条 Structure 的地址，同时使用 `TableEnd` 防止越界。

#### 2.15.3 `GetSmbiosString()`

根据 SMBIOS 字符串编号，在当前 Structure 的 string-set 中定位并返回对应 `CHAR8` 字符串。

#### 2.15.4 `DumpBytes()`

按每行16字节打印 HEX 和 ASCII，用于显示 Entry Point Formatted Area、完整 Structure、Type 1 UUID 和 Type 3 OEM Defined 数据。

#### 2.15.5 `GetDescription()`

根据枚举数值从固定说明表中取得文字。如果数值超出当前说明表范围，则返回 `Unknown`。

#### 2.15.6 `PrintSmbiosStructure()`

根据 `Structure->Type` 使用 `switch` 分别解析 Type 0、1、2、3。该函数只负责类型相关字段，不负责查找 Entry Point 和遍历整张表。

完整调用关系如下：

```text
UefiMain()
    │
    ├── EfiGetSystemConfigurationTable()
    │       └── 取得 SMBIOS_TABLE_ENTRY_POINT
    │
    ├── DumpBytes()
    │       └── 打印 Entry Point FormattedArea
    │
    └── 遍历 SMBIOS Structure
            │
            ├── GetNextStructure()
            │       └── 寻找 string-set 的双 0x00
            │
            ├── DumpBytes()
            │       └── 打印完整 Structure
            │
            └── PrintSmbiosStructure()
                    │
                    ├── GetSmbiosString()
                    │       └── 取得字符串字段
                    │
                    ├── GetDescription()
                    │       └── 解释枚举值
                    │
                    └── DumpBytes()
                            ├── UUID
                            └── OemDefined
```

---

## 3. 测试

### 3.1 编译 BIOSHomeWork5

1) 打开 PowerShell，进入 EDK2 根目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 初始化环境并单独编译模块：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork5\BIOSHomeWork5.inf -a X64 -b DEBUG -t VS2022"
```

如果当前终端已经完成 EDK2 环境初始化，也可以执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork5\BIOSHomeWork5.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 检查生成文件：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork5.efi
```

预期编译过程没有 error，并生成 `BIOSHomeWork5.efi`。

[BIOSHomeWork5 模块编译成功及 EFI 文件生成的图片]

### 3.2 准备 UEFI Shell 共享目录

1) 创建共享目录：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force
```

2) 复制 EFI 文件：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork5.efi `
  .\uefi_share\BIOSHomeWork5.efi `
  -Force
```

3) 启动 QEMU 并将共享目录作为 FAT 设备挂载：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

### 3.3 在 UEFI Shell 中执行程序

进入 UEFI Shell 后刷新映射：

```text
Shell> map -r
Shell> fs0:
FS0:\> ls
```

如果 `fs0:` 中没有 `BIOSHomeWork5.efi`，依次检查 `fs1:`、`fs2:`。

执行程序：

```text
FS0:\> BIOSHomeWork5.efi
```

输出较多时，可以重定向到文件：

```text
FS0:\> BIOSHomeWork5.efi > BIOSHomeWork5.txt
FS0:\> type BIOSHomeWork5.txt
```

程序应首先显示 SMBIOS Entry Point Structure。当前 OVMF 环境中的典型结果为：

```text
SMBIOS Entry Point Structure:
Anchor String:        _SM_
Version:              2.8
Number of Structures: 11
Max Struct size:      76
Table Address:        0x...
Table Length:         420
Inter Anchor:         _DMI_
```

地址和 Checksum 由本次启动生成，不要求与示例完全相同。

[BIOSHomeWork5 打印 SMBIOS Entry Point Structure 和 Formatted Area 的图片]

### 3.4 验证 Structure 遍历、Type 1 和 Type 3

程序应在每条目标 Structure 前显示：

```text
Type=1, Handle=0x100
Dump Structure as:
Index=0,Length=0x...,Addr=0x...
```

随后显示 Type 1 的解析结果，重点确认：

```text
Type: System Information
Manufacturer: QEMU
ProductName: Standard PC (Q35 + ICH9, 2009)
Dump Uuid
System Wakeup Type: Power Switch
```

Type 3 的典型输出为：

```text
Type: System Enclosure
Manufacturer: QEMU
System Enclosure or Chassis Types: Other
Bootup state System Enclosure or Chassis Status: Safe
Power Supply State System Enclosure or Chassis Status: Safe
Thermal state System Enclosure or Chassis Status: Safe
Security Status System Enclosure or Chassis Security Status: Unknown
Dump OemDefined
```

[BIOSHomeWork5 的 Type 1、UUID dump 和 Type 3解析结果的图片]

### 3.5 验证 Type 0

在输出中找到 Type 0。当前环境中 Type 0 的 Index 可能为8，因为 Index 按整张 SMBIOS Table 计算，中间存在其他没有显示详细字段的 Type。

重点确认：

```text
Type=0, Handle=0x0
Type: BIOS Information
Vendor: EDK II
BIOS Version: unknown
BIOS Starting Address Segment: 0xE800
BIOS Release Date: 02/02/2022
BIOS ROM Size: 64 KB
BIOS Characteristics are not supported
UEFI Specification is supported
SMBIOS table describes a virtual machine
```

同时确认 System BIOS 和 Embedded Controller Firmware 的主、次版本分别输出。

[BIOSHomeWork5 的 Type 0 原始数据和 BIOS Characteristics 解析结果的图片]

### 3.6 与 smbiosview 对比

在相同一次 QEMU 启动中执行：

```text
FS0:\> smbiosview -a -b
```

对比以下内容：

1. Entry Point 的版本、Table Address、Table Length 和 Structure Count。
2. Type、Handle、Index 和 Structure dump。
3. Type 1 的 Manufacturer、ProductName、UUID 和 WakeUpType。
4. Type 3 的机箱类型、运行状态、安全状态和 OEM Defined。
5. Type 0 的 Vendor、BIOS Version、ROM Size 和 Characteristics。

两次命令必须在同一次启动中执行，否则 Table Address 可能变化。字段名称和解析内容应基本一致；`smbiosview` 自身的 QueryType、QueryHandle、ShowType 和分页提示属于命令内部状态，不属于 SMBIOS Entry Point 数据，本程序不把它们当作表字段解析。

当前 OVMF 的 `smbiosview` 同样没有输出 Type 2，说明 Type 2 确实没有被固件放入表中，不是 `BIOSHomeWork5` 漏掉了该结构。

[BIOSHomeWork5 与 smbiosview 的 Entry Point、Type 0、Type 1和 Type 3 对比图片]

### 3.7 测试结论

完成以上测试后，应确认：

1. `BIOSHomeWork5.efi` 可以在 UEFI Shell 中运行并正常返回。
2. 程序通过 `gEfiSmbiosTableGuid` 取得 SMBIOS 2.x Entry Point。
3. Entry Point 的关键字段能够完整打印。
4. 程序能够在 `TableLength` 范围内逐条遍历 SMBIOS Structure。
5. 原始 Structure dump 与 `smbiosview` 对应数据一致。
6. Type 0、Type 1 和 Type 3 能够在当前 OVMF 环境中正确解析。
7. 如果平台提供 Type 2，程序能够解析其标准字段和 Contained Handles。
8. Type 2 不存在时程序仍正常结束，不把固件数据缺失误判为应用错误。
9. 枚举文字和位字段解释与 SMBIOS 规范及 `smbiosview` 输出一致。

---

## 4. 遇到问题

### 4.1 最初直接调用 smbiosview，不能体现手动解析过程

最初曾考虑通过 ShellExecute 执行：

```text
smbiosview -a -b
```

这种方式虽然能够显示 SMBIOS 数据，但解析工作由 Shell 自带命令完成，应用程序本身没有访问 Entry Point、遍历 Table 或解释 Type 字段，无法达到本作业“在 EDK2 中编写程序访问和解析 SMBIOS”的目的。

最终删除 Shell 命令调用，改为通过 `EfiGetSystemConfigurationTable()` 获取 Entry Point，并手工解析 Type 0～3。

### 4.2 Entry Point 最初只打印了少数字段

最初只显示 Version、Table Address、Table Length 和 Structure Count，与 `smbiosview` 的 Entry Point 输出相比不完整。

后续补充 Anchor、EPS Checksum、Entry Point Length、Max Structure Size、Revision、BCD Revision、Intermediate Anchor、Intermediate Checksum 和 Formatted Area，使 Entry Point Structure 的主要内容都能直接观察。

### 4.3 把 Type 2 缺失误认为遍历失败

程序最初要求 Type 0～3 必须全部出现，只要其中一个 Type 不存在就返回失败。实际运行时，当前 QEMU/OVMF 表中只有 Type 1、Type 3 和 Type 0，没有 Type 2。

通过与同一次启动中的 `smbiosview` 对比，确认原生命令也没有 Type 2，因此问题来自固件实际数据，不是 `GetNextStructure()` 遍历错误。

最终删除“必须找齐 Type 0～3”的状态判断。程序现在只解析实际存在的目标 Type，完整遍历成功后返回 `EFI_SUCCESS`。

### 4.4 最初没有理解为什么使用双 0x00 查找下一条 Structure

单个 `0x00` 只表示一个字符串结束，不能代表整条 Structure 结束。如果在第一个字符串结束处就返回，后续字符串会被错误地解释为 SMBIOS Header。

根据 SMBIOS string-set 格式，只有连续两个 `0x00` 才表示整组字符串结束，因此使用：

```c
(Current[0] == 0) && (Current[1] == 0)
```

其中 `Current[0]` 是当前字节，`Current[1]` 是下一个字节。确认双零后返回 `Current + 2`，即可定位下一条 Structure。

### 4.5 字段只打印数值，与 smbiosview 的可读结果差距较大

早期版本直接打印：

```text
Wake-up Type: 6
Boot State: 3
Security: 2
```

数值本身没有错误，但不能直观看出 `6` 表示 Power Switch、`3` 表示 Safe、`2` 表示 Unknown。

最终根据 SMBIOS 规范和 EDK2 `SmbiosView` 的定义增加固定枚举说明表。程序仍从 SMBIOS Structure 读取真实数值，再使用说明表转换为文字，没有把当前机器的解析结果硬编码到输出中。

### 4.6 Type 3 的 SKU 不能直接使用固定偏移

Type 3 在 SKU 前存在变长的 `ContainedElements`。如果直接把 SKU 写死在某个偏移，当 `ContainedElementCount` 或 `ContainedElementRecordLength` 改变时就会读错位置。

最终根据 SMBIOS Type 3 布局，使用：

```text
ContainedElements 起点 + Count × RecordLength
```

计算 SKU 字符串编号的位置，并在读取前检查 `Hdr.Length`。

### 4.7 UEFI Shell 屏幕无法同时显示全部解析结果

加入 Structure dump 和详细字段后，输出内容超过一屏，前面的 Entry Point 或 Type 1 容易被后续内容滚动覆盖。

测试时使用输出重定向：

```text
BIOSHomeWork5.efi > BIOSHomeWork5.txt
```

再通过 `type BIOSHomeWork5.txt` 分段查看，既不需要在程序中加入分页控制，也便于保存和对比测试结果。

---

## 5. 导师评价指导
