using System.Buffers.Binary;

namespace SonicPlayer;

internal static class PlaybackTests
{
    private static void Check(bool ok, string description)
    {
        if (!ok) throw new InvalidDataException("Playback buffer test failed: " + description);
    }

    // Does not open an audio device. Checks the exact conversion and provider
    // contract, independently of parser, tracker data and the replay engine.
    public static string Run()
    {
        foreach (bool stereo in new[] {false,true})
        {
            var settings = new RenderSettings(0,44100,stereo,true,true,false);
            var queue = new Queue<byte[]>(new[] {new byte[]{0,127,128,255},new byte[]{1,129,64,192}});
            var provider = new PlaybackSource(() => queue.TryDequeue(out var b) ? b : null, settings);
            byte[] target = Enumerable.Repeat((byte)0xA5,24).ToArray();
            // Deliberately different request sizes and nonzero offset.
            int a=provider.Read(target,4,4);
            int bCount=provider.Read(target,8,8);
            int c=provider.Read(target,16,8);
            Check(a==4 && bCount==8 && c==4,"partial reads / final short read");
            short[] expected=[0,32512,-32768,-256,256,-32512,16384,-16384];
            for(int i=0;i<expected.Length;i++)
                Check(BinaryPrimitives.ReadInt16LittleEndian(target.AsSpan(4+2*i,2))==expected[i],$"PCM16 sample {i}");
            Check(target.Take(4).All(v=>v==0xA5) && target.Skip(20).All(v=>v==0xA5),"buffer boundaries");
            Check(provider.Read(target,0,4)==0,"end of stream");
            Check(provider.WaveFormat.Channels==settings.Channels && provider.WaveFormat.BitsPerSample==16,"output format");
            var gainProvider = new PlaybackSource(() => new byte[]{127,128},settings) {Gain=50};
            Check(gainProvider.Read(target,0,4)==4 && BinaryPrimitives.ReadInt16LittleEndian(target)==16256 && BinaryPrimitives.ReadInt16LittleEndian(target.AsSpan(2))==-16384,"50 percent gain");
            gainProvider.Gain=0;
            Check(gainProvider.Read(target,0,4)==4 && target.Take(4).All(v=>v==0),"mute");
        }
        return "PASS: mono/stereo PCM8-to-PCM16, segmented requests, offsets, gain, mute and end-of-stream. No audio device used.";
    }
}
