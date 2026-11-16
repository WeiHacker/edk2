/** @file
  Display all UEFI boot options and their device paths.

  Copyright (c) 2026, Student. All rights reserved.<BR>
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiLib.h>

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware-allocated image handle.
  @param[in] SystemTable  The UEFI System Table.

  @retval EFI_SUCCESS    The boot options were displayed.
  @retval EFI_NOT_FOUND  No boot options were found.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION  *BootOptions;
  CHAR16                        *DevicePathText;
  UINTN                         BootOptionCount;
  UINTN                         Index;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  // 获取所有UEFI启动选项
  BootOptions = EfiBootManagerGetLoadOptions (
                  &BootOptionCount,
                  LoadOptionTypeBoot
                  );
  if (BootOptions == NULL) {
    Print (L"No UEFI boot options were found.\n");
    return EFI_NOT_FOUND;
  }

  Print (L"UEFI Boot Device List\n");
  Print (L"Boot option count: %u\n", BootOptionCount);

  for (Index = 0; Index < BootOptionCount; Index++) {
    // 将启动选项的设备路径转换为文本表示
    DevicePathText = ConvertDevicePathToText (
                       BootOptions[Index].FilePath,
                       FALSE,
                       FALSE
                       );

    Print (
      L"\n[%u] Boot%04x  %s\n",
      Index,
      BootOptions[Index].OptionNumber,
      BootOptions[Index].Description
      );
      // 打印启动选项的属性和设备路径
    Print (
      L"    Status:     %s\n",
      (BootOptions[Index].Attributes & LOAD_OPTION_ACTIVE) != 0 ? L"Active" : L"Inactive"// 根据启动选项的属性判断是否为活动状态
      );
    Print (
      L"    DevicePath: %s\n",
      DevicePathText != NULL ? DevicePathText : L"<unknown>"
      );

    if (DevicePathText != NULL) {
      FreePool (DevicePathText);
    }
  }

  EfiBootManagerFreeLoadOptions (BootOptions, BootOptionCount);
  return EFI_SUCCESS;
}
