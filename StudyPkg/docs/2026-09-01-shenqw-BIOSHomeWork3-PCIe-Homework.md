# BIOSHomeWork3：UEFI Shell 下 PCI/PCIe 设备信息与拓扑树作业报告

## 1. 作业题目

### 1.1 BIOS 作业3：获取 PCI/PCIe 设备配置空间并显示设备拓扑

在 EDK2 的 `OvmfPkg` 下编写一个 UEFI Shell Application，程序名称为 `BIOSHomeWork3`。程序在 UEFI Shell 下运行，通过命令行参数选择输出模式，实现与 Linux `lspci -xxxxxvvvv` 和 `lspci -tv` 相近的功能。

程序支持以下两个命令：

```text
BIOSHomeWork3.efi -xxxxxvvvv
BIOSHomeWork3.efi -tv
```

其中：

1. `-xxxxxvvvv` 用于枚举全部 PCI/PCIe 设备，打印设备的 BDF 地址、设备类型、厂商和设备名称、版本、Programming Interface、Subsystem、Command、Status、BAR、Interrupt、PCI Express Capability 等信息，并以十六进制形式显示 PCI 配置空间的前 256 字节，即从偏移 `00` 显示到 `F0` 行。
2. `-tv` 用于根据 PCI-to-PCI Bridge 的总线信息，按照 Segment、Bus、Device、Function 的层次关系打印 PCI 设备拓扑树，输出形式参考 Linux `lspci -tv`。
3. 程序必须在 UEFI 阶段直接读取 PCI 设备信息，不能调用 Linux 命令，也不能依赖操作系统驱动。
4. 代码、INF 文件、目录结构和注释风格按照 EDK2/UEFI 工程规范编写，并放置在 `OvmfPkg` 下。
5. 在满足功能要求的前提下保持实现简单，不引入不必要的数据库解析框架或复杂的数据结构。

模块目录如下：

```text
OvmfPkg/
├── BIOSHomeWork3/
│   ├── BIOSHomeWork3.c
│   └── BIOSHomeWork3.inf
└── OvmfPkgX64.dsc
```

---

## 2. 思路

### 2.1 总体设计思路

本作业需要解决两个相关但输出形式不同的问题：

1. 获取每个 PCI/PCIe 设备的详细配置和配置空间原始数据。
2. 根据 PCI Bridge 描述的总线关系还原 PCI 设备拓扑。

这两个功能的数据来源相同，都是 PCI 配置空间。因此程序没有为两种命令分别枚举设备，而是先统一完成一次设备发现和配置空间读取，把结果保存到 `Devices` 数组中，然后根据命令行参数选择详细模式或树形模式。

总体流程为：

```text
UEFI Shell 启动 BIOSHomeWork3.efi
        │
        ├── 检查参数是 -xxxxxvvvv 还是 -tv
        │
        ├── LocateHandleBuffer(PciIo)
        │       └── 获取所有安装 EFI_PCI_IO_PROTOCOL 的设备 Handle
        │
        ├── 遍历 Handle
        │       ├── HandleProtocol(PciIo)
        │       ├── GetLocation() 获取 Segment/Bus/Device/Function
        │       ├── Pci.Read() 读取前 256 字节配置空间
        │       └── IsPciExpress() 判断是否包含 PCIe Capability
        │
        ├── 按 Segment/Bus/Device/Function 排序
        │
        ├── -xxxxxvvvv
        │       └── DumpPciDevice() 逐个打印详细信息和 HEX 数据
        │
        └── -tv
                └── PrintPciTree() 从根总线递归打印 PCI 拓扑
```

这样设计的优点是数据来源统一，两种输出不会因为使用不同枚举方法而得到不同的设备集合。同时，程序只维护一个较小的设备数组，没有另外建立复杂的树节点结构，符合本作业保持简单的要求。

### 2.2 为什么使用 UEFI Application

本程序需要由用户在 UEFI Shell 中输入不同参数执行，并在完成后返回 Shell，因此模块类型选择：

```ini
MODULE_TYPE = UEFI_APPLICATION
ENTRY_POINT = ShellCEntryLib
```

`ShellCEntryLib` 把 UEFI Shell 传入的命令行转换为常见的 `Argc` 和 `Argv` 形式，入口函数可以直接声明为：

```c
INTN
EFIAPI
ShellAppMain (
  IN UINTN   Argc,
  IN CHAR16  **Argv
  );
```

因此程序能够直接比较：

```c
Argv[1] == L"-xxxxxvvvv"
Argv[1] == L"-tv"
```

如果把模块写成 DXE Driver，它会在固件启动阶段自动执行，不适合由用户在 Shell 下多次选择参数运行。选择 UEFI Application 更符合本作业“小工具”的使用方式。

### 2.3 为什么使用 EFI_PCI_IO_PROTOCOL

UEFI 为 PCI 设备定义了 `EFI_PCI_IO_PROTOCOL`。PCI Bus Driver 完成 PCI 总线枚举和资源分配后，会为每个受管理的 PCI 设备创建 Handle，并在 Handle 上安装该 Protocol。

程序使用：

```c
gBS->LocateHandleBuffer (
       ByProtocol,
       &gEfiPciIoProtocolGuid,
       NULL,
       &HandleCount,
       &Handles
       );
```

