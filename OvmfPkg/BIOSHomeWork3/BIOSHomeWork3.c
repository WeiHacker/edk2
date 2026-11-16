/** @file
  Display PCI/PCIe information in lspci-like formats.

  Copyright (c) 2026, Student. All rights reserved.<BR>
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <IndustryStandard/Acpi10.h>
#include <IndustryStandard/Pci22.h>
#include <IndustryStandard/PciExpress21.h>
#include <Protocol/PciIo.h>

#include <Library/BaseLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/ShellCEntryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

#define PCI_CONFIG_SIZE                0x100
#define PCI_CAPABILITY_MAX_COUNT       48
#define PCI_TREE_MAX_DEPTH             32
#define PCI_COMMAND_INTERRUPT_DISABLE  BIT10
#define PCI_STATUS_INTERRUPT           BIT3
#define PCI_FLAG(Value, Bit)  (((Value) & (Bit)) != 0 ? L"+" : L"-")

typedef union {
  PCI_TYPE_GENERIC  Header;
  UINT8             Bytes[PCI_CONFIG_SIZE];
} BIOS_HOMEWORK3_PCI_CONFIG;

typedef struct {
  EFI_PCI_IO_PROTOCOL        *PciIo;
  UINTN                      Segment;
  UINTN                      Bus;
  UINTN                      Device;
  UINTN                      Function;
  BIOS_HOMEWORK3_PCI_CONFIG  Config;
  BOOLEAN                    IsPcie;
} BIOS_HOMEWORK3_PCI_DEVICE;

typedef struct {
  UINT16        VendorId;
  UINT16        DeviceId;
  CONST CHAR16  *Name;
  CONST CHAR16  *Subsystem;
} BIOS_HOMEWORK3_PCI_NAME;

typedef struct {
  UINT8         BaseClass;
  UINT8         SubClass;
  CONST CHAR16  *Name;
} BIOS_HOMEWORK3_CLASS_NAME;

STATIC CONST BIOS_HOMEWORK3_PCI_NAME  mPciNames[] = {
  {
    0x8086,
    0x29C0,
    L"Intel Corporation 82G33/G31/P35/P31 Express DRAM Controller",
    L"Red Hat, Inc. QEMU Virtual Machine"
  },
  { 0x1234, 0x1111, L"Device 1234:1111", L"Red Hat, Inc. QEMU Virtual Machine" },
  {
    0x1B36,
    0x000D,
    L"Red Hat, Inc. QEMU XHCI Host Controller",
    L"Red Hat, Inc. QEMU XHCI Host Controller"
  },
  {
    0x1AF4,
    0x1001,
    L"Red Hat, Inc. Virtio block device",
    L"Red Hat, Inc. Virtio block device"
  },
  {
    0x1AF4,
    0x1000,
    L"Red Hat, Inc. Virtio network device",
    L"Red Hat, Inc. Virtio network device"
  },
  {
    0x8086,
    0x2918,
    L"Intel Corporation 82801IB (ICH9) LPC Interface Controller",
    L"Red Hat, Inc. QEMU Virtual Machine"
  },
  {
    0x8086,
    0x2922,
    L"Intel Corporation 82801IR/IO/IH (ICH9R/DO/DH) 6 port SATA Controller [AHCI mode]",
    L"Red Hat, Inc. QEMU Virtual Machine"
  },
  {
    0x8086,
    0x2930,
    L"Intel Corporation 82801I (ICH9 Family) SMBus Controller",
    L"Red Hat, Inc. QEMU Virtual Machine"
  }
};

STATIC CONST BIOS_HOMEWORK3_CLASS_NAME  mClassNames[] = {
  { 0x01, 0x00, L"SCSI storage controller" },
  { 0x01, 0x06, L"SATA controller"         },
  { 0x02, 0x00, L"Ethernet controller"     },
  { 0x03, 0x00, L"VGA compatible controller" },
  { 0x06, 0x00, L"Host bridge"             },
  { 0x06, 0x01, L"ISA bridge"              },
  { 0x06, 0x04, L"PCI bridge"              },
  { 0x0C, 0x03, L"USB controller"          },
  { 0x0C, 0x05, L"SMBus"                   }
};

STATIC CONST CHAR16  *mDevselNames[] = {
  L"fast",
  L"medium",
  L"slow",
  L"unknown"
};

/** Return the matching Q35 device name entry. **/
STATIC
CONST BIOS_HOMEWORK3_PCI_NAME *
FindPciName (
  IN CONST BIOS_HOMEWORK3_PCI_DEVICE  *Device
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mPciNames); Index++) {
    if ((mPciNames[Index].VendorId == Device->Config.Header.Device.Hdr.VendorId) &&
        (mPciNames[Index].DeviceId == Device->Config.Header.Device.Hdr.DeviceId))
    {
      return &mPciNames[Index];
    }
  }

  return NULL;
}

