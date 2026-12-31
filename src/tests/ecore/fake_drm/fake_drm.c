#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/eventfd.h>

#include "fake_drm.h"

#define NO_MASTER -1
#define OTHER_MASTER -2

static int _master = NO_MASTER;
static int _opens = 0;
static int _vblanks_asked = 0;

void
fake_drm_other_master_set(int is_master)
{
   _master = is_master ? OTHER_MASTER : NO_MASTER;
}

int
fake_drm_card_open(void)
{
   int fd = eventfd(0, EFD_CLOEXEC);

   if (fd < 0) return fd;
   _opens++;
   if (_master == NO_MASTER) _master = fd;
   return fd;
}

int
fake_drm_card_opens(void)
{
   return _opens;
}

int
fake_drm_vblanks_asked(void)
{
   return __atomic_load_n(&_vblanks_asked, __ATOMIC_ACQUIRE);
}

int
fake_drm_is_ours(void)
{
   return _master >= 0;
}

/* what follows is the part of libdrm that ecore_x looks up */

int
drmDropMaster(int fd)
{
   if (_master != fd)
     {
        errno = EACCES;
        return -1;
     }
   _master = NO_MASTER;
   return 0;
}

int
drmClose(int fd)
{
   if (_master == fd) _master = NO_MASTER;
   return close(fd);
}

int
drmWaitVBlank(int fd, void *vblank)
{
   (void)fd;
   (void)vblank;
   __atomic_add_fetch(&_vblanks_asked, 1, __ATOMIC_ACQ_REL);
   return 0;
}

int
drmHandleEvent(int fd, void *context)
{
   (void)fd;
   (void)context;
   return 0;
}

void *
drmGetVersion(int fd)
{
   (void)fd;
   return NULL;
}

void
drmFreeVersion(void *version)
{
   (void)version;
}

void *
drmModeGetResources(int fd)
{
   static int resources;

   (void)fd;
   return &resources;
}

void
drmModeFreeResources(void *resources)
{
   (void)resources;
}
