/** @file
  Locate the SMBIOS table and display Type 0 through Type 3.

  Copyright (c) 2026, Student. All rights reserved.<BR>
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Guid/SmBios.h>
#include <IndustryStandard/SmBios.h>

#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiLib.h>

STATIC CONST CHAR16  *mWakeUpType[] = {
  L"Reserved", L"Other", L"Unknown", L"APM Timer", L"Modem Ring",
  L"LAN Remote", L"Power Switch", L"AC Power Restored"
};

STATIC CONST CHAR16  *mBoardType[] = {
  L"Unknown", L"Unknown", L"Other", L"Server Blade", L"Connectivity Switch",
  L"System Management Module", L"Processor Module", L"I/O Module", L"Memory Module",
  L"Daughter board", L"Motherboard", L"Processor/Memory Module",
  L"Processor/I/O Module", L"Interconnect Board"
};

STATIC CONST CHAR16  *mBoardFeature[] = {
  L"Hosting board",
  L"Requires at least one daughter board or auxiliary card",
  L"Removable",
  L"Replaceable",
  L"Hot swappable"
};

STATIC CONST CHAR16  *mChassisType[] = {
  L"Unknown", L"Other", L"Unknown", L"Desktop", L"Low Profile Desktop",
  L"Pizza Box", L"Mini Tower", L"Tower", L"Portable", L"Laptop", L"Notebook",
  L"Hand Held", L"Docking Station", L"All in One", L"Sub Notebook", L"Space-saving",
  L"Lunch Box", L"Main Server Chassis", L"Expansion Chassis", L"SubChassis",
  L"Bus Expansion Chassis", L"Peripheral Chassis", L"RAID Chassis",
  L"Rack Mount Chassis", L"Sealed-case PC", L"Multi-system Chassis", L"CompactPCI",
  L"AdvancedTCA", L"Blade", L"Blade Enclosure", L"Tablet", L"Convertible",
  L"Detachable", L"IoT Gateway", L"Embedded PC", L"Mini PC", L"Stick PC"
};

STATIC CONST CHAR16  *mChassisState[] = {
  L"Unknown", L"Other", L"Unknown", L"Safe", L"Warning", L"Critical", L"Non-recoverable"
};

STATIC CONST CHAR16  *mSecurityState[] = {
  L"Unknown", L"Other", L"Unknown", L"None", L"External interface locked out",
  L"External interface enabled"
};

STATIC CONST CHAR16  *mBiosCharacteristics[] = {
  L"Reserved bit",
  L"Reserved bit",
  L"Unknown bit",
  L"BIOS Characteristics are not supported",
  L"ISA is supported",
  L"MCA is supported",
  L"EISA is supported",
  L"PCI is supported",
  L"PC card (PCMCIA) is supported",
  L"Plug and play is supported",
  L"APM is supported",
  L"BIOS is upgradeable (Flash)",
  L"BIOS shadowing is allowed",
  L"VL-VESA is supported",
  L"ESCD support is available",
  L"Boot from CD is supported",
  L"Selectable Boot is supported",
  L"BIOS ROM is socketed",
  L"Boot from PC card (PCMCIA) is supported",
  L"EDD specification is supported",
  L"Int 13h - Japanese floppy for NEC 9800 is supported",
  L"Int 13h - Japanese floppy for Toshiba is supported",
  L"Int 13h - 5.25 inch/360KB floppy services are supported",
  L"Int 13h - 5.25 inch/1.2MB floppy services are supported",
  L"Int 13h - 3.5 inch/720KB floppy services are supported",
  L"Int 13h - 3.5 inch/2.88MB floppy services are supported",
  L"Int 5h, print screen services are supported",
  L"Int 9h, 8042 keyboard services are supported",
  L"Int 14h, serial services are supported",
  L"Int 17h, printer services are supported",
  L"Int 10h, CGA/Mono Video services are supported",
  L"NEC PC-98"
};

STATIC CONST CHAR16  *mBiosExtension1[] = {
  L"ACPI is supported",
  L"USB Legacy is supported",
  L"AGP is supported",
  L"I2O boot is supported",
  L"LS-120 boot is supported",
  L"ATAPI ZIP drive boot is supported",
  L"1394 boot is supported",
  L"Smart battery is supported"
};

STATIC CONST CHAR16  *mBiosExtension2[] = {
  L"BIOS Boot Specification is supported",
  L"Function key-initiated network service boot is supported",
  L"Enable targeted content distribution",
  L"UEFI Specification is supported",
  L"SMBIOS table describes a virtual machine",
  L"Manufacturing mode is supported",
  L"Manufacturing mode is enabled"
};

/**
  Return the description for an SMBIOS enumeration value.

  @param[in] Table       Description table.
  @param[in] TableCount  Number of descriptions.
  @param[in] Value       SMBIOS enumeration value.

  @return Description string.
**/
STATIC
CONST CHAR16 *
GetDescription (
  IN CONST CHAR16  **Table,
  IN UINTN         TableCount,
  IN UINT8         Value
  )
{
  return (Value < TableCount) ? Table[Value] : L"Unknown";
}

