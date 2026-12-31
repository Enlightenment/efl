/* ECTOR - EFL retained mode drawing library
 * Copyright (C) 2014 Cedric Bail
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Ector.h>
#include <software/Ector_Software.h>

#include "ector_suite.h"

EFL_START_TEST(ector_init_simple)
{
}
EFL_END_TEST

/* libector alone must bring in libefl: a shape renderer implements its
 * interfaces, and this test makes no call of its own into it. */
EFL_START_TEST(ector_init_shape_renderer)
{
   Ector_Surface *surface;
   Ector_Renderer *shape;

   surface = efl_add_ref(ECTOR_SOFTWARE_SURFACE_CLASS, NULL);
   shape = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_SHAPE_MIXIN);
   ck_assert(shape != NULL);

   efl_unref(shape);
   efl_unref(surface);
}
EFL_END_TEST

void
ector_test_init(TCase *tc)
{
   tcase_add_test(tc, ector_init_simple);
   tcase_add_test(tc, ector_init_shape_renderer);
}
