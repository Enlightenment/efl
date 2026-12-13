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

// Overriding a property.
//
// A property generated from a .eo file is a plain C# property, and it is not
// virtual: what it does is call an accessor pair, and those are what a derived
// class overrides. They are protected, so they stay out of the way of anyone
// using the class while remaining available to anyone deriving from it.
//
//     public double Duration {
//         get { return GetDuration(); }
//         set { SetDuration(value); }
//     }
//
// Overriding GetDuration is what changes what Duration answers, for C# callers
// and for EFL itself: this file lives in its own assembly, which is the point
// of it being here rather than in the test suite.

using System;

// An animation that refuses to be longer than a second, however it is set.
public class CappedAnimation : Efl.Canvas.Animation
{
    public CappedAnimation(Efl.Object parent = null)
        : base(parent)
    {
    }

    private const double Cap = 1.0;

    protected override void SetDuration(double sec)
    {
        base.SetDuration(Math.Min(sec, Cap));
    }

    protected override double GetDuration()
    {
        return Math.Min(base.GetDuration(), Cap);
    }
}

public static class PropertyOverrideExample
{
    public static void Main()
    {
        Eina.Config.Init();
        Efl.Eo.Config.Init();

        var anim = new CappedAnimation();

        anim.Duration = 0.25;
        Console.WriteLine($"asked for 0.25, got {anim.Duration}");

        anim.Duration = 10.0;
        Console.WriteLine($"asked for 10.0, got {anim.Duration}");

        if (anim.Duration > 1.0)
        {
            throw new Exception("the override did not take");
        }

        anim.Dispose();
    }
}
