using NAudio.Wave;
using Module = SonicArranger.SonicArrangerFile;
using Replay = SonicArranger.Stream;
using System.Security.Cryptography;

namespace SonicPlayer;

internal sealed record RenderSettings(int Song, int Rate, bool Stereo, bool Pal, bool Filter, bool Interpolate)
{
    public int Channels => Stereo ? 2 : 1;
    public Replay Create(Module module) => new(module, Song, (uint)Rate,
        Stereo ? Replay.ChannelMode.Stereo : Replay.ChannelMode.Mono, Filter, Pal, Interpolate);
}

// Read one second at a time, exactly like SonicConvert's renderer. NAudio may ask
// for smaller or differently sized buffers; preserve all unused PCM between calls.
// Signed PCM8 is expanded to PCM16 without changing the engine's sample values.
internal sealed class PlaybackSource : IWaveProvider
{
    private readonly Func<byte[]?> readChunk;
    private byte[] pending = [];
    private int index;
    private int gain = 100;
    public WaveFormat WaveFormat { get; }
    public int Gain { get => Volatile.Read(ref gain); set => Volatile.Write(ref gain, Math.Clamp(value, 0, 100)); }
    public PlaybackSource(Replay replay, RenderSettings settings)
        : this(() => replay.EndOfStream ? null : replay.ReadSigned(1000, false), settings) { }

    internal PlaybackSource(Func<byte[]?> readChunk, RenderSettings settings)
    {
        this.readChunk = readChunk;
        WaveFormat = new WaveFormat(settings.Rate, 16, settings.Channels);
    }
    public int Read(byte[] buffer, int offset, int count)
    {
        if (count % WaveFormat.BlockAlign != 0) throw new ArgumentException("Output buffer is not frame aligned.");
        int written = 0;
        int volume = Gain;
        while (written < count)
        {
            if (index == pending.Length)
            {
                pending = readChunk() ?? [];
                index = 0;
                if (pending.Length == 0) break;
                if (pending.Length % WaveFormat.Channels != 0) throw new InvalidDataException("Replay returned a partial PCM frame.");
            }
            int take = Math.Min((count - written) / 2, pending.Length - index);
            for (int i = 0; i < take; i++)
            {
                int sample = unchecked((sbyte)pending[index++]) * 256 * volume / 100;
                buffer[offset + written++] = unchecked((byte)sample);
                buffer[offset + written++] = unchecked((byte)(sample >> 8));
            }
        }
        return written;
    }
}

internal static class ModuleIO
{
    public static Module Load(string path)
    {
        using var file = File.OpenRead(path);
        var module = new Module(file, leaveOpen: true);
        if (module.Songs is not { Length: > 0 } || module.Voices is not { Length: > 0 } || module.Voices.Length % 4 != 0)
            throw new InvalidDataException("No playable song / incomplete four-voice position table.");
        return module;
    }

    public static string Kind(string path)
    {
        using var file = File.OpenRead(path);
        Span<byte> header = stackalloc byte[4]; file.ReadExactly(header);
        return header.SequenceEqual("SOAR"u8) ? "Editable SOAR" : header.SequenceEqual(new byte[] {0,0,0,40}) ? "Raw packed SA" : "Packed / player-prefixed SA";
    }

    public sealed record Digest(long Frames, string Hash);
    public static Digest RenderDigest(string path, RenderSettings settings, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        var replay = settings.Create(Load(path));
        using var hash = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        long frames = 0;
        while (!replay.EndOfStream)
        {
            token.ThrowIfCancellationRequested();
            var pcm = replay.ReadSigned(1000, false);
            if (pcm.Length == 0) break;
            if (pcm.Length % settings.Channels != 0) throw new InvalidDataException("Partial PCM frame.");
            hash.AppendData(pcm);
            frames += pcm.Length / settings.Channels;
            if (frames > 3600L * settings.Rate) throw new InvalidDataException("Comparison exceeded one hour of rendered audio.");
        }
        if (frames == 0) throw new InvalidDataException("No audio was rendered.");
        return new(frames, Convert.ToHexString(hash.GetHashAndReset()));
    }
}
