/** @file
  Locate and parse the ACPI XSDT, FACP, and MCFG tables.

  Copyright (c) 2026, Student. All rights reserved.<BR>
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Guid/Acpi.h>
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/MemoryMappedConfigurationSpaceAccessTable.h>

#include <Library/BaseLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiLib.h>

/**
  Print the common fields of an ACPI table header.

  @param[in] Header  ACPI table header.
**/
STATIC
VOID
PrintAcpiHeader (
  IN CONST EFI_ACPI_DESCRIPTION_HEADER  *Header
  )
{
  Print (
    L"  Signature: %c%c%c%c\n",
    (CHAR16)(Header->Signature & 0xFF),
    (CHAR16)((Header->Signature >> 8) & 0xFF),
    (CHAR16)((Header->Signature >> 16) & 0xFF),
    (CHAR16)((Header->Signature >> 24) & 0xFF)
    );
  Print (L"  Address:   0x%p\n", Header);
  Print (L"  Length:    %u bytes\n", Header->Length);
  Print (L"  Revision:  %u\n", Header->Revision);
  Print (L"  Checksum:  0x%02x\n", Header->Checksum);
}

/**
  Print the main fields of the FACP table.

  @param[in] Facp  Fixed ACPI Description Table.
**/
STATIC
VOID
PrintFacp (
  IN CONST EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE  *Facp
  )
{
  Print (L"\nFACP Table\n");
  PrintAcpiHeader (&Facp->Header);

  if (Facp->Header.Length <
      OFFSET_OF (EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE, XDsdt) + sizeof (Facp->XDsdt))
  {
    Print (L"  FACP length is invalid.\n");
    return;
  }

  Print (L"  Firmware Control: 0x%08x\n", Facp->FirmwareCtrl);
  Print (L"  DSDT Address:     0x%08x\n", Facp->Dsdt);
  Print (L"  X Firmware Ctrl:  0x%016lx\n", Facp->XFirmwareCtrl);
  Print (L"  X DSDT Address:   0x%016lx\n", Facp->XDsdt);
  Print (L"  PM Profile:       %u\n", Facp->PreferredPmProfile);
  Print (L"  SCI Interrupt:    %u\n", Facp->SciInt);
  Print (L"  SMI Command Port: 0x%08x\n", Facp->SmiCmd);
  Print (L"  ACPI Enable:      0x%02x\n", Facp->AcpiEnable);
  Print (L"  ACPI Disable:     0x%02x\n", Facp->AcpiDisable);
  Print (L"  PM1a Event Block: 0x%08x\n", Facp->Pm1aEvtBlk);
  Print (L"  PM1a Control:     0x%08x\n", Facp->Pm1aCntBlk);
  Print (L"  PM Timer:         0x%08x\n", Facp->PmTmrBlk);
  Print (L"  GPE0 Block:       0x%08x\n", Facp->Gpe0Blk);
  Print (L"  Reset Register:   0x%016lx\n", Facp->ResetReg.Address);
  Print (L"  Reset Value:      0x%02x\n", Facp->ResetValue);
  Print (L"  Flags:            0x%08x\n", Facp->Flags);
}

