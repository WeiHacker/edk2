# BIOSHomeWork1：解析 BGRT、转换 BLT 并显示启动 LOGO 作业报告

## 1. 作业题目

### 1.1 BIOS 作业1：显示 LOGO

在 EDK2 的 `OvmfPkg` 下编写一个名为 `BIOSHomeWork1` 的 UEFI Application，在 UEFI Shell 中运行该程序，完成以下功能：

1. 从 UEFI System Configuration Table 中获取 ACPI RSDP。
2. 根据 RSDP 中记录的地址找到 XSDT，并解析 XSDT Entry。
3. 从 XSDT 引用的 ACPI Table 中找到 BGRT。
4. 解析 BGRT，获得系统启动 LOGO 的图像地址、类型和显示偏移等信息。
5. 将 BGRT 指向的 BMP 图像转换成 GOP 可以使用的 BLT Buffer。
6. 打印 BGRT、BMP、BLT 以及当前 GOP 显示模式的信息。
7. 通过 `EFI_GRAPHICS_OUTPUT_PROTOCOL.Blt()` 将 LOGO 显示到屏幕上。

程序文件名为 `BIOSHomeWork1.efi`。代码和 INF 文件按照 EDK2 模块格式编写，模块放在 `OvmfPkg` 下，并由 `OvmfPkgX64.dsc` 参与编译。

---

## 2. 思路

### 2.1 总体设计思路

本作业需要解决的核心问题并不只是“找一张图片并显示”，而是要按照 UEFI 和 ACPI 提供的标准信息链路，找到固件启动阶段使用过的 LOGO。这个链路可以概括为：

```text
EFI System Table
    │
    └── Configuration Table
            │
            └── ACPI 2.0 RSDP
                    │
                    └── XsdtAddress
                            │
                            └── XSDT
                                  │
                                  └── XSDT Entries
                                        │
                                        └── BGRT
                                              │
                                              └── ImageAddress
                                                    │
                                                    └── BMP Image
                                                          │
                                                          └── GOP BLT Buffer
                                                                │
                                                                └── GOP->Blt()
                                                                      │
                                                                      └── 屏幕显示 LOGO
```

程序没有通过扫描物理内存的方式寻找 ACPI 表，也没有把 LOGO 文件路径写死。这是因为 UEFI 和 ACPI 已经规定了标准的发现方式：UEFI 通过 Configuration Table 提供 RSDP，RSDP 再提供 XSDT 地址，BGRT 则通过 `ImageAddress` 描述固件保存在内存中的启动图像。按照这条链路访问，可以让代码的行为和规范保持一致，也更容易解释每一步数据来自哪里。

模块被设计成 UEFI Application，而不是 DXE Driver。原因是本作业的目标是在 UEFI Shell 下主动执行、打印解析信息并显示图片，不需要让代码在 DXE 阶段自动运行，也不需要安装新的 Protocol。使用 UEFI Application 可以直接调用 Boot Services、打印信息，并在完成后返回 Shell，结构更简单，也符合题目要求。

### 2.2 ACPI RSDP 的获取依据

UEFI System Table 中的 Configuration Table 保存了若干 GUID 和数据地址的对应关系。ACPI 2.0 及后续版本的 RSDP 使用 `gEfiAcpi20TableGuid` 标识，因此程序调用：

```c
EfiGetSystemConfigurationTable (
  &gEfiAcpi20TableGuid,
  (VOID **)&Rsdp
  );
```

这里没有直接遍历 `gST->ConfigurationTable`，而是使用 EDK2 提供的 `EfiGetSystemConfigurationTable()`。该函数内部完成 GUID 匹配，能够让应用层代码更短，也避免重复编写 Configuration Table 遍历逻辑。

拿到 RSDP 后，程序并不立即使用其中的地址，而是先检查以下内容：

1. `Rsdp` 不能为 `NULL`。
2. `Signature` 必须等于 `RSD PTR ` 对应的标准签名。
3. `Revision` 必须大于等于 2。
4. `XsdtAddress` 不能为 0。

