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

## Progress 2026-12-02
Using v5.10 Panfrost + `compat.h` shims, all C source files now compile against
the vendor 4.14 tree. Shim categories added:
- `const.h` include-order fix (`-include uapi/linux/const.h`)
- `DRM_DEBUG`/`DRM_INFO`, `drm_dev_put`, `drm_gem_objects_lookup`,
  `SZ_4G`, `drm_syncobj_find_fence` arg count
- fake `dma-resv` and `drm_gem_object_funcs` types (4.14 lacks reservation
  objects and per-object GEM funcs)
- `devm_clk_get_optional`, `dev_pm_domain_attach_by_name`, `DEVFREQ_GOV_SIMPLE_ONDEMAND`
- `dma_map_sgtable`, `dma_unmap_sgtable`, `for_each_sgtable_dma_sg`

Only `scripts/mod/modpost` (host tool) was still being built; once present,
`panfrost.ko` should link.

**Runtime caveat:** the reservation-object shims are no-ops, so GEM fence
synchronization will not work. This may still be sufficient for a simple
compositor that submits one job at a time.

## Result 2026-12-02: module builds but cannot load
- `panfrost.ko` (2.3 MB) successfully built against vendor 4.14 with v5.10
  Panfrost sources + `compat.h` shims. Build tools: local gcc-12 cross
  toolchain, hand-built `scripts/mod/modpost`, generated elfconfig/offsets.
- However `/proc/kallsyms` on the running vendor kernel has **no**
  `drm_sched_*` symbols and the vendor 4.14 source has no `drivers/gpu/drm/scheduler`.
  Panfrost requires the DRM GPU scheduler, so the module cannot load.
- Backporting Panfrost therefore also requires backporting the DRM scheduler
  subsystem — a substantially larger kernel project than the 9 API shims.

This path is not viable as a quick win. The mainline kernel path is blocked by
the bootloader refusing generic `Image` builds; the vendor kernel path is
blocked by missing DRM scheduler/reservation-object infrastructure.