获得所有支持 `EFI_PCI_IO_PROTOCOL` 的设备 Handle。相比直接遍历所有 Bus、Device、Function 并访问 PCI Configuration Mechanism，这种方法有以下依据：

1. 它是 UEFI 规范提供的标准 PCI 设备访问接口。
2. 程序不需要假设平台使用 I/O Port `0xCF8/0xCFC` 还是 PCI Express ECAM。
3. 可以同时适用于普通 PCI 和 PCI Express 设备。
4. 只访问已被固件 PCI Bus Driver 正确枚举的设备。
5. `GetBarAttributes()` 可以安全获得 BAR 资源范围，不需要改写设备 BAR。

因此，`EFI_PCI_IO_PROTOCOL` 是 UEFI Shell 程序获取 PCI 设备位置、配置空间和资源信息的合适接口。

### 2.4 PCI 设备地址的组织方式

PCI 设备通常使用 BDF 表示：

```text
Segment:Bus:Device.Function
```

例如：

```text
0000:00:1f.2
```

表示：

| 字段 | 数值 | 含义 |
| --- | --- | --- |
| Segment | `0000` | PCI Segment Group 0 |
| Bus | `00` | 0号总线 |
| Device | `1f` | 31号设备 |
| Function | `2` | 2号功能 |

程序通过：

```c
PciIo->GetLocation (
         PciIo,
         &Segment,
         &Bus,
         &Device,
         &Function
         );
```

获取这四个字段。这里不从 Device Path 字符串中手动解析 BDF，是因为 `GetLocation()` 已经直接返回结构化数据，逻辑更清楚，也避免字符串转换产生额外代码。

### 2.5 配置空间读取范围

程序定义：

```c
#define PCI_CONFIG_SIZE  0x100
```

每个设备读取 `0x100` 字节，即 256 字节：

```c
PciIo->Pci.Read (
              PciIo,
              EfiPciIoWidthUint8,
              0,
              PCI_CONFIG_SIZE,
              Config.Bytes
              );
```

其中：

| 参数 | 含义 |
| --- | --- |
| `EfiPciIoWidthUint8` | 每次以8位宽度读取 |
| `0` | 从配置空间偏移0开始 |
| `PCI_CONFIG_SIZE` | 连续读取256个字节 |
| `Config.Bytes` | 保存结果的缓冲区 |

PCI Express 扩展配置空间最大可以达到 4096 字节，但根据本作业最终显示要求，HEX 输出统一到 `F0` 行即可。因此程序只读取和显示 `0x00～0xFF`，无论普通 PCI 设备还是 PCIe 设备，输出长度都保持一致。

最终 HEX 行偏移为：

```text
00 10 20 30 40 50 60 70
80 90 A0 B0 C0 D0 E0 F0
```

`F0` 行包含 `0xF0～0xFF`，因此总共正好显示 256 字节。

### 2.6 数据结构设计

#### 2.6.1 BIOS_HOMEWORK3_PCI_CONFIG

```c
typedef union {
  PCI_TYPE_GENERIC  Header;
  UINT8             Bytes[PCI_CONFIG_SIZE];
} BIOS_HOMEWORK3_PCI_CONFIG;
```

这里使用 `union` 让同一份 256 字节配置空间能够用两种方式访问：

1. `Header`：按照 EDK2 已定义的 PCI Header 结构读取 `VendorId`、`DeviceId`、`Command`、`Status`、BAR 等字段。
2. `Bytes`：按照原始字节读取 Capability 链表、Interrupt 字段和输出 HEX Dump。

如果只定义字节数组，解析每个字段都需要手动计算偏移；如果只定义 Header 结构，又不方便逐字节显示。使用一个简单的 `union` 可以避免复制数据，也能保持代码直观。

#### 2.6.2 BIOS_HOMEWORK3_PCI_DEVICE

```c
typedef struct {
  EFI_PCI_IO_PROTOCOL        *PciIo;
  UINTN                      Segment;
  UINTN                      Bus;
  UINTN                      Device;
  UINTN                      Function;
  BIOS_HOMEWORK3_PCI_CONFIG  Config;
  BOOLEAN                    IsPcie;
} BIOS_HOMEWORK3_PCI_DEVICE;
```

该结构保存一个设备完成后续输出所需的最小信息：

| 成员 | 用途 |
| --- | --- |
| `PciIo` | 后续调用 `GetBarAttributes()` 或重新读取配置空间 |
| `Segment` | PCI Segment 编号 |
| `Bus` | PCI Bus 编号 |
| `Device` | PCI Device 编号 |
| `Function` | PCI Function 编号 |
| `Config` | 前256字节 PCI 配置空间 |
| `IsPcie` | 是否在 Capability List 中找到 PCI Express Capability |

程序没有为树形输出增加 Parent、Child 或链表节点。父子关系可以根据 Bridge 的 `SecondaryBus` 直接判断，额外树结构不是完成作业的必要条件。

#### 2.6.3 设备名称与 Class 名称表

`mPciNames` 根据 `VendorId + DeviceId` 为当前 QEMU Q35 环境中的常见设备提供可读名称，例如：

```text
8086:2922 -> Intel ICH9 SATA Controller
1B36:000D -> QEMU XHCI Host Controller
1AF4:1001 -> Virtio block device
```

