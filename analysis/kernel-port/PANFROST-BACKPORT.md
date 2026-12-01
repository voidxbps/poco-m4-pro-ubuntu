# Panfrost backport to vendor 4.14 (in progress)

Goal: build upstream Panfrost as an external module for the vendor
`4.14.186-perf-g53519c057ebf` kernel, avoiding a full kernel replacement (the
bootloader refuses generic mainline `Image` builds on fleur).

## Environment (host)
- Cross toolchain extracted to `/tmp/opencode/a64tools/root/usr/bin`
  (gcc-12-aarch64-linux-gnu + cpp + libgcc + binutils).
- Vendor kernel source copied to `/tmp/opencode/kbuild`, configured with the
  device's `/proc/config.gz` via `make ARCH=arm64 olddefconfig`.
- v5.10 kernel source at `/tmp/opencode/linux510` (Panfrost with Valhall/G57
  support, much closer to 4.14 than 7.4).

## Build command
```
cd /tmp/opencode/kbuild
make ARCH=arm64 CROSS_COMPILE=/tmp/opencode/a64tools/root/usr/bin/aarch64-linux-gnu- \
  M=/tmp/opencode/panfrost510 modules
```

## Remaining API gap (9 distinct errors, all in panfrost_drv.c)
1. `DRM_DEBUG` / `DRM_INFO` not defined — vendor DRM 4.14 uses different print macros.
2. `drm_dev_put` absent (4.14 uses `drm_dev_unref`).
3. `drm_gem_objects_lookup` absent (only `drm_gem_object_lookup`).
4. `drm_syncobj_find_fence` has fewer args in 4.14.
5. `struct drm_gem_object` has no `resv` member (no dma-resv in vendor DRM).
6. `SZ_4G` not defined in this kernel's `linux/sizes.h`.
7. `seqcount_ww_mutex_t` unknown (dma-resv header from 5.10 needs newer seqlock).

These are bounded compatibility issues. The next step is to add a small
`compat.h` with shims for 1-6 and either backport `seqcount_ww_mutex_t` or
avoid the dma-resv path. No boot changes are needed until the module builds.
