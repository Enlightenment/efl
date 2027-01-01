#ifdef HAVE_CONFIG_H
# include "config.h"
#endif /* HAVE_CONFIG_H */

#include <errno.h>
#include <sys/types.h>
#include <direct.h>

#include "evil_private.h"

#undef rename

static int
_evil_rename_errno_get(DWORD error)
{
   switch (error)
     {
      case ERROR_FILE_NOT_FOUND:
      case ERROR_PATH_NOT_FOUND:
      case ERROR_INVALID_NAME:
        return ENOENT;
      case ERROR_ACCESS_DENIED:
      case ERROR_SHARING_VIOLATION:
      case ERROR_LOCK_VIOLATION:
        return EACCES;
      case ERROR_NOT_SAME_DEVICE:
        return EXDEV;
      case ERROR_DIR_NOT_EMPTY:
        return ENOTEMPTY;
      case ERROR_FILENAME_EXCED_RANGE:
        return ENAMETOOLONG;
      case ERROR_DISK_FULL:
        return ENOSPC;
      default:
        return EIO;
     }
}

EVIL_API int
evil_rename(const char *src, const char* dst)
{
   DWORD res;

   res = GetFileAttributes(dst);
   if ((res != 0xffffffff) && (res & FILE_ATTRIBUTE_DIRECTORY))
     {
        if (!RemoveDirectory(dst))
          {
             errno = _evil_rename_errno_get(GetLastError());
             return -1;
          }
     }

   if (MoveFileEx(src, dst, MOVEFILE_REPLACE_EXISTING))
     return 0;

   errno = _evil_rename_errno_get(GetLastError());
   return -1;
}

EVIL_API int
evil_mkdir(const char *dirname, mode_t mode EVIL_UNUSED)
{
   return _mkdir(dirname);
}