检查 Revision 是因为 ACPI 1.0 的 RSDP 只提供 32 位 RSDT 地址，而本作业明确要通过 XSDT 解析。XSDT 是 ACPI 2.0 引入的结构，其中每一个 Entry 都是 64 位物理地址，更适合当前 X64 OVMF 环境。

### 2.3 XSDT 的结构和遍历方式

RSDP 的 `XsdtAddress` 是 XSDT 的物理地址。UEFI Shell 运行时仍处于 `ExitBootServices()` 之前，在当前 OVMF X64 环境中可以将该地址转换成指针，读取 XSDT 内容：

```c
Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
```

所有标准 ACPI Description Table 的开头都是 `EFI_ACPI_DESCRIPTION_HEADER`。程序先检查 XSDT 的签名和长度，然后按照下面的公式计算 Entry 数量：

```text
EntryCount =
  (XSDT总长度 - ACPI标准表头长度) / 单个64位Entry长度
```

对应代码为：

```c
EntryCount = (Xsdt->Length - sizeof (EFI_ACPI_DESCRIPTION_HEADER)) /
             sizeof (UINT64);
```

程序还检查了 XSDT 表头之后的长度能否被 `sizeof (UINT64)` 整除。如果不能整除，说明最后可能存在不完整 Entry，因此返回 `EFI_COMPROMISED_DATA`，不继续按照错误长度访问内存。

XSDT 的 ACPI 标准表头长度为 36 字节，表头后的第一个 64 位 Entry 不一定按照 8 字节边界对齐。直接将 Entry 区域转换为 `UINT64 *` 并解引用，在某些平台上可能产生非对齐访问问题。因此程序使用：

```c
ReadUnaligned64 ((CONST UINT64 *)EntryAddress)
```

这个处理既符合 XSDT 的 64 位 Entry 定义，又明确解决了数据排列和 CPU 对齐要求之间的差异。

每个 Entry 的值都是另一张 ACPI Table 的地址。程序把它转换成 `EFI_ACPI_DESCRIPTION_HEADER *`，通过 Header 的 `Signature` 判断表类型。当 Signature 等于 `BGRT` 时，就找到了本作业需要的 Boot Graphics Resource Table。

### 2.4 BGRT 的作用和字段解析

BGRT 的全称是 Boot Graphics Resource Table。它用于向操作系统描述固件启动阶段显示过的图像资源，使操作系统在接管显示设备时能够知道启动 LOGO 的内容和位置。

本程序使用 EDK2 已定义的：

```c
EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE
```

来解释 BGRT，主要解析以下字段：

| 字段 | 含义 | 程序中的用途 |
| --- | --- | --- |
| `Header` | 标准 ACPI Table Header | 获取 BGRT 的表长度等信息 |
| `Version` | BGRT 结构版本 | 打印并确认表版本 |
| `Status` | 图像显示状态和旋转方向 | 解析 displayed 位及旋转角度 |
| `ImageType` | 图像格式 | 当前规范定义 0 为 BMP |
| `ImageAddress` | BMP 图像的64位物理地址 | 定位内存中的启动 LOGO |
| `ImageOffsetX` | 图像左上角的水平坐标 | 作为 GOP BLT 的目标 X 坐标 |
| `ImageOffsetY` | 图像左上角的垂直坐标 | 作为 GOP BLT 的目标 Y 坐标 |

`Status` 的 Bit0 表示固件是否已经显示过这张图像，Bits[2:1] 表示图像相对默认方向顺时针旋转的角度。程序使用下面的关系得到角度：

```text
Rotation = ((Status >> 1) & 0x3) × 90°
```

程序会打印 Status，但不会因为 Bit0 为 0 就拒绝继续解析。原因是 Bit0 描述的是固件先前是否显示过图像，不直接说明 `ImageAddress` 指向的数据一定不可用。真正决定能否转换的是 Image Type、Image Address 和 BMP Header 是否有效。

### 2.5 从 ImageAddress 获取 BMP 图像

BGRT 的 `ImageAddress` 不是文件名，也不是文件系统路径，而是固件内存中 BMP 数据的地址。因此程序将其转换成 `BMP_IMAGE_HEADER *`：

```c
Bmp = (BMP_IMAGE_HEADER *)(UINTN)Bgrt->ImageAddress;
```

