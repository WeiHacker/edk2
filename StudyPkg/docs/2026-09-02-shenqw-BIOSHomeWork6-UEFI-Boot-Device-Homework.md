# BIOSHomeWork6：UEFI Shell 下列出全部启动设备作业报告

## 1. 作业题目

### 1.1 BIOS 作业6：列出所有 UEFI 启动设备及其 Device Path

在 EDK2 的 `OvmfPkg` 下编写一个 UEFI Shell Application，程序名称为 `BIOSHomeWork6`。程序在 UEFI Shell 下运行，读取固件当前注册的全部 Boot Load Option，并打印每个启动项的编号、描述、活动状态和 Device Path。

程序需要完成以下功能：

1. 获取 `BootOrder` 中登记的全部 UEFI 启动项。
2. 按照固件实际启动顺序逐项显示 `Boot####` 编号。
3. 打印每个启动项的 Description。
4. 根据 `LOAD_OPTION_ACTIVE` 属性显示 Active 或 Inactive。
5. 将二进制 `EFI_DEVICE_PATH_PROTOCOL` 转换成可读文本。
6. 正确释放启动项数组和 Device Path 文本占用的内存。
7. 代码、INF 文件和目录结构按照 EDK2/UEFI 模块规范编写。
8. 保持程序简单，不重复实现 EDK2 已有的 Boot Manager 解析功能。

模块目录如下：

```text
OvmfPkg/
├── BIOSHomeWork6/
│   ├── BIOSHomeWork6.c
│   └── BIOSHomeWork6.inf
└── OvmfPkgX64.dsc
```

---

## 2. 思路

### 2.1 对“可启动设备”的理解

UEFI 固件不会只保存一个启动设备，而是使用一组全局变量记录启动选项。主要变量包括：

```text
BootOrder
Boot0000
Boot0001
Boot0002
...
```

`BootOrder` 是一个 `UINT16` 数组，其中每个数值对应一个 `Boot####` 变量。例如：

```text
BootOrder = { 0004, 0000, 0001, 0002, 0005 }
```

表示固件的启动顺序为：

```text
Boot0004
Boot0000
Boot0001
Boot0002
Boot0005
```

每个 `Boot####` 变量内部保存一个 UEFI Load Option，其中包含：

```text
Attributes
FilePathListLength
Description
FilePathList
OptionalData
```

因此，本作业所说的“所有可启动设备”，具体实现为列出 `BootOrder` 所引用的全部 Boot Load Option。这些启动项通常指向磁盘上的 EFI Loader，也可能指向固件内部的 Setup、Boot Manager 或 UEFI Shell。

需要特别说明：本程序不是扫描所有 PCI、USB、SATA 或 NVMe 物理设备，也不会主动创建新的启动项。它显示的是当前固件已经注册并纳入 `BootOrder` 的启动入口，这与 UEFI Boot Manager 实际使用的启动列表一致。

### 2.2 总体设计

程序采用以下调用流程：

```text
UEFI Shell
    │
    └── BIOSHomeWork6.efi
            │
            └── UefiMain()
                    │
                    ├── EfiBootManagerGetLoadOptions()
                    │       │
                    │       ├── 读取 BootOrder
                    │       ├── 读取对应 Boot####
                    │       └── 返回 Load Option 数组
                    │
                    ├── 遍历 BootOptions[]
                    │       │
                    │       ├── 打印编号和 Description
                    │       ├── 判断 LOAD_OPTION_ACTIVE
                    │       └── ConvertDevicePathToText()
                    │
                    ├── FreePool(DevicePathText)
                    └── EfiBootManagerFreeLoadOptions()
```

程序只有一个自定义函数 `UefiMain()`。启动项读取和解析使用 EDK2 已经提供的 `UefiBootManagerLib`，Device Path 转换使用 `DevicePathLib`。这样既能完成作业要求，也避免手工解析变长的 `EFI_LOAD_OPTION`。

### 2.3 为什么使用 UEFI Application

作业要求在 UEFI Shell 中手动执行程序，因此 INF 中使用：

```ini
MODULE_TYPE = UEFI_APPLICATION
ENTRY_POINT = UefiMain
```

UEFI Application 执行结束后会返回 Shell，适合反复运行、截图以及和 `bcfg boot dump -v` 对照。

如果实现为 DXE Driver，程序会在固件启动阶段自动执行，输出会进入调试日志，不方便在 Shell 中直接观察。本作业只是读取启动项，不需要在 DXE 阶段安装 Protocol 或注册事件，因此 UEFI Application 更合适。

