# BIOSHomeWork2.1：抓取并打印 UEFI Driver List 作业报告

## 1. 作业题目

### 1.1 BIOS 作业2-1：抓取 UEFI Driver List

在 EDK2 的 `OvmfPkg` 下编写一个小型 UEFI Application，程序名称为 `BIOSHomeWork2.1`。程序在 UEFI Shell 下运行后，参考 Shell 原生 `drivers` 命令的工作方式，抓取当前系统中的 UEFI Driver List，并打印每个驱动的主要信息。

程序需要输出以下内容：

1. 当前系统中实现 UEFI Driver Model 的驱动数量。
2. Driver Binding Handle。
3. `EFI_DRIVER_BINDING_PROTOCOL.Version`。
4. Driver Name。
5. Image Name。

模块源码和 INF 文件按照 EDK2 编码及模块描述规范编写，放在 `OvmfPkg` 下，并加入 `OvmfPkgX64.dsc`。最终生成的程序为：

```text
BIOSHomeWork2.1.efi
```

---

## 2. 思路

### 2.1 作业目标分析

这个作业表面上是“打印一个驱动列表”，但首先需要明确什么才算 UEFI Driver List。

在 UEFI 中，已经加载的 PE/COFF 镜像并不一定都是驱动。例如 UEFI Application、Boot Manager、UEFI Shell 和普通 EFI 工具也会对应 Loaded Image。反过来，有些 DXE 模块虽然属于固件驱动，却不一定实现标准 UEFI Driver Model。

因此，如果只是枚举所有安装了 `EFI_LOADED_IMAGE_PROTOCOL` 的 Handle，得到的是 Loaded Image List，其中会混入应用程序和其他镜像，不能直接等同于 Shell `drivers` 命令显示的 Driver List。

Shell 原生 `drivers` 命令采用的主要筛选依据是：

```text
Handle 上是否安装 EFI_DRIVER_BINDING_PROTOCOL
```

`EFI_DRIVER_BINDING_PROTOCOL` 是 UEFI Driver Model 的核心 Protocol。一个驱动通过它提供 `Supported()`、`Start()` 和 `Stop()` 操作，完成对 Controller Handle 的检测、管理和解除管理。因此，枚举安装了该 Protocol 的 Handle，能够得到符合 UEFI Driver Model 的驱动集合。

本程序采用和原生 `drivers` 命令相同的核心依据，但没有复制原生命令的全部功能。原生命令还会处理命令行参数、语言选择、HII 字符串、配置与诊断能力、Controller 数量、Child Handle 数量、输出分页和标准格式输出。这些内容并不是本作业的重点。

为了保持程序简单，本作业只保留能够说明驱动身份的关键信息：

```text
Driver Handle
Driver Version
Driver Name
Image Name
```

### 2.2 为什么实现为 UEFI Application

本作业要求在 UEFI Shell 下手动运行一个小程序，因此模块类型选择：

```ini
MODULE_TYPE = UEFI_APPLICATION
```

选择 UEFI Application 的原因如下：

1. 可以从 Shell 中直接执行，便于观察输出。
2. 可以使用 Boot Services 枚举当前 Handle Database。
3. 不需要在 DXE 阶段自动打印大量信息。
4. 不需要创建 ReadyToBoot Event 或其他回调。
5. 不需要把应用嵌入固件卷并由 Dispatcher 自动调度。

如果将它实现为 DXE Driver，程序会在固件启动过程中自动运行，输出只能从 Debug Log 中查看，不符合“在 Shell 下使用小程序”的使用方式。UEFI Application 更适合本作业，也能让代码保持直接。

### 2.3 模块文件结构

模块位于：

```text
OvmfPkg/BIOSHomeWork2.1/
├── BIOSHomeWork2.1.c
└── BIOSHomeWork2.1.inf
```

没有额外创建 `.h` 文件。当前模块只有一个 C 文件，没有跨文件共享的结构体、宏或函数声明。Driver Binding、Component Name、Loaded Image 和 Firmware Volume 等结构均由 EDK2 标准头文件提供，因此不需要为了形式而增加一个内容很少的头文件。

模块在 `OvmfPkg/OvmfPkgX64.dsc` 的 `[Components]` 中声明：

```ini
OvmfPkg/BIOSHomeWork2.1/BIOSHomeWork2.1.inf
```

该声明使模块可以使用 `OvmfPkgX64.dsc` 中已经配置好的 Library Instance，并生成：

```text
Build/OvmfX64/DEBUG_VS2022/X64/BIOSHomeWork2.1.efi
```

