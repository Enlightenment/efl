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
using System.Runtime.InteropServices;

namespace TestSuite {

/// <summary>The Efl.Io stream family: Buffer, Queue, File and Copier, used
/// through Efl.Io.Reader, Efl.Io.Writer and Efl.Io.Closer.
/// </summary>

class TestEflIo
{
    private static byte[] payload = System.Text.Encoding.ASCII.GetBytes(
        "the quick brown fox jumps over the lazy dog");

    private static Eina.Slice SliceOf(GCHandle pin, int length)
    {
        return new Eina.Slice(pin.AddrOfPinnedObject(), (UIntPtr)length);
    }

    public static void buffer_round_trip()
    {
        var buffer = new Efl.Io.Buffer(null);
        var pin = GCHandle.Alloc(payload, GCHandleType.Pinned);

        try
        {
            Eina.Slice remaining = new Eina.Slice();
            Eina.Slice outgoing = SliceOf(pin, payload.Length);
            buffer.Write(ref outgoing, ref remaining);
            Test.AssertEquals((int)buffer.Size, payload.Length);
            Test.Assert(buffer.CanRead);

            byte[] scratch = new byte[payload.Length];
            var scratchPin = GCHandle.Alloc(scratch, GCHandleType.Pinned);
            try
            {
                var into = new Eina.RwSlice(scratchPin.AddrOfPinnedObject(),
                                            (UIntPtr)scratch.Length);
                buffer.Read(ref into);
                Test.AssertEquals((int)into.Len, payload.Length);
            }
            finally
            {
                scratchPin.Free();
            }

            for (int i = 0; i < payload.Length; i++)
                Test.AssertEquals<byte>(scratch[i], payload[i]);

            // everything has been read, so the reader is at the end of stream
            Test.Assert(buffer.IsEos);
        }
        finally
        {
            pin.Free();
            buffer.Dispose();
        }
    }

    public static void buffer_seek()
    {
        var buffer = new Efl.Io.Buffer(null);
        var pin = GCHandle.Alloc(payload, GCHandleType.Pinned);

        try
        {
            Eina.Slice remaining = new Eina.Slice();
            Eina.Slice outgoing = SliceOf(pin, payload.Length);
            buffer.Write(ref outgoing, ref remaining);

            // the whole buffer stays addressable behind the read position
            Test.AssertEquals((int)buffer.Slice.Len, payload.Length);

            byte[] scratch = new byte[8];
            var scratchPin = GCHandle.Alloc(scratch, GCHandleType.Pinned);
            try
            {
                var into = new Eina.RwSlice(scratchPin.AddrOfPinnedObject(),
                                            (UIntPtr)scratch.Length);
                buffer.Read(ref into);

                buffer.Seek(0, Efl.Io.PositionerWhence.Start);

                into = new Eina.RwSlice(scratchPin.AddrOfPinnedObject(),
                                        (UIntPtr)scratch.Length);
                buffer.Read(ref into);
                Test.AssertEquals((int)into.Len, scratch.Length);
            }
            finally
            {
                scratchPin.Free();
            }

            for (int i = 0; i < scratch.Length; i++)
                Test.AssertEquals<byte>(scratch[i], payload[i]);
        }
        finally
        {
            pin.Free();
            buffer.Dispose();
        }
    }

    /// <summary>A queue hands each byte out once and does not keep it.</summary>
    public static void queue_streams()
    {
        var queue = new Efl.Io.Queue(null);
        var pin = GCHandle.Alloc(payload, GCHandleType.Pinned);

        try
        {
            Test.Assert(!queue.CanRead);

            Eina.Slice remaining = new Eina.Slice();
            Eina.Slice outgoing = SliceOf(pin, payload.Length);
            queue.Write(ref outgoing, ref remaining);
            Test.Assert(queue.CanRead);
            Test.AssertEquals((int)queue.Usage, payload.Length);

            byte[] scratch = new byte[payload.Length];
            var scratchPin = GCHandle.Alloc(scratch, GCHandleType.Pinned);
            try
            {
                var into = new Eina.RwSlice(scratchPin.AddrOfPinnedObject(),
                                            (UIntPtr)scratch.Length);
                queue.Read(ref into);
                Test.AssertEquals((int)into.Len, payload.Length);
            }
            finally
            {
                scratchPin.Free();
            }

            Test.AssertEquals((int)queue.Usage, 0);
            Test.Assert(!queue.CanRead);
        }
        finally
        {
            pin.Free();
            queue.Dispose();
        }
    }

    /// <summary>A copier drains a reader into memory, and reports it done.
    ///
    /// This also exercises the "data" event, whose payload is an Eina.Slice.
    /// </summary>
    public static void copier_collects_into_a_binbuf()
    {
        var source = new Efl.Io.Buffer(null);
        var pin = GCHandle.Alloc(payload, GCHandleType.Pinned);

        try
        {
            Eina.Slice remaining = new Eina.Slice();
            Eina.Slice outgoing = SliceOf(pin, payload.Length);
            source.Write(ref outgoing, ref remaining);

            bool done = false;
            int seen = 0;

            var copier = new Efl.Io.Copier(Efl.App.AppMain);
            copier.Source = source;
            copier.Done += (object sender, EventArgs e) => {
                done = true;
                Efl.App.AppMain.Quit(new Eina.Value(0));
            };
            copier.Data += (object sender, Efl.Io.CopierDataEventArgs e) => {
                seen += (int)e.Arg.Len;
            };

            Efl.App.AppMain.Begin();

            Test.Assert(done);
            Test.Assert(copier.IsDone);
            Test.AssertEquals(seen, payload.Length);

            var collected = copier.StealBinbuf();
            Test.AssertEquals(collected.Length, payload.Length);
            var bytes = collected.GetBytes();
            for (int i = 0; i < payload.Length; i++)
                Test.AssertEquals<byte>(bytes[i], payload[i]);

            copier.Dispose();
        }
        finally
        {
            pin.Free();
            source.Dispose();
        }
    }
}

}
