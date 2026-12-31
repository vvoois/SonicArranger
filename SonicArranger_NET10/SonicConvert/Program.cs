using System;
using System.IO;
using System.Linq;
using System.Globalization;
using System.Collections.Generic;
using Replay = SonicArranger.Stream;
using Module = SonicArranger.SonicArrangerFile;

namespace SonicConvert;

internal static class Program
{
    const string BuildName = "SonicConvert 1.11.0 / .NET 10 local port";
    sealed record Options(int Rate = 44100, bool Pal = true, Replay.ChannelMode Channels = Replay.ChannelMode.Mono,
        bool Filter = true, bool Interpolate = false, int Song = 0, int Loops = 0);

    static int Main(string[] args)
    {
        Console.WriteLine(BuildName);
        try
        {
            if (args.Length == 0 || args.Any(a => a is "--help" or "-h" or "/?")) { Usage(); return 0; }
            if (args.Length == 1 && args[0] == "--version") return 0;
            if (args.Length == 1 && args[0] == "--self-test") { SelfTest.Run(); return 0; }
            if (args[0].Equals("dec", StringComparison.OrdinalIgnoreCase))
            {
                if (args.Length != 3) throw new ArgumentException("Usage: SonicConvert dec <input.sa> <output.soar>");
                return Decode(args[1], args[2]);
            }
            if (args[0].Equals("wavs", StringComparison.OrdinalIgnoreCase)) return ConvertDirectory(args.Skip(1).ToArray());
            var (paths, options) = Parse(args);
            if (paths.Count != 2) throw new ArgumentException("Expected exactly two paths: input and output.");
            return Convert(paths[0], paths[1], options);
        }
        catch (Exception ex) { return Error("Arguments / command", ex, 1); }
    }

    static void Usage()
    {
        Console.WriteLine("SonicConvert <input.sa|input.soar> <output.wav> [options]");
        Console.WriteLine("SonicConvert dec <input.sa> <output.soar>");
        Console.WriteLine("SonicConvert wavs <input-directory> <output-directory> [options]");
        Console.WriteLine("SonicConvert --self-test | --version");
        Console.WriteLine(" -n NTSC (default PAL); -r44100 sample rate; -s stereo; -q four channels;");
        Console.WriteLine(" -d disable hardware LPF; -i interpolate; -t0 song index; -l0 additional loops.");
        Console.WriteLine(" WAV uses unsigned 8-bit PCM.");
    }

    static (List<string>, Options) Parse(string[] args)
    {
        var paths = new List<string>(); var o = new Options(); bool stereo = false, quad = false, literal = false;
        foreach (var a in args)
        {
            if (!literal && a == "--") { literal = true; continue; }
            if (literal || !a.StartsWith('-')) { paths.Add(a); continue; }
            int Number(int min, int max)
            {
                if (!int.TryParse(a.AsSpan(2), NumberStyles.None, CultureInfo.InvariantCulture, out int n) || n < min || n > max)
                    throw new ArgumentException($"Invalid option {a}: expected {min}..{max}.");
                return n;
            }
            switch (a)
            {
                case "-s": stereo = true; o = o with { Channels = Replay.ChannelMode.Stereo }; break;
                case "-q": quad = true; o = o with { Channels = Replay.ChannelMode.Quad }; break;
                case "-n": o = o with { Pal = false }; break;
                case "-d": o = o with { Filter = false }; break;
                case "-i": o = o with { Interpolate = true }; break;
                default:
                    if (a.StartsWith("-r", StringComparison.Ordinal)) o = o with { Rate = Number(2000, 200000) };
                    else if (a.StartsWith("-t", StringComparison.Ordinal)) o = o with { Song = Number(0, int.MaxValue) };
                    else if (a.StartsWith("-l", StringComparison.Ordinal)) o = o with { Loops = Number(0, 100) };
                    else throw new ArgumentException($"Unknown option: {a}");
                    break;
            }
        }
        if (stereo && quad) Console.Error.WriteLine($"Warning: both -s and -q specified; last option wins ({o.Channels}). Use only one.");
        return (paths, o);
    }

    static int Error(string stage, Exception ex, int code)
    {
        Console.Error.WriteLine($"ERROR [{stage}] (exit {code})");
        Console.Error.WriteLine(ex.ToString());
        return code;
    }

