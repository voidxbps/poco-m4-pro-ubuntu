# Stage 3 inputs: display + GPU register map from vendor `mt6781.dts`

Extracted while the first mainline `Image.gz` build was running.

## GPU (Panfrost target)
Vendor node `mali@13000000`:
- `reg = <0 0x13000000 0 0x4000>`
- interrupts: GIC_SPI 274..278 (GPU, MMU, JOB, ...)

Upstream Panfrost for Valhall (Mali-G57) binds `arm,mali-valhall` /
`arm,mali-midgard` style nodes with clocks/regulators. This node will need a
mainline-compatible rewrite (clock phandles + power domains) before Panfrost
can probe. The mainline config already has `CONFIG_DRM_PANFROST=m`.

## Display pipeline (vendor)
- `dispsys_config@14000000` (0x1000)
- `disp_mutex@14001000`, `disp_ovl0@14005000`, `disp_ovl0_2l@14006000`,
  `disp_rdma0@14007000`, `disp_color0@14009000`, `disp_ccorr0@1400b000`
- `dsi@14013000` (0x1000), GIC_SPI 311
  clocks: `CLK_MM_DSI0`, `CLK_MM_DSI0_DSI_CK_DOMAIN`, `mipi_tx_config0`
- `disp_pwm0@1100e000`

Mainline `mediatek-dsi` supports `mediatek,mt8188-dsi` etc., not
`mediatek,mt6781-dsi`. The DSI binding will need a new `mt6781` compat entry
plus driver data (register layout is close to mt8188 but must be verified).

## Storage (for boot root)
- `msdc0@11230000` (0x10000), `msdc1@11240000`
- `ufshci@11270000` (0x2300) — fleur uses UFS, so this is the critical one.

## Immediate consequence
Even after the kernel image builds, a bootable fleur DTS needs:
1. UFS node + clocks/regulators (rootfs),
2. DSI/PWM panel timings (1080x2400, htotal 1120 / vtotal 2420, 322629 kHz
   from the working xfbmirror configuration),
3. Panfrost GPU node with GPU clocks and `mali` power domain.

These are stage 3 work items; no boot attempts until they compile and the
DTB validates.


## Stage 3 DSI/panel nodes (in progress)
Vendor registers: `mipi_tx_config0` at `0x11c80000` (clock + PHY, 0x1000),
`dsi0` at `0x14013000` (SPI 311). Mainline binding can be reused via
`mediatek,mt8188-dsi` / `mediatek,mt8183-mipi-tx` fallbacks, but the mt6779
mmsys clock header only exposes `CLK_MM_DSI0_MM_CK` (32) and
`CLK_MM_DSI0_IF_CK` (33), not the vendor `CLK_MM_DSI0` names. Clock mapping
must be confirmed before the DSI node is added.
