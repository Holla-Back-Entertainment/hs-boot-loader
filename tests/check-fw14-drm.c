#include "screen.h"
#include <drm/drm.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int portrait, dirty, kept;
int __real_open(const char *,int,...);
int __wrap_open(const char *path,int flags,...) {
    if (strcmp(path,"/dev/dri/card1")) {errno=ENOENT;return -1;}
    return __real_open("/dev/zero",flags);
}
int __wrap_ioctl(int fd,unsigned long op,...) {
    (void)fd;
    va_list ap;va_start(ap,op);
    if(op==DRM_IOCTL_SET_MASTER || op==DRM_IOCTL_DROP_MASTER) {va_end(ap);return 0;}
    void *arg=va_arg(ap,void*);va_end(ap);
    if(op==DRM_IOCTL_MODE_GETRESOURCES) {
        struct drm_mode_card_res *r=arg;r->count_crtcs=1;r->count_connectors=1;
        *(uint32_t*)(uintptr_t)r->crtc_id_ptr=31;*(uint32_t*)(uintptr_t)r->connector_id_ptr=55;
    } else if(op==DRM_IOCTL_MODE_GETCONNECTOR) {
        struct drm_mode_get_connector *c=arg;
        if(c->modes_ptr) {
            assert(c->count_props==0);
            struct drm_mode_modeinfo *m=(void*)(uintptr_t)c->modes_ptr;
            m[0]=(struct drm_mode_modeinfo){.hdisplay=portrait?240:320,.vdisplay=portrait?320:240};
            *(uint32_t*)(uintptr_t)c->encoders_ptr=27;
        }
        c->connection=1;c->count_modes=1;c->count_encoders=1;c->count_props=2;
    } else if(op==DRM_IOCTL_MODE_GETENCODER) {
        ((struct drm_mode_get_encoder*)arg)->possible_crtcs=1;
    } else if(op==DRM_IOCTL_MODE_CREATE_DUMB) {
        struct drm_mode_create_dumb *d=arg;d->pitch=d->width*4;d->size=d->pitch*d->height;d->handle=4;
    } else if(op==DRM_IOCTL_MODE_ADDFB2) ((struct drm_mode_fb_cmd2*)arg)->fb_id=32;
    else if(op==DRM_IOCTL_MODE_SETCRTC) assert(((struct drm_mode_crtc*)arg)->crtc_id==31);
    else if(op==DRM_IOCTL_MODE_DIRTYFB) dirty++;
    else if(op==DRM_IOCTL_MODE_CLOSEFB) {
        struct drm_mode_closefb *request=arg;assert(request->fb_id==32 && !request->pad);kept++;
    }
    else assert(op==DRM_IOCTL_MODE_MAP_DUMB);
    return 0;
}
int main(void) {
    for (portrait=0;portrait<2;portrait++) {
        struct screen s;assert(screen_open(&s)==0);assert(s.portrait==portrait);
        assert(s.stride==(portrait?240:320));screen_close(&s);
    }
    assert(dirty==2);
    struct screen s;
    assert(screen_open(&s)==0);
    assert(screen_keep_frame(&s)==0);
    assert(!s.ok && s.fd==-1 && s.px==NULL);
    assert(kept==1 && dirty==2);
    return 0;
}
