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

/// <summary>The constructors of the layouts as 1.29 shipped them.
///
/// 1.29 gave the constructor of every Efl.Ui.Layout_Base class a parent and a
/// style, in that order. The theme (klass, group, style) became a constructor
/// option in 1.30 and has to come behind the style: a program built against
/// 1.29 that writes new Efl.Ui.Button(win, "anchor") must still set the style,
/// not the theme klass. The signature gate checks the order of the parameters;
/// this checks what a call by position does.
/// </summary>
class TestThemeConstructors
{
    private static Efl.Ui.Win NewWin()
    {
        return new Efl.Ui.Win(null, "theme-constructors");
    }

    public static void button_style_by_position_is_the_style()
    {
        var win = NewWin();
        var plain = new Efl.Ui.Button(win);

        var anchor = new Efl.Ui.Button(win, "anchor");

        Test.AssertEquals("anchor", anchor.Style);
        Test.AssertEquals(plain.Theme.Item1, anchor.Theme.Item1);
        Test.AssertEquals(plain.Theme.Item2, anchor.Theme.Item2);

        win.Dispose();
    }

    public static void style_by_position_leaves_the_theme_klass_alone()
    {
        var win = NewWin();

        CheckStyleIsNotTheme(new Efl.Ui.Bg(win), new Efl.Ui.Bg(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Check(win), new Efl.Ui.Check(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Layout(win), new Efl.Ui.Layout(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Popup(win), new Efl.Ui.Popup(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Radio(win), new Efl.Ui.Radio(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Scroller(win), new Efl.Ui.Scroller(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Slider(win), new Efl.Ui.Slider(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Spin(win), new Efl.Ui.Spin(win, "default"));
        CheckStyleIsNotTheme(new Efl.Ui.Textbox(win), new Efl.Ui.Textbox(win, "default"));

        win.Dispose();
    }

    public static void separator_keeps_its_orientation_before_the_style()
    {
        var win = NewWin();
        var plain = new Efl.Ui.Separator(win, Efl.Ui.LayoutOrientation.Vertical);

        var styled = new Efl.Ui.Separator(win, Efl.Ui.LayoutOrientation.Vertical, "default");

        Test.AssertEquals(Efl.Ui.LayoutOrientation.Vertical, styled.Orientation);
        Test.AssertEquals("default", styled.Style);
        Test.AssertEquals(plain.Theme.Item1, styled.Theme.Item1);

        win.Dispose();
    }

    private static void CheckStyleIsNotTheme(Efl.Ui.LayoutBase plain, Efl.Ui.LayoutBase styled)
    {
        Test.AssertEquals("default", styled.Style);
        Test.AssertEquals(plain.Theme.Item1, styled.Theme.Item1);
    }
}

}
