# BIOSHomeWork2.2：抓取并打印 UEFI Device Tree 作业报告

## 1. 作业题目

### 1.1 BIOS 作业2-2：抓取 UEFI Device Tree

在 EDK2 的 `OvmfPkg` 下编写一个小型 UEFI Application，程序名称为 `BIOSHomeWork2.2`。程序在 UEFI Shell 下运行后，参考 Shell 原生 `devtree` 命令的工作方式，读取当前 UEFI Handle Database，识别控制器之间的父子关系，并以带缩进的树形结构打印当前系统中的 UEFI Device Tree。

本作业要求输出的不是 `devices` 命令那样的平面设备列表，而是能够体现设备层级关系的控制器树。例如：

```text
PCI Root Bridge
  USB Host Controller
    USB Keyboard
      Primary Console Input Device
```

程序需要完成以下功能：

1. 获取当前系统中的全部 UEFI Handle。
2. 排除 Driver Binding Handle 和 Loaded Image Handle，只保留可以作为控制器显示的 Handle。
3. 识别没有父控制器的根控制器。
4. 根据 `EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER` 的 Protocol 打开记录判断父子控制器关系。
5. 获取并打印每个控制器的可读名称。
6. 使用递归方式打印完整的控制器层级。
7. 正确处理同一个共享控制器出现在多个父节点下的情况，同时避免异常关系引起无限递归。

模块源码和 INF 文件按照 EDK2 模块结构编写，放置在 `OvmfPkg` 下，并加入 `OvmfPkgX64.dsc`。最终生成的 UEFI Application 为：

```text
BIOSHomeWork2.2.efi
```

---

## 2. 思路

### 2.1 作业目标分析

这个作业的关键并不是简单地把所有 Handle 打印出来，而是要回答两个问题：

```text
哪些 Handle 代表可以显示的控制器？
这些控制器之间是什么父子关系？
```

UEFI 中的 Handle 可以看作一个不透明的对象标识。Handle 本身不直接说明它是 PCI 控制器、USB 键盘、文件系统还是驱动程序，真正描述对象能力的是安装在 Handle 上的 Protocol。因此，只有先读取 Handle Database 中的 Protocol 信息，才能判断 Handle 的类型及其与其他 Handle 的关系。

Shell 原生 `devices` 命令偏重于列出设备 Handle 的属性，输出形式接近表格。它可以告诉使用者系统里有哪些设备，但不直观表现父子层级。原生 `devtree` 命令则从根控制器出发，递归查找每个控制器的 Child Controller，因此输出的是一棵或多棵树。

本程序最终选择以下简单流程：

```text
获取全部 Handle
  -> 排除驱动和镜像 Handle
  -> 找出没有父节点的根控制器
  -> 打印根控制器
  -> 查找其直接子控制器
  -> 递归打印下一层
```

程序没有复制 Shell `devtree` 的参数解析、HII 帮助信息、语言选项和中断处理等外围功能，只保留完成作业所必需的设备树识别与打印逻辑。这样既能体现原生命令的核心机制，也能避免让一个小作业变得过于复杂。

### 2.2 UEFI Device Tree 的含义

本作业中的 Device Tree 是 UEFI Handle Database 中的控制器关系树，不是 Linux、ARM 平台常见的 Flattened Device Tree，也不是 `.dtb` 文件。

两者虽然都使用“Device Tree”这个名称，但数据来源不同：

| 项目 | 本作业的 UEFI Device Tree | FDT/DTB Device Tree |
| --- | --- | --- |
| 数据来源 | UEFI Handle Database | 固件提供的设备树二进制数据 |
| 关系依据 | Protocol 打开关系 | Device Tree Node 的父子结构 |
| 主要接口 | Boot Services | libfdt 或操作系统设备树接口 |
| 本作业是否使用 | 是 | 否 |

UEFI 控制器关系更准确地说是一张“图”。多数硬件设备表现为树形层级，但某些逻辑控制器可能同时与多个父控制器有关。例如 Primary Console Input Device 可以同时与 USB Keyboard、串口控制台和 PS/2 Keyboard 建立关系。因此，打印结果中同一个 Handle 可能合法地出现在多个分支下。

### 2.3 为什么实现为 UEFI Application

本作业要求在 UEFI Shell 下手动运行程序并观察输出，所以模块类型选择：

```ini
MODULE_TYPE = UEFI_APPLICATION
```

选择 UEFI Application 的主要原因如下：