/** Return a readable PCI class name. **/
STATIC
CONST CHAR16 *
FindClassName (
  IN UINT8  BaseClass,
  IN UINT8  SubClass
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mClassNames); Index++) {
    if ((mClassNames[Index].BaseClass == BaseClass) &&
        (mClassNames[Index].SubClass == SubClass))
    {
      return mClassNames[Index].Name;
    }
  }

  return L"PCI device";
}

/** Print a known name or a numeric device identifier. **/
STATIC
VOID
PrintPciName (
  IN CONST BIOS_HOMEWORK3_PCI_DEVICE  *Device
  )
{
  CONST BIOS_HOMEWORK3_PCI_NAME  *Name;

  Name = FindPciName (Device);
  if (Name != NULL) {
    Print (L"%s", Name->Name);
  } else {
    Print (
      L"Device %04x:%04x",
      Device->Config.Header.Device.Hdr.VendorId,
      Device->Config.Header.Device.Hdr.DeviceId
      );
  }
}

/** Check the standard Capability List for the PCI Express Capability. **/
STATIC
BOOLEAN
IsPciExpress (
  IN CONST BIOS_HOMEWORK3_PCI_CONFIG  *Config
  )
{
  UINT8  Capability;
  UINT8  Next;
  UINTN  Count;

  if ((Config->Header.Device.Hdr.Status & EFI_PCI_STATUS_CAPABILITY) == 0) {
    return FALSE;
  }

  Capability = Config->Bytes[PCI_CAPABILITY_POINTER_OFFSET] & 0xFC;
  for (Count = 0; Count < PCI_CAPABILITY_MAX_COUNT; Count++) {
    if (Capability < 0x40) {
      break;
    }

    // 如果 Capability ID 为 PCI_EXPRESS_CAPABILITY_ID，则返回 TRUE
    if (Config->Bytes[Capability] == PCI_EXPRESS_CAPABILITY_ID) {
      return TRUE;
    }

    // 获取下一个 Capability 的偏移量，并检查是否循环引用
    Next = Config->Bytes[Capability + 1] & 0xFC;
    // 如果下一个 Capability 的偏移量与当前 Capability 相同，则说明存在循环引用，退出循环
    if (Next == Capability) {
      break;
    }

    Capability = Next;
  }

  return FALSE;
}

/** Print one bus and recursively follow PCI-to-PCI bridges. **/
STATIC
VOID
PrintPciBus (
  IN BIOS_HOMEWORK3_PCI_DEVICE  *Devices,
  IN UINTN                      DeviceCount,
  IN UINTN                      Segment,
  IN UINTN                      Bus,
  IN UINTN                      Depth
  )
{
  UINTN  Index;
  UINTN  Space;
  UINTN  Count;
  UINTN  Position;
  UINT8  SecondaryBus;

  if (Depth > PCI_TREE_MAX_DEPTH) {
    return;
  }

  Count = 0;
  for (Index = 0; Index < DeviceCount; Index++) {
    if ((Devices[Index].Segment == Segment) && (Devices[Index].Bus == Bus)) {
      Count++;
    }
  }

  Position = 0;
  for (Index = 0; Index < DeviceCount; Index++) {
    if ((Devices[Index].Segment != Segment) || (Devices[Index].Bus != Bus)) {
      continue;
    }

    for (Space = 0; Space < Depth; Space++) {
      Print (L"  ");
    }

    Print (Position == 0 ? L"-[%04x:%02x]-" : L"           ", Segment, Bus);
    Position++;
    Print (Position == Count ? L"\\-" : L"+-");
    Print (L"%02x.%x  ", Devices[Index].Device, Devices[Index].Function);
    PrintPciName (&Devices[Index]);
    Print (L"\n");

    if ((Devices[Index].Config.Header.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) !=
        HEADER_TYPE_PCI_TO_PCI_BRIDGE)
    {
      continue;
    }

    SecondaryBus = Devices[Index].Config.Header.Bridge.Bridge.SecondaryBus;
    if (SecondaryBus > Bus) {
      PrintPciBus (Devices, DeviceCount, Segment, SecondaryBus, Depth + 1);
    }
  }
}

