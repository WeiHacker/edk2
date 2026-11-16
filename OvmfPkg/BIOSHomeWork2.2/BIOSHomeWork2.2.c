/** @file
  Display the UEFI device tree.

  Copyright (c) 2026, Student. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Protocol/DevicePath.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/Shell.h>

#include <Library/MemoryAllocationLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

/**
  Check whether a handle produces a specified protocol.

  @param[in] Handle        Handle to check.
  @param[in] ProtocolGuid  GUID of the protocol to find.

  @retval TRUE   The protocol is present.
  @retval FALSE  The protocol is not present.
**/
STATIC
BOOLEAN
HasProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *ProtocolGuid
  )
{
  EFI_STATUS  Status;
  VOID        *Interface;

  Status = gBS->HandleProtocol (
                  Handle,
                  ProtocolGuid,
                  &Interface
                  );
  return (BOOLEAN)!EFI_ERROR (Status);// 如果没有找到指定的协议，则返回FALSE，否则返回TRUE
}

/**
  Check whether a handle represents a controller rather than a driver image.

  @param[in] Handle  Handle to check.

  @retval TRUE   The handle can be displayed as a controller.
  @retval FALSE  The handle is a driver binding or loaded image handle.
**/
STATIC
BOOLEAN
IsControllerHandle (
  IN EFI_HANDLE  Handle
  )
{
  if (HasProtocol (Handle, &gEfiDriverBindingProtocolGuid) ||
      HasProtocol (Handle, &gEfiLoadedImageProtocolGuid))
  {
    // 如果找到了Driver Binding协议或Loaded Image协议，则说明该句柄是驱动程序句柄，而不是控制器句柄，因此返回FALSE
    return FALSE;
  }

  return TRUE;
}

