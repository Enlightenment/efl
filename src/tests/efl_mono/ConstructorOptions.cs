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

/// <summary>The construction options of the stable widgets.
///
/// A program passes the parameters of a constructor by position, so the ones
/// 1.29 shipped must stay where they were: the options added in 1.30 carry
/// @since(1.30) in their constructors block, which puts them behind. The first
/// half of this file passes the recorded parameters by position, as a 1.29
/// program does (Label became stable after 1.29, and takes its style first the
/// same way), and has to keep compiling and behaving. The second half passes
/// the new options by name.
/// </summary>
class TestConstructorOptions
{
    private static Efl.Ui.Win NewWin()
    {
        return new Efl.Ui.Win(null, winName: "constructor-options");
    }

    public static void button_keeps_its_positional_style()
    {
        var win = NewWin();

        var plain = new Efl.Ui.Button(win);
        Test.AssertNotNull(plain);

        // the style is the first parameter after the parent, as in 1.29
        var styled = new Efl.Ui.Button(win, "anchor");
        Test.AssertEquals("anchor", styled.Style);

        var named = new Efl.Ui.Button(win, style: "anchor");
        Test.AssertEquals("anchor", named.Style);

        win.Dispose();
    }

    public static void other_widgets_keep_their_positional_parameters()
    {
        var win = NewWin();

        // style only
        var box = new Efl.Ui.Box(win, "default");
        Test.AssertEquals("default", box.Style);
        var image = new Efl.Ui.Image(win, "default");
        Test.AssertEquals("default", image.Style);

        // the layouts take their style first, then the theme added in 1.30
        var label = new Efl.Ui.Label(win, "default");
        Test.AssertEquals("default", label.Style);
        var check = new Efl.Ui.Check(win, "default");
        Test.AssertEquals("default", check.Style);
        var slider = new Efl.Ui.Slider(win, "default");
        Test.AssertEquals("default", slider.Style);

        // the orientation of a separator is the first one
        var separator = new Efl.Ui.Separator(win, Efl.Ui.LayoutOrientation.Horizontal);
        Test.AssertEquals(Efl.Ui.LayoutOrientation.Horizontal, separator.Orientation);

        // a window: name, then style
        var other = new Efl.Ui.Win(null, "constructor-options-other", "default");
        Test.AssertEquals("constructor-options-other", other.WinName);
        Test.AssertEquals("default", other.Style);

        other.Dispose();
        win.Dispose();
    }

    public static void positional_parameters_take_the_new_options_behind_them()
    {
        var win = NewWin();

        var button = new Efl.Ui.Button(win, "anchor", text: "Press");
        Test.AssertEquals("anchor", button.Style);
        Test.AssertEquals("Press", button.Text);

        win.Dispose();
    }

    public static void text_and_disabled_at_construction()
    {
        var win = NewWin();

        var button = new Efl.Ui.Button(win, text: "Press", disabled: true);
        Test.AssertEquals("Press", button.Text);
        Test.Assert(button.Disabled);

        var label = new Efl.Ui.Label(win, text: "Hello");
        Test.AssertEquals("Hello", label.Text);

        var check = new Efl.Ui.Check(win, text: "Option", selected: true);
        Test.AssertEquals("Option", check.Text);
        Test.Assert(check.IsSelected);

        var plain = new Efl.Ui.Button(win);
        Test.Assert(!plain.Disabled);

        win.Dispose();
    }

    public static void orientation_and_range_at_construction()
    {
        var win = NewWin();

        var box = new Efl.Ui.Box(win, orientation: Efl.Ui.LayoutOrientation.Horizontal);
        Test.AssertEquals(Efl.Ui.LayoutOrientation.Horizontal, box.Orientation);

        // the limits are applied before the value, which would be refused
        // against the default ones
        var slider = new Efl.Ui.Slider(win,
                                       orientation: Efl.Ui.LayoutOrientation.Vertical,
                                       rangeLimitsMin: 100.0, rangeLimitsMax: 300.0,
                                       rangeValue: 250.0, rangeStep: 5.0);
        Test.AssertEquals(Efl.Ui.LayoutOrientation.Vertical, slider.Orientation);
        Test.AssertEquals(250.0, slider.RangeValue);
        Test.AssertEquals(5.0, slider.RangeStep);

        win.Dispose();
    }

    public static void the_values_of_a_range_are_given_together()
    {
        var win = NewWin();

        Test.AssertRaises<ArgumentException>(() => new Efl.Ui.Slider(win, rangeLimitsMin: 1.0));
        Test.AssertRaises<ArgumentException>(() => new Efl.Ui.Slider(win, rangeLimitsMax: 1.0));

        win.Dispose();
    }