`mClassNames` 根据 `BaseClass + SubClass` 把标准 PCI Class Code 转换为：

```text
SATA controller
Ethernet controller
VGA compatible controller
PCI bridge
USB controller
```

PCI 配置空间只存放数字 ID，不保存 `Intel Corporation` 等可读字符串。Linux `lspci` 会查询系统中的 `pci.ids` 数据库，而 UEFI Shell 默认没有完整的 PCI ID 数据库。为了保持作业代码简单，本程序只内置与 QEMU 测试平台相关的小型名称表；如果没有匹配项，则回退显示：

```text
Device VVVV:DDDD
```

这种设计适合固定的 QEMU 实验环境，但它不是通用的完整 PCI ID 数据库。Class Code 来源于 PCI 规范，相对稳定；设备名称表则主要用于改善本实验环境中的可读性。

### 2.7 PCI Express Capability 判断

PCI 和 PCI Express 设备都可以通过 `EFI_PCI_IO_PROTOCOL` 访问，因此不能仅根据 Protocol 是否存在判断设备是不是 PCIe。程序通过标准 Capability List 查找 `PCI_EXPRESS_CAPABILITY_ID`。

判断流程如下：

1. 检查 PCI Status Register 的 Capabilities List 位。
2. 从配置空间 Capability Pointer 取得第一个 Capability 偏移。
3. 读取当前节点的 Capability ID。
4. 如果 ID 等于 PCI Express Capability ID，则返回 `TRUE`。
5. 否则读取 Next Capability Pointer，继续遍历。

程序使用：

```c
Capability = Config->Bytes[PCI_CAPABILITY_POINTER_OFFSET] & 0xFC;
```

低两位被屏蔽，是因为 Capability 结构按 DWORD 对齐。每个 Capability 的前两个字节为：

```text
+0：Capability ID
+1：Next Capability Pointer
```

同时设置 `PCI_CAPABILITY_MAX_COUNT`，并检查 `Next == Capability`，防止异常配置空间中的循环指针使程序无限循环。这些检查只增加很少代码，却能保证遍历逻辑完整。

### 2.8 设备排序设计

`LocateHandleBuffer()` 返回的 Handle 顺序不保证等同于 PCI 地址顺序。如果直接按照 Handle 顺序输出，同一总线上的设备可能分散，树形结果也不容易阅读。

程序把 BDF 组合成一个用于比较的数值：

```c
Location = ((UINT64)Segment << 24) |
           ((UINT64)Bus << 16) |
           ((UINT64)Device << 8) |
           Function;
```

然后使用简单的双层循环交换设备，使数组按照以下优先级递增排列：

```text
Segment -> Bus -> Device -> Function
```

本实验环境中的 PCI 设备数量很少，因此简单排序已经足够。为了少量设备引入通用排序回调和额外上下文并不会明显改善效果，反而会增加理解成本。

### 2.9 `-xxxxxvvvv` 详细输出设计

当参数为 `-xxxxxvvvv` 时，`ShellAppMain()` 对每个设备调用：

```c
DumpPciDevice (&Devices[Index]);
```

`DumpPciDevice()` 的输出由以下部分组成。

#### 2.9.1 BDF、Class、设备名称和 Revision

程序首先显示：

```text
00:1f.2 SATA controller: Intel Corporation ... (rev 02) (prog-if 01 [AHCI 1.0])
```

数据来源如下：

| 输出 | 配置空间字段 |
| --- | --- |
| `00:1f.2` | `GetLocation()` 返回的 Bus、Device、Function |
| `SATA controller` | Base Class 和 Sub Class |
| `Intel Corporation ...` | Vendor ID 和 Device ID 名称映射 |
| `rev 02` | Revision ID |
| `prog-if 01` | Programming Interface |
| `[AHCI 1.0]` | SATA Class 下对 Prog IF `0x01` 的解释 |

对于 USB XHCI，Programming Interface `0x30` 会补充显示 `[XHCI]`。

#### 2.9.2 Subsystem 信息

对于 Header Type 0 的普通设备，程序打印 Subsystem。已知 QEMU 设备使用小型名称表显示可读字符串，未知设备回退显示：

```text
Subsystem: SubsystemVendorID:SubsystemID
```

PCI-to-PCI Bridge 使用 Header Type 1，其相同偏移位置不是普通设备的 Subsystem 字段，因此程序只对 Header Type 0 执行这部分输出。

#### 2.9.3 Command Register

程序将 PCI Command Register 各控制位显示为 `+` 或 `-`：

```text
Control: I/O+ Mem+ BusMaster+ SpecCycle- MemWINV- ...
```

其中：

| 名称 | 含义 |
| --- | --- |
| `I/O` | 是否允许设备响应 I/O Space |
| `Mem` | 是否允许设备响应 Memory Space |
| `BusMaster` | 是否允许设备发起总线主控访问 |
| `SpecCycle` | Special Cycle Enable |
| `MemWINV` | Memory Write and Invalidate Enable |
| `VGASnoop` | VGA Palette Snoop Enable |
| `ParErr` | Parity Error Response Enable |
| `SERR` | SERR# Enable |
| `FastB2B` | Fast Back-to-Back Enable |
| `DisINTx` | INTx Disable |

宏：

```c
#define PCI_FLAG(Value, Bit)  (((Value) & (Bit)) != 0 ? L"+" : L"-")
```