1. 可以在 Shell 中直接执行 `BIOSHomeWork2.2.efi`。
2. 程序运行时 Boot Services 仍然有效，可以访问 Handle Database。
3. 可以直接使用 `EFI_SHELL_PROTOCOL.GetDeviceName()` 获取设备名称。
4. 运行结束后返回 Shell，方便立即执行原生 `devtree` 进行对比。
5. 不需要在 DXE 阶段自动执行，也不需要把调试结果写入串口日志。

如果实现为 DXE Driver，程序会在固件启动过程中自动运行，测试者需要查看 Debug Log，使用方式与“在 Shell 下运行一个小工具”的作业目标不一致。因此，UEFI Application 是更直接也更合适的模块形式。

### 2.4 模块文件结构

模块目录为：

```text
OvmfPkg/BIOSHomeWork2.2/
├── BIOSHomeWork2.2.c
└── BIOSHomeWork2.2.inf
```

其中：

| 文件 | 作用 |
| --- | --- |
| `BIOSHomeWork2.2.c` | 实现 Handle 枚举、控制器筛选、父子关系判断和递归打印 |
| `BIOSHomeWork2.2.inf` | 描述模块类型、入口函数、源码、Library Class 和使用的 Protocol |

当前模块只有一个 C 文件，不存在跨文件共享的结构体、宏或接口，所以没有额外创建 `.h` 文件。代码使用的 `EFI_HANDLE`、`EFI_SHELL_PROTOCOL`、`EFI_OPEN_PROTOCOL_INFORMATION_ENTRY` 等类型均由 EDK2 标准头文件提供，不需要重复定义。

模块已在 `OvmfPkg/OvmfPkgX64.dsc` 的 `[Components]` 中声明：

```ini
OvmfPkg/BIOSHomeWork2.2/BIOSHomeWork2.2.inf
```

加入 DSC 后，EDK2 Build 工具能够为本模块解析对应的 Library Instance，并生成：

```text
Build/OvmfX64/DEBUG_VS2022/X64/BIOSHomeWork2.2.efi
```

本模块由 Shell 手动加载，因此不需要加入 `OvmfPkgX64.fdf`。测试时将生成的 EFI 文件复制到 QEMU 使用的 FAT 共享目录即可。

### 2.5 INF 文件设计

`BIOSHomeWork2.2.inf` 中的主要定义如下：

```ini
[Defines]
  BASE_NAME       = BIOSHomeWork2.2
  MODULE_TYPE     = UEFI_APPLICATION
  ENTRY_POINT     = UefiMain
```

Library Class 的用途如下：

| Library Class | 用途 |
| --- | --- |
| `MemoryAllocationLib` | 使用 `AllocateZeroPool()` 和 `FreePool()` 管理动态内存 |
| `UefiApplicationEntryPoint` | 为 UEFI Application 提供标准入口支持 |
| `UefiBootServicesTableLib` | 提供全局 Boot Services 指针 `gBS` |
| `UefiLib` | 提供 `Print()` 等常用 UEFI 辅助接口 |

模块声明使用的 Protocol 如下：

| Protocol | 用途 |
| --- | --- |
| `gEfiDevicePathProtocolGuid` | 判断根节点是否具有设备路径 |
| `gEfiDriverBindingProtocolGuid` | 排除 Driver Binding Handle |
| `gEfiLoadedImageProtocolGuid` | 排除 Loaded Image Handle |
| `gEfiShellProtocolGuid` | 获取控制器名称 |

这些依赖均直接服务于 Device Tree 的构建，没有引入与本作业无关的 Library 或 Protocol。

### 2.6 UEFI Handle 与 Protocol

`EFI_HANDLE` 是一个不透明标识，程序不能通过解引用 Handle 直接获得设备信息。Handle 的主要作用是作为 Protocol 的容器和 UEFI 对象的身份。

可以把二者的关系理解为：

```text
EFI_HANDLE
  ├── Device Path Protocol
  ├── PCI I/O Protocol
  ├── Simple File System Protocol
  └── 其他 Protocol
```

例如，一个 PCI 设备 Handle 可能安装 Device Path Protocol 和 PCI I/O Protocol；一个文件系统 Handle 可能安装 Device Path Protocol 和 Simple File System Protocol；一个驱动 Handle 则可能安装 Driver Binding Protocol。

本程序没有根据 Handle 地址猜测对象类型，而是通过 Boot Services 查询 Protocol。这是符合 UEFI Handle Database 工作方式的判断方法。

### 2.7 `HasProtocol()`：检查 Handle 是否安装指定 Protocol

`HasProtocol()` 是一个简单的辅助函数：

