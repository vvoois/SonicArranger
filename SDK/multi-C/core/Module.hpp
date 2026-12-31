// Derived from SonicArranger2026 by Pyrdacor (MIT); see LICENSE.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>
namespace sa {
using uint8 = std::uint8_t; using int64 = std::int64_t;
// Shared sample storage is essential: Paula's latched DMA pointer must see synth mutations.
struct Bytes {
    std::shared_ptr<std::vector<uint8>> p;
    Bytes() = default;
    explicit Bytes(int n): p(std::make_shared<std::vector<uint8>>(n < 0 ? throw std::runtime_error("Negative byte count") : n)) {}
    int size() const { return p ? static_cast<int>(p->size()) : 0; }
    uint8& operator[](int i) { if (!p) throw std::out_of_range("Empty byte buffer"); return p->at(i); }
    const uint8& operator[](int i) const { if (!p) throw std::out_of_range("Empty byte buffer"); return p->at(i); }
    const uint8* data() const { return p ? p->data() : nullptr; }
};
template<class T> struct Vec : std::vector<T> {
    using std::vector<T>::vector;
    int size() const { return static_cast<int>(std::vector<T>::size()); }
    T& operator[](int i) { return this->at(i); }
    const T& operator[](int i) const { return this->at(i); }
};
//! The data of a Sonic Arranger module: songs, the over table (4 voices per position), the note table, instruments,
//! synth waves, ADSR and AMF waves and samples. Every value is kept as it is in the file (also the bytes nobody knows
//! the meaning of), so a module that is loaded and saved again stays the same.





/// One song (subsong) of a module: its positions in the over table and its timing.
struct SongInfo
{
    /// Ticks per row (1 to 16, 6 by default); note command F changes it while playing.
    int Speed{};
    /// Rows of a pattern (64 by default); note command 9 changes it while playing.
    int PatternLength{};
    /// First position of the song.
    int StartPos{};
    /// Last position of the song (inclusive).
    int StopPos{};
    /// Where the song goes on after the last position.
    int RepeatPos{};
    /// Ticks (interrupts) per second, 50 by default.
    int TicksPerSecond{};

    /// Beats per minute at the start, as Sonic Arranger shows them (125 with speed 6 and 50 ticks per second).
    int Bpm()
    {
        if (Speed == 0)
            return 0;
        return 60 * TicksPerSecond / 24 * 6 / Speed;
    }
};

// Musical meter is not encoded in STBL. This is display-only, not replay timing.
inline double DisplayBpm(int irq, int speed, int rowsPerBeat) {
    return irq>0 && speed>0 && rowsPerBeat>0 ? 60.0*irq/(speed*rowsPerBeat) : 0.0;
}
inline int EstimateRowsPerBeat(const SongInfo& song) {
    if(song.Speed<=0 || song.TicksPerSecond<=0) return 4;
    int best=4; double score=1e30;
    // Readable initial grid near 125 BPM, like SA Studio's initial-grid heuristic.
    // No claim to recover the original XRNS meter or its dynamic LPB mapping.
    for(int rows=1;rows<=64;++rows) {
        double bpm=DisplayBpm(song.TicksPerSecond,song.Speed,rows);
        if(bpm<32 || bpm>999) continue;
        double candidate=std::abs(bpm-125.0)+std::abs(rows-6)*0.12;
        if(candidate<score){score=candidate;best=rows;}
    }
    return best;
}

/// One voice of one position in the over table: the pattern (the address of its first note in the note table) and the
/// transposes for it.
struct Voice
{
    int NoteAddress{};
    /// Added to the instrument of each note (unless the note disables it).
    int SoundTranspose{};
    /// Added to the note value of each note (unless the note disables it).
    int NoteTranspose{};
};

/// One row of a voice in a pattern.
struct Note
{
    /// 0 no note, 1 to 108 the notes C-0 to B-8 (higher values are special for the replayer).
    int Value{};
    /// 1-based instrument, 0 none.
    int Instrument{};
    /// Bit 7: no sound transpose, bit 6: no note transpose, bits 5-4: arpeggio table (1 to 3, 0 none),
    /// bits 3-0: the command.
    int Flags{};
    /// The parameter of the command (two nibbles).
    int Param{};

    int Command()
    {
        return Flags & 0xf;
    }

    int Arpeggio()
    {
        return (Flags >> 4) & 3;
    }

    bool NoSoundTranspose()
    {
        return (Flags & 0x80) != 0;
    }

    bool NoNoteTranspose()
    {
        return (Flags & 0x40) != 0;
    }