在使用 BMP 数据前，程序进行了几项必要检查：

1. `ImageType` 必须为 `EFI_ACPI_6_6_BGRT_IMAGE_TYPE_BMP`。
2. `ImageAddress` 不能为 0。
3. 文件头前两个字符必须分别为 `B` 和 `M`。
4. `Size` 不能小于 `BMP_IMAGE_HEADER`。
5. `Size` 不能超过本程序设置的 16 MB 上限。
6. `ImageOffset` 必须位于 BMP 数据范围内。
7. `PixelWidth` 和 `PixelHeight` 不能为 0。

16 MB 并不是 BGRT 规范规定的固定值，而是本程序设置的保护上限。OVMF 启动 LOGO 通常远小于该值，这个限制不会影响正常图片，却可以防止异常 Header 给出非常大的 Size，导致后续转换申请不合理的内存空间。

程序打印的 BMP 信息包括：

```text
File Size
Pixel Offset
Width
Height
Bits Per Pixel
Compression
```

这些字段能够说明 `ImageAddress` 确实指向一张结构完整的 BMP，也为后续 BLT 转换结果提供对照。

### 2.6 为什么需要将 BMP 转换成 BLT

BMP 是一种文件格式，它包含文件头、位图信息头、可能存在的调色板、按行排列的像素数据和行对齐填充。GOP 的 `Blt()` 接口并不直接接收完整 BMP 文件，它要求传入由 `EFI_GRAPHICS_OUTPUT_BLT_PIXEL` 组成的像素 Buffer。

`EFI_GRAPHICS_OUTPUT_BLT_PIXEL` 的每个像素由 Blue、Green、Red 和 Reserved 分量组成。BMP 的像素排列方式、色深、行方向和行对齐方式不一定与 GOP BLT Buffer 相同，所以不能把 `ImageAddress` 直接传给 `Gop->Blt()`。

程序调用 EDK2 的 `BmpSupportLib`：

```c
TranslateBmpToGopBlt (
  Bmp,
  Bmp->Size,
  &Blt,
  &BltSize,
  &PixelHeight,
  &PixelWidth
  );
```

该函数负责验证它支持的 BMP 格式、处理像素数据和行方向，并分配 BLT Buffer。转换成功后得到：

| 输出参数 | 含义 |
| --- | --- |
| `Blt` | 转换后的 GOP 像素 Buffer 地址 |
| `BltSize` | BLT Buffer 的字节数 |
| `PixelHeight` | 转换后的图像高度 |
| `PixelWidth` | 转换后的图像宽度 |

这里直接使用 EDK2 已有库，而不是手工编写 BMP 解码循环。这样做的依据并不是为了减少作业内容，而是因为作业重点在 BGRT 解析和 GOP 显示。`BmpSupportLib` 本身就是 EDK2 为 BMP 与 GOP BLT 相互转换提供的标准库，使用它能够保持代码简单，也能复用已有的边界检查。

### 2.7 GOP 定位和 LOGO 显示

完成 BLT 转换后，程序通过 Boot Services 定位 `EFI_GRAPHICS_OUTPUT_PROTOCOL`：

```c
gBS->LocateProtocol (
       &gEfiGraphicsOutputProtocolGuid,
       NULL,
       (VOID **)&Gop
       );
```

GOP 提供当前显示模式信息和图形输出操作。程序从 `Gop->Mode->Info` 取得：

```text
HorizontalResolution
VerticalResolution
```

在显示之前，需要确认图片和 BGRT 给出的目标坐标没有超出屏幕。判断关系为：

```text
PixelWidth  <= HorizontalResolution
PixelHeight <= VerticalResolution
ImageOffsetX + PixelWidth  <= HorizontalResolution
ImageOffsetY + PixelHeight <= VerticalResolution
```

源码中采用减法形式比较坐标，可以避免直接执行坐标加图片尺寸时可能发生的整数溢出。并且 C 语言的 `||` 会从左到右短路求值，只有确认图像宽高不大于屏幕宽高后，才会计算 `Resolution - PixelSize`。

边界检查通过后，程序执行：