```c
STATIC
BOOLEAN
HasProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *ProtocolGuid
  )
```

函数内部调用：

```c
Status = gBS->HandleProtocol (
                Handle,
                ProtocolGuid,
                &Interface
                );
```

参数含义如下：

| 参数 | 含义 |
| --- | --- |
| `Handle` | 要检查的 UEFI Handle |
| `ProtocolGuid` | 要查找的 Protocol GUID |
| `Interface` | 找到后返回 Protocol Interface 地址 |

本函数只需要知道 Protocol 是否存在，并不使用返回的 Interface 内容。因此，最后只根据 `Status` 返回布尔结果：

```c
return (BOOLEAN)!EFI_ERROR (Status);
```

对应关系为：

```text
HandleProtocol() 成功 -> Protocol 存在 -> TRUE
HandleProtocol() 失败 -> Protocol 不存在 -> FALSE
```

将这个判断封装为单独函数，可以避免在根节点筛选和控制器筛选处重复编写相同的 `HandleProtocol()` 代码。

### 2.8 `IsControllerHandle()`：排除驱动程序 Handle

从 `LocateHandleBuffer(AllHandles)` 得到的 Handle 不全是设备控制器，其中还包括驱动程序、EFI Application 和其他 UEFI 对象。Device Tree 只应显示控制器 Handle，因此程序使用 `IsControllerHandle()` 进行筛选。

主要判断如下：

```c
if (HasProtocol (Handle, &gEfiDriverBindingProtocolGuid) ||
    HasProtocol (Handle, &gEfiLoadedImageProtocolGuid))
{
  return FALSE;
}
```

判断依据为：

```text
安装 Driver Binding Protocol -> 该 Handle 表示 UEFI Driver Model 驱动
安装 Loaded Image Protocol   -> 该 Handle 表示已加载的 EFI 镜像
```

例如：

```text
USB Bus Driver Handle       不作为控制器打印
BIOSHomeWork2.2 ImageHandle 不作为控制器打印
USB Host Controller Handle  可以作为控制器打印
USB Keyboard Handle         可以作为控制器打印
```

这种筛选逻辑参考了 Shell 原生 `devtree` 的核心处理方式。它没有尝试给所有 UEFI Handle 做复杂分类，而是只排除明确不属于控制器树的驱动和镜像 Handle，足以满足本作业在 OVMF 环境中的需求。

### 2.9 父子控制器关系的设计依据

Device Path 字符串看起来具有层级，例如：

```text
PciRoot(0x0)/Pci(0x1,0x0)/USB(0x5,0x0)
```

但本程序没有通过比较 Device Path 字符串前缀判断父子关系。原因是 Device Path 描述的是设备访问路径，而 UEFI Driver Model 中实际的控制器管理关系记录在 Protocol 的打开信息中。对于逻辑控制器和共享 Console Handle，只比较 Device Path 也可能无法得到完整关系。

当总线驱动管理父控制器并创建 Child Controller 时，通常会以以下属性打开父控制器上的 Protocol：

```c
EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
```

概念上可以表示为：

```text
Bus Driver
  |
  | OpenProtocol(
  |   ParentHandle,
  |   ProtocolGuid,
  |   AgentHandle = DriverHandle,
  |   ControllerHandle = ChildHandle,
  |   EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
  | )
  v
ParentHandle ---------------- ChildHandle
```

因此，`OpenProtocolInformation()` 返回的记录能够说明：哪个驱动打开了父 Handle 的哪个 Protocol，以及本次打开操作关联了哪个 Child Controller。它是判断 UEFI 控制器关系的可靠依据。

### 2.10 `IsDirectChild()`：判断直接子控制器

`IsDirectChild()` 接收两个 Handle：

```c
IsDirectChild (
  IN EFI_HANDLE  ParentHandle,
  IN EFI_HANDLE  ChildHandle
  )
```

其目标是判断：

```text
ChildHandle 是否是 ParentHandle 的直接子控制器
```

第一步调用 `ProtocolsPerHandle()`，取得父 Handle 上安装的所有 Protocol GUID：

```c
Status = gBS->ProtocolsPerHandle (
                ParentHandle,
                &ProtocolGuidArray,
                &ProtocolCount
                );
```

例如，某个控制器上可能安装：

```text
Device Path Protocol
PCI I/O Protocol
USB Host Controller Protocol
```

`ProtocolGuidArray` 保存 GUID 数组，`ProtocolCount` 保存数组元素数量。

第二步遍历这些 Protocol，并调用：