本程序是供 Shell 手动执行的 Application，所以不需要加入 `OvmfPkgX64.fdf`。测试时只需将编译得到的 EFI 文件复制到 QEMU 的 FAT 共享目录。

### 2.4 UEFI Driver Model 与 Driver Binding Protocol

`EFI_DRIVER_BINDING_PROTOCOL` 是本程序枚举驱动的基础，其主要结构可以概括为：

```c
typedef struct _EFI_DRIVER_BINDING_PROTOCOL {
  EFI_DRIVER_BINDING_SUPPORTED  Supported;
  EFI_DRIVER_BINDING_START      Start;
  EFI_DRIVER_BINDING_STOP       Stop;
  UINT32                        Version;
  EFI_HANDLE                    ImageHandle;
  EFI_HANDLE                    DriverBindingHandle;
} EFI_DRIVER_BINDING_PROTOCOL;
```

各字段的作用如下：

| 字段 | 作用 |
| --- | :-: |
| `Supported()` | 判断驱动是否支持指定 Controller Handle |
| `Start()` | 启动驱动对 Controller 的管理 |
| `Stop()` | 停止驱动对 Controller 或 Child Handle 的管理 |
| `Version` | 驱动绑定版本，用于同类驱动之间的版本选择 |
| `ImageHandle` | 实现该 Driver Binding 的已加载镜像 Handle |
| `DriverBindingHandle` | 安装该 Driver Binding Protocol 的 Handle |

本程序没有调用 `Supported()`、`Start()` 或 `Stop()`，因为程序只读取驱动信息，不应改变当前驱动与设备的连接状态。它主要使用：

```text
DriverBinding->Version
DriverBinding->ImageHandle
```

其中 Version 直接显示在 Driver List 中；ImageHandle 用于继续获取 `EFI_LOADED_IMAGE_PROTOCOL`，进而找到驱动的 Image Name。

### 2.5 Driver Handle、Image Handle 和 Device Handle 的关系

程序中涉及多个 Handle。它们都属于 UEFI Handle Database，但代表的对象不同。

整体关系如下：

```text
DriverHandles[Index]
    │
    └── EFI_DRIVER_BINDING_PROTOCOL
            │
            ├── Version
            │
            └── ImageHandle
                    │
                    └── EFI_LOADED_IMAGE_PROTOCOL
                            │
                            ├── FilePath
                            │     └── 镜像在来源设备中的路径
                            │
                            └── DeviceHandle
                                  └── 镜像来源设备或 Firmware Volume
```

三个 Handle 的含义如下：

| Handle | 含义 |
| --- | --- |
| Driver Handle | 安装 Driver Binding Protocol 的 Handle，是驱动模型中的驱动身份 |
| Image Handle | 固件通过 `LoadImage()` 加载 PE/COFF 镜像时创建的 Handle |
| Device Handle | 镜像的来源设备，例如 Firmware Volume、ESP 或 FAT 文件系统 |

很多 EDK2 驱动会把 Driver Binding Protocol 安装在自己的 Image Handle 上，因此 Driver Handle 和 Image Handle 经常看起来相同。但 UEFI 规范并不要求它们必须相同，代码应该通过 `DriverBinding->ImageHandle` 获取镜像 Handle，而不是自行假设二者关系。

### 2.6 获取 Driver Handle List

程序入口调用：

```c
Status = gBS->LocateHandleBuffer (
                ByProtocol,
                &gEfiDriverBindingProtocolGuid,
                NULL,
                &DriverCount,
                &DriverHandles
                );
```

参数含义如下：

| 参数 | 本程序中的值 | 含义 |
| --- | --- | --- |
| `SearchType` | `ByProtocol` | 按 Protocol GUID 查找 Handle |
| `Protocol` | `gEfiDriverBindingProtocolGuid` | 只查找 Driver Binding Handle |
| `SearchKey` | `NULL` | `ByProtocol` 模式不使用该参数 |
| `NoHandles` | `&DriverCount` | 返回 Handle 数量 |
| `Buffer` | `&DriverHandles` | 返回动态分配的 Handle 数组 |

调用成功后得到：

```text
DriverHandles[0]
DriverHandles[1]
...
DriverHandles[DriverCount - 1]
```

这一步只负责筛选 Handle，还没有取得每个 Protocol 的具体内容。因此循环中还需要针对每个 Handle 调用 `HandleProtocol()`。

### 2.7 获取 Driver Binding 实例和 Version

循环中的代码为：