把重复的位判断统一成 `+/-` 输出，使格式接近 `lspci -vvvv`。

#### 2.9.4 Status Register

程序解析 Status Register 中的 Capability、66 MHz、Fast Back-to-Back、Parity Error、DEVSEL Timing、Abort、SERR、PERR 和 INTx 等状态。

DEVSEL 使用两位编码，因此通过：

```c
mDevselNames[(PciStatus >> 9) & 0x3]
```

转换为：

```text
fast / medium / slow / unknown
```

#### 2.9.5 Cache Line、Latency 和 Interrupt

程序显示：

```text
Latency: 0, Cache Line Size: 64 bytes
Interrupt: pin A routed to IRQ 22
```

Cache Line Size Register 的单位是 DWORD，因此显示字节数时乘以4：

```c
CacheLineSize * 4
```

Interrupt Pin 的规范值为：

```text
1 -> INTA#
2 -> INTB#
3 -> INTC#
4 -> INTD#
```

程序把 `1～4` 转换为字符 `A～D`，并同时输出 Interrupt Line。

#### 2.9.6 BAR 地址和资源长度

程序使用：

```c
PciIo->GetBarAttributes()
```

获得每个 BAR 对应的 ACPI Address Space Descriptor，然后根据资源类型显示：

```text
Region 0: I/O ports at 6000 [size=32]
Region 0: Memory at C0000000 (64-bit, non-prefetchable) [size=16384]
```

使用 Protocol 返回的资源描述符有一个重要原因：传统做法会向 BAR 写入全1，再读回掩码计算长度。该方法会暂时修改正在工作的硬件配置，Shell 程序还必须保存和恢复 BAR。`GetBarAttributes()` 已经提供固件分配后的地址和长度，因此这里不需要改写设备寄存器，逻辑更安全也更简单。

普通 Header Type 0 设备最多有6个 BAR，PCI-to-PCI Bridge 的 Header Type 1 最多有2个 BAR。对于64位 Memory BAR，地址会占用相邻两个 BAR，所以程序识别64位类型后跳过下一项，避免把高32位误认为独立 BAR。

`GetBarAttributes()` 返回的 `Resources` 是动态分配的 Buffer，每次处理完成后必须调用：

```c
FreePool (Resources);
```

#### 2.9.7 PCI Express 标识

如果 `IsPciExpress()` 找到 PCI Express Capability，则输出：

```text
Capabilities: PCI Express
```

这里表示设备的标准 Capability List 中存在 PCI Express Capability，并不是仅根据厂商名称猜测设备类型。

#### 2.9.8 配置空间 HEX Dump

程序按每行16字节输出：

```c
for (Offset = 0; Offset < PCI_CONFIG_SIZE; Offset += 16) {
  Print (L"%02x:", Offset);
  for (Byte = 0; Byte < 16; Byte++) {
    Print (L" %02x", Config[Offset + Byte]);
  }
  Print (L"\n");
}
```

输出示例：

```text
00: 86 80 22 29 07 00 10 02 ...
10: ...
20: ...
...
F0: ...
```

外层循环控制行偏移，内层循环打印该行的16个字节。最后一行从 `F0` 开始，因此最后一个字节是 `FF`。这样所有设备都固定输出256字节，便于在不同设备之间对比。

### 2.10 `-tv` 树形输出设计

PCI 拓扑的关键不是普通设备之间直接保存父子指针，而是 PCI-to-PCI Bridge 配置空间中的总线编号：

```text
Primary Bus
Secondary Bus
Subordinate Bus
```

例如某桥的配置是：

```text
Primary Bus   = 00
Secondary Bus = 01
Subordinate   = 01
```

表示该桥位于 Bus 00，并连接下级 Bus 01。程序利用 `SecondaryBus` 判断哪一条总线属于哪个桥。

#### 2.10.1 PrintPciTree：寻找根总线

`PrintPciTree()` 遍历设备数组，对每个设备所在的总线进行两个判断：

1. `Seen`：前面的设备是否已经属于同一个 Segment 和 Bus，用于避免同一条总线被重复处理。
2. `Secondary`：是否存在一个 PCI-to-PCI Bridge，其 `SecondaryBus` 等于当前 Bus，用于判断当前 Bus 是否为下级总线。

只有同时满足：

```text
Seen      == FALSE
Secondary == FALSE
```

当前 Bus 才是根总线。程序从该总线调用：

```c
PrintPciBus (Devices, DeviceCount, Segment, Bus, 0);
```

最后一个参数 `Depth = 0`，表示从树的第0层开始。

#### 2.10.2 PrintPciBus：打印当前总线

`PrintPciBus()` 首先统计当前 Segment 和 Bus 上的设备数量。然后再次遍历数组，打印属于当前总线的设备。

`Position` 和 `Count` 用于选择连接符：

```text
+-  后面还有其他同级设备
\-  当前是最后一个同级设备
```

第一项打印 Segment 和 Bus：

```text
-[0000:00]-
```

后续同一条总线上的设备使用空格对齐。设备本身显示为：

```text
Device.Function  Device Name
```

#### 2.10.3 递归进入下级总线

打印一个设备后，程序检查 Header Type：

```c
(HeaderType & HEADER_LAYOUT_CODE) ==
HEADER_TYPE_PCI_TO_PCI_BRIDGE
```