```c
Gop->Blt (
       Gop,
       Blt,
       EfiBltBufferToVideo,
       0,
       0,
       Bgrt->ImageOffsetX,
       Bgrt->ImageOffsetY,
       PixelWidth,
       PixelHeight,
       0
       );
```

其中：

| 参数 | 取值及含义 |
| --- | --- |
| `Blt` | 源 BLT Buffer |
| `EfiBltBufferToVideo` | 从内存 Buffer 复制到显存 |
| `SourceX/SourceY` | 从源图像 `(0, 0)` 开始 |
| `DestinationX/Y` | 使用 BGRT 的 `ImageOffsetX/Y` |
| `Width/Height` | 使用转换后返回的图像宽高 |
| `Delta` | 设为 0，表示使用默认紧密排列方式 |

显示位置直接使用 BGRT 中记录的偏移，而不是自行居中。这样能够体现 BGRT 对启动图像位置的描述，也使最终显示行为和表中信息一致。如果 BGRT 坐标不适用于当前 GOP 模式，程序会明确报错，而不会悄悄换成另一个位置。

### 2.8 模块文件结构

为了保持作业代码简单，模块只包含一个 C 文件和一个 INF 文件：

```text
OvmfPkg/BIOSHomeWork1/
├── BIOSHomeWork1.c
└── BIOSHomeWork1.inf
```

没有单独创建 `.h` 文件，是因为当前模块没有多个 C 文件之间需要共享的结构、宏或函数声明。BGRT、BMP 和 GOP 的标准定义已经分别由 EDK2 头文件提供。为了形式上增加一个头文件而重复声明内容，反而会让这个小程序变得分散。

模块在 `OvmfPkg/OvmfPkgX64.dsc` 的 `[Components]` 中声明：

```ini
OvmfPkg/BIOSHomeWork1/BIOSHomeWork1.inf
```

没有将 `BIOSHomeWork1.efi` 加入 FDF 固件卷。因为它是手动运行的 UEFI Shell Application，只需要编译出 EFI 文件并复制到 FAT 共享目录即可，不需要作为常驻固件模块随 OVMF 自动加载。

### 2.9 INF 依赖说明

`BIOSHomeWork1.inf` 中使用了以下主要 Library Class：

| Library Class | 用途 |
| --- | --- |
| `BaseLib` | 使用 `ReadUnaligned64()` 读取 XSDT Entry |
| `BmpSupportLib` | 将 BMP 转换成 GOP BLT Buffer |
| `MemoryAllocationLib` | 使用 `FreePool()` 释放 BLT Buffer |
| `UefiApplicationEntryPoint` | 提供 UEFI Application 入口支持 |
| `UefiBootServicesTableLib` | 使用全局 `gBS` 调用 Boot Services |
| `UefiLib` | 使用 `Print()` 和 `EfiGetSystemConfigurationTable()` |

模块消费以下 GUID 和 Protocol：

```ini
[Guids]
  gEfiAcpi20TableGuid

[Protocols]
  gEfiGraphicsOutputProtocolGuid
```

`gEfiAcpi20TableGuid` 用于定位 RSDP，`gEfiGraphicsOutputProtocolGuid` 用于定位 GOP。`OvmfPkgX64.dsc` 已经为 `BmpSupportLib` 配置 `BaseBmpSupportLib` 实例，因此 INF 只需要声明 Library Class，不需要在模块内再次实现 BMP 转换。

### 2.10 函数功能说明

#### 2.10.1 `UefiMain()`

`UefiMain()` 是应用入口，主要负责控制总体流程，不在入口函数里堆放具体解析细节。

它首先调用 `LocateBgrt()` 获取 BGRT 指针。如果 RSDP、XSDT 或 BGRT 不存在，程序打印错误状态并返回。找到 BGRT 后，再调用 `DisplayBgrtLogo()` 完成 BGRT 字段打印、BMP 解析、BLT 转换和 GOP 显示。

这种入口设计让程序主流程一眼就可以看清：

```text
查找 BGRT
    │
    ├── 失败：打印错误并返回
    │
    └── 成功：转换并显示 LOGO
                  │
                  ├── 失败：打印错误并返回
                  │
                  └── 成功：返回 EFI_SUCCESS
```