/**
  Dump bytes in the same HEX and ASCII layout used by smbiosview.

  @param[in] Buffer  Buffer to display.
  @param[in] Size    Buffer size in bytes.
**/
STATIC
VOID
DumpBytes (
  IN CONST UINT8  *Buffer,
  IN UINTN        Size
  )
{
  UINTN  Index;
  UINTN  Offset;

  for (Offset = 0; Offset < Size; Offset += 16) {
    Print (L"%08x: ", (UINT32)Offset);
    for (Index = 0; Index < 16; Index++) {
      if ((Offset + Index) < Size) {
        Print (L"%02x ", Buffer[Offset + Index]);
      } else {
        Print (L"   ");
      }
    }

    Print (L"*");
    for (Index = 0; (Index < 16) && ((Offset + Index) < Size); Index++) {
      Print (
        L"%c",
        ((Buffer[Offset + Index] >= 0x20) && (Buffer[Offset + Index] <= 0x7E)) ?
        (CHAR16)Buffer[Offset + Index] : L'.'
        );
    }

    Print (L"*\n");
  }
}

/**
  Return a string from the unformatted section of an SMBIOS structure.

  @param[in] Structure     SMBIOS structure.
  @param[in] StringNumber  One-based string number.

  @return SMBIOS string, or an empty string when StringNumber is zero.
**/
STATIC
CONST CHAR8 *
GetSmbiosString (
  IN CONST SMBIOS_STRUCTURE  *Structure,
  IN SMBIOS_TABLE_STRING     StringNumber
  )
{
  CONST CHAR8  *String;
  UINTN        Index;

  if (StringNumber == 0) {
    return "";
  }

  String = (CONST CHAR8 *)Structure + Structure->Length;
  for (Index = 1; Index < StringNumber; Index++) {
    while (*String != '\0') {
      String++;
    }

    String++;
  }

  return String;
}

/**
  Return the structure after the current SMBIOS string-set.

  @param[in] Structure  Current SMBIOS structure.
  @param[in] TableEnd   End of the SMBIOS table.

  @return Next SMBIOS structure, or NULL when the string-set is invalid.
**/
STATIC
SMBIOS_STRUCTURE *
GetNextStructure (
  IN CONST SMBIOS_STRUCTURE  *Structure,
  IN CONST UINT8             *TableEnd
  )
{
  UINT8  *Current;

  Current = (UINT8 *)Structure + Structure->Length;
  while ((Current + 1) < TableEnd) {
    // 检查是否到达字符串集的末尾（两个连续的空字符表示字符串集结束）
    if ((Current[0] == 0) && (Current[1] == 0)) {
      // Current[0]指向的是第一个空字符（*current），Current[1]指向的是第二个空字符（*(current + 1)）
      return (SMBIOS_STRUCTURE *)(Current + 2);
    }

    Current++;
  }

  return NULL;
}