/**
  Print every PCI Express ECAM allocation in the MCFG table.

  @param[in] Mcfg  MCFG table.
**/
STATIC
VOID
PrintMcfg (
  IN CONST EFI_ACPI_MEMORY_MAPPED_CONFIGURATION_BASE_ADDRESS_TABLE_HEADER  *Mcfg
  )
{
  CONST EFI_ACPI_MEMORY_MAPPED_ENHANCED_CONFIGURATION_SPACE_BASE_ADDRESS_ALLOCATION_STRUCTURE  *Allocation;
  UINTN                                                                                         Count;
  UINTN                                                                                         Index;

  Print (L"\nMCFG Table\n");
  PrintAcpiHeader (&Mcfg->Header);

  if ((Mcfg->Header.Length < sizeof (*Mcfg)) ||
      (((Mcfg->Header.Length - sizeof (*Mcfg)) % sizeof (*Allocation)) != 0))
  {
    Print (L"  MCFG length is invalid.\n");
    return;
  }

  Count = (Mcfg->Header.Length - sizeof (*Mcfg)) / sizeof (*Allocation);
  Allocation =
    (CONST EFI_ACPI_MEMORY_MAPPED_ENHANCED_CONFIGURATION_SPACE_BASE_ADDRESS_ALLOCATION_STRUCTURE *)
    ((CONST UINT8 *)Mcfg + sizeof (*Mcfg));

  Print (L"  Allocation Count: %u\n", Count);
  for (Index = 0; Index < Count; Index++) {
    Print (L"  Allocation[%u]\n", Index);
    Print (L"    ECAM Base:     0x%016lx\n", Allocation[Index].BaseAddress);
    Print (L"    Segment Group: %u\n", Allocation[Index].PciSegmentGroupNumber);
    Print (L"    Start Bus:     0x%02x\n", Allocation[Index].StartBusNumber);
    Print (L"    End Bus:       0x%02x\n", Allocation[Index].EndBusNumber);
  }
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware-allocated image handle.
  @param[in] SystemTable  The UEFI System Table.

  @retval EFI_SUCCESS           FACP and MCFG were found and parsed.
  @retval EFI_NOT_FOUND         A required ACPI table was not found.
  @retval EFI_COMPROMISED_DATA  The XSDT is invalid.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                                                      Status;
  EFI_ACPI_6_6_ROOT_SYSTEM_DESCRIPTION_POINTER                    *Rsdp;
  EFI_ACPI_DESCRIPTION_HEADER                                     *Xsdt;
  EFI_ACPI_DESCRIPTION_HEADER                                     *Table;
  EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE                       *Facp;
  EFI_ACPI_MEMORY_MAPPED_CONFIGURATION_BASE_ADDRESS_TABLE_HEADER  *Mcfg;
  UINT8                                                           *Entry;
  UINT64                                                          TableAddress;
  UINTN                                                           EntryCount;
  UINTN                                                           Index;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Status = EfiGetSystemConfigurationTable (
             &gEfiAcpi20TableGuid,
             (VOID **)&Rsdp
             );
  if (EFI_ERROR (Status) || (Rsdp == NULL)) {
    Print (L"ACPI 2.0 RSDP was not found.\n");
    return EFI_NOT_FOUND;
  }

  if ((Rsdp->Signature != EFI_ACPI_6_6_ROOT_SYSTEM_DESCRIPTION_POINTER_SIGNATURE) ||
      (Rsdp->Revision < 2) ||
      (Rsdp->XsdtAddress == 0))
  {
    Print (L"RSDP does not provide a valid XSDT.\n");
    return EFI_COMPROMISED_DATA;
  }

  Print (L"RSDP Address: 0x%p\n", Rsdp);
  Print (L"RSDP Revision: %u\n", Rsdp->Revision);
  Print (L"XSDT Address: 0x%016lx\n", Rsdp->XsdtAddress);

  Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
  if ((Xsdt->Signature != EFI_ACPI_6_6_EXTENDED_SYSTEM_DESCRIPTION_TABLE_SIGNATURE) ||
      (Xsdt->Length < sizeof (*Xsdt)) ||
      (((Xsdt->Length - sizeof (*Xsdt)) % sizeof (UINT64)) != 0))
  {
    Print (L"XSDT is invalid.\n");
    return EFI_COMPROMISED_DATA;
  }

  Print (L"\nXSDT Table\n");
  PrintAcpiHeader (Xsdt);

  EntryCount = (Xsdt->Length - sizeof (*Xsdt)) / sizeof (UINT64);
  Entry      = (UINT8 *)Xsdt + sizeof (*Xsdt);
  Facp       = NULL;
  Mcfg       = NULL;

  Print (L"  Entry Count: %u\n", EntryCount);
  for (Index = 0; Index < EntryCount; Index++) {
    TableAddress = ReadUnaligned64 ((CONST UINT64 *)(Entry + Index * sizeof (UINT64)));
    if (TableAddress == 0) {
      continue;
    }

    Table = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)TableAddress;
    Print (
      L"  [%02u] 0x%016lx %c%c%c%c\n",
      Index,
      TableAddress,
      (CHAR16)(Table->Signature & 0xFF),
      (CHAR16)((Table->Signature >> 8) & 0xFF),
      (CHAR16)((Table->Signature >> 16) & 0xFF),
      (CHAR16)((Table->Signature >> 24) & 0xFF)
      );

    if (Table->Signature == EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE) {
      Facp = (EFI_ACPI_6_6_FIXED_ACPI_DESCRIPTION_TABLE *)Table;
    } else if (
      Table->Signature ==
      EFI_ACPI_6_6_PCI_EXPRESS_MEMORY_MAPPED_CONFIGURATION_SPACE_BASE_ADDRESS_DESCRIPTION_TABLE_SIGNATURE)
    {
      Mcfg = (EFI_ACPI_MEMORY_MAPPED_CONFIGURATION_BASE_ADDRESS_TABLE_HEADER *)Table;
    }
  }

  if (Facp != NULL) {
    PrintFacp (Facp);
  } else {
    Print (L"\nFACP was not found.\n");
  }

  if (Mcfg != NULL) {
    PrintMcfg (Mcfg);
  } else {
    Print (L"\nMCFG was not found.\n");
  }

  return ((Facp != NULL) && (Mcfg != NULL)) ? EFI_SUCCESS : EFI_NOT_FOUND;
}
