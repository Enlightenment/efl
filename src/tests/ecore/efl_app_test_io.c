#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
# include <evil_private.h> /* fcntl */
#endif
#include "efl_app_suite.h"
#include "../efl_check.h"

static const char payload[] = "the quick brown fox jumps over the lazy dog";

/* Write into a buffer, then read it back through the stable interfaces. */
EFL_START_TEST(efl_io_test_buffer_round_trip)
{
   Eo *buffer;
   Eina_Slice to_write;
   Eina_Rw_Slice to_read;
   char scratch[sizeof(payload)];

   buffer = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
   fail_if(!buffer);

   to_write.mem = payload;
   to_write.len = sizeof(payload) - 1;
   ck_assert_int_eq(efl_io_writer_write(buffer, &to_write, NULL), 0);
   ck_assert_int_eq(to_write.len, sizeof(payload) - 1);

   ck_assert_int_eq(efl_io_sizer_size_get(buffer), sizeof(payload) - 1);
   ck_assert(efl_io_reader_can_read_get(buffer));

   to_read.mem = scratch;
   to_read.len = sizeof(scratch);
   ck_assert_int_eq(efl_io_reader_read(buffer, &to_read), 0);
   ck_assert_int_eq(to_read.len, sizeof(payload) - 1);
   ck_assert(!memcmp(to_read.mem, payload, to_read.len));
   ck_assert(efl_io_reader_eos_get(buffer));

   efl_del(buffer);
}
EFL_END_TEST

/* Seeking a buffer back to its start reads the same bytes again. */
EFL_START_TEST(efl_io_test_buffer_seek)
{
   Eo *buffer;
   Eina_Slice to_write;
   Eina_Rw_Slice to_read;
   char scratch[8];

   buffer = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
   fail_if(!buffer);
   to_write.mem = payload;
   to_write.len = sizeof(payload) - 1;
   efl_io_writer_write(buffer, &to_write, NULL);

   to_read.mem = scratch;
   to_read.len = sizeof(scratch);
   efl_io_reader_read(buffer, &to_read);
   ck_assert(!memcmp(scratch, payload, sizeof(scratch)));

   ck_assert_int_eq(efl_io_positioner_seek(buffer, 0, EFL_IO_POSITIONER_WHENCE_START), 0);

   to_read.mem = scratch;
   to_read.len = sizeof(scratch);
   ck_assert_int_eq(efl_io_reader_read(buffer, &to_read), 0);
   ck_assert_int_eq(to_read.len, sizeof(scratch));
   ck_assert(!memcmp(scratch, payload, sizeof(scratch)));

   /* The safety check behind this logs an ERR line. */
   ck_assert_int_ne(efl_io_positioner_seek(buffer, 4096, EFL_IO_POSITIONER_WHENCE_START), 0);

   efl_del(buffer);
}
EFL_END_TEST

/* What a queue hands out is consumed: nothing stays queued behind the read. */
EFL_START_TEST(efl_io_test_queue_streams)
{
   Eo *queue;
   Eina_Slice to_write;
   Eina_Rw_Slice to_read;
   char scratch[sizeof(payload)];

   queue = efl_add(EFL_IO_QUEUE_CLASS, efl_main_loop_get());
   fail_if(!queue);
   ck_assert(!efl_io_reader_can_read_get(queue));

   to_write.mem = payload;
   to_write.len = sizeof(payload) - 1;
   ck_assert_int_eq(efl_io_writer_write(queue, &to_write, NULL), 0);
   ck_assert(efl_io_reader_can_read_get(queue));
   ck_assert_int_eq(efl_io_queue_usage_get(queue), sizeof(payload) - 1);

   to_read.mem = scratch;
   to_read.len = sizeof(scratch);
   ck_assert_int_eq(efl_io_reader_read(queue, &to_read), 0);
   ck_assert_int_eq(to_read.len, sizeof(payload) - 1);
   ck_assert_int_eq(efl_io_queue_usage_get(queue), 0);
   ck_assert(!efl_io_reader_can_read_get(queue));

   efl_del(queue);
}
EFL_END_TEST