/** Print every root PCI bus. **/
STATIC
VOID
PrintPciTree (
  IN BIOS_HOMEWORK3_PCI_DEVICE  *Devices,
  IN UINTN                      DeviceCount
  )
{
  UINTN    Index;
  UINTN    Other;
  BOOLEAN  Seen;
  BOOLEAN  Secondary;

  for (Index = 0; Index < DeviceCount; Index++) {
    Seen = FALSE;
    // 检查是否已经打印过该设备所在的总线，如果已经打印过，则跳过
    for (Other = 0; Other < Index; Other++) {
      if ((Devices[Other].Segment == Devices[Index].Segment) &&
          (Devices[Other].Bus == Devices[Index].Bus))
      {
        Seen = TRUE;
        break;
      }
    }

    Secondary = FALSE;
    for (Other = 0; !Seen && (Other < DeviceCount); Other++) {
      // 判断是否存在 PCI-to-PCI 桥，其 SecondaryBus 与当前设备的 Bus 相同，如果存在，则说明当前设备是该桥的下级设备，设置 Secondary 为 TRUE
      if ((Devices[Other].Segment == Devices[Index].Segment) &&
          ((Devices[Other].Config.Header.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) ==
           HEADER_TYPE_PCI_TO_PCI_BRIDGE) &&
          (Devices[Other].Config.Header.Bridge.Bridge.SecondaryBus == Devices[Index].Bus))
      {
        Secondary = TRUE;
        break;
      }
    }

    // 如果当前设备所在的总线没有被打印过，并且不是任何 PCI-to-PCI 桥的下级设备，则打印该总线及其下的所有设备
    if (!Seen && !Secondary) {
      PrintPciBus (
        Devices,
        DeviceCount,
        Devices[Index].Segment,
        Devices[Index].Bus,
        0
        );
    }
  }
}

/** Print BAR addresses and lengths without modifying BAR registers. **/
STATIC
VOID
PrintPciBars (
  IN BIOS_HOMEWORK3_PCI_DEVICE  *Device
  )
{
  EFI_STATUS                         Status;
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR  *Descriptor;
  VOID                               *Resources;
  UINT32                             RawBar;
  UINTN                              Bar;
  UINTN                              BarCount;
  BOOLEAN                            Is64Bit;

  BarCount =
    ((Device->Config.Header.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) ==
     HEADER_TYPE_PCI_TO_PCI_BRIDGE) ? 2 : 6;

  for (Bar = 0; Bar < BarCount; Bar++) {
    Resources = NULL;
    Status = Device->PciIo->GetBarAttributes (
                              Device->PciIo,
                              (UINT8)Bar,
                              NULL,
                              &Resources
                              );
    if (EFI_ERROR (Status) || (Resources == NULL)) {
      continue;
    }

    Descriptor = (EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *)Resources;
    RawBar     = Device->Config.Header.Device.Device.Bar[Bar];
    Is64Bit    = (BOOLEAN)((RawBar & 0x6) == 0x4);

    if ((Descriptor->Desc == ACPI_QWORD_ADDRESS_SPACE_DESCRIPTOR) &&
        (Descriptor->ResType == ACPI_ADDRESS_SPACE_TYPE_IO))
    {
      Print (
        L"\tRegion %u: I/O ports at %lx [size=%lu]\n",
        Bar,
        Descriptor->AddrRangeMin,
        Descriptor->AddrLen
        );
    } else if ((Descriptor->Desc == ACPI_QWORD_ADDRESS_SPACE_DESCRIPTOR) &&
               (Descriptor->ResType == ACPI_ADDRESS_SPACE_TYPE_MEM))
    {
      Print (
        L"\tRegion %u: Memory at %lx (%s, %s) [size=%lu]\n",
        Bar,
        Descriptor->AddrRangeMin,
        Is64Bit ? L"64-bit" : L"32-bit",
        (RawBar & BIT3) != 0 ? L"prefetchable" : L"non-prefetchable",
        Descriptor->AddrLen
        );
    }

    FreePool (Resources);
    if (Is64Bit) {
      Bar++;
    }
  }
}

