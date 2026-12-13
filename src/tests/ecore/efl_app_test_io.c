#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_BETA_API_SUPPORT
#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

static const char payload[] = "the quick brown fox jumps over the lazy dog";

static void
_copier_done(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eina_Bool *done = data;

   *done = EINA_TRUE;
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* A source set after construction still starts the copy of what it holds. */
EFL_START_TEST(efl_io_test_copier_source_set_after_construction)
{
   Eo *source, *copier;
   Eina_Slice to_write;
   Eina_Bool done = EINA_FALSE;
   Eina_Binbuf *collected;

   source = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
   to_write.mem = payload;
   to_write.len = sizeof(payload) - 1;
   efl_io_writer_write(source, &to_write, NULL);

   copier = efl_add(EFL_IO_COPIER_CLASS, efl_main_loop_get(),
                    efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_DONE,
                                           _copier_done, &done));
   fail_if(!copier);

   efl_io_copier_source_set(copier, source);

   efl_loop_begin(efl_main_loop_get());
   ck_assert(done);

   collected = efl_io_copier_binbuf_steal(copier);
   fail_if(!collected);
   ck_assert_int_eq(eina_binbuf_length_get(collected), sizeof(payload) - 1);
   eina_binbuf_free(collected);

   efl_del(copier);
   efl_del(source);
}
EFL_END_TEST

/* A file that does not exist yet is created by the open flags, not by set. */
EFL_START_TEST(efl_io_test_file_create_new)
{
   char path[PATH_MAX];
   Eina_Slice slice = EINA_SLICE_STR_LITERAL("created");
   Eina_Slice remaining;
   Eo *file;
   Eina_Error err = ENOENT;
   struct stat st;

   snprintf(path, sizeof(path), "%s/efl-io-file-%d.txt",
            eina_environment_tmp_get(), (int)getpid());
   unlink(path);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  err = efl_file_set(efl_added, path),
                  efl_io_file_flags_set(efl_added, O_CREAT | O_WRONLY),
                  efl_io_file_mode_set(efl_added, 0600));
   fail_if(!file);
   ck_assert_int_eq(err, 0);
   ck_assert_int_eq(efl_io_writer_write(file, &slice, &remaining), 0);
   efl_del(file);

   ck_assert_int_eq(stat(path, &st), 0);
   ck_assert_int_eq(st.st_size, (int)slice.len);
   unlink(path);
}
EFL_END_TEST

/* The file is opened by the class itself: the Efl.File mixin must not map it
 * a second time. */
EFL_START_TEST(efl_io_test_file_not_mapped_twice)
{
   char path[PATH_MAX];
   char buf[sizeof(payload)];
   Eina_Rw_Slice rw = { .mem = buf, .len = sizeof(buf) };
   FILE *f;
   Eo *file;

   snprintf(path, sizeof(path), "%s/efl-io-file-map-%d.txt",
            eina_environment_tmp_get(), (int)getpid());
   f = fopen(path, "w");
   fail_if(!f);
   fputs(payload, f);
   fclose(f);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path));
   fail_if(!file);
   ck_assert_ptr_null(efl_file_mmap_get(file));
   ck_assert_int_eq(efl_io_reader_read(file, &rw), 0);
   ck_assert_int_eq(rw.len, sizeof(payload) - 1);
   ck_assert(!memcmp(rw.mem, payload, rw.len));
   efl_del(file);
   unlink(path);
}
EFL_END_TEST

void
efl_app_test_efl_io(TCase *tc)
{
   tcase_add_test(tc, efl_io_test_copier_source_set_after_construction);
   tcase_add_test(tc, efl_io_test_file_create_new);
   tcase_add_test(tc, efl_io_test_file_not_mapped_twice);
}