static void
_copier_done(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eina_Bool *done = data;

   *done = EINA_TRUE;
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* A file copied into a buffer, with the copier doing the work from the loop. */
EFL_START_TEST(efl_io_test_copier_file_to_buffer)
{
   Eo *file, *buffer, *copier;
   char path[PATH_MAX];
   Eina_Bool done = EINA_FALSE;
   Eina_Slice content;
   FILE *f;

   snprintf(path, sizeof(path), "%s/efl-io-copy-%d.txt",
            eina_environment_tmp_get(), (int)getpid());
   f = fopen(path, "w");
   fail_if(!f);
   fputs(payload, f);
   fclose(f);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path));
   fail_if(!file);
   ck_assert_int_eq(efl_io_sizer_size_get(file), sizeof(payload) - 1);

   buffer = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
   fail_if(!buffer);
   copier = efl_add(EFL_IO_COPIER_CLASS, efl_main_loop_get(),
                    efl_io_copier_source_set(efl_added, file),
                    efl_io_copier_destination_set(efl_added, buffer),
                    efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_DONE,
                                           _copier_done, &done));
   fail_if(!copier);

   efl_loop_begin(efl_main_loop_get());
   ck_assert(done);
   ck_assert(efl_io_copier_done_get(copier));

   content = efl_io_buffer_slice_get(buffer);
   ck_assert_int_eq(content.len, sizeof(payload) - 1);
   ck_assert(!memcmp(content.mem, payload, content.len));

   efl_del(copier);
   efl_del(buffer);
   efl_del(file);
   unlink(path);
}
EFL_END_TEST

/* Without a destination the copier keeps what it read. */
EFL_START_TEST(efl_io_test_copier_binbuf_steal)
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
                    efl_io_copier_source_set(efl_added, source),
                    efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_DONE,
                                           _copier_done, &done));
   fail_if(!copier);

   efl_loop_begin(efl_main_loop_get());
   ck_assert(done);

   collected = efl_io_copier_binbuf_steal(copier);
   fail_if(!collected);
   ck_assert_int_eq(eina_binbuf_length_get(collected), sizeof(payload) - 1);
   ck_assert(!memcmp(eina_binbuf_string_get(collected), payload, sizeof(payload) - 1));
   eina_binbuf_free(collected);

   efl_del(copier);
   efl_del(source);
}
EFL_END_TEST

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

/* What is written is what the file holds, ends of lines included. */
EFL_START_TEST(efl_io_test_file_keeps_bytes)
{
   static const char lines[] = "one\ntwo\r\n\x1a three\n";
   Eo *file;
   Eina_Slice to_write = { .mem = lines, .len = sizeof(lines) - 1 };
   Eina_Rw_Slice to_read;
   char path[PATH_MAX], scratch[2 * sizeof(lines)];

   snprintf(path, sizeof(path), "%s/efl-io-bytes-%d.txt",
            eina_environment_tmp_get(), (int)getpid());

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path),
                  efl_io_file_flags_set(efl_added, O_WRONLY | O_CREAT | O_TRUNC),
                  efl_io_file_mode_set(efl_added, 0600));
   fail_if(!file);
   ck_assert_int_eq(efl_io_writer_write(file, &to_write, NULL), 0);
   efl_del(file);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path));
   fail_if(!file);
   ck_assert_int_eq(efl_io_sizer_size_get(file), sizeof(lines) - 1);
   to_read.mem = scratch;
   to_read.len = sizeof(scratch);
   ck_assert_int_eq(efl_io_reader_read(file, &to_read), 0);
   ck_assert_int_eq(to_read.len, sizeof(lines) - 1);
   ck_assert(!memcmp(scratch, lines, sizeof(lines) - 1));
   efl_del(file);
   unlink(path);
}
EFL_END_TEST

/* A program that is started keeps a file open that it inherits: it only gets
 * the ones that are meant for it. */
EFL_START_TEST(efl_io_test_file_close_on_exec)
{
   Eo *file;
   Eina_Tmpstr *path = NULL;
   int fd;

   fd = eina_file_mkstemp("efl_io_close_on_exec_XXXXXX", &path);
   ck_assert_int_ge(fd, 0);
   close(fd);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path));
   ck_assert_ptr_ne(file, NULL);
   ck_assert_int_eq(fcntl(efl_loop_fd_file_get(file), F_GETFD), FD_CLOEXEC);
   efl_del(file);

   file = efl_add(EFL_IO_FILE_CLASS, efl_main_loop_get(),
                  efl_file_set(efl_added, path),
                  efl_io_closer_close_on_exec_set(efl_added, EINA_FALSE));
   ck_assert_ptr_ne(file, NULL);
   ck_assert_int_eq(fcntl(efl_loop_fd_file_get(file), F_GETFD), 0);
   efl_del(file);

   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

void
efl_app_test_efl_io(TCase *tc)
{
   tcase_add_test(tc, efl_io_test_buffer_round_trip);
   tcase_add_test(tc, efl_io_test_buffer_seek);
   tcase_add_test(tc, efl_io_test_queue_streams);
   tcase_add_test(tc, efl_io_test_copier_file_to_buffer);
   tcase_add_test(tc, efl_io_test_copier_binbuf_steal);
   tcase_add_test(tc, efl_io_test_copier_source_set_after_construction);
   tcase_add_test(tc, efl_io_test_file_create_new);
   tcase_add_test(tc, efl_io_test_file_not_mapped_twice);
   tcase_add_test(tc, efl_io_test_file_keeps_bytes);
   tcase_add_test(tc, efl_io_test_file_close_on_exec);
}