```c
Status = gBS->HandleProtocol (
                DriverHandles[Index],
                &gEfiDriverBindingProtocolGuid,
                (VOID **)&DriverBinding
                );
```

`DriverHandles[Index]` 是 Handle，`DriverBinding` 是该 Handle 上安装的 Protocol Interface 指针。二者不是同一个概念：

```text
Handle
  └── 作为 Protocol 的容器和身份

DriverBinding
  └── 可以访问 Version、ImageHandle、Supported、Start、Stop 的接口
```

取得 Interface 后，Version 可以直接读取：

```c
DriverBinding->Version
```

输出时使用十六进制：

```text
0x00000010
```

这样与 Shell 原生 `drivers` 命令的版本显示方式更接近，也方便观察版本字段的完整 32 位值。

### 2.8 Driver Name 的获取依据

Driver Binding Protocol 本身没有保存可读的 Driver Name。驱动名称通常由以下两个 Protocol 提供：

```text
EFI_COMPONENT_NAME2_PROTOCOL
EFI_COMPONENT_NAME_PROTOCOL
```

二者功能相似，区别主要在语言代码标准：

| Protocol | 语言代码标准 | 英语代码示例 |
| --- | --- | --- |
| Component Name 2 | RFC 4646 | `en`、`en-US` |
| Component Name | ISO 639-2 | `eng` |

Component Name 2 是较新的 UEFI Protocol，所以程序优先使用：

```c
ComponentName2->GetDriverName (
                  ComponentName2,
                  "en",
                  &DriverName
                  );
```

如果 Handle 没有安装 Component Name 2，或者不支持 `en`，则回退使用旧版 Component Name：

```c
ComponentName->GetDriverName (
                 ComponentName,
                 "eng",
                 &DriverName
                 );
```

如果两个 Protocol 都不能返回名称，`GetDriverName()` 返回 `NULL`，主函数显示：

```text
<unknown>
```

没有 Driver Name 不代表它不是 UEFI Driver。Driver List 的判断依据仍然是 Driver Binding Protocol，Component Name 只是可选的显示信息，因此 INF 中使用：

```ini
gEfiComponentNameProtocolGuid   ## SOMETIMES_CONSUMES
gEfiComponentName2ProtocolGuid  ## SOMETIMES_CONSUMES
```

### 2.9 Driver Name 和 Image Name 的区别

原生 `drivers` 命令中这两列容易混淆。它们通常类似：

```text
Driver Name             Image Name
PCI Bus Driver          PciBusDxe
USB Keyboard Driver     UsbKbDxe
Graphics Console Driver GraphicsConsoleDxe
```

Driver Name 描述驱动功能，来源是 Component Name Protocol；Image Name 描述承载驱动代码的模块镜像，通常来源于 Firmware Volume 中 FFS 文件的 UI Section。

因此：

```text
GetDriverName()
    └── 得到 PCI Bus Driver

GetDriverImageName()
    └── 得到 PciBusDxe
```

这两个名称有联系，但不是同一个字段，不能使用 Driver Name 重复填充 Image Name。

### 2.10 Image Name 的获取总体思路

OVMF 中的大部分内置 DXE Driver 存放在 FD 文件内部的 Firmware Volume 中。一个 Firmware Volume 包含多个 FFS 文件，每个 FFS 文件用 GUID 标识，并包含若干 Section：

```text
Firmware Volume
    │
    └── FFS File（由 File GUID 标识）
            │
            ├── PE32 Section
            ├── Dependency Expression Section
            ├── Version Section
            └── User Interface Section
                   └── PciBusDxe 等可读模块名称
```

如果只把 `LoadedImage->FilePath` 转换成字符串，固件卷内驱动通常会显示成：

```text
Fv(...)/FvFile(XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX)
```

这种字符串虽然能定位镜像，但不是原生 `drivers` 命令中的可读 Image Name。因此程序优先通过 Firmware Volume 2 Protocol 读取：

```c
EFI_SECTION_USER_INTERFACE
```

如果驱动不是从 Firmware Volume 加载，例如用户在 Shell 中执行：

```text
load fs0:\MyDriver.efi
```

它就没有可以通过 Firmware Volume Protocol 读取的 UI Section。此时程序回退为 FilePath 文本，例如：

```text
\MyDriver.efi
```

因此 Image Name 的获取策略为：

```text
优先：Firmware Volume UI Section
失败：Loaded Image FilePath 文本
```

### 2.11 `GetDriverImageName()` 详细流程

#### 2.11.1 检查 Image Handle