`ImageHandle` 和 `SystemTable` 当前不需要直接使用，因此采用 EDK2 常见的 `(VOID)Parameter;` 写法消除未使用参数警告。

#### 2.10.2 `LocateBgrt()`

`LocateBgrt()` 的职责只包括 ACPI 表发现，不负责处理 BMP 和显示。具体步骤为：

1. 检查输出参数 `Bgrt`。
2. 调用 `EfiGetSystemConfigurationTable()` 获取 RSDP。
3. 检查 RSDP Signature、Revision 和 XSDT 地址。
4. 将 `XsdtAddress` 转换成 XSDT Header 指针。
5. 检查 XSDT Signature 和 Length。
6. 计算 XSDT Entry 数量。
7. 使用 `ReadUnaligned64()` 逐项读取 ACPI Table 地址。
8. 比较每张表的 Signature。
9. 找到 BGRT 后检查长度，并通过输出参数返回地址。

返回值区分了几类常见情况：

| 返回值 | 含义 |
| --- | --- |
| `EFI_SUCCESS` | 成功找到 BGRT |
| `EFI_INVALID_PARAMETER` | 调用者没有提供有效输出参数 |
| `EFI_NOT_FOUND` | 没有 ACPI 2.0 RSDP 或没有 BGRT |
| `EFI_COMPROMISED_DATA` | RSDP、XSDT 或 BGRT 的关键字段不合理 |

#### 2.10.3 `DisplayBgrtLogo()`

`DisplayBgrtLogo()` 负责从 BGRT 到屏幕输出的完整图像处理过程：

1. 检查 BGRT Image Type 和 Image Address。
2. 将 Image Address 转换成 BMP Header 指针。
3. 检查 BMP Signature、Size、Offset 和宽高。
4. 打印 BGRT 和 BMP 信息。
5. 调用 `TranslateBmpToGopBlt()` 完成格式转换。
6. 定位 `EFI_GRAPHICS_OUTPUT_PROTOCOL`。
7. 获取当前 GOP 屏幕分辨率。
8. 检查图片目标区域是否超出屏幕。
9. 打印 BLT Buffer 和 GOP 信息。
10. 调用 `Gop->Blt()` 显示 LOGO。
11. 调用 `FreePool()` 释放 BLT Buffer。

BLT Buffer 是由 `TranslateBmpToGopBlt()` 动态分配的，所以必须由调用者释放。当前代码在 GOP 定位失败、屏幕边界检查失败以及 GOP 显示完成后都会释放 Buffer，避免 UEFI Boot Services 内存泄漏。

### 2.11 函数调用关系

程序的完整调用关系如下：

```text
UefiMain()
    │
    ├── Print()
    │     └── 打印程序名称
    │
    ├── LocateBgrt()
    │     │
    │     ├── EfiGetSystemConfigurationTable()
    │     │     └── 根据 gEfiAcpi20TableGuid 获取 RSDP
    │     │
    │     ├── 读取 Rsdp->XsdtAddress
    │     │     └── 定位 XSDT
    │     │
    │     ├── ReadUnaligned64()
    │     │     └── 逐项读取 XSDT Entry
    │     │
    │     └── 比较 ACPI Table Signature
    │           └── 返回 BGRT 地址
    │
    └── DisplayBgrtLogo()
          │
          ├── 解析 BGRT.ImageAddress
          │     └── 获取 BMP_IMAGE_HEADER
          │
          ├── Print()
          │     └── 打印 BGRT 和 BMP 信息
          │
          ├── TranslateBmpToGopBlt()
          │     └── BMP 转换为 BLT Buffer
          │
          ├── gBS->LocateProtocol()
          │     └── 获取 EFI_GRAPHICS_OUTPUT_PROTOCOL
          │
          ├── Print()
          │     └── 打印 BLT 和 GOP 信息
          │
          ├── Gop->Blt()
          │     └── 将 BLT Buffer 复制到 Video
          │
          └── FreePool()
                └── 释放 BLT Buffer
```

---

## 3. 测试

### 3.1 编译环境准备

1) 打开 PowerShell，进入 EDK2 工作目录：

```powershell
Set-Location D:\shen_work\Uefi_Project\edk2
```

