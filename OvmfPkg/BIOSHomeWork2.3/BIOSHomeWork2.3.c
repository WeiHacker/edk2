/** @file
  Perform a warm reset through the 8042 keyboard controller.

  Copyright (c) 2026, Student. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseLib.h>
#include <Library/IoLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiLib.h>

#define KEYBOARD_CONTROLLER_COMMAND_PORT  0x64
#define KEYBOARD_CONTROLLER_RESET         0xFE

/**
  Reset the system through the 8042 keyboard controller.

  This function does not return if the reset is successful.
**/
STATIC
VOID
BIOSHomeWork23WarmReset (
  VOID
  )
{
  // 往IO端口0x64写入0xFE，触发8042键盘控制器进行复位
  IoWrite8 (KEYBOARD_CONTROLLER_COMMAND_PORT, KEYBOARD_CONTROLLER_RESET);
  CpuDeadLoop ();
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware allocated handle for this image.
  @param[in] SystemTable  A pointer to the EFI System Table.

  @retval EFI_DEVICE_ERROR  The warm reset returned unexpectedly.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"BIOSHomeWork2.3: Performing a warm reset.\n");
  BIOSHomeWork23WarmReset ();

  return EFI_DEVICE_ERROR;
}