函数入口参数是 `EFI_DRIVER_BINDING_PROTOCOL *`。首先检查：

```c
if (DriverBinding->ImageHandle == NULL) {
  return NULL;
}
```

ImageHandle 是后续获取 Loaded Image Protocol 的入口。如果它为空，就无法确定驱动镜像来自哪里。

#### 2.11.2 获取 Loaded Image Protocol

代码通过：

```c
gBS->HandleProtocol (
       DriverBinding->ImageHandle,
       &gEfiLoadedImageProtocolGuid,
       (VOID **)&LoadedImage
       );
```

取得 `EFI_LOADED_IMAGE_PROTOCOL`。本函数主要使用它的两个字段：

```c
LoadedImage->FilePath
LoadedImage->DeviceHandle
```

如果 Protocol 获取失败，或者 FilePath 为空，函数返回 `NULL`。

#### 2.11.3 遍历 Device Path 节点

Device Path 是由多个节点组成的二进制结构，不是一个普通字符串。程序使用：

```c
for (
  Node = LoadedImage->FilePath;
  !IsDevicePathEnd (Node);
  Node = NextDevicePathNode (Node)
  )
```

逐项检查节点。

每个节点都调用：

```c
EfiGetNameGuidFromFwVolDevicePathNode (
  (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)Node
  );
```

该辅助函数会验证当前节点是否为有效的 Firmware Volume File Path 节点。如果不是，返回 `NULL`，循环继续检查下一个节点；如果是，则返回该 FFS 文件的 File GUID。

#### 2.11.4 定位 Firmware Volume 2 Protocol

找到 File GUID 后，程序从：

```c
LoadedImage->DeviceHandle
```

获取 `EFI_FIRMWARE_VOLUME2_PROTOCOL`。

这里不能使用 Driver Handle，因为 Firmware Volume Protocol 描述的是镜像来源设备，不是驱动本身。Loaded Image 的 DeviceHandle 才表示镜像从哪个 Firmware Volume 或文件系统加载。

#### 2.11.5 读取 User Interface Section

程序调用：

```c
FirmwareVolume->ReadSection (
                  FirmwareVolume,
                  FileGuid,
                  EFI_SECTION_USER_INTERFACE,
                  0,
                  (VOID **)&ImageName,
                  &ImageNameSize,
                  &AuthenticationStatus
                  );
```

参数含义如下：

| 参数 | 含义 |
| --- | --- |
| `FirmwareVolume` | Firmware Volume 2 Protocol 实例 |
| `FileGuid` | 目标 FFS 文件 GUID |
| `EFI_SECTION_USER_INTERFACE` | 指定读取 UI Section |
| `0` | 读取第一个符合条件的 UI Section |
| `ImageName` | 返回动态分配的名称缓冲区 |
| `ImageNameSize` | 返回名称缓冲区大小 |
| `AuthenticationStatus` | 返回固件内容的认证状态 |

读取成功后，`ImageName` 是一个 Unicode 字符串，例如：

```text
PciBusDxe
UsbKbDxe
GraphicsConsoleDxe
```

函数直接将它返回给调用者。

#### 2.11.6 回退为 Device Path 文本

如果 FilePath 中没有 FV File 节点，或者无法读取 UI Section，函数执行：

```c
ConvertDevicePathToText (
  LoadedImage->FilePath,
  TRUE,
  TRUE
  );
```

第一个 `TRUE` 表示生成适合显示的文本，第二个 `TRUE` 表示允许使用简化的 Device Path 表达。

这个回退保证从 FAT 文件系统手动加载的驱动也能得到可读 Image Name，而不是一律显示 `<unknown>`。

### 2.12 内存归属和释放

本程序中有三类容易混淆的指针：

| 指针 | 内存归属 | 是否由本程序释放 |
| --- | --- | --- |
| `DriverHandles` | `LocateHandleBuffer()` 动态分配 | 是，循环结束后 `FreePool()` |
| `DriverName` | Component Name Protocol 管理 | 否 |
| `ImageName` | `ReadSection()` 或 `ConvertDevicePathToText()` 动态分配 | 是，每次打印后 `FreePool()` |

`GetDriverName()` 返回的是 Protocol 内部维护的字符串，调用者只是借用，不能随意释放。

`GetDriverImageName()` 的两个成功返回路径都会产生新分配的 Buffer：

1. `FirmwareVolume->ReadSection()` 分配 UI Section Buffer。
2. `ConvertDevicePathToText()` 分配 Device Path 文本 Buffer。

所以主循环在打印后执行：

