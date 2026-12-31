using System;
using System.IO;
using System.Text;

namespace SonicConvert;

internal static class WaveOutput
{
    // Stream interleaved unsigned PCM bytes. The byte count already includes every channel.
    public static void Write(Stream destination, int rate, int channels, Action<Stream> render)
    {
        if (!destination.CanSeek || !destination.CanWrite || rate <= 0 || channels is not (1 or 2 or 4))
            throw new ArgumentException("Invalid WAV stream or format.");
        long start = destination.Position;
        using var w = new BinaryWriter(destination, Encoding.ASCII, leaveOpen: true);
        w.Write("RIFF"u8); w.Write(0u); w.Write("WAVEfmt "u8); w.Write(16u);
        w.Write((ushort)1); w.Write((ushort)channels); w.Write((uint)rate);
        w.Write(checked((uint)rate * (uint)channels)); w.Write((ushort)channels); w.Write((ushort)8);
        w.Write("data"u8); w.Write(0u); w.Flush();
        long dataStart = destination.Position;
        render(destination);
        long count = destination.Position - dataStart;
        if (count < 0 || count % channels != 0) throw new InvalidDataException("PCM data does not contain whole channel frames.");
        if (count + (count & 1) + 36 > uint.MaxValue) throw new IOException("PCM exceeds classic RIFF/WAV size limit; RF64 is not supported.");
        if ((count & 1) != 0) destination.WriteByte(0);
        long end = destination.Position;
        destination.Position = start + 4; w.Write(checked((uint)(end - start - 8)));
        destination.Position = dataStart - 4; w.Write(checked((uint)count));
        w.Flush(); destination.Position = end;
    }
}