/** Print lspci-like verbose fields and the raw configuration space. **/
STATIC
VOID
DumpPciDevice (
  IN BIOS_HOMEWORK3_PCI_DEVICE  *Device
  )
{
  EFI_STATUS                     Status;
  CONST BIOS_HOMEWORK3_PCI_NAME  *Name;
  UINT8                          *Config;
  UINTN                          Offset;
  UINTN                          Byte;
  UINT16                         Command;
  UINT16                         PciStatus;
  UINT8                          BaseClass;
  UINT8                          SubClass;
  UINT8                          ProgIf;
  UINT8                          Pin;

  Config = AllocateZeroPool (PCI_CONFIG_SIZE);
  if (Config == NULL) {
    return;
  }

  Status = Device->PciIo->Pci.Read (
                                Device->PciIo,
                                EfiPciIoWidthUint8,
                                0,
                                PCI_CONFIG_SIZE,
                                Config
                                );
  if (EFI_ERROR (Status)) {
    Print (L"%02x:%02x.%x configuration read failed: %r\n", Device->Bus, Device->Device, Device->Function, Status);
    FreePool (Config);
    return;
  }

  BaseClass = Device->Config.Header.Device.Hdr.ClassCode[2];
  SubClass  = Device->Config.Header.Device.Hdr.ClassCode[1];
  ProgIf    = Device->Config.Header.Device.Hdr.ClassCode[0];
  Name      = FindPciName (Device);
  Print (
    L"\n%02x:%02x.%x %s: ",
    Device->Bus,
    Device->Device,
    Device->Function,
    FindClassName (BaseClass, SubClass)
    );
  PrintPciName (Device);
  Print (L" (rev %02x)", Device->Config.Header.Device.Hdr.RevisionID);
  if (ProgIf != 0) {
    Print (L" (prog-if %02x", ProgIf);
    if ((BaseClass == 0x0C) && (SubClass == 0x03) && (ProgIf == 0x30)) {
      Print (L" [XHCI]");
    } else if ((BaseClass == 0x01) && (SubClass == 0x06) && (ProgIf == 0x01)) {
      Print (L" [AHCI 1.0]");
    }

    Print (L")");
  }

  Print (L"\n");
  if ((Device->Config.Header.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) == HEADER_TYPE_DEVICE) {
    if (Name != NULL) {
      Print (L"\tSubsystem: %s\n", Name->Subsystem);
    } else {
      Print (
        L"\tSubsystem: %04x:%04x\n",
        Device->Config.Header.Device.Device.SubsystemVendorID,
        Device->Config.Header.Device.Device.SubsystemID
        );
    }
  }

  Command   = Device->Config.Header.Device.Hdr.Command;
  PciStatus = Device->Config.Header.Device.Hdr.Status;
  Print (
    L"\tControl: I/O%s Mem%s BusMaster%s SpecCycle%s MemWINV%s "
    L"VGASnoop%s ParErr%s Stepping%s SERR%s FastB2B%s DisINTx%s\n",
    PCI_FLAG (Command, BIT0), PCI_FLAG (Command, BIT1),
    PCI_FLAG (Command, BIT2), PCI_FLAG (Command, BIT3),
    PCI_FLAG (Command, BIT4), PCI_FLAG (Command, BIT5),
    PCI_FLAG (Command, BIT6), PCI_FLAG (Command, BIT7),
    PCI_FLAG (Command, BIT8), PCI_FLAG (Command, BIT9),
    PCI_FLAG (Command, PCI_COMMAND_INTERRUPT_DISABLE)
    );
  Print (
    L"\tStatus: Cap%s 66MHz%s UDF%s FastB2B%s ParErr%s DEVSEL=%s "
    L">TAbort%s <TAbort%s <MAbort%s >SERR%s <PERR%s INTx%s\n",
    PCI_FLAG (PciStatus, BIT4), PCI_FLAG (PciStatus, BIT5),
    PCI_FLAG (PciStatus, BIT6), PCI_FLAG (PciStatus, BIT7),
    PCI_FLAG (PciStatus, BIT8), mDevselNames[(PciStatus >> 9) & 0x3],
    PCI_FLAG (PciStatus, BIT11), PCI_FLAG (PciStatus, BIT12),
    PCI_FLAG (PciStatus, BIT13), PCI_FLAG (PciStatus, BIT14),
    PCI_FLAG (PciStatus, BIT15), PCI_FLAG (PciStatus, PCI_STATUS_INTERRUPT)
    );
  Print (
    L"\tLatency: %u, Cache Line Size: %u bytes\n",
    Device->Config.Header.Device.Hdr.LatencyTimer,
    (UINT32)Device->Config.Header.Device.Hdr.CacheLineSize * 4
    );

  Pin = Device->Config.Bytes[PCI_INT_PIN_OFFSET];
  if ((Pin >= 1) && (Pin <= 4)) {
    Print (
      L"\tInterrupt: pin %c routed to IRQ %u\n",
      (CHAR16)(L'A' + Pin - 1),
      Device->Config.Bytes[PCI_INT_LINE_OFFSET]
      );
  }

  PrintPciBars (Device);
  if (Device->IsPcie) {
    Print (L"\tCapabilities: PCI Express\n");
  }

  for (Offset = 0; Offset < PCI_CONFIG_SIZE; Offset += 16) {
    Print (L"%02x:", Offset);
    for (Byte = 0; Byte < 16; Byte++) {
      Print (L" %02x", Config[Offset + Byte]);
    }

    Print (L"\n");
  }

  FreePool (Config);
}