```c
if (ImageName != NULL) {
  FreePool (ImageName);
}
```

如果遗漏这一步，每遍历一个驱动就可能泄漏一次 Pool Memory。

### 2.13 输出格式设计

程序输出表头为：

```text
No.  Driver Handle       Version     Driver Name                          Image Name
---  ------------------  ----------  -----------------------------------  ------------------------------
```

每一行使用：

```c
Print (
  L"%3u  %p  0x%08x  %-35s  %s\n",
  ...
  );
```

格式说明如下：

| 格式 | 作用 |
| --- | --- |
| `%3u` | 序号至少占3列 |
| `%p` | 按指针格式打印 Driver Handle |
| `0x%08x` | 以8位十六进制打印 Version |
| `%-35s` | Driver Name 左对齐，至少占35列 |
| `%s` | 打印 Image Name |

Driver Name 和 Image Name 的实际长度可能超过列宽。程序没有为了截断字符串再增加额外缓冲区和复制逻辑，因为题目重点是正确抓取信息。终端宽度较小时可能换行，但不会丢失名称内容。

### 2.14 INF 依赖说明

`BIOSHomeWork2.1.inf` 声明的 Library Class 如下：

| Library Class | 用途 |
| --- | --- |
| `DevicePathLib` | 使用 `ConvertDevicePathToText()` |
| `MemoryAllocationLib` | 使用 `FreePool()` |
| `UefiApplicationEntryPoint` | 提供 UEFI Application 入口支持 |
| `UefiBootServicesTableLib` | 使用全局 `gBS` 访问 Boot Services |
| `UefiLib` | 使用 `Print()` 和 FV Device Path 辅助函数 |

Protocol 依赖如下：

| Protocol | 消费方式 | 用途 |
| --- | --- | --- |
| Driver Binding | `CONSUMES` | 枚举驱动并读取 Version、ImageHandle |
| Component Name 2 | `SOMETIMES_CONSUMES` | 优先读取 RFC 4646 Driver Name |
| Component Name | `SOMETIMES_CONSUMES` | 兼容读取 ISO 639-2 Driver Name |
| Loaded Image | `CONSUMES` | 获取 Image FilePath 和 DeviceHandle |
| Firmware Volume 2 | `SOMETIMES_CONSUMES` | 读取固件卷内镜像的 UI Section |

Firmware Volume 2 标记为 `SOMETIMES_CONSUMES`，因为并非所有驱动镜像都来自固件卷。从磁盘加载的驱动会直接走 Device Path 回退路径。

### 2.15 函数功能说明

#### 2.15.1 `UefiMain()`

`UefiMain()` 是程序入口，负责：

1. 按 Driver Binding Protocol 枚举 Handle。
2. 打印 Driver Count 和表头。
3. 遍历每个 Driver Handle。
4. 获取 Driver Binding Interface。
5. 调用 `GetDriverName()`。
6. 调用 `GetDriverImageName()`。
7. 打印 Handle、Version、Driver Name 和 Image Name。
8. 释放每个 Image Name。
9. 释放 Driver Handle Buffer。

入口函数只负责组织流程，名称获取细节分别放在两个辅助函数中，避免主循环变得难以阅读。

#### 2.15.2 `GetDriverName()`

该函数接收 Driver Handle，优先从 Component Name 2 获取英文名称，失败后回退到 Component Name。

返回值可能是：

```text
有效 CHAR16 字符串指针
NULL
```

返回的字符串由 Protocol 管理，调用者不能释放。

#### 2.15.3 `GetDriverImageName()`

该函数接收 Driver Binding Interface，沿着：

```text
DriverBinding->ImageHandle
  -> LoadedImage
  -> FilePath / DeviceHandle
  -> Firmware Volume 2
  -> UI Section
```

取得镜像名称。如果无法从固件卷读取名称，则把 FilePath 转成文本。

返回值是动态分配的字符串，调用者必须释放。

### 2.16 函数调用关系

完整调用关系如下：