    public static void content_and_children_at_construction()
    {
        var win = NewWin();

        var content = new Efl.Ui.Box(win);
        var scroller = new Efl.Ui.Scroller(win, content: content);
        Test.AssertEquals(content.NativeHandle, scroller.Content.NativeHandle);

        var first = new Efl.Ui.Box(win);
        var box = new Efl.Ui.Box(win, packEnd: first);
        Test.AssertEquals(1, box.ContentCount());
        Test.AssertEquals(first.NativeHandle, box.GetPackContent(0).NativeHandle);

        var cell = new Efl.Ui.Box(win);
        var table = new Efl.Ui.Table(win, packTableSubobj: cell, packTableCol: 1, packTableRow: 2,
                                     packTableColspan: 1, packTableRowspan: 1);
        Test.AssertEquals(1, table.ContentCount());
        Test.AssertEquals(cell.NativeHandle, table.GetTableContent(1, 2).NativeHandle);

        win.Dispose();
    }

    public static void radio_and_image_options_at_construction()
    {
        var win = NewWin();

        var radio = new Efl.Ui.Radio(win, stateValue: 7, text: "Seven");
        Test.AssertEquals(7, radio.StateValue);
        Test.AssertEquals("Seven", radio.Text);

        var image = new Efl.Ui.Image(win, icon: "folder");
        Test.AssertEquals("folder", image.Icon);

        win.Dispose();
    }

    public static void collection_view_options_at_construction()
    {
        var win = NewWin();

        var factory = new Efl.Ui.ItemFactory<Efl.Ui.ListDefaultItem>(win);
        var model = new Efl.GenericModel(win);
        var view = new Efl.Ui.CollectionView(win, factory: factory, model: model,
                                             selectMode: Efl.Ui.SelectMode.Multi);

        Test.AssertEquals(factory.NativeHandle, view.Factory.NativeHandle);
        Test.AssertEquals(model.NativeHandle, view.Model.NativeHandle);
        Test.AssertEquals(Efl.Ui.SelectMode.Multi, view.SelectMode);

        win.Dispose();
    }

    public static void window_options_at_construction()
    {
        var win = new Efl.Ui.Win(null, "constructor-options-window",
                                 winType: Efl.Ui.WinType.DialogBasic,
                                 autodel: true, autohide: true, text: "Title");
        Test.AssertEquals("constructor-options-window", win.WinName);
        Test.AssertEquals(Efl.Ui.WinType.DialogBasic, win.WinType);
        Test.Assert(win.Autodel);
        Test.Assert(win.Autohide);
        Test.AssertEquals("Title", win.Text);

        var plain = new Efl.Ui.Win(null, "constructor-options-plain");
        Test.AssertEquals(Efl.Ui.WinType.Basic, plain.WinType);
        Test.Assert(!plain.Autodel);
        Test.Assert(!plain.Autohide);

        plain.Dispose();
        win.Dispose();
    }

    public static void window_acceleration_at_construction()
    {
        var win = new Efl.Ui.Win(null, "constructor-options-accel",
                                 accel: Efl.Ui.WinAccel.Hardware,
                                 glDepth: 24, glStencil: 8,
                                 glMsaa: Efl.Ui.WinGlMsaa.Mid);
        Test.AssertEquals(Efl.Ui.WinAccel.Hardware, win.Accel);
        Test.AssertEquals(24, win.GlDepth);
        Test.AssertEquals(8, win.GlStencil);
        Test.AssertEquals(Efl.Ui.WinGlMsaa.Mid, win.GlMsaa);

        var plain = new Efl.Ui.Win(null, "constructor-options-no-accel");
        Test.AssertEquals(Efl.Ui.WinAccel.Default, plain.Accel);
        Test.AssertEquals(0, plain.GlDepth);
        Test.AssertEquals(0, plain.GlStencil);
        Test.AssertEquals(Efl.Ui.WinGlMsaa.None, plain.GlMsaa);

        plain.Dispose();
        win.Dispose();
    }

    public static void text_input_options_at_construction()
    {
        var win = NewWin();

        var textbox = new Efl.Ui.Textbox(win, text: "Typed", editable: false, multiline: true);
        Test.AssertEquals("Typed", textbox.Text);
        Test.Assert(!textbox.Editable);
        Test.Assert(textbox.Multiline);

        win.Dispose();
    }
}

}