```c
Status = gBS->OpenProtocolInformation (
                ParentHandle,
                ProtocolGuidArray[ProtocolIndex],
                &OpenInfo,
                &OpenInfoCount
                );
```

`OpenInfo` 数组中的每个 `EFI_OPEN_PROTOCOL_INFORMATION_ENTRY` 主要包含：

| 字段 | 含义 |
| --- | --- |
| `AgentHandle` | 打开该 Protocol 的驱动 Handle |
| `ControllerHandle` | 与打开操作关联的控制器 Handle |
| `Attributes` | Protocol 的打开方式 |
| `OpenCount` | 对应打开方式的引用计数 |

第三步检查打开记录：

```c
if (((OpenInfo[OpenInfoIndex].Attributes &
      EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER) != 0) &&
    (OpenInfo[OpenInfoIndex].ControllerHandle == ChildHandle))
{
  Found = TRUE;
}
```

这里有两个条件：

1. `Attributes` 中存在 `EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER`，说明该记录用于某个 Child Controller。
2. 记录中的 `ControllerHandle` 等于当前待检查的 `ChildHandle`。

两个条件同时满足，就可以确认当前两个 Handle 存在直接父子关系。函数找到一条有效记录后即可结束搜索，不需要继续扫描其他 Protocol。

函数中由 `ProtocolsPerHandle()` 和 `OpenProtocolInformation()` 分配的缓冲区分别通过 `FreePool()` 释放，避免应用程序运行过程中产生内存泄漏。

### 2.11 根控制器的判断

打印 Device Tree 必须先找到树的起点，也就是没有父控制器的根节点。入口函数先遍历全部 Handle，并进行第一层筛选：

```c
if (!IsControllerHandle (HandleBuffer[HandleIndex]) ||
    !HasProtocol (HandleBuffer[HandleIndex], &gEfiDevicePathProtocolGuid))
{
  continue;
}
```

候选根节点需要满足：

```text
是可以显示的控制器 Handle
安装了 EFI_DEVICE_PATH_PROTOCOL
```

要求根节点具有 Device Path Protocol，是因为 Device Tree 的根通常应当能够描述其设备位置，而且这也与 Shell 原生 `devtree` 搜索根节点的处理思路一致。

随后程序先假设当前 Handle 是根节点：

```c
IsRoot = TRUE;
```

再把系统中的其他控制器依次当作可能的父节点：

```c
if (IsDirectChild (
      HandleBuffer[ParentIndex],
      HandleBuffer[HandleIndex]
      ))
{
  IsRoot = FALSE;
}
```

只要找到一个父控制器，当前 Handle 就不是根节点。只有遍历完成仍然没有找到父节点时，才调用 `PrintDeviceTree()` 从该 Handle 开始打印。

由于系统中可能存在多套互不相连的控制器关系，所以程序允许存在多个根节点。QEMU/OVMF 输出中除了主要的 PCI Root 外，还可能出现独立的 Firmware Volume Handle 或 Vendor Hardware Device Path Handle。

### 2.12 `PrintDeviceTree()`：递归打印控制器树

`PrintDeviceTree()` 的参数如下：

```c
PrintDeviceTree (
  IN EFI_SHELL_PROTOCOL  *Shell,
  IN EFI_HANDLE          *HandleBuffer,
  IN UINTN               HandleCount,
  IN UINTN               HandleIndex,
  IN UINTN               Depth,
  IN BOOLEAN             *ActivePath
  )
```

参数作用如下：

| 参数 | 作用 |
| --- | --- |
| `Shell` | 获取设备名称使用的 Shell Protocol |
| `HandleBuffer` | 当前系统中的全部 Handle |
| `HandleCount` | Handle 数量 |
| `HandleIndex` | 当前要打印的控制器在数组中的位置 |
| `Depth` | 当前控制器的树深度 |
| `ActivePath` | 记录当前递归路径，防止形成递归环 |

函数先按照 `Depth` 输出缩进：

```c
for (Index = 0; Index < Depth; Index++) {
  Print (L"  ");
}
```

每增加一层深度，就多打印两个空格：

```text
Depth 0: Ctrl[35] PciRoot(0x0)
Depth 1:   Ctrl[A4] eXtensible Host Controller (USB 3.0)
Depth 2:     Ctrl[B6] Generic Usb Keyboard
Depth 3:       Ctrl[7C] Primary Console Input Device
```

打印完当前控制器后，函数遍历全部 Handle，查找当前控制器的直接子节点：

