#!/bin/sh
# Present the Xvfb/Plasma desktop on the physical panel using Vulkan
# (PanVK kbase) instead of X11+glamor/xfbmirror. No GLX, GBM or Mesa GL.
# Must be the first opener of /dev/dri/card0 so it becomes DRM master.
export DISPLAY=:0
export HOME=/root
nohup gpu-run /usr/local/sbin/vkomp-drm :0 10000000 drm > /var/log/vkomp-drm.log 2>&1 &
sleep 6
if ! pgrep -f "vkomp-drm :0" >/dev/null 2>&1; then
    # Fall back to the proven X11 mirror if Vulkan compositing fails.
    /usr/local/sbin/xfbmirror :0 > /var/log/xfbmirror.log 2>&1 &
fi