2) 如果当前终端还没有初始化 EDK2 编译环境，在同一个 `cmd` 进程中执行环境初始化和编译：

```powershell
cmd /c "edksetup.bat && build -p OvmfPkg\OvmfPkgX64.dsc -m OvmfPkg\BIOSHomeWork1\BIOSHomeWork1.inf -a X64 -b DEBUG -t VS2022"
```

如果当前终端已经可以直接使用 `build`，则执行：

```powershell
build -p OvmfPkg\OvmfPkgX64.dsc `
      -m OvmfPkg\BIOSHomeWork1\BIOSHomeWork1.inf `
      -a X64 `
      -b DEBUG `
      -t VS2022
```

3) 编译完成后，确认生成文件存在：

```powershell
Get-Item .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork1.efi
```

预期结果是 `build` 最终显示成功，并且可以看到 `BIOSHomeWork1.efi` 的文件信息。

[BIOSHomeWork1 模块编译成功的图片]

[BIOSHomeWork1.efi 生成路径和文件信息的图片]

### 3.2 将 EFI 程序放入 QEMU 共享目录

1) 创建或确认 FAT 共享目录：

```powershell
New-Item -ItemType Directory -Path .\uefi_share -Force
```

2) 将程序复制到共享目录：

```powershell
Copy-Item `
  .\Build\OvmfX64\DEBUG_VS2022\X64\BIOSHomeWork1.efi `
  .\uefi_share\BIOSHomeWork1.efi `
  -Force
```

3) 确认共享目录中的文件：

```powershell
Get-ChildItem .\uefi_share\BIOSHomeWork1.efi
```

[BIOSHomeWork1.efi 已复制到 uefi_share 目录的图片]

### 3.3 启动 QEMU 并进入 UEFI Shell

1) 使用编译得到的 OVMF 固件启动 QEMU，并把 `uefi_share` 暴露为 FAT 磁盘：

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\run_qemu_uefi_linux.ps1 `
  -EnterSetup `
  -FatDir .\uefi_share
```

2) 在 OVMF 启动画面按 `F2` 或 `Esc` 进入固件菜单，然后进入：

```text
Boot Manager
  -> UEFI Internal Shell
```

3) 在 UEFI Shell 中重新映射文件系统：

```text
Shell> map -r
Shell> map
```

4) 依次检查 `fs0:`、`fs1:` 等映射，找到 `BIOSHomeWork1.efi`：

```text
Shell> fs0:
FS0:\> ls
```

如果 `fs0:` 中没有程序，则继续检查：

```text
Shell> fs1:
FS1:\> ls
```

[OVMF Boot Manager 中选择 UEFI Internal Shell 的图片]

[UEFI Shell 下 map 命令显示 FAT 文件系统映射的图片]

[UEFI Shell 中找到 BIOSHomeWork1.efi 的图片]

### 3.4 验证 XSDT 和 BGRT 解析

1) 在 EFI 程序所在文件系统中执行：

```text
FS0:\> BIOSHomeWork1.efi
```

2) 首先检查程序是否打印 XSDT 地址和 Entry 数量，例如：

```text
BIOSHomeWork1: Parse and display BGRT logo

XSDT Address: 0x...
XSDT Entries: ...
```

XSDT Address 不应为 0，XSDT Entries 应该是大于 0 的合理数值。这说明程序已经通过 Configuration Table 找到 RSDP，并通过 `XsdtAddress` 找到 XSDT。

3) 检查 BGRT Information 部分：

```text
BGRT Information
  BGRT Address:  0x...
  Table Length:  ... bytes
  Version:       1
  Status:        0x... (..., rotation ... degrees)
  Image Type:    BMP (0)
  Image Address: 0x...
  Image Offset:  (..., ...)
```

预期 BGRT Address 和 Image Address 都不为 0，Image Type 为 BMP。Status 的 displayed 信息取决于 OVMF 是否把启动 LOGO 标记为已显示。

[XSDT Address 和 XSDT Entries 打印结果的图片]

[BGRT Address、Version、Status 和 Image Type 解析结果的图片]

[BGRT ImageAddress 和 ImageOffset 解析结果的图片]