```c
if (IsControllerHandle (HandleBuffer[Index]) &&
    IsDirectChild (HandleBuffer[HandleIndex], HandleBuffer[Index]))
{
  PrintDeviceTree (
    Shell,
    HandleBuffer,
    HandleCount,
    Index,
    Depth + 1,
    ActivePath
    );
}
```

递归调用时使用 `Depth + 1`，所以子节点会比父节点多缩进一级。当一个节点没有直接子控制器时，循环结束并返回上一层，继续打印父节点的下一个子节点。

这种实现不需要额外建立复杂的树节点结构，也不需要提前保存邻接表。虽然它会多次扫描 Handle 数组，但 OVMF Shell 环境中的 Handle 数量有限，对本作业来说代码清晰比提前优化更重要。

### 2.13 通过 Shell Protocol 获取设备名称

Handle 是不透明值，直接打印 Handle 地址不能让使用者看出它对应什么设备。因此程序通过 `EFI_SHELL_PROTOCOL.GetDeviceName()` 获取可读名称：

```c
Status = Shell->GetDeviceName (
                  HandleBuffer[HandleIndex],
                  EFI_DEVICE_NAME_USE_COMPONENT_NAME |
                  EFI_DEVICE_NAME_USE_DEVICE_PATH,
                  NULL,
                  &DeviceName
                  );
```

名称来源标志包含：

```text
EFI_DEVICE_NAME_USE_COMPONENT_NAME
EFI_DEVICE_NAME_USE_DEVICE_PATH
```

这表示优先尝试从 Component Name Protocol 获取设备名称；如果无法获取可读的组件名称，则允许使用 Device Path 作为显示内容。

例如，最终名称可能是：

```text
QEMU Video PCI Adapter
eXtensible Host Controller (USB 3.0)
Generic Usb Keyboard
PciRoot(0x0)/Pci(0x4,0x0)
```

如果调用失败或没有返回名称，程序打印：

```text
<unknown>
```

`GetDeviceName()` 返回的 `DeviceName` 缓冲区由调用者负责释放，因此输出后调用 `FreePool(DeviceName)`。

### 2.14 Handle Index 的显示

程序使用以下格式打印控制器编号：

```c
Print (
  L"Ctrl[%02x] %s\n",
  HandleIndex + 1,
  DeviceName
  );
```

其中 `%02x` 表示使用至少两位十六进制显示，不足两位时在前面补零：

```text
3   -> 03
10  -> 0A
124 -> 7C
```

`HandleIndex + 1` 是因为数组下标从 0 开始，而 Shell Handle Index 从 1 开始。在当前 OVMF 环境中，`LocateHandleBuffer(AllHandles)` 返回顺序与 Shell 建立 Handle Index 的顺序一致，所以输出能够与原生 `devtree` 对照。

严格来说，Shell 原生命令使用内部的 `ConvertHandleToHandleIndex()` 维护 Handle 与显示编号的映射。该函数属于 Shell 的 Handle Parsing Library，不是 `EFI_SHELL_PROTOCOL` 中的普通接口。本作业为了保持 standalone Application 简单，没有引入整套 Shell 命令库，而是使用当前 OVMF 环境中可验证的数组顺序生成编号。真正的父子关系判断仍然使用 EFI Handle 本身，不依赖这个显示编号，所以编号只影响输出格式，不影响树结构。

### 2.15 `ActivePath`：防止循环并保留共享节点

UEFI Handle Database 不一定是严格意义上每个子节点只有一个父节点的树。Console 设备就是一个典型例子：

```text
Generic Usb Keyboard
  Primary Console Input Device

VT-UTF8 Serial Console
  Primary Console Input Device
  Primary Console Output Device
  Primary Standard Error Device

PS/2 Keyboard Device
  Primary Console Input Device
```

这里的 Primary Console Input Device 是同一个 Handle，但它可以在多个合法父节点下重复出现。

程序使用 `ActivePath` 数组记录“当前递归调用路径”中的节点：

```c
if (ActivePath[HandleIndex]) {
  return;
}

ActivePath[HandleIndex] = TRUE;
```

当前节点及其全部子节点打印完成后再清除：

```c
ActivePath[HandleIndex] = FALSE;
```

这样可以同时满足两个要求：

1. 如果异常关系形成 `A -> B -> A`，第二次进入 A 时会立即返回，避免无限递归。
2. 离开当前分支后标记被清除，同一 Handle 可以在另一个父节点分支下再次打印。

不能使用一个运行期间永久保持的全局 `Visited` 标记，因为那会把共享 Console Handle 当成重复数据过滤掉，导致程序输出比原生 `devtree` 少。`ActivePath` 只针对当前路径防环，才符合 UEFI 控制器关系图的特点。