程序没有命令行参数，所以使用标准 `UefiMain()`，不引入 Shell 参数解析库。

### 2.4 为什么使用 EfiBootManagerGetLoadOptions

EDK2 在 `UefiBootManagerLib` 中提供：

```c
EFI_BOOT_MANAGER_LOAD_OPTION *
EFIAPI
EfiBootManagerGetLoadOptions (
  OUT UINTN                             *LoadOptionCount,
  IN  EFI_BOOT_MANAGER_LOAD_OPTION_TYPE LoadOptionType
  );
```

本程序调用：

```c
BootOptions = EfiBootManagerGetLoadOptions (
                &BootOptionCount,
                LoadOptionTypeBoot
                );
```

这个函数会根据 `BootOrder` 和它引用的 `Boot####` 变量，返回一个已经解析好的 `EFI_BOOT_MANAGER_LOAD_OPTION` 数组。

如果手工读取变量，需要自己完成：

1. 两次调用 `GetVariable()` 取得变量大小和内容。
2. 遍历 `BootOrder` 数组。
3. 组合 `Boot%04x` 变量名。
4. 解析 `EFI_LOAD_OPTION` 的固定字段和变长 Description。
5. 计算 FilePathList 的起始位置。
6. 处理 Device Path 可能未自然对齐的问题。
7. 计算 OptionalData 的位置和长度。
8. 管理多个动态缓冲区。

这些步骤适合用于专门研究 `EFI_LOAD_OPTION` 内存布局，但本作业目标只是列出启动设备。EDK2 已经提供标准库完成这些工作，继续手写会明显增加代码量和错误风险。因此直接使用 `UefiBootManagerLib` 更符合本次作业强调的 simple 原则。

### 2.5 两个参数的含义

第一个参数为：

```c
&BootOptionCount
```

它是输出参数。函数返回后，`BootOptionCount` 保存数组中启动项的数量。传递地址是因为库函数需要修改调用者的变量。

第二个参数为：

```c
LoadOptionTypeBoot
```

它表示读取 Boot 类型的 Load Option，也就是 `BootOrder` 和 `Boot####`，而不是 Driver 类型的 `DriverOrder` 和 `Driver####`。

EDK2 定义的 Load Option 类型包括：

```c
LoadOptionTypeDriver
LoadOptionTypeSysPrep
LoadOptionTypeBoot
LoadOptionTypePlatformRecovery
```

本作业只需要可启动项，因此使用 `LoadOptionTypeBoot`。

### 2.6 返回值和 EFI_BOOT_MANAGER_LOAD_OPTION

`EfiBootManagerGetLoadOptions()` 的返回值为：

```c
EFI_BOOT_MANAGER_LOAD_OPTION *BootOptions;
```

它指向动态分配的数组。数组元素数量由 `BootOptionCount` 指定：

```text
BootOptions[0]
BootOptions[1]
...
BootOptions[BootOptionCount - 1]
```

本作业使用的主要成员如下：

| 成员 | 含义 |
| --- | --- |
| `OptionNumber` | `Boot####` 中的十六进制编号 |
| `OptionType` | Load Option 类型，本程序中为 Boot |
| `Attributes` | 启动项属性，如 Active |
| `Description` | 用户可读的启动项名称 |
| `FilePath` | 启动项对应的二进制 Device Path |
| `OptionalData` | 传递给 EFI Image 的可选数据 |
| `OptionalDataSize` | OptionalData 长度 |

例如：

```c
BootOptions[Index].OptionNumber
```

如果值为4，显示时对应：

```text
Boot0004
```

```c
BootOptions[Index].Description
```

可能显示：

```text
ubuntu
EFI Firmware Setup
EFI Internal Shell
```

### 2.7 为什么返回顺序不是按 Boot 编号排列

`EfiBootManagerGetLoadOptions()` 按 `BootOrder` 返回启动项，不会按 `Boot####` 的编号大小重新排序。

当前测试结果为：

```text
Boot0004
Boot0000
Boot0001
Boot0002
Boot0005
```

这说明 `Boot0004 ubuntu` 是当前首选启动项。虽然它的编号大于 `Boot0000`，但固件启动时仍会优先尝试它。

这种顺序正是作业需要展示的真实启动顺序，所以程序直接遍历返回数组，不增加排序操作。

### 2.8 判断启动项是否活动

`Attributes` 是32位属性字段。程序通过：

```c
(BootOptions[Index].Attributes & LOAD_OPTION_ACTIVE) != 0
```

判断 Bit 0 是否置位。

如果置位，打印：

```text
Status: Active
```

否则打印：

```text
Status: Inactive
```