```text
UefiMain()
    │
    ├── gBS->LocateHandleBuffer()
    │     └── 获取所有 Driver Binding Handle
    │
    ├── for each DriverHandle
    │     │
    │     ├── gBS->HandleProtocol()
    │     │     └── 获取 EFI_DRIVER_BINDING_PROTOCOL
    │     │
    │     ├── GetDriverName()
    │     │     │
    │     │     ├── HandleProtocol(ComponentName2)
    │     │     ├── ComponentName2->GetDriverName("en")
    │     │     └── 失败时回退 ComponentName->GetDriverName("eng")
    │     │
    │     ├── GetDriverImageName()
    │     │     │
    │     │     ├── DriverBinding->ImageHandle
    │     │     ├── HandleProtocol(LoadedImage)
    │     │     ├── 遍历 LoadedImage->FilePath
    │     │     ├── EfiGetNameGuidFromFwVolDevicePathNode()
    │     │     ├── HandleProtocol(FirmwareVolume2)
    │     │     ├── FirmwareVolume->ReadSection(UI Section)
    │     │     └── 失败时 ConvertDevicePathToText()
    │     │
    │     ├── Print()
    │     └── FreePool(ImageName)
    │
    └── FreePool(DriverHandles)
```

---

## 3. 测试

### 3.1 编译环境准备

1) 打开 PowerShell，进入 EDK2 工作目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 如果当前终端还不能直接使用 `build`，在同一个 `cmd` 进程中初始化环境并编译：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork2.1\BIOSHomeWork2.1.inf -a X64 -b DEBUG -t VS2022"
```

如果当前环境已经初始化，则执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork2.1\BIOSHomeWork2.1.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 编译成功后确认 EFI 文件：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.1.efi
```

预期结果是 Build Summary 显示成功，并且目标目录中存在 `BIOSHomeWork2.1.efi`。

[BIOSHomeWork2.1 模块编译成功的图片]

[BIOSHomeWork2.1.efi 文件生成路径的图片]

### 3.2 准备 QEMU FAT 共享目录

1) 创建共享目录：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force
```

2) 复制程序：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.1.efi `
  .\uefi_share\BIOSHomeWork2.1.efi `
  -Force
```

3) 检查文件：

```powershell
Get-Item .\uefi_share\BIOSHomeWork2.1.efi
```

[BIOSHomeWork2.1.efi 已复制到 FAT 共享目录的图片]

### 3.3 启动 QEMU 并进入 UEFI Shell

1) 使用现有启动脚本运行 QEMU：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

2) 在 OVMF 启动阶段按 `F2` 或 `Esc`，进入 Boot Manager，然后选择 UEFI Internal Shell。

3) 在 Shell 中刷新文件系统映射：

```text
Shell> map -r
Shell> map
```

4) 检查 `fs0:`、`fs1:` 等文件系统，找到程序：

```text
Shell> fs0:
FS0:\> ls
```

如果当前文件系统没有程序，则继续检查：

```text
Shell> fs1:
FS1:\> ls
```

[OVMF Boot Manager 中进入 UEFI Internal Shell 的图片]

[UEFI Shell 中 FAT 文件系统映射结果的图片]

[UEFI Shell 中找到 BIOSHomeWork2.1.efi 的图片]

### 3.4 执行 BIOSHomeWork2.1

在程序所在文件系统执行：

```text
FS0:\> BIOSHomeWork2.1.efi
```

预期首先输出 Driver Count：

```text
UEFI Driver List: xx drivers
```

随后输出表头和驱动条目：

```text
No.  Driver Handle       Version     Driver Name                          Image Name
---  ------------------  ----------  -----------------------------------  ------------------------------
  0  000000007xxxxxxx    0x00000010  PCI Bus Driver                       PciBusDxe
  1  000000007xxxxxxx    0x00000010  USB Keyboard Driver                  UsbKbDxe
```

实际 Handle 地址和 Driver Count 会随固件编译结果、QEMU 设备配置和启动状态变化，不要求与示例数值完全一致。

[BIOSHomeWork2.1 打印 Driver Count 和表头的图片]

[BIOSHomeWork2.1 打印完整 UEFI Driver List 的图片]

### 3.5 验证 Driver Handle 和 Version

观察每一行的 Driver Handle：

```text
000000007xxxxxxx
```

Handle 不应为 0。不同驱动通常对应不同 Driver Binding Handle。

观察 Version 列：

```text
0x00000010
0x00000020
```

Version 来自 `EFI_DRIVER_BINDING_PROTOCOL.Version`，不是 INF 文件中的 `VERSION_STRING`，也不是 FFS Version Section。二者用途不同。

[Driver Handle 和 Driver Binding Version 输出结果的图片]

### 3.6 验证 Driver Name

检查 Driver Name 列，应能看到类似：

```text
PCI Bus Driver
USB Keyboard Driver
Graphics Console Driver
```

这些名称来自 Component Name 2 或 Component Name Protocol。

个别驱动可能显示：

```text
<unknown>
```

这表示该 Driver Binding Handle 没有提供能够按 `en` 或 `eng` 读取的名称，不代表 Driver Binding 枚举错误。

