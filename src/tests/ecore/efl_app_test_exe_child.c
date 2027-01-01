/* What the Efl.Exe tests run. It uses nothing of the EFL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
# include <fcntl.h>
# include <io.h>
# include <windows.h>
# define sleep_ms(ms) Sleep(ms)
#else
# include <unistd.h>
# define sleep_ms(ms) usleep((ms) * 1000)
#endif

/* Copies that many bytes of the input. */
static int
_cat(long count)
{
   int c;

   while ((count > 0) && ((c = getchar()) != EOF))
     {
        putchar(c);
        count--;
     }
   return (count == 0) ? 0 : 1;
}

/* Lets the input fill up first, and leaves its size in a file. */
static int
_count(const char *path)
{
   FILE *f;
   char tmp[4096];
   long count = 0;

   sleep_ms(300);
   while (getchar() != EOF) count++;
   snprintf(tmp, sizeof(tmp), "%s.tmp", path);
   f = fopen(tmp, "w");
   if (!f) return 1;
   fprintf(f, "%ld", count);
   fclose(f);
   return rename(tmp, path) ? 1 : 0;
}

int
main(int argc, char **argv)
{
   int i;

#ifdef _WIN32
   _setmode(0, _O_BINARY);
   _setmode(1, _O_BINARY);
#endif
   if (argc < 2) return 1;
   if (!strcmp(argv[1], "args"))
     {
        for (i = 2; i < argc; i++) printf("[%s]\n", argv[i]);
        return 0;
     }
   if (argc < 3) return 1;
   if (!strcmp(argv[1], "getenv"))
     {
        const char *value = getenv(argv[2]);

        printf("%s", value ? value : "");
        return 0;
     }
   if (!strcmp(argv[1], "exit")) return atoi(argv[2]);
   if (!strcmp(argv[1], "sleep"))
     {
        sleep_ms(atoi(argv[2]));
        return 0;
     }
   if (!strcmp(argv[1], "cat")) return _cat(atol(argv[2]));
   if (!strcmp(argv[1], "count")) return _count(argv[2]);
   return 1;
}