/**
  Display one SMBIOS Type 0, Type 1, Type 2, or Type 3 structure.

  @param[in] Structure  SMBIOS structure to display.

**/
STATIC
VOID
PrintSmbiosStructure (
  IN SMBIOS_STRUCTURE  *Structure
  )
{
  SMBIOS_TABLE_TYPE0  *Type0;
  SMBIOS_TABLE_TYPE1  *Type1;
  SMBIOS_TABLE_TYPE2  *Type2;
  SMBIOS_TABLE_TYPE3  *Type3;
  CONST UINT8         *Characteristics;
  SMBIOS_TABLE_STRING SkuNumber;
  UINT8               Value;
  UINTN               Bit;
  UINTN               Index;
  UINTN               SkuOffset;

  switch (Structure->Type) {
    case SMBIOS_TYPE_BIOS_INFORMATION:
      Type0 = (SMBIOS_TABLE_TYPE0 *)Structure;
      if (Type0->Hdr.Length < OFFSET_OF (SMBIOS_TABLE_TYPE0, BIOSCharacteristicsExtensionBytes)) {
        return;
      }

      Print (L"Type: BIOS Information\n");
      Print (L"Length: %u\n", Type0->Hdr.Length);
      Print (L"Handle: %u\n", Type0->Hdr.Handle);
      Print (L"Vendor: %a\n", GetSmbiosString (&Type0->Hdr, Type0->Vendor));
      Print (L"BIOS Version: %a\n", GetSmbiosString (&Type0->Hdr, Type0->BiosVersion));
      Print (L"BIOS Starting Address Segment: 0x%x\n", Type0->BiosSegment);
      Print (L"BIOS Release Date: %a\n", GetSmbiosString (&Type0->Hdr, Type0->BiosReleaseDate));
      if (Type0->BiosSize != 0xFF) {
        Print (L"BIOS ROM Size: %u KB\n", (UINTN)(Type0->BiosSize + 1) * 64);
      } else if (Type0->Hdr.Length >= sizeof (*Type0)) {
        Print (
          L"Extended BIOS ROM Size: %u %s\n",
          Type0->ExtendedBiosSize.Size,
          Type0->ExtendedBiosSize.Unit == 0 ? L"MB" : L"GB"
          );
      } else {
        Print (L"BIOS ROM Size: Unknown\n");
      }

      Characteristics = (CONST UINT8 *)&Type0->BiosCharacteristics;
      Print (L"BIOS Characteristics:\n");
      for (Bit = 0; Bit < ARRAY_SIZE (mBiosCharacteristics); Bit++) {
        if ((Characteristics[Bit / 8] & (1U << (Bit % 8))) != 0) {
          Print (L"%s\n", mBiosCharacteristics[Bit]);
        }
      }

      Print (L" Bits 32:47 are reserved for BIOS vendor\n");
      Print (L" Bits 48:63 are reserved for system vendor\n");
      if (Type0->Hdr.Length > OFFSET_OF (SMBIOS_TABLE_TYPE0, BIOSCharacteristicsExtensionBytes)) {
        Print (L"BIOS Characteristics Extension Byte1:\n");
        Value = Type0->BIOSCharacteristicsExtensionBytes[0];
        for (Bit = 0; Bit < ARRAY_SIZE (mBiosExtension1); Bit++) {
          if ((Value & (1U << Bit)) != 0) {
            Print (L"%s\n", mBiosExtension1[Bit]);
          }
        }
      }

      if (Type0->Hdr.Length > OFFSET_OF (SMBIOS_TABLE_TYPE0, BIOSCharacteristicsExtensionBytes) + 1) {
        Print (L"BIOS Characteristics Extension Byte2:\n");
        Value = Type0->BIOSCharacteristicsExtensionBytes[1];
        for (Bit = 0; Bit < ARRAY_SIZE (mBiosExtension2); Bit++) {
          if ((Value & (1U << Bit)) != 0) {
            Print (L"%s\n", mBiosExtension2[Bit]);
          }
        }

        Print (L" Bits 5:7 are reserved for future assignment\n");
      }

      if (Type0->Hdr.Length > OFFSET_OF (SMBIOS_TABLE_TYPE0, EmbeddedControllerFirmwareMinorRelease)) {
        Print (L"System BIOS Major Release: %u\n", Type0->SystemBiosMajorRelease);
        Print (L"System BIOS Minor Release: %u\n", Type0->SystemBiosMinorRelease);
        Print (L"Embedded Controller Firmware Major Release: %u\n", Type0->EmbeddedControllerFirmwareMajorRelease);
        Print (L"Embedded Controller Firmware Minor Release: %u\n", Type0->EmbeddedControllerFirmwareMinorRelease);
      }

      return;

    case SMBIOS_TYPE_SYSTEM_INFORMATION:
      Type1 = (SMBIOS_TABLE_TYPE1 *)Structure;
      if (Type1->Hdr.Length < OFFSET_OF (SMBIOS_TABLE_TYPE1, WakeUpType) + sizeof (Type1->WakeUpType)) {
        return;
      }

      Print (L"Type: System Information\n");
      Print (L"Length: %u\n", Type1->Hdr.Length);
      Print (L"Handle: %u\n", Type1->Hdr.Handle);
      Print (L"Manufacturer: %a\n", GetSmbiosString (&Type1->Hdr, Type1->Manufacturer));
      Print (L"ProductName: %a\n", GetSmbiosString (&Type1->Hdr, Type1->ProductName));
      Print (L"Version: %a\n", GetSmbiosString (&Type1->Hdr, Type1->Version));
      Print (L"SerialNumber: %a\n", GetSmbiosString (&Type1->Hdr, Type1->SerialNumber));
      Print (L"Dump Uuid\nsize=16:\n");
      DumpBytes ((CONST UINT8 *)&Type1->Uuid, sizeof (Type1->Uuid));
      Print (
        L"System Wakeup Type: %s\n",
        GetDescription (mWakeUpType, ARRAY_SIZE (mWakeUpType), Type1->WakeUpType)
        );
      if (Type1->Hdr.Length > OFFSET_OF (SMBIOS_TABLE_TYPE1, Family)) {
        Print (L"SKUNumber: %a\n", GetSmbiosString (&Type1->Hdr, Type1->SKUNumber));
        Print (L"Family: %a\n", GetSmbiosString (&Type1->Hdr, Type1->Family));
      }

      return;

    case SMBIOS_TYPE_BASEBOARD_INFORMATION:
      Type2 = (SMBIOS_TABLE_TYPE2 *)Structure;
      if (Type2->Hdr.Length <
          OFFSET_OF (SMBIOS_TABLE_TYPE2, NumberOfContainedObjectHandles) +
          sizeof (Type2->NumberOfContainedObjectHandles))
      {
        return;
      }

      Print (L"Type: Base Board Information\n");
      Print (L"Length: %u\n", Type2->Hdr.Length);
      Print (L"Handle: %u\n", Type2->Hdr.Handle);
      Print (L"Manufacturer: %a\n", GetSmbiosString (&Type2->Hdr, Type2->Manufacturer));
      Print (L"ProductName: %a\n", GetSmbiosString (&Type2->Hdr, Type2->ProductName));
      Print (L"Version: %a\n", GetSmbiosString (&Type2->Hdr, Type2->Version));
      Print (L"SerialNumber: %a\n", GetSmbiosString (&Type2->Hdr, Type2->SerialNumber));
      Print (L"AssetTag: %a\n", GetSmbiosString (&Type2->Hdr, Type2->AssetTag));
      Print (L"Base Board Feature Flags:\n");
      Value = *(UINT8 *)&Type2->FeatureFlag;
      for (Bit = 0; Bit < ARRAY_SIZE (mBoardFeature); Bit++) {
        if ((Value & (1U << Bit)) != 0) {
          Print (L"%s\n", mBoardFeature[Bit]);
        }
      }

      Print (L"LocationInChassis: %a\n", GetSmbiosString (&Type2->Hdr, Type2->LocationInChassis));
      Print (L"ChassisHandle: 0x%x\n", Type2->ChassisHandle);
      Print (
        L"Base Board Board Type: %s\n",
        GetDescription (mBoardType, ARRAY_SIZE (mBoardType), Type2->BoardType)
        );
      Print (L"Number of Contained Object Handles: %u\n", Type2->NumberOfContainedObjectHandles);
      for (Index = 0;
           (Index < Type2->NumberOfContainedObjectHandles) &&
           ((OFFSET_OF (SMBIOS_TABLE_TYPE2, ContainedObjectHandles) +
             ((Index + 1) * sizeof (UINT16))) <= Type2->Hdr.Length);
           Index++)
      {
        Print (L"  Contained Object Handle: 0x%x\n", Type2->ContainedObjectHandles[Index]);
      }

      return;

    case SMBIOS_TYPE_SYSTEM_ENCLOSURE:
      Type3 = (SMBIOS_TABLE_TYPE3 *)Structure;
      if (Type3->Hdr.Length < OFFSET_OF (SMBIOS_TABLE_TYPE3, SecurityStatus) + sizeof (Type3->SecurityStatus)) {
        return;
      }

      Print (L"Type: System Enclosure\n");
      Print (L"Length: %u\n", Type3->Hdr.Length);
      Print (L"Handle: %u\n", Type3->Hdr.Handle);
      Print (L"Manufacturer: %a\n", GetSmbiosString (&Type3->Hdr, Type3->Manufacturer));
      Print (L"Type: %u\n", Type3->Type);
      Print (
        L"System Enclosure or Chassis Types: %s\n",
        GetDescription (mChassisType, ARRAY_SIZE (mChassisType), Type3->Type & 0x7F)
        );
      if ((Type3->Type & BIT7) != 0) {
        Print (L"Chassis Lock present\n");
      }

      Print (L"Version: %a\n", GetSmbiosString (&Type3->Hdr, Type3->Version));
      Print (L"SerialNumber: %a\n", GetSmbiosString (&Type3->Hdr, Type3->SerialNumber));
      Print (L"AssetTag: %a\n", GetSmbiosString (&Type3->Hdr, Type3->AssetTag));
      Print (
        L"Bootup state System Enclosure or Chassis Status: %s\n",
        GetDescription (mChassisState, ARRAY_SIZE (mChassisState), Type3->BootupState)
        );
      Print (
        L"Power Supply State System Enclosure or Chassis Status: %s\n",
        GetDescription (mChassisState, ARRAY_SIZE (mChassisState), Type3->PowerSupplyState)
        );
      Print (
        L"Thermal state System Enclosure or Chassis Status: %s\n",
        GetDescription (mChassisState, ARRAY_SIZE (mChassisState), Type3->ThermalState)
        );
      Print (
        L"Security Status System Enclosure or Chassis Security Status: %s\n",
        GetDescription (mSecurityState, ARRAY_SIZE (mSecurityState), Type3->SecurityStatus)
        );
      if (Type3->Hdr.Length > OFFSET_OF (SMBIOS_TABLE_TYPE3, ContainedElementRecordLength)) {
        Print (L"Dump OemDefined\nsize=4:\n");
        DumpBytes (Type3->OemDefined, sizeof (Type3->OemDefined));
        Print (L"Height: %u\n", Type3->Height);
        Print (L"NumberofPowerCords: %u\n", Type3->NumberofPowerCords);
        Print (L"ContainedElementCount: %u\n", Type3->ContainedElementCount);
        Print (L"ContainedElementRecordLength: %u\n", Type3->ContainedElementRecordLength);

        for (Index = 0; Index < Type3->ContainedElementCount; Index++) {
          Print (L"Contained Element %u:\n", Index + 1);
          DumpBytes (
            (UINT8 *)Type3->ContainedElements + (Index * Type3->ContainedElementRecordLength),
            Type3->ContainedElementRecordLength
            );
        }

        SkuOffset = OFFSET_OF (SMBIOS_TABLE_TYPE3, ContainedElements) +
                    Type3->ContainedElementCount * Type3->ContainedElementRecordLength;
        if (Type3->Hdr.Length > SkuOffset) {
          SkuNumber = *((SMBIOS_TABLE_STRING *)((UINT8 *)Type3 + SkuOffset));
          Print (L"SKUNumber: %a\n", GetSmbiosString (&Type3->Hdr, SkuNumber));
        }
      }

      return;
  }
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware-allocated image handle.
  @param[in] SystemTable  The UEFI System Table.

  @retval EFI_SUCCESS           The SMBIOS table was parsed successfully.
  @retval EFI_NOT_FOUND         The SMBIOS table was not found.
  @retval EFI_COMPROMISED_DATA  The SMBIOS table layout is invalid.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                Status;
  SMBIOS_TABLE_ENTRY_POINT  *EntryPoint;
  SMBIOS_STRUCTURE          *Next;
  SMBIOS_STRUCTURE          *Structure;
  UINT8                     *TableEnd;
  UINTN                     Index;
  UINTN                     StructureSize;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  // 获取SMBIOS表的入口点
  Status = EfiGetSystemConfigurationTable (
             &gEfiSmbiosTableGuid,
             (VOID **)&EntryPoint
             );
  if (EFI_ERROR (Status) || (EntryPoint == NULL)) {
    Print (L"SMBIOS entry point was not found.\n");
    return EFI_NOT_FOUND;
  }

  // 打印SMBIOS表的入口点信息
  Print (L"SMBIOS Entry Point Structure:\n");
  Print (
    L"Anchor String:        %c%c%c%c\n",
    EntryPoint->AnchorString[0], EntryPoint->AnchorString[1],
    EntryPoint->AnchorString[2], EntryPoint->AnchorString[3]
    );
  Print (L"EPS Checksum:         0x%02x\n", EntryPoint->EntryPointStructureChecksum);
  Print (L"Entry Point Len:      %u\n", EntryPoint->EntryPointLength);
  Print (L"Version:              %u.%u\n", EntryPoint->MajorVersion, EntryPoint->MinorVersion);
  Print (L"Number of Structures: %u\n", EntryPoint->NumberOfSmbiosStructures);
  Print (L"Max Struct size:      %u\n", EntryPoint->MaxStructureSize);
  Print (L"Table Address:        0x%08x\n", EntryPoint->TableAddress);
  Print (L"Table Length:         %u\n", EntryPoint->TableLength);
  Print (L"Entry Point revision: 0x%x\n", EntryPoint->EntryPointRevision);
  Print (L"SMBIOS BCD Revision:  0x%x\n", EntryPoint->SmbiosBcdRevision);
  Print (
    L"Inter Anchor:         %c%c%c%c%c\n",
    EntryPoint->IntermediateAnchorString[0], EntryPoint->IntermediateAnchorString[1],
    EntryPoint->IntermediateAnchorString[2], EntryPoint->IntermediateAnchorString[3],
    EntryPoint->IntermediateAnchorString[4]
    );
  Print (L"Inter Checksum:       0x%02x\n", EntryPoint->IntermediateChecksum);
  Print (L"Formatted Area:\n");
  DumpBytes (EntryPoint->FormattedArea, sizeof (EntryPoint->FormattedArea));
  Print (L"\n=========================================================\n");

  if ((EntryPoint->TableAddress == 0) || (EntryPoint->TableLength == 0)) {
    return EFI_COMPROMISED_DATA;
  }

  // 获取SMBIOS表的结构体指针和结束地址
  Structure  = (SMBIOS_STRUCTURE *)(UINTN)EntryPoint->TableAddress;
  TableEnd   = (UINT8 *)Structure + EntryPoint->TableLength;
  Index      = 0;

  while (((UINT8 *)Structure + sizeof (*Structure)) <= TableEnd) {
    if ((Structure->Length < sizeof (*Structure)) ||
        (((UINT8 *)Structure + Structure->Length) > TableEnd))
    {
      return EFI_COMPROMISED_DATA;
    }

    if (Structure->Type == SMBIOS_TYPE_END_OF_TABLE) {
      break;
    }

    // 获取下一个结构体的指针
    Next = GetNextStructure (Structure, TableEnd);
    if (Next == NULL) {
      return EFI_COMPROMISED_DATA;
    }

    if (Structure->Type <= SMBIOS_TYPE_SYSTEM_ENCLOSURE) {
      StructureSize = (UINTN)((UINT8 *)Next - (UINT8 *)Structure);
      Print (L"\n=========================================================\n");
      Print (L"Type=%u, Handle=0x%x\n", Structure->Type, Structure->Handle);
      Print (L"Dump Structure as:\n");
      Print (L"Index=%u,Length=0x%x,Addr=0x%p\n", Index, StructureSize, Structure);
      DumpBytes ((UINT8 *)Structure, StructureSize);
      PrintSmbiosStructure (Structure);
      Print (L"\n");
    }

    Structure = Next;
    Index++;
  }

  return EFI_SUCCESS;
}
