/*
 * Filtering a directory listing from C++.
 *
 * Efl.Io.Model decides what becomes a child while the directory is still
 * being walked, which is much cheaper than building every child and hiding
 * most of them afterwards. Both ways of saying so are here: the criteria,
 * which are plain data, and a callback, which is a C++ lambda.
 *
 * The lambda is called from the thread doing the listing, so it reads its
 * arguments and nothing else -- no Eo calls, no main loop. That is the
 * contract on Efl.Io.Filter_Func, and the reason its arguments are two
 * strings and an enum rather than objects.
 *
 * Everything the model is told has to be told during construction, which in
 * C++ is the lambda form of the constructor. A model finalizes with no path
 * by refusing to exist, and the filters are construction-only for the same
 * reason: the listing starts once, and these decide what it looks at.
 */

#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#else
# define EFL_BETA_API_SUPPORT 1
#endif

#include <Eio.hh>
#include <Efl_Ui.hh>
#include <iostream>

using efl::eo::instantiate;

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   std::string path = (argc > 1) ? argv[1] : "/usr/include";

   efl::ui::Win win(instantiate);

   // As data: only the headers, and no dot-entries.
   efl::io::Model declarative(instantiate, win, [&] (efl::io::Model m)
     {
        m.path_set(path);
        m.filter_pattern_set("*.h");
        m.filter_content_set(EFL_IO_LISTING_CONTENT_FILES_ONLY);
        m.hidden_files_visible_set(false);
     });

   std::cout << "pattern: " << declarative.filter_pattern_get() << std::endl;
   std::cout << "files only: "
             << (declarative.filter_content_get() == EFL_IO_LISTING_CONTENT_FILES_ONLY)
             << std::endl;
   std::cout << "hidden visible: " << declarative.hidden_files_visible_get() << std::endl;

   // As code: the same idea, decided per entry, in the listing thread.
   efl::io::Model callback(instantiate, win, [&] (efl::io::Model m)
     {
        m.path_set(path);
        m.children_filter_set([] (efl::eina::string_view, efl::eina::string_view name,
                                  Efl_Io_Entry_Type type)
          {
             return type == EFL_IO_ENTRY_TYPE_FILE && name.size() > 2;
          });
     });

   std::cout << "callback installed on " << callback.path_get() << std::endl;

   return 0;
}
ELM_MAIN()
