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

namespace TestSuite {

/// <summary>The hints of Efl.Canvas.Object, and the colour of a rectangle, are
/// offered as optional constructor parameters.
///
/// Every class below Efl.Canvas.Object gets the hint ones, and hint_align is
/// an alias, which the generator used to turn into a parameter that did not
/// compile. That every class still builds is what compiling this file proves;
/// what it checks at run time is that they are applied, and that a caller who
/// passes only what it did before is unaffected.
/// </summary>
class TestCanvasConstruction
{
    // Its constructor does not name the one of Efl.Canvas.Group, so it calls
    // it with no argument: that compiles while the parent has a default.
    private class GroupWithImplicitBase : Efl.Canvas.Group
    {
        public GroupWithImplicitBase()
        {
        }

        private GroupWithImplicitBase(ConstructingHandle ch) : base(ch)
        {
        }
    }

    private static Efl.Ui.Win NewWin()
    {
        return new Efl.Ui.Win(null, winName: "canvas-construction", accelPreference: "");
    }

    public static void rectangle_with_only_a_parent()
    {
        var win = NewWin();

        var rect = new Efl.Canvas.Rectangle(win);
        Test.AssertNotNull(rect);
        Test.AssertEquals(win.NativeHandle, rect.Parent.NativeHandle);

        // nothing was asked for, so the colour is still the canvas default:
        // an opaque white
        var (r, g, b, a) = rect.Color;
        Test.AssertEquals(255, r);
        Test.AssertEquals(255, a);

        win.Dispose();
    }

    public static void rectangle_with_colour_and_hints()
    {
        var win = NewWin();

        var rect = new Efl.Canvas.Rectangle(win,
                                            colorR: 255, colorG: 0, colorB: 0, colorA: 255,
                                            hintWeightX: 1.0, hintWeightY: 0.5,
                                            hintSizeMin: new Eina.Size2D(10, 20),
                                            hintAlignX: 0.25, hintAlignY: 0.75,
                                            hintFillX: false, hintFillY: true);

        var (r, g, b, a) = rect.Color;
        Test.AssertEquals(255, r);
        Test.AssertEquals(0, g);
        Test.AssertEquals(255, a);

        var (wx, wy) = rect.HintWeight;
        Test.AssertEquals(1.0, wx);
        Test.AssertEquals(0.5, wy);

        Test.AssertEquals(10, rect.HintSizeMin.W);
        Test.AssertEquals(20, rect.HintSizeMin.H);

        var (ax, ay) = rect.HintAlign;
        Test.AssertEquals(0.25, (double)ax);
        Test.AssertEquals(0.75, (double)ay);

        var (fx, fy) = rect.HintFill;
        Test.Assert(!fx);
        Test.Assert(fy);

        win.Dispose();
    }

    public static void other_classes_take_the_hints_too()
    {
        var win = NewWin();

        var poly = new Efl.Canvas.Polygon(win, hintWeightX: 1.0, hintWeightY: 1.0);
        var (wx, wy) = poly.HintWeight;
        Test.AssertEquals(1.0, wx);
        Test.AssertEquals(1.0, wy);

        win.Dispose();
    }

    public static void hint_values_are_given_together()
    {
        var win = NewWin();

        Test.AssertRaises<ArgumentException>(() => new Efl.Canvas.Rectangle(win, hintWeightX: 0.0));
        Test.AssertRaises<ArgumentException>(() => new Efl.Canvas.Rectangle(win, hintFillY: true));
        Test.AssertRaises<ArgumentException>(() => new Efl.Canvas.Rectangle(win, colorR: 255, colorA: 255));

        var rect = new Efl.Canvas.Rectangle(win, hintWeightX: 0.0, hintWeightY: 0.0);
        var (wx, wy) = rect.HintWeight;
        Test.AssertEquals(0.0, wx);
        Test.AssertEquals(0.0, wy);

        win.Dispose();
    }

    public static void canvas_classes_can_still_be_written_without_a_parent()
    {
        // Compiling is the test: these classes took no parent in 1.29. They
        // are not run, a canvas object needs a canvas to live in.
        Func<Efl.Canvas.Group> group = () => new Efl.Canvas.Group();
        Func<Efl.Canvas.Group> subclass = () => new GroupWithImplicitBase();
        Func<Efl.Canvas.Rectangle> rectangle = () => new Efl.Canvas.Rectangle();
        Func<Efl.Canvas.Polygon> polygon = () => new Efl.Canvas.Polygon();
        Func<Efl.Canvas.Textblock> textblock = () => new Efl.Canvas.Textblock();
        Test.AssertNotNull(group);
        Test.AssertNotNull(subclass);
        Test.AssertNotNull(rectangle);
        Test.AssertNotNull(polygon);
        Test.AssertNotNull(textblock);
    }

    public static void image_keeps_its_positional_parameters()
    {
        var win = NewWin();

        // file and key were the parameters of the 1.29 constructor, so they
        // stay right after the parent, and the hints are named behind them
        var image = new Efl.Canvas.Image(win, null, null, hintWeightX: 1.0, hintWeightY: 0.0);
        Test.AssertNotNull(image);
        var (wx, wy) = image.HintWeight;
        Test.AssertEquals(1.0, wx);
        Test.AssertEquals(0.0, wy);

        win.Dispose();
    }

    public static void window_keeps_its_own_positional_parameters()
    {
        // what is declared on the class itself still comes right after the
        // parent, so a caller that passes it positionally compiles as before
        var win = new Efl.Ui.Win(null, "canvas-construction", style: "", accelPreference: "");
        Test.AssertNotNull(win);
        Test.AssertEquals("canvas-construction", win.WinName);
        win.Dispose();
    }
}

}