[Component Name Protocol 返回 Driver Name 的图片]

[部分驱动显示 unknown 时结果的图片]

### 3.7 验证 Image Name

检查 Image Name 列。OVMF 固件卷中的驱动应优先显示 UI Section 名称，例如：

```text
PciBusDxe
UsbKbDxe
GraphicsConsoleDxe
```

如果 UI Section 不存在或读取失败，则可能显示 Device Path，例如：

```text
Fv(...)/FvFile(...)
```

或者：

```text
\MyDriver.efi
```

该结果能够验证：

1. `DriverBinding->ImageHandle` 有效。
2. Loaded Image Protocol 获取成功。
3. Firmware Volume File GUID 解析成功。
4. Firmware Volume 2 Protocol 的 UI Section 读取成功，或者 Device Path 回退成功。

[Firmware Volume UI Section 解析出 Image Name 的图片]

[Image Name 回退为 Device Path 的图片]

### 3.8 与 Shell 原生 drivers 命令对比

先执行原生命令：

```text
FS0:\> drivers
```

记录其 Driver 数量、Version、Driver Name 和 Image Name。

再执行本程序：

```text
FS0:\> BIOSHomeWork2.1.efi
```

对比要点：

1. 两者都以 Driver Binding Protocol 作为主要筛选依据。
2. Driver 数量应基本一致。
3. 对应驱动的 Version 应一致。
4. Driver Name 应基本一致。
5. Firmware Volume 内驱动的 Image Name 应显示为相同或等价的模块名称。
6. 原生命令额外显示的 Type、Config、Diagnostics 和 Controller 数量不属于本程序要求。

原生命令可能按照 Shell Handle Index 显示 Handle，而本程序显示实际 Handle 指针，因此 Handle 一列的显示形式不要求完全相同。

[Shell 原生 drivers 命令完整输出的图片]

[BIOSHomeWork2.1 与原生 drivers 输出对比的图片]

### 3.9 验证外部加载驱动的 Image Name 回退

如果共享目录中有一个可加载的 UEFI Driver，可以执行：

```text
FS0:\> load MyDriver.efi
FS0:\> BIOSHomeWork2.1.efi
```

从文件系统加载的驱动不位于 OVMF Firmware Volume 中，因此 Image Name 可能显示为：

```text
\MyDriver.efi
```

这一步是扩展验证，不是完成基本作业的必要条件。它主要验证 `ConvertDevicePathToText()` 回退路径。

[加载外部 UEFI Driver 后重新打印 Driver List 的图片]

[外部驱动 Image Name 显示为文件路径的图片]

### 3.10 测试结果总结

测试应从以下几个层面确认程序完成要求：

1. 枚举层：能够找到所有 Driver Binding Handle。
2. Protocol 层：能够读取 Driver Binding Version。
3. 名称层：能够通过 Component Name Protocol 取得 Driver Name。
4. 镜像层：能够通过 Loaded Image 和 Firmware Volume 取得 Image Name。
5. 对比层：结果与 Shell 原生 `drivers` 命令基本一致。
6. 资源层：程序执行完成后正常返回 Shell，没有卡死或异常复位。

[BIOSHomeWork2.1 最终完整测试结果的图片]

---

## 4. 遇到问题

### 4.1 最初输出缺少 Image Name

程序最初只打印了：

```text
Driver Handle
Version
Driver Name
```

但 Shell 原生 `drivers` 命令还包含 `IMAGE NAME`。Driver Name 和 Image Name 不能简单地使用同一字符串，因为 Driver Name 表示功能名称，Image Name 表示承载驱动代码的模块名称。

解决方法是增加 `GetDriverImageName()`，通过 `DriverBinding->ImageHandle` 获取 Loaded Image，再读取 Firmware Volume UI Section。这样输出的 Image Name 才能接近原生命令中的 `PciBusDxe`、`UsbKbDxe` 等内容。

### 4.2 直接使用 Device Path 不能得到理想的 Image Name

如果只调用：

```c
ConvertDevicePathToText (LoadedImage->FilePath, TRUE, TRUE)
```

OVMF 内置驱动通常显示为带 GUID 的 FV File Path。它能够说明驱动位置，但不够直观，也和原生 `drivers` 的 IMAGE NAME 不一致。

因此程序先通过 FFS File GUID 和 Firmware Volume 2 Protocol 读取 `EFI_SECTION_USER_INTERFACE`，只有失败时才回退为 Device Path。

### 4.3 `FirmwareVolume2.h` 出现大量类型和语法错误

