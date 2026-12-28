/* Stable-API consumer gate: Efl.Canvas.Layout through the C++ binding.
 *
 * Built with -UEFL_BETA_API_SUPPORT, so what this file can name is what a C++
 * application gets without opting in. The layout and its seven part classes
 * went stable in 1.30; this is that statement for C++.
 *
 * Built in a function main() never calls: naming a group does not require a
 * theme to load it from, and what is checked is that the API is declared and
 * links.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Edje.hh>

static void
never_called(void)
{
   efl::canvas::Layout layout(efl::eo::instantiate);

   layout.animated_set(true);
   (void) layout.animated_get();
   (void) layout.layout_load_error_get();
   (void) layout.seat_name_get(nullptr);

   /* A part is a view onto something the layout owns. */
   efl::canvas::Layout_Part part(efl::eo::instantiate);
   efl::eina::string_view state_name;
   double state_val = 0.0;
   part.state_get(state_name, state_val);
   (void) part.part_type_get();
}

int
main(void)
{
   const void * volatile sym = (const void *) never_called;

   (void) sym;

   return 0;
}