### 2.16 动态内存与错误处理

本程序涉及以下动态分配：

| 缓冲区 | 分配来源 | 释放位置 |
| --- | --- | --- |
| `HandleBuffer` | `LocateHandleBuffer()` | `UefiMain()` 结束前 |
| `ActivePath` | `AllocateZeroPool()` | `UefiMain()` 结束前 |
| `ProtocolGuidArray` | `ProtocolsPerHandle()` | `IsDirectChild()` 返回前 |
| `OpenInfo` | `OpenProtocolInformation()` | 每次 Protocol 检查完成后 |
| `DeviceName` | `Shell->GetDeviceName()` | 当前节点打印完成后 |

入口函数对关键步骤进行了错误判断：

```text
无法定位 Shell Protocol       -> 打印错误并返回 Status
无法获取 Handle Buffer        -> 打印错误并返回 Status
ActivePath 分配失败           -> 释放 HandleBuffer 并返回 EFI_OUT_OF_RESOURCES
单个设备名称获取失败          -> 使用 <unknown>，继续打印其他节点
单个 Protocol 信息获取失败    -> 跳过该 Protocol，继续检查其他 Protocol
```

名称查询失败不应导致整个程序退出，因为一个 Handle 没有可读名称并不表示设备树关系无效。相反，无法获取全部 Handle 或无法分配递归状态数组会影响程序核心逻辑，因此需要立即返回错误。

### 2.17 函数功能与调用关系

本模块共包含四个主要函数：

| 函数 | 功能 | 主要调用接口 |
| --- | --- | --- |
| `HasProtocol()` | 判断 Handle 是否安装指定 Protocol | `gBS->HandleProtocol()` |
| `IsControllerHandle()` | 排除 Driver Binding 和 Loaded Image Handle | `HasProtocol()` |
| `IsDirectChild()` | 根据 Protocol 打开信息判断直接父子关系 | `ProtocolsPerHandle()`、`OpenProtocolInformation()` |
| `PrintDeviceTree()` | 获取名称、打印当前节点并递归打印子节点 | `GetDeviceName()`、`IsControllerHandle()`、`IsDirectChild()` |
| `UefiMain()` | 初始化环境、获取全部 Handle、寻找根节点并启动递归 | `LocateProtocol()`、`LocateHandleBuffer()`、上述辅助函数 |

整体调用关系如下：

```text
UefiMain
  |
  +-- gBS->LocateProtocol()
  |     获取 EFI_SHELL_PROTOCOL
  |
  +-- gBS->LocateHandleBuffer(AllHandles)
  |     获取 HandleBuffer 和 HandleCount
  |
  +-- IsControllerHandle()
  |     |
  |     +-- HasProtocol(DriverBinding)
  |     +-- HasProtocol(LoadedImage)
  |
  +-- HasProtocol(DevicePath)
  |     筛选候选根控制器
  |
  +-- IsDirectChild(Parent, Current)
  |     判断 Current 是否存在父控制器
  |
  +-- PrintDeviceTree(Root, Depth = 0)
        |
        +-- ActivePath[Root] = TRUE
        +-- Shell->GetDeviceName()
        +-- Print()
        +-- IsDirectChild(Current, Child)
        +-- PrintDeviceTree(Child, Depth + 1)
        +-- ActivePath[Root] = FALSE
```

### 2.18 完整执行流程

程序从 Shell 启动后的完整流程如下：

```text
Shell 加载 BIOSHomeWork2.2.efi
  |
  v
进入 UefiMain()
  |
  v
定位 EFI_SHELL_PROTOCOL
  |
  v
获取当前系统中的全部 Handle
  |
  v
为 ActivePath 分配布尔数组
  |
  v
遍历全部 Handle
  |
  +-- 是否为控制器 Handle？ -- 否 --> 跳过
  |
  +-- 是否有 Device Path？ --- 否 --> 跳过根节点判断
  |
  v
遍历所有可能父控制器
  |
  +-- 找到父控制器 ----------- 是 --> 当前节点不是根，跳过
  |
  v
当前节点是根控制器
  |
  v
调用 PrintDeviceTree()
  |
  +-- 打印缩进和当前控制器名称
  +-- 查找直接子控制器
  +-- 递归打印下一层
  +-- 递归返回并清除 ActivePath
  |
  v
所有根控制器处理完成
  |
  v
释放 ActivePath 和 HandleBuffer
  |
  v
返回 EFI_SUCCESS，回到 UEFI Shell
```

---

## 3. 测试

### 3.1 测试环境