之所以使用掩码，是因为 Header Type 的最高位表示 Multi-function，低7位才是 Header Layout 类型。

如果当前设备是 PCI-to-PCI Bridge，就读取：

```c
SecondaryBus = Config.Header.Bridge.Bridge.SecondaryBus;
```

然后递归调用：

```c
PrintPciBus (
  Devices,
  DeviceCount,
  Segment,
  SecondaryBus,
  Depth + 1
  );
```

`Depth + 1` 表示输出缩进增加一级。程序还设置：

```c
#define PCI_TREE_MAX_DEPTH  32
```

避免异常桥关系导致递归层数无限增加。

#### 2.10.4 树形输出示例

假设系统中有以下关系：

```text
Bus 00
├── 00.0 Host Bridge
├── 01.0 PCI Bridge -> Secondary Bus 01
└── 1f.2 SATA Controller

Bus 01
└── 00.0 Ethernet Controller
```

程序执行关系为：

```text
PrintPciTree()
  └── 找到 Bus 00 是根总线
      └── PrintPciBus(Bus 00, Depth 0)
          ├── 打印 00.0
          ├── 打印 01.0 Bridge
          │   └── PrintPciBus(Bus 01, Depth 1)
          │       └── 打印 00.0 Ethernet
          └── 打印 1f.2 SATA
```

输出形式接近：

```text
-[0000:00]-+-00.0  Intel Corporation ... Host Bridge
           +-01.0  Device VVVV:DDDD
             -[0000:01]-\-00.0  Device VVVV:DDDD
           \-1f.2  Intel Corporation ... SATA Controller
```

本实现重点是依据 PCI Bridge 的 Secondary Bus 还原总线层次，并没有复制 Linux `lspci` 的全部排版逻辑。设备关系和 BDF 是核心验证内容，具体空格宽度可能因 UEFI Shell 的终端列数而不同。

### 2.11 参数检查与模式选择

程序要求参数数量必须为2，并且第二个参数必须精确匹配：

```text
-xxxxxvvvv
-tv
```

否则显示：

```text
Usage:
  BIOSHomeWork3.efi -xxxxxvvvv
  BIOSHomeWork3.efi -tv
```

参数正确后，程序用：

```c
ShowTree = (BOOLEAN)(StrCmp (Argv[1], L"-tv") == 0);
```

记录输出模式。设备枚举和排序结束后，只需要一次分支：

```c
if (ShowTree) {
  PrintPciTree (...);
} else {
  DumpPciDevice (...);
}
```

这种方式没有建立复杂的参数解析表，因为程序只有两个明确选项，直接比较更容易阅读。

### 2.12 与 Linux lspci 的关系和边界

本程序参考 `lspci` 的输出形式，但运行阶段不同：

| 项目 | BIOSHomeWork3 | Linux lspci |
| --- | --- | --- |
| 运行环境 | UEFI Shell | Linux OS Runtime |
| PCI 访问方式 | `EFI_PCI_IO_PROTOCOL` | Linux PCI 子系统/sysfs/libpci |
| 设备名称 | 小型固定映射表 | 完整 `pci.ids` 数据库 |
| 内核驱动信息 | 无法获取 | 可以显示 |
| 模块信息 | 无法获取 | 可以显示 Kernel modules |
| 配置空间范围 | 按作业要求固定256字节 | 取决于参数、权限和设备能力 |
| 树关系 | PCI Bridge 的总线号 | Linux PCI 总线模型 |

UEFI 阶段不存在 Linux Kernel，因此以下信息不能从 UEFI PCI 配置空间得到：

```text
Kernel driver in use
Kernel modules
IOMMU group
```

本程序不伪造这些字段，而是重点完成在 UEFI 阶段能够真实获得的 BDF、配置寄存器、BAR 和桥拓扑。

### 2.13 内存和资源管理

程序涉及以下动态内存：

| Buffer | 来源 | 释放位置 |
| --- | --- | --- |
| `Handles` | `LocateHandleBuffer()` | 设备枚举完成后 `FreePool()` |
| `Devices` | `AllocateZeroPool()` | 所有输出完成后 `FreePool()` |
| `Config` | `DumpPciDevice()` 中 `AllocateZeroPool()` | 每个设备输出完成后 `FreePool()` |
| `Resources` | `GetBarAttributes()` | 每个 BAR 处理完成后 `FreePool()` |

如果某个 Handle 无法取得 PciIo、位置或配置空间，程序跳过该设备，继续处理其他设备。若配置空间详细读取失败，则打印错误并释放当前 `Config`。

`mPciNames`、`mClassNames` 和 Protocol Interface 指针由静态数据或固件管理，不由本程序释放。

### 2.14 INF 与 DSC 配置

`BIOSHomeWork3.inf` 声明：

```ini
[Defines]
  BASE_NAME    = BIOSHomeWork3
  MODULE_TYPE  = UEFI_APPLICATION
  ENTRY_POINT  = ShellCEntryLib
```

依赖的 Package：

| Package | 用途 |
| --- | --- |
| `MdePkg/MdePkg.dec` | UEFI、PCI、PCIe、Protocol 和基础类型定义 |
| `ShellPkg/ShellPkg.dec` | Shell Application 入口和参数支持 |