Active 表示该启动项允许被 Boot Manager 按启动顺序尝试。Inactive 启动项虽然仍可能保存在 NVRAM 中，但通常不会参与自动启动。

这里只判断作业需要的 Active 属性，没有继续展开 Force Reconnect、Hidden、Category 等字段，避免把简单的启动设备列表变成完整的 Load Option 属性分析工具。

### 2.9 Device Path 转换

`FilePath` 的类型为：

```c
EFI_DEVICE_PATH_PROTOCOL *
```

它在内存中是一组二进制 Device Path Node，不能直接使用 `%s` 打印。程序调用：

```c
DevicePathText = ConvertDevicePathToText (
                   BootOptions[Index].FilePath,
                   FALSE,
                   FALSE
                   );
```

两个 `FALSE` 分别表示：

1. `DisplayOnly = FALSE`：使用较完整的文本表达，而不是只用于界面显示的简写。
2. `AllowShortcuts = FALSE`：不使用 Device Path 快捷形式，便于观察完整节点。

例如 Ubuntu 启动项可以显示为：

```text
HD(1,GPT,...)/\EFI\ubuntu\shimx64.efi
```

它表示先定位 GPT 磁盘分区，再在该分区上找到 Ubuntu 的 UEFI Loader。

固件内部应用可能显示为：

```text
Fv(...)/FvFile(...)
```

其中 `Fv` 表示 Firmware Volume，`FvFile` 表示固件卷中的某个 FFS File。`EFI Firmware Setup` 和 `EFI Internal Shell` 使用这种路径是正常现象。

某些设备启动项可能只显示：

```text
PciRoot(0x0)/Pci(0x3,0x0)
```

它表示该启动项关联到 PCI Root Bridge 下的某个 PCI 设备。

### 2.10 内存释放设计

`ConvertDevicePathToText()` 返回动态分配的 `CHAR16` 字符串。每次打印完成后需要执行：

```c
if (DevicePathText != NULL) {
  FreePool (DevicePathText);
}
```

`BootOptions` 也是动态分配的数据，并且数组内部的 Description、FilePath 和 OptionalData 可能各自拥有缓冲区。因此不能只调用：

```c
FreePool (BootOptions);
```

程序使用配套接口：

```c
EfiBootManagerFreeLoadOptions (
  BootOptions,
  BootOptionCount
  );
```

由 `UefiBootManagerLib` 统一释放数组及其内部成员，符合谁分配、谁提供释放接口的使用原则。

### 2.11 无启动项时的处理

当不存在 Boot Load Option 时，`EfiBootManagerGetLoadOptions()` 返回 `NULL`。程序进行检查：

```c
if (BootOptions == NULL) {
  Print (L"No UEFI boot options were found.\n");
  return EFI_NOT_FOUND;
}
```

这样不会继续访问空指针，也能让 Shell 看到明确的错误结果。

### 2.12 当前测试结果的含义

当前 QEMU/OVMF 环境中程序列出5个启动项：

| 启动项 | Description | Device Path 含义 |
| --- | --- | --- |
| `Boot0004` | `ubuntu` | GPT 分区上的 `\EFI\ubuntu\shimx64.efi` |
| `Boot0000` | `BootManagerMenuApp` | Firmware Volume 中的 Boot Manager Menu |
| `Boot0001` | `EFI Firmware Setup` | Firmware Volume 中的 Setup 应用 |
| `Boot0002` | `EFI Internal Shell` | Firmware Volume 中的 UEFI Shell |
| `Boot0005` | `UEFI Misc Device` | PCI Root Bridge 下的启动设备 |

这些项目不全是物理磁盘，但它们都是 UEFI Boot Manager 能够处理的 Boot Load Option，因此都属于程序应该列出的内容。

### 2.13 模块文件设计

`BIOSHomeWork6.inf` 的关键配置为：

```ini
[Defines]
  BASE_NAME   = BIOSHomeWork6
  MODULE_TYPE = UEFI_APPLICATION
  ENTRY_POINT = UefiMain

[Packages]
  MdePkg/MdePkg.dec
  MdeModulePkg/MdeModulePkg.dec

[LibraryClasses]
  DevicePathLib
  MemoryAllocationLib
  UefiApplicationEntryPoint
  UefiBootManagerLib
  UefiLib
```

各 LibraryClass 的用途为：

| LibraryClass | 用途 |
| --- | --- |
| `UefiApplicationEntryPoint` | 提供标准 UEFI Application 入口封装 |
| `UefiBootManagerLib` | 获取并释放 Boot Load Option |
| `DevicePathLib` | 将二进制 Device Path 转换为文本 |
| `MemoryAllocationLib` | 释放 Device Path 文本缓冲区 |
| `UefiLib` | 使用 `Print()` 输出到 UEFI Console |