本作业使用以下环境进行编译和验证：

```text
主机系统：Windows PowerShell
开发环境：EDK2
目标平台：OvmfPkgX64
虚拟机：QEMU x86_64
固件：OVMF DEBUG Firmware
运行环境：UEFI Shell
工具链：VS2022
模块类型：UEFI_APPLICATION
```

[EDK2、QEMU 和 OVMF 测试环境的图片]

### 3.2 检查模块目录和 DSC 配置

在 EDK2 根目录执行：

```powershell
Get-ChildItem .\OvmfPkg\BIOSHomeWork2.2
Select-String -Path .\OvmfPkg\OvmfPkgX64.dsc -Pattern "BIOSHomeWork2.2"
```

预期能够看到：

```text
BIOSHomeWork2.2.c
BIOSHomeWork2.2.inf
OvmfPkg/BIOSHomeWork2.2/BIOSHomeWork2.2.inf
```

[BIOSHomeWork2.2 模块目录和 DSC 配置的图片]

### 3.3 编译 UEFI Application

先进入 EDK2 根目录并初始化编译环境，然后执行单模块编译：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork2.2\BIOSHomeWork2.2.inf `
      -a X64 -b DEBUG -t VS2022
```

预期结果为：

```text
Build end time: ...
Build total time: ...
- Success -
```

生成文件位于：

```text
Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.2.efi
```

[BIOSHomeWork2.2 编译成功的图片]

### 3.4 复制程序并启动 QEMU

将生成的 EFI 文件复制到 QEMU 使用的 UEFI FAT 共享目录：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.2.efi `
  .\uefi_share\BIOSHomeWork2.2.efi `
  -Force
```

复制后检查源码与 EFI 文件时间，确认运行的不是旧版本：

```powershell
Get-Item `
  .\OvmfPkg\BIOSHomeWork2.2\BIOSHomeWork2.2.c, `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork2.2.efi, `
  .\uefi_share\BIOSHomeWork2.2.efi |
  Select-Object FullName, LastWriteTime, Length
```

编译得到的 `.efi` 时间应晚于或等于源码最后修改时间，共享目录中的文件时间及大小应与编译产物一致。覆盖文件后完全关闭并重新启动 QEMU，避免 FAT 共享目录缓存旧文件。

[BIOSHomeWork2.2.efi 复制到 uefi_share 目录的图片]

[QEMU 进入 UEFI Shell 的图片]

### 3.5 使用原生 `devtree` 获取基准结果

在 UEFI Shell 中先执行：

```text
FS0:\> devtree
```

该命令作为基准，用来确认当前 OVMF 环境中实际存在的根控制器、子控制器、设备名称和共享 Console Handle。

预期可以观察到类似结构：

```text
Ctrl[35] PciRoot(0x0)
  Ctrl[A4] eXtensible Host Controller (USB 3.0)
    Ctrl[B6] Generic Usb Keyboard
      Ctrl[7C] Primary Console Input Device
```

[UEFI Shell 原生 devtree 完整输出的图片]

### 3.6 运行 `BIOSHomeWork2.2.efi`

在相同的 UEFI Shell 环境执行：

```text
FS0:\> BIOSHomeWork2.2.efi
```

程序首先打印标题：

```text
UEFI Device Tree
```

随后从根控制器开始，以两个空格为一级缩进打印设备树。需要检查以下内容：

1. 根节点从第 0 级缩进开始。
2. 子控制器比父控制器多两个空格。
3. USB Keyboard 位于 USB Host Controller 下。
4. FAT File System 位于对应的 PCI/存储设备分支下。
5. 串口控制器和 Console Device 的层级正确。
6. 独立 Firmware Volume 或 Vendor Device Path Handle 能够作为其他根节点显示。

[UEFI Shell 下运行 BIOSHomeWork2.2.efi 的完整输出图片]

### 3.7 对比原生 `devtree` 与程序输出

将两次输出放在相同 OVMF 启动环境下对比，避免因设备连接状态不同造成 Handle 数量变化。重点检查以下典型层级：

```text
PciRoot
  QEMU Video PCI Adapter
    Primary Console Output Device

PciRoot
  eXtensible Host Controller (USB 3.0)
    Generic Usb Keyboard
      Primary Console Input Device

PciRoot
  Serial
    SIO Serial Port #0
      VT-UTF8 Serial Console
```

程序输出中的控制器名称、缩进层级和父子关系应与原生 `devtree` 基本一致。

[原生 devtree 与 BIOSHomeWork2.2.efi 输出并排对比的图片]

