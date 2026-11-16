/** @file
  Parse the ACPI BGRT and display its BMP image through GOP.

  Copyright (c) 2026, Student. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Guid/Acpi.h>
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/Bmp.h>
#include <Protocol/GraphicsOutput.h>

#include <Library/BaseLib.h>
#include <Library/BmpSupportLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

#define BIOS_HOMEWORK1_MAX_BMP_SIZE  (16 * 1024 * 1024)

/**
  Locate the BGRT by walking the ACPI XSDT.

  @param[out] Bgrt  Pointer to the located BGRT.

  @retval EFI_SUCCESS           The BGRT was located.
  @retval EFI_INVALID_PARAMETER Bgrt is NULL.
  @retval EFI_NOT_FOUND         The ACPI 2.0 RSDP or BGRT was not found.
  @retval EFI_COMPROMISED_DATA  The RSDP, XSDT, or BGRT is invalid.
**/
STATIC
EFI_STATUS
LocateBgrt (
  OUT EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE  **Bgrt
  )
{
  EFI_STATUS                                     Status;
  EFI_ACPI_6_6_ROOT_SYSTEM_DESCRIPTION_POINTER  *Rsdp;
  EFI_ACPI_DESCRIPTION_HEADER                    *Xsdt;
  EFI_ACPI_DESCRIPTION_HEADER                    *Table;
  UINT8                                          *Entry;
  UINT64                                         TableAddress;
  UINTN                                          EntryCount;
  UINTN                                          Index;

  if (Bgrt == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Bgrt = NULL;
  //获取RSDP表
  Status = EfiGetSystemConfigurationTable (
             &gEfiAcpi20TableGuid,
             (VOID **)&Rsdp
             );
  //返回错误码或者RSDP表为空，直接返回EFI_NOT_FOUND
  if (EFI_ERROR (Status) || (Rsdp == NULL)) {
    return EFI_NOT_FOUND;
  }

  //判断RSDP表的签名是否正确，版本是否大于等于2，XSDT地址是否为0，其中有一个不满足条件就返回EFI_COMPROMISED_DATA
  if ((Rsdp->Signature != EFI_ACPI_6_6_ROOT_SYSTEM_DESCRIPTION_POINTER_SIGNATURE) ||
      (Rsdp->Revision < 2) ||
      (Rsdp->XsdtAddress == 0))
  {
    return EFI_COMPROMISED_DATA;
  }

  //获取XSDT表的地址
  Xsdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
  //判断XSDT表的签名是否正确，长度是否小于EFI_ACPI_DESCRIPTION_HEADER的大小，长度减去EFI_ACPI_DESCRIPTION_HEADER的大小是否能被UINT64整除，其中有一个不满足条件就返回EFI_COMPROMISED_DATA
  if ((Xsdt->Signature != EFI_ACPI_6_6_EXTENDED_SYSTEM_DESCRIPTION_TABLE_SIGNATURE) ||
      (Xsdt->Length < sizeof (EFI_ACPI_DESCRIPTION_HEADER)) ||
      (((Xsdt->Length - sizeof (EFI_ACPI_DESCRIPTION_HEADER)) % sizeof (UINT64)) != 0))
  {
    return EFI_COMPROMISED_DATA;
  }

  EntryCount = (Xsdt->Length - sizeof (EFI_ACPI_DESCRIPTION_HEADER)) /
               sizeof (UINT64);
  Entry = (UINT8 *)Xsdt + sizeof (EFI_ACPI_DESCRIPTION_HEADER);

  Print (L"XSDT Address: 0x%p\n", Xsdt);
  Print (L"XSDT Entries: %u\n", EntryCount);

  for (Index = 0; Index < EntryCount; Index++) {
    TableAddress = ReadUnaligned64 ((CONST UINT64 *)(Entry + Index * sizeof (UINT64)));
    if (TableAddress == 0) {
      continue;
    }

    Table = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)TableAddress;
    //通过签名找到BGRT表
    if (Table->Signature == EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE_SIGNATURE) {
      if (Table->Length < sizeof (EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE)) {
        return EFI_COMPROMISED_DATA;
      }

      //将BGRT表的地址赋值给Bgrt指针
      *Bgrt = (EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE *)Table;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

/**
  Convert the BGRT BMP image to a BLT buffer and display it through GOP.

  @param[in] Bgrt  Pointer to the BGRT.

  @retval EFI_SUCCESS          The image was displayed.
  @retval EFI_UNSUPPORTED      The BGRT image is not a supported BMP image.
  @retval EFI_BAD_BUFFER_SIZE  The BMP size is invalid.
  @retval Others               An error returned by BMP conversion or GOP.
**/
STATIC
EFI_STATUS
DisplayBgrtLogo (
  IN EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE  *Bgrt
  )
{
  EFI_STATUS                         Status;
  RETURN_STATUS                      ReturnStatus;
  BMP_IMAGE_HEADER                   *Bmp;
  EFI_GRAPHICS_OUTPUT_PROTOCOL       *Gop;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL      *Blt;
  UINTN                              BltSize;
  UINTN                              PixelHeight;
  UINTN                              PixelWidth;
  UINTN                              HorizontalResolution;
  UINTN                              VerticalResolution;

  //判断BGRT表的ImageType是否为BMP，ImageAddress是否为0，如果不满足条件就返回EFI_UNSUPPORTED
  if ((Bgrt->ImageType != EFI_ACPI_6_6_BGRT_IMAGE_TYPE_BMP) ||
      (Bgrt->ImageAddress == 0))
  {
    return EFI_UNSUPPORTED;
  }

  //获取BMP图像的地址，并判断BMP图像的签名是否为BM，如果不满足条件就返回EFI_UNSUPPORTED
  Bmp = (BMP_IMAGE_HEADER *)(UINTN)Bgrt->ImageAddress;
  if ((Bmp->CharB != 'B') || (Bmp->CharM != 'M')) {
    return EFI_UNSUPPORTED;
  }

  //判断BMP图像的大小是否小于BMP_IMAGE_HEADER的大小，是否大于BIOS_HOMEWORK1_MAX_BMP_SIZE，ImageOffset是否大于等于Size，PixelWidth是否为0，PixelHeight是否为0，如果有一个不满足条件就返回EFI_BAD_BUFFER_SIZE
  if ((Bmp->Size < sizeof (BMP_IMAGE_HEADER)) ||
      (Bmp->Size > BIOS_HOMEWORK1_MAX_BMP_SIZE) ||
      (Bmp->ImageOffset >= Bmp->Size) ||
      (Bmp->PixelWidth == 0) ||
      (Bmp->PixelHeight == 0))
  {
    return EFI_BAD_BUFFER_SIZE;
  }

  Print (L"\nBGRT Information\n");
  Print (L"  BGRT Address:  0x%p\n", Bgrt);
  Print (L"  Table Length:  %u bytes\n", (UINTN)Bgrt->Header.Length);
  Print (L"  Version:       %u\n", (UINTN)Bgrt->Version);
  Print (
    L"  Status:        0x%02x (%s, rotation %u degrees)\n",
    (UINTN)Bgrt->Status,
    ((Bgrt->Status & BIT0) != 0) ? L"displayed" : L"not displayed",
    (UINTN)(((Bgrt->Status >> 1) & 0x3) * 90)
    );
  Print (L"  Image Type:    BMP (%u)\n", (UINTN)Bgrt->ImageType);
  Print (L"  Image Address: 0x%016lx\n", Bgrt->ImageAddress);
  Print (L"  Image Offset:  (%u, %u)\n", (UINTN)Bgrt->ImageOffsetX, (UINTN)Bgrt->ImageOffsetY);

  Print (L"\nBMP Information\n");
  Print (L"  File Size:     %u bytes\n", (UINTN)Bmp->Size);
  Print (L"  Pixel Offset:  %u bytes\n", (UINTN)Bmp->ImageOffset);
  Print (L"  Width:         %u pixels\n", (UINTN)Bmp->PixelWidth);
  Print (L"  Height:        %u pixels\n", (UINTN)Bmp->PixelHeight);
  Print (L"  Bits Per Pixel:%u\n", (UINTN)Bmp->BitPerPixel);
  Print (L"  Compression:   %u\n", (UINTN)Bmp->CompressionType);

  Blt         = NULL;
  BltSize     = 0;
  PixelHeight = 0;
  PixelWidth  = 0;
  ReturnStatus = TranslateBmpToGopBlt (
                   Bmp,
                   (UINTN)Bmp->Size,
                   &Blt,
                   &BltSize,
                   &PixelHeight,
                   &PixelWidth
                   );
  if (RETURN_ERROR (ReturnStatus)) {
    Print (L"TranslateBmpToGopBlt failed: %r\n", ReturnStatus);
    return (EFI_STATUS)ReturnStatus;
  }

  Status = gBS->LocateProtocol (
                  &gEfiGraphicsOutputProtocolGuid,
                  NULL,
                  (VOID **)&Gop
                  );
  if (EFI_ERROR (Status)) {
    FreePool (Blt);
    return Status;
  }

  //获取当前GOP的分辨率，并判断BGRT图像是否在当前GOP屏幕范围内，如果不满足条件就返回EFI_UNSUPPORTED
  HorizontalResolution = Gop->Mode->Info->HorizontalResolution;
  VerticalResolution   = Gop->Mode->Info->VerticalResolution;
  if ((PixelWidth > HorizontalResolution) ||
      (PixelHeight > VerticalResolution) ||
      (Bgrt->ImageOffsetX > HorizontalResolution - PixelWidth) ||
      (Bgrt->ImageOffsetY > VerticalResolution - PixelHeight))
  {
    Print (L"BGRT image is outside the current GOP screen.\n");
    FreePool (Blt);
    return EFI_UNSUPPORTED;
  }

  Print (L"\nBLT Information\n");
  Print (L"  BLT Address:   0x%p\n", Blt);
  Print (L"  BLT Size:      %u bytes\n", BltSize);
  Print (L"  Width:         %u pixels\n", PixelWidth);
  Print (L"  Height:        %u pixels\n", PixelHeight);
  Print (L"  GOP Screen:    %u x %u\n", HorizontalResolution, VerticalResolution);
  Print (L"  Destination:   (%u, %u)\n\n", (UINTN)Bgrt->ImageOffsetX, (UINTN)Bgrt->ImageOffsetY);

  //调用GOP的Blt函数将BGRT图像显示在屏幕上
  Status = Gop->Blt (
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
  FreePool (Blt);

  return Status;
}

/**
  UEFI application entry point.

  @param[in] ImageHandle  The firmware allocated handle for this image.
  @param[in] SystemTable  A pointer to the EFI System Table.

  @retval EFI_SUCCESS  The BGRT logo was displayed.
  @retval Others       The BGRT could not be parsed or displayed.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                                     Status;
  EFI_ACPI_6_6_BOOT_GRAPHICS_RESOURCE_TABLE      *Bgrt;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"BIOSHomeWork1: Parse and display BGRT logo\n\n");

  Status = LocateBgrt (&Bgrt);
  if (EFI_ERROR (Status)) {
    Print (L"BGRT was not found or is invalid: %r\n", Status);
    return Status;
  }

  Status = DisplayBgrtLogo (Bgrt);
  if (EFI_ERROR (Status)) {
    Print (L"BGRT logo display failed: %r\n", Status);
    return Status;
  }

  return EFI_SUCCESS;
}
