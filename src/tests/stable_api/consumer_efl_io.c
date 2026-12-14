/* Stable-API consumer gate: the Efl.Io family.
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the headers are seen the way
 * an application that never opted into the beta API sees them. See the README
 * in this directory.
 *
 * Efl.Io.Reader, Efl.Io.Writer and Efl.Io.Closer are stable, so the classes
 * implementing them have to be reachable from this view too. The file names
 * every class of the family, so that one of them going back to beta fails to
 * build.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Core.h>

/* The class getters are declared EWAPI, that is, weak, so their addresses are
 * collected rather than asserted -- see the README. What is being tested is
 * that each name is declared at all in this view of the headers.
 */
static const void * volatile classes[] = {
   /* in-memory */
   (const void *) efl_io_buffer_class_get,
   (const void *) efl_io_queue_class_get,
   /* the two mixins that give position and size to the above */
   (const void *) efl_io_sizer_mixin_get,
   (const void *) efl_io_positioner_mixin_get,
   /* fds, and the loop object that watches one */
   (const void *) efl_loop_fd_class_get,
   (const void *) efl_io_reader_fd_mixin_get,
   (const void *) efl_io_writer_fd_mixin_get,
   (const void *) efl_io_closer_fd_mixin_get,
   (const void *) efl_io_sizer_fd_mixin_get,
   (const void *) efl_io_positioner_fd_mixin_get,
   /* the concrete streams */
   (const void *) efl_io_file_class_get,
   (const void *) efl_io_stdin_class_get,
   (const void *) efl_io_stdout_class_get,
   (const void *) efl_io_stderr_class_get,
   /* and what links any two of them */
   (const void *) efl_io_copier_class_get,
   (const void *) efl_io_buffered_stream_class_get,
};

/* Not called. It is here so that the calls below are compiled: a class getter
 * being declared says nothing about the methods, and the methods are the part
 * an application uses.
 */
static void
never_called(Eo *io, Eo *copier)
{
   Eina_Slice ro = { 0, { NULL } };
   Eina_Rw_Slice rw = { 0, { NULL } };

   /* the stable interfaces, on a stable object */
   efl_io_reader_read(io, &rw);
   efl_io_writer_write(io, &ro, NULL);
   efl_io_closer_close(io);

   /* what the promotion added under them */
   efl_io_sizer_resize(io, 32);
   efl_io_positioner_seek(io, 0, EFL_IO_POSITIONER_WHENCE_START);
   efl_io_buffer_preallocate(io, 32);
   eina_binbuf_free(efl_io_buffer_binbuf_steal(io));

   efl_io_copier_source_set(copier, io);
   efl_io_copier_destination_set(copier, io);
   efl_io_copier_flush(copier, EINA_TRUE, EINA_TRUE);
}

int
main(void)
{
   (void) classes;
   (void) never_called;

   return 0;
}
