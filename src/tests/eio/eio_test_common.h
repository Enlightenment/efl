#ifndef _EIO_TEST_COMMON_H
#define _EIO_TEST_COMMON_H

#include <Eina.h>

#define DEFAULT_RIGHTS 0755;
extern unsigned int default_rights;
extern const char *files[];

Eina_Tmpstr* get_full_path(const char* tmpdirname, const char* filename);

Eina_Tmpstr* get_eio_test_file_tmp_dir();

Eina_Tmpstr* create_test_dirs(Eina_Tmpstr *test_dirname);

/* The rights stat() gives for an entry made with these. Windows only keeps
 * whether a file can be written. */
unsigned int eio_test_rights_expected(unsigned int rights, Eina_Bool is_dir);

/* Moves the mtime of a directory ten seconds ahead: eio makes another
 * monitor for a path whose mtime changed since it was last added. */
void eio_test_dir_mtime_bump(const char *dir);

#endif