    static Module Load(string path)
    {
        using var input = File.OpenRead(path);
        Span<byte> header = stackalloc byte[4]; input.ReadExactly(header); input.Position = 0;
        Console.WriteLine($"Input: {Path.GetFullPath(path)} ({input.Length:N0} bytes; {(header.SequenceEqual("SOAR"u8) ? "editable SOAR" : "packed/player-prefixed candidate")})");
        var module = new Module(input, leaveOpen: true);
        Console.WriteLine($"Loaded: {module.Songs?.Length ?? 0} songs, {module.Voices?.Length ?? 0} voices, {module.Notes?.Length ?? 0} notes, {module.Instruments?.Length ?? 0} instruments, {module.Samples?.Length ?? 0} samples");
        return module;
    }

    static void EnsureDifferentPaths(string input, string output)
    {
        var comparison = OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
        if (string.Equals(Path.GetFullPath(input), Path.GetFullPath(output), comparison))
            throw new IOException("Input and output paths must be different.");
    }

    // Write in the destination directory and publish only after closing the successful output.
    static void AtomicWrite(string output, Action<FileStream> write)
    {
        string full = Path.GetFullPath(output);
        string directory = Path.GetDirectoryName(full)!;
        string temp = Path.Combine(directory, ".sonicconvert-" + Guid.NewGuid().ToString("N") + ".tmp");
        try
        {
            using (var stream = new FileStream(temp, FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None))
            { write(stream); stream.Flush(true); }
            File.Move(temp, full, overwrite: true);
        }
        finally { if (File.Exists(temp)) { try { File.Delete(temp); } catch { } } }
    }

    static int Decode(string input, string output)
    {
        Module module;
        try { EnsureDifferentPaths(input, output); module = Load(input); }
        catch (Exception ex) { return Error("Load SA/SOAR", ex, 1); }
        try { AtomicWrite(output, s => module.Save(s, true, leaveOpen: true)); }
        catch (Exception ex) { return Error($"Write editable SOAR: {output}", ex, 3); }
        Console.WriteLine($"Wrote editable SOAR: {Path.GetFullPath(output)}"); return 0;
    }

    static void ValidateOutput(string output)
    {
        if (!Path.GetExtension(output).Equals(".wav", StringComparison.OrdinalIgnoreCase))
            throw new ArgumentException("Output extension must be .wav.");
    }

    static int Convert(string input, string output, Options o)
    {
        Module module;
        try { EnsureDifferentPaths(input, output); ValidateOutput(output); module = Load(input); }
        catch (Exception ex) { return Error("Input / output options / load SA", ex, 1); }
        Replay replay;
        try
        {
            if (module.Songs == null || o.Song >= module.Songs.Length) throw new ArgumentOutOfRangeException(nameof(o.Song), "Song index does not exist.");
            var song = module.Songs[o.Song];
            Console.WriteLine($"Render: song {o.Song}; {song.PatternLength} rows; speed {song.SongSpeed}; IRQ {song.NBIrqps}; positions {song.StartPos}..{song.StopPos}; {o.Rate} Hz; {o.Channels}; {(o.Pal ? "PAL" : "NTSC")}");
            replay = new Replay(module, o.Song, (uint)o.Rate, o.Channels, o.Filter, o.Pal, o.Interpolate);
        }
        catch (Exception ex) { return Error("Initialize replay engine", ex, 2); }
        string stage = "Create temporary output";
        try
        {
            AtomicWrite(output, destination =>
            {
                stage = "Render PCM / write WAV";
                WaveOutput.Write(destination, o.Rate, (int)o.Channels, pcm => replay.WriteUnsignedTo(pcm, o.Loops));
                stage = "Flush / publish output";
            });
        }
        catch (Exception ex) { return Error($"{stage}: {output}", ex, 4); }
        Console.WriteLine($"Successfully converted: {Path.GetFullPath(output)} ({new FileInfo(output).Length:N0} bytes)"); return 0;
    }


    static int ConvertDirectory(string[] args)
    {
        var (paths, options) = Parse(args);
        if (paths.Count != 2) throw new ArgumentException("wavs expects input and output directories.");
        ValidateOutput("test.wav");
        Directory.CreateDirectory(paths[1]);
        int failures = 0; var processed = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var file in Directory.EnumerateFiles(paths[0]))
        {
            if (new[] { ".wav", ".mp3", ".txt", ".md" }.Contains(Path.GetExtension(file), StringComparer.OrdinalIgnoreCase)) continue;
            string name = Path.GetExtension(file).Equals(".sa", StringComparison.OrdinalIgnoreCase) ? Path.GetFileNameWithoutExtension(file) : Path.GetFileName(file);
            if (!processed.Add(name)) continue;
            if (Convert(file, Path.Combine(paths[1], name + ".wav"), options) != 0) failures++;
        }
        return failures == 0 ? 0 : 4;
    }
}