`OvmfPkgX64.dsc` 的 `[Components]` 中加入：

```text
OvmfPkg/BIOSHomeWork6/BIOSHomeWork6.inf
```

这样既可以单独编译模块，也可以随 OVMF 平台一起构建。

### 2.14 函数功能与调用关系

本程序只定义 `UefiMain()` 一个函数，它负责完整流程：

1. 调用 `EfiBootManagerGetLoadOptions()` 获取全部 Boot Load Option。
2. 检查返回值是否为 `NULL`。
3. 打印启动项总数。
4. 使用 `for` 循环遍历启动项数组。
5. 调用 `ConvertDevicePathToText()` 取得文本路径。
6. 打印 OptionNumber、Description、Status 和 DevicePath。
7. 调用 `FreePool()` 释放当前 Device Path 文本。
8. 循环结束后调用 `EfiBootManagerFreeLoadOptions()`。
9. 返回 `EFI_SUCCESS`。

调用关系如下：

```text
UefiMain()
    │
    ├── EfiBootManagerGetLoadOptions()
    │       └── 返回 BootOptions[] 和 BootOptionCount
    │
    ├── for (Index = 0; Index < BootOptionCount; Index++)
    │       │
    │       ├── ConvertDevicePathToText()
    │       ├── Print()
    │       └── FreePool(DevicePathText)
    │
    └── EfiBootManagerFreeLoadOptions()
```

整个程序没有事件、Protocol 安装、链表、自定义容器或额外状态机，代码规模与作业目标相匹配。

---

## 3. 测试

### 3.1 编译 BIOSHomeWork6

1) 打开 PowerShell，进入 EDK2 根目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 初始化环境并单独编译模块：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork6\BIOSHomeWork6.inf -a X64 -b DEBUG -t VS2022"
```

如果当前 PowerShell 已经初始化 EDK2 环境，也可以执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork6\BIOSHomeWork6.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 检查生成文件：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork6.efi
```

预期编译过程没有 error，并生成 `BIOSHomeWork6.efi`。

[BIOSHomeWork6 模块编译成功及 EFI 文件生成的图片]

### 3.2 准备共享目录并启动 QEMU

1) 将程序复制到共享目录：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force

Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork6.efi `
  .\uefi_share\BIOSHomeWork6.efi `
  -Force
```

2) 启动 QEMU：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

进入 OVMF 界面后选择 UEFI Internal Shell。

### 3.3 在 UEFI Shell 中运行

刷新设备映射并找到共享目录：

```text
Shell> map -r
Shell> fs0:
FS0:\> ls
```

如果 `fs0:` 中没有 `BIOSHomeWork6.efi`，继续检查 `fs1:`、`fs2:`。

执行程序：

```text
FS0:\> BIOSHomeWork6.efi
```

当前环境中的典型输出为：

```text
UEFI Boot Device List
Boot option count: 5

[0] Boot0004  ubuntu
    Status:     Active
    DevicePath: HD(1,GPT,...)/\EFI\ubuntu\shimx64.efi

[1] Boot0000  BootManagerMenuApp
    Status:     Active
    DevicePath: Fv(...)/FvFile(...)

[2] Boot0001  EFI Firmware Setup
    Status:     Active
    DevicePath: Fv(...)/FvFile(...)

[3] Boot0002  EFI Internal Shell
    Status:     Active
    DevicePath: Fv(...)/FvFile(...)

[4] Boot0005  UEFI Misc Device
    Status:     Active
    DevicePath: PciRoot(0x0)/Pci(0x3,0x0)
```

实际 Boot 编号、数量、描述和 Device Path 取决于当前 NVRAM、虚拟磁盘、ISO 和 QEMU 设备参数，不要求与示例完全相同。

[UEFI Shell 下 BIOSHomeWork6 列出全部启动项和 Device Path 的图片]

### 3.4 使用 bcfg 交叉验证

在同一次 UEFI Shell 会话中执行：

```text
FS0:\> bcfg boot dump -v
```

重点对比：

1. 启动项总数。
2. `Boot####` 编号。
3. 启动项排列顺序。
4. Description。
5. Device Path。

程序输出和 `bcfg boot dump -v` 都来自当前固件的 Boot 变量，因此对应启动项应一致。文本格式可能不同，但表达的 Device Path 节点应相同。

