/* Check what format modifier GBM picks for a 1080x2400 BO on mtk_drm. */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <gbm.h>
int main(void){
  int fd=open("/dev/dri/card0",O_RDWR);
  if(fd<0){perror("open");return 1;}
  struct gbm_device *gbm=gbm_create_device(fd);
  if(!gbm){printf("no gbm\n");return 2;}
  printf("gbm backend: %s\n",gbm_device_get_backend_name(gbm));
  struct gbm_bo *bo=NULL;
  unsigned flags_arr[]={GBM_BO_USE_SCANOUT|GBM_BO_USE_RENDERING, GBM_BO_USE_RENDERING, GBM_BO_USE_SCANOUT, GBM_BO_USE_LINEAR, GBM_BO_USE_RENDERING|GBM_BO_USE_LINEAR, 0};
  const char* names[]={"SCANOUT|REND","REND","SCANOUT","LINEAR","REND|LINEAR","0"};
  for(int i=0;i<6;i++){
    struct gbm_bo*b=gbm_bo_create(gbm,1080,2400,GBM_FORMAT_XRGB8888,flags_arr[i]);
    union gbm_bo_handle h=b?gbm_bo_get_handle(b):(union gbm_bo_handle){.u32=0};
    printf("flags=%s handle=%u\n",names[i],h.u32);
    if(b)gbm_bo_destroy(b);
  }
  bo=gbm_bo_create(gbm,1080,2400,GBM_FORMAT_XRGB8888,GBM_BO_USE_SCANOUT|GBM_BO_USE_RENDERING);
  if(!bo){printf("bo create failed\n");return 3;}
  union gbm_bo_handle h=gbm_bo_get_handle(bo); printf("bo modifier=0x%llx fd=%d stride=%u handle.u32=%u\n",(unsigned long long)gbm_bo_get_modifier(bo),gbm_bo_get_fd(bo),gbm_bo_get_stride(bo),h.u32);
  gbm_bo_destroy(bo); gbm_device_destroy(gbm); close(fd); return 0;
}