### 3.5 验证 BMP 图像解析

检查 `BMP Information` 输出：

```text
BMP Information
  File Size:     ... bytes
  Pixel Offset:  ... bytes
  Width:         ... pixels
  Height:        ... pixels
  Bits Per Pixel:...
  Compression:   ...
```

验证要点如下：

1. File Size 大于 BMP Header 长度且小于 16 MB。
2. Pixel Offset 小于 File Size。
3. Width 和 Height 都大于 0。
4. Bits Per Pixel 是 `BmpSupportLib` 支持的 BMP 色深。
5. Compression 应当是转换库支持的类型，OVMF BGRT LOGO 通常为未压缩 BMP。

这一组输出说明程序不只是取得了 BGRT 地址，而且已经把 `ImageAddress` 指向的内存成功解释为 BMP 文件结构。

[BMP File Size、Pixel Offset 和像素尺寸解析结果的图片]

[BMP Bits Per Pixel 和 Compression 解析结果的图片]

### 3.6 验证 BMP 到 BLT 的转换

检查 `BLT Information` 输出：

```text
BLT Information
  BLT Address:   0x...
  BLT Size:      ... bytes
  Width:         ... pixels
  Height:        ... pixels
  GOP Screen:    ... x ...
  Destination:   (..., ...)
```

验证要点如下：

1. BLT Address 不为 0，说明转换函数成功分配了 BLT Buffer。
2. BLT Size 大于 0。
3. BLT Width 和 Height 应与 BMP 的 Width 和 Height 一致。
4. GOP Screen 应显示当前 QEMU 图形输出分辨率。
5. Destination 应与 BGRT 的 Image Offset 一致。
6. `DestinationX + Width` 和 `DestinationY + Height` 不应超过 GOP Screen。

[BMP 转换后 BLT Address、BLT Size 和宽高信息的图片]

[GOP Screen 和 BLT Destination 信息的图片]

### 3.7 验证 LOGO 显示效果

当所有检查和转换都成功后，程序调用 `Gop->Blt()`，把 BLT Buffer 显示在 BGRT 指定的位置。

实际观察时应确认：

1. 屏幕上出现 OVMF 启动 LOGO。
2. LOGO 内容完整，没有明显错色或上下颠倒。
3. LOGO 的显示位置与输出的 Destination 坐标一致。
4. 程序执行后没有出现 `TranslateBmpToGopBlt failed`。
5. 程序执行后没有出现 `BGRT image is outside the current GOP screen`。
6. 程序结束后正常返回 UEFI Shell，没有发生卡死或异常复位。

[UEFI Shell 下执行 BIOSHomeWork1.efi 并成功显示 LOGO 的完整结果的图片]

[LOGO 图像内容和显示位置的图片]

### 3.8 测试结果总结

通过上述测试，可以从三个层面验证程序功能：

1. ACPI 层：能够通过 RSDP 和 XSDT 找到 BGRT。
2. 图像数据层：能够从 `ImageAddress` 识别 BMP，并转换为 BLT Buffer。
3. 显示层：能够定位 GOP，并通过 `EfiBltBufferToVideo` 把 LOGO 显示在屏幕上。

只有这三部分全部成功，才说明本作业完成了“解析 BGRT、取得 LOGO、BMP 转 BLT、打印图片信息并显示图片”的完整要求。

---

## 4. 遇到问题

### 4.1 `UNREFERENCED_PARAMETER` 导致编译失败

第一次编译时出现以下错误：

```text
error C2220
warning C4013: UNREFERENCED_PARAMETER 未定义；假设外部返回 int
```

出现问题的代码为：

```c
UNREFERENCED_PARAMETER (ImageHandle);
UNREFERENCED_PARAMETER (SystemTable);
```

原因是当前 EDK2 工程中没有提供 `UNREFERENCED_PARAMETER` 宏。MSVC 因为找不到宏定义，把它当作一个没有声明的函数调用，于是产生 C4013 警告。EDK2 编译选项会把警告当作错误处理，所以随后出现 C2220，导致编译终止。

最终改成 EDK2 工程中更常见、也更直接的写法：

```c
(VOID)ImageHandle;
(VOID)SystemTable;
```