依赖的 Library Class：

| Library Class | 用途 |
| --- | --- |
| `BaseLib` | `StrCmp()` 等基础函数 |
| `MemoryAllocationLib` | `AllocateZeroPool()`、`FreePool()` |
| `ShellCEntryLib` | 提供 `Argc/Argv` 形式的 Shell 入口 |
| `UefiBootServicesTableLib` | 使用全局 `gBS` |
| `UefiLib` | 使用 `Print()` |

Protocol 声明：

```ini
[Protocols]
  gEfiPciIoProtocolGuid  ## CONSUMES
```

表示本模块消费 `EFI_PCI_IO_PROTOCOL`，但不安装新的 Protocol。

在 `OvmfPkgX64.dsc` 的 Components 中加入：

```ini
OvmfPkg/BIOSHomeWork3/BIOSHomeWork3.inf
```

使模块可以随 OVMF 平台工程一起参与构建。

### 2.15 函数功能说明

#### 2.15.1 `FindPciName()`

遍历 `mPciNames`，比较设备的 Vendor ID 和 Device ID。匹配成功时返回名称项地址；没有匹配时返回 `NULL`。

#### 2.15.2 `FindClassName()`

根据 Base Class 和 Sub Class 查询 `mClassNames`。如果没有匹配项，返回通用名称 `PCI device`，保证未知 Class 不影响输出。

#### 2.15.3 `PrintPciName()`

调用 `FindPciName()`。已知设备打印可读名称，未知设备打印 `Device VVVV:DDDD`。它被详细模式和树形模式共同调用，从而保证两种模式的设备命名一致。

#### 2.15.4 `IsPciExpress()`

检查 Status Register 是否支持 Capability List，然后沿标准 Capability 链表查找 PCI Express Capability ID。返回值保存在设备结构的 `IsPcie` 中。

#### 2.15.5 `PrintPciBus()`

打印指定 Segment 和 Bus 上的全部设备。遇到 PCI-to-PCI Bridge 时读取 Secondary Bus，并递归打印下一级总线。`Depth` 控制缩进并限制最大递归深度。

#### 2.15.6 `PrintPciTree()`

在全部设备中寻找没有作为任何 Bridge Secondary Bus 出现的根总线，并从每条根总线调用 `PrintPciBus()`。`Seen` 防止同一 Bus 因包含多个设备而被重复处理。

#### 2.15.7 `PrintPciBars()`

根据 Header Type 确定 BAR 数量，调用 `GetBarAttributes()` 获取资源描述符，打印 I/O 或 Memory 地址、长度、32/64位属性和 Prefetchable 属性。遇到64位 BAR 时跳过其高32位 BAR 项。

#### 2.15.8 `DumpPciDevice()`

重新读取当前设备前256字节配置空间，打印 Class、设备名称、Revision、Prog IF、Subsystem、Command、Status、Latency、Cache Line、Interrupt、BAR、PCIe Capability 和 HEX Dump。

#### 2.15.9 `ShellAppMain()`

程序总入口，负责参数检查、PciIo Handle 枚举、设备信息收集、BDF 排序、模式选择和动态内存释放。

### 2.16 函数调用关系

完整调用关系如下：

```text
ShellAppMain(Argc, Argv)
    │
    ├── StrCmp()
    │     └── 检查 -xxxxxvvvv / -tv
    │
    ├── gBS->LocateHandleBuffer(PciIo)
    │     └── 获取 PCI 设备 Handle Buffer
    │
    ├── AllocateZeroPool(Devices)
    │
    ├── for each Handle
    │     │
    │     ├── gBS->HandleProtocol(PciIo)
    │     ├── PciIo->GetLocation()
    │     ├── PciIo->Pci.Read(256 bytes)
    │     └── IsPciExpress()
    │           └── 遍历标准 Capability List
    │
    ├── FreePool(Handles)
    │
    ├── 按 Segment/Bus/Device/Function 排序
    │
    ├── 参数为 -tv
    │     └── PrintPciTree()
    │           └── PrintPciBus(Root Bus, Depth 0)
    │                 ├── PrintPciName()
    │                 │     └── FindPciName()
    │                 └── 遇到 PCI Bridge
    │                       └── PrintPciBus(Secondary Bus, Depth + 1)
    │
    ├── 参数为 -xxxxxvvvv
    │     └── for each Device
    │           └── DumpPciDevice()
    │                 ├── PciIo->Pci.Read(256 bytes)
    │                 ├── FindClassName()
    │                 ├── PrintPciName()
    │                 │     └── FindPciName()
    │                 ├── PrintPciBars()
    │                 │     └── PciIo->GetBarAttributes()
    │                 └── 输出 00～F0 HEX 行
    │
    └── FreePool(Devices)
```

---

## 3. 测试

### 3.1 编译 BIOSHomeWork3

1) 打开 PowerShell，进入 EDK2 根目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 如果当前终端尚未初始化 EDK2 构建环境，可以执行：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork3\BIOSHomeWork3.inf -a X64 -b DEBUG -t VS2022"
```

如果当前 PowerShell 已经可以直接使用 `build`，执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork3\BIOSHomeWork3.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 检查生成文件：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork3.efi
```

预期构建结果为 `Build end time` 前没有 error，并且目标目录中存在 `BIOSHomeWork3.efi`。

