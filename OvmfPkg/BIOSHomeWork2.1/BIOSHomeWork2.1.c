/** @file
  List UEFI drivers that produce the Driver Binding Protocol.

  Copyright (c) 2026, Student. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Pi/PiFirmwareFile.h>
#include <Pi/PiFirmwareVolume.h>
#include <Protocol/ComponentName.h>
#include <Protocol/ComponentName2.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/FirmwareVolume2.h>
#include <Protocol/LoadedImage.h>

#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

/**
  Get the name of a UEFI driver.

  Component Name 2 uses RFC 4646 language codes. Component Name uses ISO
  639-2 language codes and is retained as a compatibility fallback.

  @param[in] DriverHandle  Handle that produces Driver Binding Protocol.

  @return The driver name, or NULL if the driver does not provide one.
**/
STATIC
CHAR16 *
GetDriverName (
  IN EFI_HANDLE  DriverHandle
  )
{
  EFI_STATUS                    Status;
  EFI_COMPONENT_NAME2_PROTOCOL  *ComponentName2;
  EFI_COMPONENT_NAME_PROTOCOL   *ComponentName;
  CHAR16                        *DriverName;

  // 通过HandleProtocol函数获取DriverHandle句柄上安装的Component Name 2协议实例，并调用GetDriverName函数获取驱动程序名称
  Status = gBS->HandleProtocol (
                  DriverHandle,
                  &gEfiComponentName2ProtocolGuid,
                  (VOID **)&ComponentName2
                  );
  // 通过HandleProtocol函数获取DriverHandle句柄上安装的Component Name协议实例，并调用GetDriverName函数获取驱动程序名称
  if (!EFI_ERROR (Status)) {
    Status = ComponentName2->GetDriverName (
                               ComponentName2,
                               "en",
                               &DriverName
                               );
    if (!EFI_ERROR (Status)) {
      return DriverName;
    }
  }

  // 如果Component Name 2协议不可用，则尝试获取Component Name协议实例，并调用GetDriverName函数获取驱动程序名称
  Status = gBS->HandleProtocol (
                  DriverHandle,
                  &gEfiComponentNameProtocolGuid,
                  (VOID **)&ComponentName
                  );
  if (!EFI_ERROR (Status)) {
    Status = ComponentName->GetDriverName (
                              ComponentName,
                              "eng",
                              &DriverName
                              );
    if (!EFI_ERROR (Status)) {
      return DriverName;
    }
  }

  return NULL;
}

/**
  Get the UI name or device path of a driver image.

  @param[in] DriverBinding  Pointer to the Driver Binding Protocol.

  @return An allocated image name string, or NULL if no name is available.
**/
STATIC
CHAR16 *
GetDriverImageName (
  IN EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding
  )
{
  EFI_STATUS                     Status;
  EFI_LOADED_IMAGE_PROTOCOL      *LoadedImage;
  EFI_DEVICE_PATH_PROTOCOL       *Node;
  EFI_GUID                       *FileGuid;
  EFI_FIRMWARE_VOLUME2_PROTOCOL  *FirmwareVolume;
  CHAR16                         *ImageName;
  UINTN                          ImageNameSize;
  UINT32                         AuthenticationStatus;

  if (DriverBinding->ImageHandle == NULL) {
    return NULL;
  }

  // 通过HandleProtocol函数获取DriverBinding->ImageHandle句柄上安装的Loaded Image协议实例，并获取驱动程序的文件路径
  Status = gBS->HandleProtocol (
                  DriverBinding->ImageHandle,
                  &gEfiLoadedImageProtocolGuid,
                  (VOID **)&LoadedImage
                  );
  if (EFI_ERROR (Status) || (LoadedImage->FilePath == NULL)) {
    return NULL;
  }

  // 遍历驱动程序的文件路径中的每个设备路径节点，查找MEDIA_FW_VOL_FILEPATH_DEVICE_PATH类型的节点，并从中获取驱动程序的文件GUID，然后使用Firmware Volume协议读取驱动程序的用户界面名称
  for (Node = LoadedImage->FilePath; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
    FileGuid = EfiGetNameGuidFromFwVolDevicePathNode (
                 (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)Node
                 );
    if (FileGuid == NULL) {
      continue;
    }

    // 通过HandleProtocol函数获取LoadedImage->DeviceHandle句柄上安装的Firmware Volume 2协议实例，并调用ReadSection函数读取驱动程序的用户界面名称
    Status = gBS->HandleProtocol (
                    LoadedImage->DeviceHandle,
                    &gEfiFirmwareVolume2ProtocolGuid,
                    (VOID **)&FirmwareVolume
                    );
    if (EFI_ERROR (Status)) {
      break;
    }

    ImageName = NULL;
    // 调用Firmware Volume协议的ReadSection函数读取驱动程序的用户界面名称，如果成功则返回ImageName，否则继续查找下一个设备路径节点
    Status = FirmwareVolume->ReadSection (
                               FirmwareVolume,
                               FileGuid,
                               EFI_SECTION_USER_INTERFACE,
                               0,
                               (VOID **)&ImageName,
                               &ImageNameSize,
                               &AuthenticationStatus
                               );
    if (!EFI_ERROR (Status)) {
      return ImageName;
    }

    break;
  }

  return ConvertDevicePathToText (LoadedImage->FilePath, TRUE, TRUE);
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware allocated handle for this image.
  @param[in] SystemTable  A pointer to the EFI System Table.

  @retval EFI_SUCCESS           The driver list was displayed.
  @retval EFI_NOT_FOUND         No Driver Binding handle was found.
  @retval EFI_OUT_OF_RESOURCES  The handle buffer could not be allocated.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{ 
  EFI_STATUS                   Status;
  EFI_HANDLE                   *DriverHandles;
  UINTN                        DriverCount;
  UINTN                        Index;
  EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding;
  CHAR16                       *DriverName;
  CHAR16                       *ImageName;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  DriverHandles = NULL;
  DriverCount   = 0;
  // 查找所有安装了Driver Binding协议的句柄，并将句柄存储在DriverHandles数组中，同时获取驱动程序的数量
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiDriverBindingProtocolGuid,
                  NULL,
                  &DriverCount,
                  &DriverHandles
                  );
  if (EFI_ERROR (Status)) {
    Print (L"Locate Driver Binding handles failed: %r\n", Status);
    return Status;
  }

  Print (L"UEFI Driver List: %u drivers\n\n", DriverCount);
  Print (L"No.  Driver Handle       Version     Driver Name                          Image Name\n");
  Print (L"---  ------------------  ----------  -----------------------------------  ------------------------------\n");

  // 根据驱动程序句柄数组中的每个句柄以及GUID，获取其Driver Binding协议实例，并打印驱动程序的相关信息，包括驱动程序句柄、版本号、驱动程序名称和图像名称
  for (Index = 0; Index < DriverCount; Index++) {
    Status = gBS->HandleProtocol (
                    DriverHandles[Index],
                    &gEfiDriverBindingProtocolGuid,
                    (VOID **)&DriverBinding
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    DriverName = GetDriverName (DriverHandles[Index]);
    ImageName  = GetDriverImageName (DriverBinding);
    Print (
      L"%3u  %p  0x%08x  %-35s  %s\n",
      Index,
      DriverHandles[Index],
      (UINTN)DriverBinding->Version,
      (DriverName != NULL) ? DriverName : L"<unknown>",
      (ImageName != NULL) ? ImageName : L"<unknown>"
      );

    if (ImageName != NULL) {
      FreePool (ImageName);
    }
  }

  FreePool (DriverHandles);
  return EFI_SUCCESS;
}
