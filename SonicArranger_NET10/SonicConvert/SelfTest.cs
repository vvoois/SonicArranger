using System;
using System.Buffers.Binary;
using System.IO;
using System.Linq;
using System.Text;
using Replay = SonicArranger.Stream;
using Module = SonicArranger.SonicArrangerFile;

namespace SonicConvert;

internal static class SelfTest
{
    static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidDataException("Self-test failed: " + message);
    }

    public static void Run()
    {
        // Independent expected header values, including RIFF padding of odd mono data.
        foreach (int channels in new[] { 1, 2, 4 })
        {
            byte[] data = Enumerable.Range(0, channels * 3).Select(i => (byte)(128 + i)).ToArray();
            using var wav = new MemoryStream();
            WaveOutput.Write(wav, 44100, channels, s => s.Write(data));
            CheckWave(wav.ToArray(), channels, 44100, data);
        }
        Console.WriteLine("PASS: PCM8 WAV headers, mono/stereo/quad and odd-byte padding");

        foreach (bool synth in new[] { false, true })
        {
            byte[] editable = Fixture(synth, packed: false);
            byte[] packed = Fixture(synth, packed: true);
            var a = new Module(new MemoryStream(editable));
            var b = new Module(new MemoryStream(packed));
            Check(a.Songs.Length == 1 && b.Songs.Length == 1, "song tables");
            Check(a.Samples.Length == (synth ? 0 : 1) && b.Samples.Length == a.Samples.Length, "sample tables (including zero samples)");
            using var unpacked = new MemoryStream();
            b.Save(unpacked, true, leaveOpen: true);
            unpacked.Position = 0;
            var c = new Module(unpacked, leaveOpen: true);
            foreach (var mode in new[] { Replay.ChannelMode.Mono, Replay.ChannelMode.Stereo, Replay.ChannelMode.Quad })
            {
                byte[] Render(Module m) => new Replay(m, 0, 8000, mode).ToUnsignedArray();
                byte[] pcm = Render(a);
                Check(pcm.Length != 0 && pcm.Any(v => v != 128), "fixture must produce audible nonzero PCM");
                Check(pcm.SequenceEqual(Render(b)), "packed and editable PCM equivalence");
                Check(pcm.SequenceEqual(Render(c)), "decoded packed to SOAR PCM equivalence");
                using var wav = new MemoryStream();
                WaveOutput.Write(wav, 8000, (int)mode, s => new Replay(b, 0, 8000, mode).WriteUnsignedTo(s));
                CheckWave(wav.ToArray(), (int)mode, 8000, pcm);
            }
            Console.WriteLine($"PASS: {(synth ? "synth-only" : "PCM")} SOAR / raw packed / decoded SOAR in 1, 2 and 4 channels");
        }
        Console.WriteLine("All self-tests passed.");
    }

    static void CheckWave(byte[] wav, int channels, int rate, byte[] pcm)
    {
        ushort U16(int offset) => BinaryPrimitives.ReadUInt16LittleEndian(wav.AsSpan(offset));
        uint U32(int offset) => BinaryPrimitives.ReadUInt32LittleEndian(wav.AsSpan(offset));
        Check(wav.AsSpan(0, 4).SequenceEqual("RIFF"u8) && wav.AsSpan(8, 8).SequenceEqual("WAVEfmt "u8), "RIFF/WAVE signature");
        Check(wav.Length == 44 + pcm.Length + (pcm.Length & 1), "physical length");
        Check(U32(4) == wav.Length - 8 && U32(16) == 16 && U16(20) == 1, "RIFF and format chunk sizes");
        Check(U16(22) == channels && U32(24) == rate && U32(28) == rate * channels && U16(32) == channels && U16(34) == 8, "PCM format");
        Check(wav.AsSpan(36, 4).SequenceEqual("data"u8) && U32(40) == pcm.Length, "data header");
        Check(wav.AsSpan(44, pcm.Length).SequenceEqual(pcm), "PCM bytes");
        if ((pcm.Length & 1) != 0) Check(wav[^1] == 0, "padding byte");
    }

    // Small original test song with one audible track, not third-party music.
    static byte[] Fixture(bool synth, bool packed)
    {
        byte[] Bytes(Action<BinaryWriter> write) { using var ms = new MemoryStream(); using var w = new BinaryWriter(ms); write(w); w.Flush(); return ms.ToArray(); }
        void BE16(BinaryWriter w, int x) { Span<byte> b = stackalloc byte[2]; BinaryPrimitives.WriteUInt16BigEndian(b, (ushort)x); w.Write(b); }
        void BE32(BinaryWriter w, int x) { Span<byte> b = stackalloc byte[4]; BinaryPrimitives.WriteInt32BigEndian(b, x); w.Write(b); }
        void Tag(BinaryWriter w, string s) => w.Write(Encoding.ASCII.GetBytes(s));
        byte[] songs = Bytes(w => { foreach (int x in new[] { 6, 4, 0, 0, 0, 50 }) BE16(w, x); });
        byte[] voices = Bytes(w => { foreach (int addr in new[] { 0, 4, 4, 4 }) { BE16(w, addr); BE16(w, 0); } });
        byte[] notes = new byte[8 * 4]; notes[0] = 49; notes[1] = 1;
        byte[] inst = new byte[152];
        BinaryPrimitives.WriteUInt16BigEndian(inst.AsSpan(0), (ushort)(synth ? 1 : 0));
        BinaryPrimitives.WriteUInt16BigEndian(inst.AsSpan(4), 32);
        BinaryPrimitives.WriteUInt16BigEndian(inst.AsSpan(6), (ushort)(synth ? 0 : 32));
        BinaryPrimitives.WriteUInt16BigEndian(inst.AsSpan(16), 63);
        BinaryPrimitives.WriteUInt16BigEndian(inst.AsSpan(22), 255);
        Encoding.ASCII.GetBytes("Self-test instrument").CopyTo(inst, 122);
        byte[] wave = Enumerable.Range(0, 128).Select(i => (byte)(i % 64 < 32 ? 80 : 176)).ToArray();
        byte[] waves = synth ? wave : Array.Empty<byte>();
        byte[] sample = synth ? Array.Empty<byte>() : wave;
        byte[] samples = Bytes(w => {
            BE32(w, synth ? 0 : 1);
            if (!synth) {
                if (!packed) { BE32(w, 32); BE32(w, 32); Tag(w, "Self-test sample".PadRight(30, '\0')); }
                BE32(w, sample.Length); w.Write(sample);
            }
        });
        return Bytes(w => {
            if (!packed) {
                Tag(w, "SOARV1.0");
                void Chunk(string tag, int count, byte[] data) { Tag(w, tag); BE32(w, count); w.Write(data); }
                Chunk("STBL", 1, songs); Chunk("OVTB", 1, voices); Chunk("NTBL", 8, notes); Chunk("INST", 1, inst);
                Tag(w, "SD8B"); w.Write(samples); Chunk("SYWT", synth ? 1 : 0, waves); Chunk("SYAR", 0, Array.Empty<byte>()); Chunk("SYAF", 0, Array.Empty<byte>());
            } else {
                int next = 40;
                foreach (var part in new[] { songs, voices, notes, inst, waves, Array.Empty<byte>(), Array.Empty<byte>(), samples }) { BE32(w, next); next += part.Length; }
                BE16(w, 0x2144); BE16(w, 0xffff); BE32(w, 0);
                foreach (var part in new[] { songs, voices, notes, inst, waves, samples }) w.Write(part);
                Tag(w, "deadbeef"); BE32(w, 0); w.Write((byte)0);
            }
        });
    }
}