[BIOSHomeWork3 模块编译成功及 EFI 文件生成的图片]

### 3.2 准备共享目录并进入 UEFI Shell

1) 创建 FAT 共享目录并复制程序：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force

Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork3.efi `
  .\uefi_share\BIOSHomeWork3.efi `
  -Force
```

2) 使用现有 QEMU 启动脚本进入 UEFI Shell：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

3) 在 Shell 中刷新并查找文件系统：

```text
Shell> map -r
Shell> fs0:
FS0:\> ls
```

如果 `fs0:` 中没有程序，继续检查 `fs1:`、`fs2:`。

### 3.3 参数检查测试

分别执行不带参数和无效参数：

```text
FS0:\> BIOSHomeWork3.efi
FS0:\> BIOSHomeWork3.efi -x
```

预期输出：

```text
Usage:
  BIOSHomeWork3.efi -xxxxxvvvv
  BIOSHomeWork3.efi -tv
```

随后执行两个有效参数，程序应正常进入对应模式：

```text
FS0:\> BIOSHomeWork3.efi -tv
FS0:\> BIOSHomeWork3.efi -xxxxxvvvv
```

### 3.4 测试 `-tv` PCI 拓扑树

在 UEFI Shell 执行：

```text
FS0:\> BIOSHomeWork3.efi -tv
```

检查以下内容：

1. 根节点显示 Segment 和 Bus，例如 `[0000:00]`。
2. 每个设备显示 `Device.Function`。
3. 同一 Bus 下的设备按 Device、Function 递增排列。
4. 如果存在 PCI Bridge，其 Secondary Bus 设备显示在下一级。
5. 最后一个同级设备使用 `\-`，其他同级设备使用 `+-`。
6. 设备名称能够识别时显示可读名称，不能识别时显示 `Device VVVV:DDDD`。

示例结果：

```text
-[0000:00]-+-00.0  Intel Corporation 82G33/G31/P35/P31 Express DRAM Controller
           +-01.0  Device 1234:1111
           +-02.0  Red Hat, Inc. QEMU XHCI Host Controller
           +-1f.0  Intel Corporation 82801IB (ICH9) LPC Interface Controller
           +-1f.2  Intel Corporation ... SATA Controller
           \-1f.3  Intel Corporation ... SMBus Controller