加入 Firmware Volume 2 Protocol 后，编译曾从 `FirmwareVolume2.h` 第299行开始出现大量错误，例如：

```text
EFI_FV_FILE_ATTRIBUTES 未定义
EFI_FV_WRITE_FILE_DATA 相关语法错误
ReadSection 指向未定义结构
```

这些错误看起来很多，但根因只有一个：`FirmwareVolume2.h` 依赖 PI Firmware File 和 Firmware Volume 类型，而源文件最初只包含了 `<Uefi.h>` 和 `<Pi/PiFirmwareFile.h>`，没有包含定义 `EFI_FV_FILE_ATTRIBUTES` 的头文件。

解决方法是在 `FirmwareVolume2.h` 之前加入：

```c
#include <Pi/PiFirmwareFile.h>
#include <Pi/PiFirmwareVolume.h>
```

其中：

| 头文件 | 提供的关键类型 |
| --- | --- |
| `PiFirmwareFile.h` | `EFI_FV_FILETYPE`、`EFI_SECTION_TYPE`、`EFI_SECTION_USER_INTERFACE` |
| `PiFirmwareVolume.h` | `EFI_FV_FILE_ATTRIBUTES` |

前面的类型解析恢复后，后续 `ReadSection` 和结构体错误也随之消失。这说明遇到系统头文件中突然出现大量错误时，应优先查看第一个未知类型，而不是逐条修改后续连锁错误。

### 4.4 Component Name 2 和 Component Name 使用不同语言代码

Component Name 2 使用 RFC 4646，英语通常写为：

```text
en
```

旧版 Component Name 使用 ISO 639-2，英语写为：

```text
eng
```

如果把两处都写成 `en` 或都写成 `eng`，其中一个 Protocol 可能返回 `EFI_UNSUPPORTED`。因此程序分别使用正确语言代码，并采用先 Component Name 2、后 Component Name 的回退顺序。

### 4.5 容易混淆 Driver Handle 和 Image Handle

获取 Driver Name 时使用 Driver Handle，因为 Component Name Protocol 通常和 Driver Binding 安装在同一个驱动句柄上。

获取 Loaded Image 时必须使用：

```c
DriverBinding->ImageHandle
```

不能直接假设 `DriverHandles[Index]` 就是 ImageHandle。虽然在很多 EDK2 驱动中二者相同，但 Protocol 已经提供了明确的 ImageHandle 字段，应当按照字段关系访问。

### 4.6 获取 Firmware Volume Protocol 时应使用 DeviceHandle

Firmware Volume 2 Protocol 描述的是镜像所在的 Firmware Volume，所以应该从：

```c
LoadedImage->DeviceHandle
```

获取，而不是从 Driver Handle 或 ImageHandle 获取。

这三个 Handle 的职责不同：Driver Handle 表示驱动模型身份，ImageHandle 表示已加载镜像，DeviceHandle 表示镜像来源设备。

### 4.7 Driver Name 和 Image Name 的内存释放规则不同

Component Name Protocol 返回的 Driver Name 由驱动管理，本程序不能释放。

Firmware Volume `ReadSection()` 和 `ConvertDevicePathToText()` 返回的 Image Name 是动态分配的 Buffer，本程序必须释放。

如果把 Driver Name 也 `FreePool()`，可能破坏驱动内部字符串；如果不释放 Image Name，则每个驱动都会产生一次内存泄漏。因此主循环只释放 Image Name。

### 4.8 部分驱动显示 `<unknown>`

Driver Binding Protocol 是驱动列表的必要依据，但 Component Name Protocol 是可选的。因此，一个驱动完全可能出现在 Driver List 中，却没有可用的 Driver Name。

同样，如果 Loaded Image 没有 FilePath，Image Name 也可能为 `NULL`。程序在这两种情况下显示 `<unknown>`，并继续处理其他驱动，不让单个驱动缺少可选信息影响整个列表。

### 4.9 输出宽度可能超过默认终端列数

加入 Image Name 后，表格宽度明显增加。在较窄的 UEFI Shell 模式下，较长的 Driver Name 或 Image Name 可能自动换行。

本程序没有增加截断、分页和动态终端宽度计算，因为这些属于 Shell 命令框架功能，会明显增加代码量。作业重点是正确抓取和解释驱动信息，完整显示名称比强制截断更有价值。测试截图时可以选择较高分辨率的 GOP 模式，或使用 Shell 的 `mode` 命令查看和调整终端模式。

---

## 5. 导师评价指导