/**
  Check whether ChildHandle is a direct child of ParentHandle.

  @param[in] ParentHandle  Possible parent controller handle.
  @param[in] ChildHandle   Possible child controller handle.

  @retval TRUE   ChildHandle is a direct child of ParentHandle.
  @retval FALSE  No direct child relationship was found.
**/
STATIC
BOOLEAN
IsDirectChild (
  IN EFI_HANDLE  ParentHandle,
  IN EFI_HANDLE  ChildHandle
  )
{
  EFI_STATUS                           Status;
  EFI_GUID                             **ProtocolGuidArray;
  UINTN                                ProtocolCount;
  UINTN                                ProtocolIndex;
  EFI_OPEN_PROTOCOL_INFORMATION_ENTRY  *OpenInfo;
  UINTN                                OpenInfoCount;
  UINTN                                OpenInfoIndex;
  BOOLEAN                              Found;

  ProtocolGuidArray = NULL;
  ProtocolCount     = 0;
  Found             = FALSE;

  // 得到改Handler下安装的所有协议
  Status = gBS->ProtocolsPerHandle (
                  ParentHandle,
                  &ProtocolGuidArray,
                  &ProtocolCount
                  );
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  for (ProtocolIndex = 0; ProtocolIndex < ProtocolCount; ProtocolIndex++) {
    OpenInfo      = NULL;
    OpenInfoCount = 0;
    // 获取所有协议的打开信息
    Status = gBS->OpenProtocolInformation (
                    ParentHandle,
                    ProtocolGuidArray[ProtocolIndex],
                    &OpenInfo,
                    &OpenInfoCount
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    for (OpenInfoIndex = 0; OpenInfoIndex < OpenInfoCount; OpenInfoIndex++) {
      if (((OpenInfo[OpenInfoIndex].Attributes &
            EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER) != 0) &&
          (OpenInfo[OpenInfoIndex].ControllerHandle == ChildHandle))
      {
        // 如果当前Handler里的某个协议的属性包含EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER，并且其ControllerHandle等于ChildHandle（之前步骤找到的控制Handler），则说明ChildHandle是ParentHandle的直接子控制器
        Found = TRUE;
        break;
      }
    }

    FreePool (OpenInfo);
    if (Found) {
      break;
    }
  }

  FreePool (ProtocolGuidArray);
  return Found;
}

/**
  Print one controller and all of its child controllers.

  @param[in] Shell         Pointer to the Shell Protocol.
  @param[in] HandleBuffer  Array containing all handles.
  @param[in] HandleCount   Number of handles in HandleBuffer.
  @param[in] HandleIndex   Index of the current controller.
  @param[in] Depth         Tree depth of the current controller.
  @param[in] ActivePath    Array used to prevent recursion cycles.
**/
STATIC
VOID
PrintDeviceTree (
  IN EFI_SHELL_PROTOCOL  *Shell,
  IN EFI_HANDLE          *HandleBuffer,
  IN UINTN               HandleCount,
  IN UINTN               HandleIndex,
  IN UINTN               Depth,
  IN BOOLEAN             *ActivePath
  )
{
  EFI_STATUS  Status;
  CHAR16      *DeviceName;
  UINTN       Index;

  // 如果当前句柄已经在递归路径中，或者不是控制器句柄，则直接返回，避免循环引用
  if (ActivePath[HandleIndex] || !IsControllerHandle (HandleBuffer[HandleIndex])) {
    return;
  }

  ActivePath[HandleIndex] = TRUE;
  // 打印当前控制器的缩进（深度）
  for (Index = 0; Index < Depth; Index++) {
    Print (L"  ");
  }

  DeviceName = NULL;
  // 得到当前控制器的设备名称
  Status = Shell->GetDeviceName (
                    HandleBuffer[HandleIndex],
                    EFI_DEVICE_NAME_USE_COMPONENT_NAME | EFI_DEVICE_NAME_USE_DEVICE_PATH,
                    NULL,
                    &DeviceName
                    );
  Print (
    L"Ctrl[%02x] %s\n",
    HandleIndex + 1,
    (!EFI_ERROR (Status) && (DeviceName != NULL)) ? DeviceName : L"<unknown>"
    );

  if (DeviceName != NULL) {
    FreePool (DeviceName);
  }

  for (Index = 0; Index < HandleCount; Index++) {
    if (IsControllerHandle (HandleBuffer[Index]) &&
        IsDirectChild (HandleBuffer[HandleIndex], HandleBuffer[Index]))
    {
      // 寻找当前控制器的所有子控制器，并递归打印它们
      PrintDeviceTree (Shell, HandleBuffer, HandleCount, Index, Depth + 1, ActivePath);
    }
  }

  // 在递归返回时，将当前句柄从ActivePath中移除，以便其他路径可以访问它
  ActivePath[HandleIndex] = FALSE;
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware allocated handle for this image.
  @param[in] SystemTable  A pointer to the EFI System Table.

  @retval EFI_SUCCESS           The device tree was displayed.
  @retval EFI_NOT_FOUND         The Shell Protocol or handle list was not found.
  @retval EFI_OUT_OF_RESOURCES  The recursion path array could not be allocated.
  @retval Others                An error returned by a Boot Service.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS          Status;
  EFI_SHELL_PROTOCOL  *Shell;
  EFI_HANDLE          *HandleBuffer;
  UINTN               HandleCount;
  UINTN               HandleIndex;
  UINTN               ParentIndex;
  BOOLEAN             *ActivePath;
  BOOLEAN             IsRoot;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Status = gBS->LocateProtocol (
                  &gEfiShellProtocolGuid,
                  NULL,
                  (VOID **)&Shell
                  );
  if (EFI_ERROR (Status)) {
    Print (L"Locate Shell Protocol failed: %r\n", Status);
    return Status;
  }

  HandleBuffer = NULL;
  HandleCount  = 0;
  // 找到所有的句柄
  Status = gBS->LocateHandleBuffer (
                  AllHandles,
                  NULL,
                  NULL,
                  &HandleCount,
                  &HandleBuffer
                  );
  if (EFI_ERROR (Status)) {
    Print (L"Locate all handles failed: %r\n", Status);
    return Status;
  }

  // 分配一个布尔数组ActivePath，用于跟踪当前递归路径中的句柄，以防止循环引用
  ActivePath = AllocateZeroPool (HandleCount * sizeof (BOOLEAN));
  if (ActivePath == NULL) {
    FreePool (HandleBuffer);
    return EFI_OUT_OF_RESOURCES;
  }

  Print (L"UEFI Device Tree\n\n");

  for (HandleIndex = 0; HandleIndex < HandleCount; HandleIndex++) {
    if (!IsControllerHandle (HandleBuffer[HandleIndex]) ||
        !HasProtocol (HandleBuffer[HandleIndex], &gEfiDevicePathProtocolGuid))
    {
      // 如果不是控制器句柄，或者没有安装Device Path协议，则跳过该句柄
      continue;
    }

    IsRoot = TRUE;
    for (ParentIndex = 0; ParentIndex < HandleCount; ParentIndex++) {
      if ((ParentIndex != HandleIndex) &&
          IsControllerHandle (HandleBuffer[ParentIndex]) &&
          IsDirectChild (HandleBuffer[ParentIndex], HandleBuffer[HandleIndex])) // 如果找到了一个父句柄，则说明该句柄不是根控制器
      {
        IsRoot = FALSE;
        break;
      }
    }

    if (IsRoot) {
      // 如果没找到当前控制Handler的父句柄，则说明该句柄是根控制器，打印该控制器及其子控制器
      PrintDeviceTree (Shell, HandleBuffer, HandleCount, HandleIndex, 0, ActivePath);
    }
  }

  FreePool (ActivePath);
  FreePool (HandleBuffer);
  return EFI_SUCCESS;
}
