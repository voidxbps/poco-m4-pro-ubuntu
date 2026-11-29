/* Test DRM dumb buffer + FB creation paths on mtk_drm. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <xf86drm.h>
#include <drm_fourcc.h>
#include <xf86drmMode.h>
int main(void){
  int fd=open("/dev/dri/card0",O_RDWR);
  if(fd<0){perror("open");return 1;}
  struct drm_mode_create_dumb c; memset(&c,0,sizeof c);
  c.width=1080;c.height=2400;c.bpp=32;
  int r=drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&c);
  printf("CREATE_DUMB rc=%d size=%u pitch=%u handle=%u\n",r,c.size,c.pitch,c.handle);
  if(r) return 2;
  uint32_t fb=0;
  r=drmModeAddFB(fd,1080,2400,24,32,c.pitch,c.handle,&fb);
  printf("AddFB rc=%d errno=%d fb=%u\n",r,errno,fb);
  uint32_t h[4]={c.handle,0,0,0},p[4]={c.pitch,0,0,0},o[4]={0};
  r=drmModeAddFB2(fd,1080,2400,DRM_FORMAT_XRGB8888,h,p,o,&fb,0);
  printf("AddFB2 rc=%d errno=%d fb=%u\n",r,errno,fb);
  // ARGB8888 with linear modifier
  uint64_t mods[4]={DRM_FORMAT_MOD_LINEAR,0,0,0};
  r=drmModeAddFB2WithModifiers(fd,1080,2400,DRM_FORMAT_ARGB8888,h,p,o,mods,&fb,0);
  printf("AddFB2Mod ARGB8888 rc=%d errno=%d fb=%u\n",r,errno,fb);
  r=drmModeAddFB2WithModifiers(fd,1080,2400,DRM_FORMAT_XRGB8888,h,p,o,mods,&fb,0);
  r=drmModeAddFB2WithModifiers(fd,1080,2400,DRM_FORMAT_XRGB8888,h,p,o,mods,&fb,0);
  printf("AddFB2WithModifiers rc=%d errno=%d fb=%u\n",r,errno,fb);
  return 0;
}