这两行只是明确表示入口参数当前未使用，不会生成实际功能逻辑，也不会改变程序行为。修改后既能消除未使用参数警告，也不依赖额外宏定义。

### 4.2 XSDT Entry 不能简单地按普通 `UINT64 *` 读取

XSDT Header 后面是连续的 64 位地址，但 ACPI Header 长度为 36 字节，因此第一个 Entry 地址不天然满足 8 字节对齐。如果直接使用：

```c
TableAddress = Entry64[Index];
```

代码会隐含假设 Entry 已按 8 字节对齐。x86 通常允许非对齐访问，但这种写法没有准确表达 ACPI Packed Table 的特点，也不利于代码在其他架构上使用。

程序改用 `ReadUnaligned64()`。这样既按照 64 位 Entry 读取，又不要求地址天然对齐，逻辑更符合 ACPI 表的实际内存布局。

### 4.3 BMP 数据不能直接交给 GOP 显示

开始分析这个作业时，容易把 BGRT 的 `ImageAddress` 理解成可以直接显示的像素 Buffer。实际上它指向的是完整 BMP 数据，里面包含文件头、图像信息头和按 BMP 规则排列的像素，而 GOP 的 `Blt()` 需要 `EFI_GRAPHICS_OUTPUT_BLT_PIXEL` 数组。

如果直接把 BMP 地址作为 `Gop->Blt()` 的源 Buffer，GOP 会把 BMP Header 的字节也当作像素，导致颜色错误、图像错位，甚至产生越界访问。

因此程序在中间增加了 `TranslateBmpToGopBlt()`。这个转换不是多余步骤，而是 BMP 文件格式和 GOP 像素格式之间必需的适配过程。

### 4.4 BLT Buffer 的释放问题

当 `TranslateBmpToGopBlt()` 的输入 `Blt` 为 `NULL` 时，转换库会为结果动态分配内存。应用使用完这块内存后必须调用 `FreePool()`。

本程序需要考虑的不只是显示成功后的释放，还包括转换成功后 GOP 定位失败、屏幕边界检查失败等路径。当前实现会在这些路径返回前释放 BLT Buffer，避免因为错误返回造成 Boot Services Pool 内存泄漏。

### 4.5 BGRT 坐标可能与当前 GOP 模式不匹配

BGRT 中的偏移描述的是固件记录 LOGO 时的显示位置。如果进入 UEFI Shell 后 GOP 模式发生改变，原来的图片位置不一定仍然适用于当前分辨率。

程序没有直接执行 BLT，而是先比较图像宽高、偏移和当前 GOP 分辨率。如果目标区域超出屏幕，会打印：

```text
BGRT image is outside the current GOP screen.
```

然后释放 Buffer 并返回 `EFI_UNSUPPORTED`。这样比让 GOP 接收越界区域更容易定位问题，也不会把图片自动移动到与 BGRT 描述不一致的位置。

### 4.6 UEFI Shell 下 FAT 映射编号不固定

QEMU 中的 FAT 共享目录不一定每次都是 `fs0:`。如果还连接了 Ubuntu 磁盘、ESP、ISO 或其他存储设备，FAT 共享目录可能被映射成 `fs1:` 或更后的编号。

因此测试时应先执行：

```text
map -r
map
```

再通过 `ls` 确认哪个文件系统包含 `BIOSHomeWork1.efi`，不能把 `fs0:` 当作固定结果。

### 4.7 BGRT 不存在时的判断

如果 OVMF 没有安装 `BootGraphicsResourceTableDxe`、启动过程中没有产生可用 Boot Logo，或者应用运行时 BGRT 尚未进入 ACPI Table 集合，程序会返回：

```text
BGRT was not found or is invalid: Not Found
```

这时应先检查当前使用的 FD 是否确实来自包含 `BootGraphicsResourceTableDxe` 的 `OvmfPkgX64.dsc/fdf` 编译结果，并确认是在完成 OVMF 启动后进入的 UEFI Internal Shell 中运行程序。该错误表示 ACPI 表发现阶段没有找到 BGRT，不等同于 BMP 转换失败。

---

## 5. 导师评价指导
