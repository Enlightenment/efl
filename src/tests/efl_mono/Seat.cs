/*
 * Copyright 2026 by its authors. See AUTHORS.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
using System;
using System.Linq;

namespace TestSuite {

/// <summary>Multi-seat input, stable in 1.30.
///
/// A window's canvas has one seat, so what is checked is that the per-seat
/// API answers coherently about it from C#. Two seats behaving independently
/// is tested on the canvas itself, in the evas suite.
/// </summary>
class TestSeat
{
    private static Efl.Ui.Win NewWin()
    {
        return new Efl.Ui.Win(null, winName: "seat", accelPreference: "");
    }

    public static void canvas_has_a_default_seat()
    {
        var win = NewWin();

        var seat = win.SeatDefault;
        Test.AssertNotNull(seat);
        Test.AssertEquals(Efl.Input.DeviceType.Seat, seat.DeviceType);

        var seats = win.Seats().ToList();
        Test.AssertEquals(1, seats.Count);
        Test.AssertEquals(seat.NativeHandle, seats[0].NativeHandle);

        // the id a seat has is the id it is found by, both unsigned
        Test.AssertEquals(seat.NativeHandle, win.GetSeat(seat.SeatId).NativeHandle);
        Test.AssertNull(win.GetSeat(uint.MaxValue));

        win.Dispose();
    }

    public static void focus_is_per_seat()
    {
        var win = NewWin();
        var btn = new Efl.Ui.Button(win);
        win.Content = btn;

        var seat = win.SeatDefault;

        Test.Assert(!btn.CheckSeatFocus(seat));
        Test.Assert(btn.AddSeatFocus(seat));
        Test.Assert(btn.CheckSeatFocus(seat));
        Test.Assert(btn.DelSeatFocus(seat));
        Test.Assert(!btn.CheckSeatFocus(seat));

        win.Dispose();
    }

    public static void pointer_mode_is_per_device()
    {
        var win = NewWin();
        var btn = new Efl.Ui.Button(win);

        Test.AssertEquals(Efl.Input.ObjectPointerMode.AutoGrab, btn.PointerMode);
        Test.Assert(btn.SetPointerMode(Efl.Input.ObjectPointerMode.NoGrab));
        Test.AssertEquals(Efl.Input.ObjectPointerMode.NoGrab, btn.PointerMode);

        Test.Assert(btn.SetPointerModeByDevice(null, Efl.Input.ObjectPointerMode.AutoGrab));
        Test.AssertEquals(Efl.Input.ObjectPointerMode.AutoGrab,
                          btn.GetPointerModeByDevice(null));

        win.Dispose();
    }
}

}