### 3.8 验证共享 Console Handle

共享 Handle 是验证 `ActivePath` 设计是否正确的重点。原生 `devtree` 中，同一个 Primary Console Handle 可能在不同分支重复出现：

```text
Generic Usb Keyboard
  Ctrl[7C] Primary Console Input Device

VT-UTF8 Serial Console
  Ctrl[7C] Primary Console Input Device
  Ctrl[7D] Primary Console Output Device
  Ctrl[7E] Primary Standard Error Device

PS/2 Keyboard Device
  Ctrl[7C] Primary Console Input Device
```

运行本程序后，应确认：

1. `Ctrl[7C]` 可以在 USB Keyboard、串口控制台和 PS/2 Keyboard 分支中重复显示。
2. `Ctrl[7D]` 可以在图形输出分支和串口控制台分支中重复显示。
3. `Ctrl[7E]` 位于串口控制台分支下。
4. 程序能够正常返回 Shell，没有发生递归死循环。

[BIOSHomeWork2.2 正确显示共享 Ctrl 7C、7D 和 7E 节点的图片]

### 3.9 验证错误处理和程序返回

程序打印完成后应正常返回 Shell 提示符：

```text
FS0:\>
```

然后执行：

```text
FS0:\> echo %lasterror%
```

若程序正常完成，Shell Last Error 应表示成功。还应确认输出过程中没有出现：

```text
Locate Shell Protocol failed
Locate all handles failed
<unknown> 大量异常出现
```

单独出现 `<unknown>` 并不一定代表树关系错误，它只表示该 Handle 没有提供可用的 Component Name 或 Device Path 名称。

[BIOSHomeWork2.2 执行完成并正常返回 Shell 的图片]

### 3.10 测试结论

通过以上测试，可以验证程序完成了以下目标：

1. 能够在 UEFI Shell 下作为独立 Application 运行。
2. 能够访问 UEFI Handle Database 并取得全部 Handle。
3. 能够排除 Driver Binding 和 Loaded Image Handle。
4. 能够根据 `EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER` 判断父子控制器关系。
5. 能够识别根控制器并递归打印子控制器。
6. 输出形式为真正的 Device Tree，而不是平面设备列表。
7. 能够正确保留多个父节点共享的 Console Handle。
8. 能够防止异常父子关系造成无限递归。
9. 输出结果可以与 Shell 原生 `devtree` 命令进行直接对照。

---

## 4. 遇到问题

### 4.1 最初输出更接近 `devices`，没有体现 Device Tree

4) 最初实现只枚举设备 Handle 并逐行打印，每个设备处于同一级，没有父子缩进。这种输出本质上是设备列表，与 Shell 的 `devices` 命令更接近，并不满足“Device Tree”的明确要求。

解决时重新分析了 Shell `devtree` 的核心目标：它不是按照 Device Path 字符串排序，而是从根控制器开始，查询每个控制器管理的 Child Controller，再递归向下打印。因此程序增加 `IsDirectChild()` 和 `PrintDeviceTree()`，输出形式才从平面列表变为控制器树。

### 4.2 不能只通过 Device Path 判断父子关系

5) 最初容易想到的方法是比较 Device Path 的路径前缀，例如把较短路径当作较长路径的父节点。但这种方法只适用于一部分物理设备，对于 Console Handle 等逻辑设备并不可靠，也没有直接使用 UEFI Driver Model 已经保存的管理关系。

最终改为调用 `ProtocolsPerHandle()` 和 `OpenProtocolInformation()`，检查 `EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER` 记录中的 `ControllerHandle`。这种关系是驱动在管理父控制器和子控制器时建立的，比手工比较路径字符串更符合 UEFI 的实际工作机制。

### 4.3 全局去重导致输出比原生 `devtree` 少

6) 递归打印的早期版本使用了全局 `Visited` 数组。某个 Handle 第一次打印后会一直保持“已访问”状态，因此后续分支即使与它存在合法关系，也会被跳过。

在 QEMU/OVMF 中，这个问题主要表现为：

```text
Ctrl[7C] 第一次在 USB Keyboard 下打印后，串口和 PS/2 分支不再显示
Ctrl[7D] 第一次在图形输出分支打印后，串口分支不再显示
```

经过对比发现，UEFI Handle Database 并不是每个子节点只能有一个父节点的严格树。为此，将 `Visited` 改成 `ActivePath`：进入当前递归路径时置位，退出该路径时清零。这样既能阻止循环，又允许共享 Handle 在不同父节点下重复显示。

---

## 5. 导师评价指导