/** Shell application entry point. **/
INTN
EFIAPI
ShellAppMain (
  IN UINTN   Argc,
  IN CHAR16  **Argv
  )
{
  EFI_STATUS                 Status;
  EFI_HANDLE                 *Handles;
  UINTN                      HandleCount;
  UINTN                      Index;
  UINTN                      Other;
  UINTN                      DeviceCount;
  EFI_PCI_IO_PROTOCOL        *PciIo;
  BIOS_HOMEWORK3_PCI_DEVICE  *Devices;
  BIOS_HOMEWORK3_PCI_DEVICE  Temp;
  UINT64                     Location;
  UINT64                     OtherLocation;
  BOOLEAN                    ShowTree;

  if ((Argc != 2) ||
      ((StrCmp (Argv[1], L"-xxxxxvvvv") != 0) &&
       (StrCmp (Argv[1], L"-tv") != 0)))
  {
    Print (L"Usage:\n");
    Print (L"  BIOSHomeWork3.efi -xxxxxvvvv\n");
    Print (L"  BIOSHomeWork3.efi -tv\n");
    return 1;
  }

  // 参数检查是否为 -tv 或 -xxxxxvvvv
  ShowTree   = (BOOLEAN)(StrCmp (Argv[1], L"-tv") == 0);
  Handles    = NULL;
  HandleCount = 0;
  // 查找所有支持 gEfiPciIoProtocolGuid 的句柄
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiPciIoProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return (INTN)Status;
  }

  // 为所有设备分配内存
  Devices = AllocateZeroPool (HandleCount * sizeof (*Devices));
  if (Devices == NULL) {
    FreePool (Handles);
    return (INTN)EFI_OUT_OF_RESOURCES;
  }

  DeviceCount = 0;
  for (Index = 0; Index < HandleCount; Index++) {
    // 获取 EFI_PCI_IO_PROTOCOL 接口
    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEfiPciIoProtocolGuid,
                    (VOID **)&PciIo
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    // 获取设备的 PCI 的位置（Segment, Bus, Device, Function）
    Status = PciIo->GetLocation (
                      PciIo,
                      &Devices[DeviceCount].Segment,
                      &Devices[DeviceCount].Bus,
                      &Devices[DeviceCount].Device,
                      &Devices[DeviceCount].Function
                      );
    if (EFI_ERROR (Status)) {
      continue;
    }

    // 读取设备的 PCI 配置空间的前 256 字节
    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint8,
                          0,
                          PCI_CONFIG_SIZE,
                          Devices[DeviceCount].Config.Bytes
                          );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Devices[DeviceCount].PciIo  = PciIo;
    // 判断设备是否为 PCI Express 设备
    Devices[DeviceCount].IsPcie = IsPciExpress (&Devices[DeviceCount].Config);
    DeviceCount++;
  }

  FreePool (Handles);

  // 从小到大排序设备列表，按 Segment, Bus, Device, Function 排序
  for (Index = 0; Index < DeviceCount; Index++) {
    for (Other = Index + 1; Other < DeviceCount; Other++) {
      Location = ((UINT64)Devices[Index].Segment << 24) |
                 ((UINT64)Devices[Index].Bus << 16) |
                 ((UINT64)Devices[Index].Device << 8) |
                 Devices[Index].Function;
      OtherLocation = ((UINT64)Devices[Other].Segment << 24) |
                      ((UINT64)Devices[Other].Bus << 16) |
                      ((UINT64)Devices[Other].Device << 8) |
                      Devices[Other].Function;
      if (OtherLocation < Location) {
        Temp           = Devices[Index];
        Devices[Index] = Devices[Other];
        Devices[Other] = Temp;
      }
    }
  }

  // 如果 ShowTree 为 TRUE，则打印 PCI 树状结构，否则打印每个设备的详细信息
  if (ShowTree) {
    PrintPciTree (Devices, DeviceCount);
  } else {
    for (Index = 0; Index < DeviceCount; Index++) {
      DumpPciDevice (&Devices[Index]);
    }
  }

  FreePool (Devices);
  return 0;
}