[BIOSHomeWork6 输出与 bcfg boot dump -v 结果对比的图片]

### 3.5 验证 Active 和 Inactive 状态

如果当前所有启动项都是 Active，程序会全部显示：

```text
Status: Active
```

可以使用 `bcfg boot dump -v` 检查相应 Load Option 的 Attributes，确认 `LOAD_OPTION_ACTIVE` 位为1。

如果测试环境中存在 Inactive 启动项，程序应显示：

```text
Status: Inactive
```

本项只验证属性读取，不建议为了截图随意删除或覆盖 Ubuntu 启动项。

### 3.6 测试结论

完成测试后，应确认：

1. `BIOSHomeWork6.efi` 能够在 UEFI Shell 中正常执行并返回。
2. 程序能够取得 Boot Load Option 数组和准确的启动项数量。
3. 输出顺序与 `BootOrder` 一致，而不是按 Boot 编号排序。
4. 每个启动项都显示 Boot 编号和 Description。
5. Active/Inactive 状态能够正确显示。
6. Device Path 能够转换为完整、可读的文本。
7. 输出结果能够与 `bcfg boot dump -v` 对应。
8. 程序结束后没有保留已分配的 Load Option 或 Device Path 文本缓冲区。

---

## 4. 遇到问题

### 4.1 手工解析 BootOrder 和 Boot#### 会使简单作业复杂化

最直接的底层实现是调用 `GetVariable()` 读取 `BootOrder`，再逐个读取 `Boot####`。但 `EFI_LOAD_OPTION` 包含变长 Description 和 FilePathList，并且 FilePathList 可能未自然对齐，需要增加长度检查、偏移计算、对齐复制和多次内存分配。

这些代码能够展示 Load Option 的底层格式，但会让“列出启动设备”这个简单作业变得过长。

最终使用 EDK2 标准 `UefiBootManagerLib`。它仍然读取相同的 UEFI 变量，只是复用 EDK2 已经验证过的解析逻辑，使本程序只关注结果展示。

### 4.2 Boot0004 为什么排在 Boot0000 前面

最初容易把 `Boot####` 编号理解成启动顺序，认为 `Boot0000` 必须是第一项。实际上编号只是变量标识，真正顺序由 `BootOrder` 决定。

当前 `Boot0004 ubuntu` 排在第一项，说明 BootOrder 首项为 `0x0004`。程序直接使用库返回顺序，不进行排序，结果才与固件真正的启动顺序一致。

### 4.3 启动列表中为什么有 Setup 和 Internal Shell

“启动设备”容易被理解为只有硬盘、光驱和网卡，但 UEFI Boot Option 的目标也可以是 Firmware Volume 内的应用。

因此以下项目属于正常结果：

```text
BootManagerMenuApp
EFI Firmware Setup
EFI Internal Shell
```

它们的 Device Path 使用 `Fv()/FvFile()`，表示 EFI Image 位于固件卷，而不是硬盘文件系统中。

### 4.4 Device Path 不能直接使用 Print 输出

`BootOptions[Index].FilePath` 是二进制 Device Path Node，不是 `CHAR16` 字符串。如果直接使用 `%s`，会把二进制内容错误地当作字符串读取。

最终调用 `ConvertDevicePathToText()` 将其转换为文本，再使用 `%s` 输出。

### 4.5 ConvertDevicePathToText 返回的内存需要逐项释放

每次转换都会产生一个新的动态字符串。如果只在循环结束后释放最后一次结果，前面启动项对应的字符串都会泄漏。

因此程序在每次打印后立即调用：

```c
FreePool (DevicePathText);
```

然后再处理下一项。

### 4.6 BootOptions 不能只使用 FreePool 释放

`BootOptions` 不只是一个简单数组，内部还包含 Description、FilePath 和 OptionalData 等由库管理的数据。只释放数组首地址会遗漏内部缓冲区。

最终使用与获取函数配套的：

```c
EfiBootManagerFreeLoadOptions (
  BootOptions,
  BootOptionCount
  );
```

完成统一释放。

### 4.7 EfiBootManagerGetLoadOptions 不会扫描全部物理设备

该函数返回的是 `BootOrder` 引用的启动项，不是系统中所有能够连接的硬件 Handle。如果某个磁盘存在但没有对应 `Boot####`，它不会自动出现在本程序列表中。

本作业的验证目标是固件已经登记的 UEFI 启动设备，因此当前实现符合要求。如果题目进一步要求扫描所有潜在启动介质，就需要另外枚举 Simple File System、Block I/O 或 Load File Protocol，那属于不同的功能范围。

---

## 5. 导师评价指导