```

[UEFI Shell 下 BIOSHomeWork3.efi -tv 完整拓扑输出的图片]

### 3.5 与 Linux `lspci -tv` 对比

启动同一台 QEMU 虚拟机中的 Ubuntu，在终端执行：

```bash
lspci -tv
```

重点对比：

1. PCI Segment 和根 Bus 是否一致。
2. 设备的 Bus、Device、Function 是否一致。
3. PCI Bridge 下级 Bus 的层次是否一致。
4. Host Bridge、SATA、USB、SMBus、Virtio 等设备是否都能在两边找到。

UEFI 程序与 Linux `lspci` 的空格、连接符和名称完整程度可以有差异，但设备数量、BDF 和桥接层次应一致。Linux 使用完整 `pci.ids`，所以它可能显示更完整的设备型号。

[Ubuntu 下 lspci -tv 与 UEFI PCI 拓扑对比的图片]

### 3.6 测试 `-xxxxxvvvv` 详细信息

详细模式输出较长，建议重定向到文件：

```text
FS0:\> BIOSHomeWork3.efi -xxxxxvvvv > pci_dump.txt
FS0:\> type pci_dump.txt
```

也可以直接执行：

```text
FS0:\> BIOSHomeWork3.efi -xxxxxvvvv
```

逐个设备检查：

1. 首行包含 BDF、Class、设备名称、Revision 和 Prog IF。
2. 普通设备包含 Subsystem 信息。
3. Control 行能够显示 Command Register 位状态。
4. Status 行能够显示 Capability、DEVSEL、Abort、SERR、PERR 等状态。
5. 显示 Latency、Cache Line Size 和有效的 Interrupt Pin。
6. 存在 BAR 的设备显示 Region 地址、类型和长度。
7. PCIe 设备显示 `Capabilities: PCI Express`。
8. 每个设备后面包含配置空间 HEX Dump。

[BIOSHomeWork3.efi -xxxxxvvvv 设备详细信息和 BAR 输出的图片]

### 3.7 验证 HEX 只输出到 `F0`

在 `pci_dump.txt` 中检查每个设备的 HEX 部分。第一行必须是：

```text
00: ...
```

最后一行必须是：

```text
F0: ...
```

`F0` 行应包含16个字节，对应偏移 `0xF0～0xFF`。其后应开始下一个 PCI 设备的信息，不能继续出现：

```text
100:
110:
...
```

这可以验证普通 PCI 和 PCIe 设备都按照最终要求统一输出前256字节。

[每个设备 HEX Dump 从 00 开始并在 F0 行结束的图片]

### 3.8 与 Linux `lspci -xxxxxvvvv` 对比

在 Ubuntu 中执行：

```bash
sudo lspci -xxxxxvvvv
```

如果终端内容过长，可以保存到文件：

```bash
sudo lspci -xxxxxvvvv > lspci_dump.txt
less lspci_dump.txt
```

选择同一个 BDF 的设备进行对比，例如：

```text
00:1f.2 SATA controller
```

重点对比：

1. Vendor ID 和 Device ID。
2. Class Code、Revision ID 和 Programming Interface。
3. Command 和 Status Register 的 `+/-` 状态。
4. BAR 地址和长度。
5. Interrupt Pin 和 Interrupt Line。
6. `00～F0` 范围内的原始 HEX 数据。

Linux 可能显示 Kernel Driver、Kernel Module、NUMA、IOMMU 等 OS 信息，这些不属于 UEFI 阶段能够取得的数据，不作为本程序缺失。Linux 在不同权限或参数组合下也可能显示不同长度的配置空间，本作业以 UEFI 程序固定显示256字节为准。

[同一 BDF 设备在 UEFI 输出与 Linux lspci 输出中的对比图片]

### 3.9 测试结果总结

完成以上验证后，应得到以下结论：

1. 程序能够在 UEFI Shell 中正常识别两个参数。
2. 能够通过 `EFI_PCI_IO_PROTOCOL` 枚举 OVMF/QEMU 下的 PCI/PCIe 设备。
3. 每个设备能够取得稳定的 Segment、Bus、Device、Function 地址。
4. `-tv` 能够根据 PCI Bridge 的 Secondary Bus 显示总线层次。
5. `-xxxxxvvvv` 能够显示主要配置寄存器、BAR 和 Capability 信息。
6. 配置空间 HEX 输出固定为 `0x00～0xFF`，最后显示到 `F0` 行。
7. UEFI 和 Ubuntu 中相同设备的 BDF、主要配置字段和拓扑关系能够相互对应。
8. 程序执行结束后能够正常返回 Shell，没有卡死、异常复位或明显资源泄漏。

---

## 4. 遇到问题

### 4.1 最初的输出只是设备列表，不是真正的 PCI Device Tree

最初如果只遍历 `EFI_PCI_IO_PROTOCOL` Handle 并逐行打印 BDF，得到的是平面设备列表。即使按 Bus 排序，也只能看出设备分组，不能说明 Bus 01 是通过哪个 PCI Bridge 连接到 Bus 00。

解决方法是识别 Header Type 1 的 PCI-to-PCI Bridge，并读取其 `SecondaryBus`。`PrintPciTree()` 先找出不是任何 Bridge Secondary Bus 的根总线，`PrintPciBus()` 再遇到 Bridge 时递归进入 Secondary Bus。这样打印依据来自真实配置空间，而不是根据 BDF 大小猜测父子关系。

### 4.2 与 Linux `lspci -tv` 对比时设备数量曾经偏少

树形输出如果只从 Bus 00 开始，或者只处理一条根总线，会遗漏其他 PCI Segment 或独立根 Bus。另一个容易遗漏的情况是只打印桥本身，却没有继续遍历桥的 Secondary Bus。

当前实现遍历全部设备总线，对每个 Segment 分别判断根 Bus，并由每个根 Bus 递归向下打印。`Seen` 只负责消除同一 Bus 的重复检查，`Secondary` 负责区分根 Bus 和下级 Bus，两者职责分开后可以避免重复，也不会把正常下级总线当成新的根重复打印。

### 4.3 UEFI 配置空间中没有 Linux 那样的设备名称数据库

PCI 配置空间只提供 Vendor ID、Device ID、Subsystem ID 和 Class Code 等数字。`Intel Corporation`、`QEMU XHCI Host Controller` 等字符串不是设备配置空间中的字段。Linux `lspci` 通过 `pci.ids` 查询这些名称，而 UEFI Shell 默认没有该数据库。

为了兼顾可读性和代码规模，本程序只为当前 QEMU Q35 常见设备设置 `mPciNames`，未知设备仍然显示原始 `VVVV:DDDD`。`mClassNames` 则依据标准 Class Code 提供常见类别名称。这样不会因为名称表不完整而漏掉设备，也避免为作业增加完整 `pci.ids` 文件解析器。

### 4.4 PCIe 扩展配置空间输出过多

早期实现对识别为 PCI Express 的设备尝试读取4096字节，因此 HEX 输出会从 `00` 一直延伸到 `FF0`。多个设备连续输出时内容很长，不方便在 UEFI Shell 中查看，也不符合最终“只显示到 F0”的要求。

解决方法是把所有设备的读取和打印范围统一为：

```c
#define PCI_CONFIG_SIZE  0x100
```

删除 PCIe 扩展区域的额外读取，HEX 外层循环固定以16字节为一行，从 `00` 循环到 `F0`。PCIe 身份仍通过 Capability List 判断和显示，不受 HEX 长度调整影响。

### 4.5 UEFI 输出不能完全复制 Linux 的所有字段

Linux `lspci -vvvv` 可以显示：

```text
Kernel driver in use
Kernel modules
IOMMU group
```

这些信息来自 Linux PCI 子系统和驱动模型，不存在于 PCI 配置空间中。程序运行在 OS Loader 之前的 UEFI Shell 阶段，因此无法真实取得这些字段。

本作业的处理原则是不伪造 OS 信息，只对齐 UEFI 阶段能够可靠获得的设备地址、Class、配置寄存器、BAR、Capability、原始 HEX 和 PCI Bridge 拓扑。这也明确了“参考 lspci 输出格式”和“完全拥有 Linux Runtime 信息”之间的边界。

---

## 5. 导师评价指导
