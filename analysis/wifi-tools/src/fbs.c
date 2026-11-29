/* Enumerate DRM framebuffers and print geometry. */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
int main(void){
  int fd=open("/dev/dri/card0",O_RDWR);
  if(fd<0){perror("open");return 1;}
  for(int id=1;id<300;id++){
    drmModeFBPtr f=drmModeGetFB(fd,id);
    if(!f) continue;
    printf("fb %d: %ux%u pitch=%u bpp=%u depth=%u handle=%u\n",id,f->width,f->height,f->pitch,f->bpp,f->depth,f->handle);
    drmModeFreeFB(f);
  }
  close(fd);return 0;
}
