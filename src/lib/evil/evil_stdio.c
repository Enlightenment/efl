#ifdef HAVE_CONFIG_H
# include "config.h"
#endif /* HAVE_CONFIG_H */

#include <errno.h>
#include <stdlib.h>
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

/* MoveFileEx() denies the access when somebody has dst open, or mapped. A POSIX
 * rename replaces it, and who has it open keeps the old file; NTFS has it since
 * Windows 10 1607:
 * https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/ns-ntifs-_file_rename_information
 * The headers only declare it for a Windows that recent, and EFL can be built
 * for an older one. */
#define EVIL_FILE_RENAME_INFO_EX 22
#define EVIL_RENAME_REPLACE_IF_EXISTS 0x1
#define EVIL_RENAME_POSIX_SEMANTICS 0x2

typedef struct _Evil_Rename_Info Evil_Rename_Info;
struct _Evil_Rename_Info
{
   DWORD flags;
   HANDLE root;
   DWORD name_size;
   WCHAR name[1];
};

static BOOL
_evil_rename_posix(const char *src, const char *dst)
{
   Evil_Rename_Info *info;
   wchar_t *wdst;
   HANDLE h;
   DWORD len;
   BOOL ret = FALSE;

   wdst = evil_char_to_wchar(dst);
   if (!wdst) return FALSE;

   h = CreateFile(src, DELETE,
                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  NULL, OPEN_EXISTING,
                  FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
   if (h == INVALID_HANDLE_VALUE) goto free_wdst;

   len = GetFullPathNameW(wdst, 0, NULL, NULL);
   if (!len) goto close_handle;
   info = calloc(1, sizeof(Evil_Rename_Info) + (len * sizeof(WCHAR)));
   if (!info) goto close_handle;
   info->flags = EVIL_RENAME_REPLACE_IF_EXISTS | EVIL_RENAME_POSIX_SEMANTICS;
   info->name_size = GetFullPathNameW(wdst, len, info->name, NULL) * sizeof(WCHAR);

   ret = SetFileInformationByHandle(h, EVIL_FILE_RENAME_INFO_EX, info,
                                    sizeof(Evil_Rename_Info) + (len * sizeof(WCHAR)));
   free(info);

close_handle:
   CloseHandle(h);
free_wdst:
   free(wdst);
   return ret;
}

EVIL_API int
evil_rename(const char *src, const char* dst)
{
   DWORD res;
   DWORD error;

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

   error = GetLastError();
   if ((error == ERROR_ACCESS_DENIED) && _evil_rename_posix(src, dst))
     return 0;

   errno = _evil_rename_errno_get(error);
   return -1;
}

EVIL_API int
evil_mkdir(const char *dirname, mode_t mode EVIL_UNUSED)
{
   return _mkdir(dirname);
}