    bool IsEmpty()
    {
        return Value == 0 && Instrument == 0 && Flags == 0 && Param == 0;
    }
};

/// One of the three arpeggio tables of an instrument.
struct Arpeggio
{
    int Length{};
    int Repeat{};
    /// 14 signed note offsets.
    Bytes Data{};
};

/// An instrument: 152 bytes in the file.
struct Instrument
{
    /// 0 a sample, else a synth wave.
    int SynthMode{};
    /// 0-based sample or synth wave.
    int SampleWaveNo{};
    /// In words.
    int Length{};
    /// In words; 1 means: played once.
    int Repeat{};
    Bytes Unknown8{};
    /// 0 to 64.
    int Volume{};
    int FineTuning{};
    int Portamento{};
    /// 255: no vibrato.
    int VibDelay{};
    int VibSpeed{};
    int VibLevel{};
    int AmfWave{};
    int AmfDelay{};
    int AmfLength{};
    int AmfRepeat{};
    int AdsrWave{};
    int AdsrDelay{};
    int AdsrLength{};
    int AdsrRepeat{};
    int SustainPt{};
    int SustainVal{};
    Bytes Unknown16{};
    int Effect1{};
    /// See Effects.Names.
    int Effect{};
    int Effect2{};
    int Effect3{};
    int EffectDelay{};
    Vec<Arpeggio> Arpeggios{};
    /// 30 bytes, padded with zeros.
    Bytes Name{};

    bool IsSynth() const
    {
        return SynthMode != 0;
    }
};

/// A sample: 8-bit signed data. Length, repeat and name are only in the module format (SOAR).
struct Sample
{
    Bytes Data{};
    /// In words.
    int Length{};
    /// In words.
    int Repeat{};
    /// 30 bytes.
    Bytes Name{};
};

/// A whole module.
struct Module
{
    /// True when it was read from the packed format (with or without a replayer before it).
    bool Packed{};
    bool LhCompressed{};
    bool UltraPacked{};
    /// The 4 characters after "SOAR", "V1.0" for a packed file.
    std::string Version{};
    /// The owner (author) at the end of a packed file.
    std::string Owner{};
    Vec<SongInfo> Songs{};
    /// 4 voices per position.
    Vec<Voice> Voices{};
    Vec<Note> Notes{};
    Vec<Instrument> Instruments{};
    /// Synth waves, 128 bytes each.
    Vec<Bytes> Waves{};
    /// ADSR waves (volumes 0 to 64), 128 bytes each.
    Vec<Bytes> AdsrWaves{};
    /// AMF waves, 128 bytes each.
    Vec<Bytes> AmfWaves{};
    Vec<Sample> Samples{};
    /// True when the samples have lengths, repeats and names (the module format).
    bool SampleInfo{};
    /// The editor state (EDAT, 20 bytes), empty when the file has none.
    Bytes EditData{};

    /// The number of positions in the over table.
    int Positions() const
    {
        return Voices.size() / 4;
    }

    /// The voice of a position (0 to 3).
    Voice VoiceAt(int position, int voice) const
    {
        return Voices[position * 4 + voice];
    }

    /// A note of the note table, or an empty one past its end.
    Note NoteAt(int address) const
    {
        if (address < 0 || address >= Notes.size())
            return Note{};
        return Notes[address];
    }

};

inline std::string TextOf(const Bytes& b) { std::string s; for(int i=0;i<b.size() && b[i];++i) s += b[i]>=32 && b[i]<127 ? char(b[i]) : '?'; return s; }
// SA Studio export naming convention only; other authors may choose the same suffix.
// This is an informational label, not a change to instrument IDs or playback.
inline std::string ExportVariantTag(const Instrument& inst) {
    auto name=TextOf(inst.Name);
    while(!name.empty() && name.back()==' ') name.pop_back();
    const auto n=name.size();
    auto isHex=[](char c){return (c>='0'&&c<='9')||(c>='A'&&c<='F');};
    if(inst.IsSynth() && n>=5 && name[n-4]==' ' && (name[n-3]=='V'||name[n-3]=='R') && isHex(name[n-2]) && isHex(name[n-1])) return name.substr(n-3);
    if(name.size()>6 && name.ends_with(" (vol)")) return "VOL";
    return {};
}
inline bool UsesE1ControlWave(const Instrument& inst) {
    if(!inst.IsSynth()) return false;
    switch(inst.Effect){case 2:case 5:case 7:case 8:case 9:case 14:case 15:return true;default:return false;}
}

}
