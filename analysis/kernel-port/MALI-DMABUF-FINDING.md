# Mali kbase dma-buf finding (2026-12-02)

Source: `analysis/kbuild/android_kernel_mt6781-fleur-r-oss/drivers/misc/mediatek/gpu/gpu_mali/mali_valhall/mali-r25p0/`

- `drivers/gpu/arm/midgard/mali_kbase_ioctl.h:480`: `KBASE_IOCTL_MEM_IMPORT` (`_IOWR(..., 22, ...)`) exists.
- `mali_base_kernel.h:122-128`: import types are `INVALID`, `UMM` (=2, a file descriptor), `USER_BUFFER` (=3).
- `mali_kbase_mem_linux.c:2020` `kbase_mem_import()`: for `UMM`, it reads an `int fd` and calls `kbase_mem_from_umm()` — so **dma-buf/GEM fd import into GPU memory works**.
- No `dma_buf_export` / `MEM_EXPORT` path exists in this kbase source. PanVK therefore cannot export its GPU allocations to DRM, which explains:
  - `vkGetMemoryFdKHR(DMA_BUF)` -> `VK_ERROR_OUT_OF_HOST_MEMORY`
  - EGL `eglExportDRMImageMESA` / dma-buf export -> segfault
  - `VK_KHR_display` -> 0 displays

Consequence: the only kernel-supported GPU memory bridge on this stack is
**into** the GPU. A true zero-copy compositor must therefore allocate the
framebuffer in DRM/CMA, export it as dma-buf, import it into kbase with
`KBASE_IOCTL_MEM_IMPORT(UMM)`, and render into the resulting GPU VA.

This is a concrete, code-backed path. It does not require replacing the kernel.
