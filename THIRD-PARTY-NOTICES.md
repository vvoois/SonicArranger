# Third-party notices

The original project and fork modifications use the MIT license; see LICENSE.

- **NAudio.WinMM 2.2.1 / NAudio.Core 2.2.1** — MIT, Copyright 2020 Mark Heath. Used by the .NET 10 Windows listening player only. [Versioned source notice](https://github.com/naudio/NAudio/blob/v2.2.1/license.txt). A local copy is in `SonicArranger_NET10/SonicPlayer/ThirdPartyLicenses/NAudio-LICENSE.txt` and is included in build and publish outputs.
- **LH decompression** — see `SDK/68K/LICENSES-LH.md`, `SDK/multi-C/LICENSES-LH.md` and `SonicPlayerNative/LICENSES-LH.md` for the NostalgicPlayer and Ancient notices. SDK installers/distributions must retain these notices.
- **MP3 encoding** — removed from both C# converters; no NAudio.Lame package or LAME native library is required by these builds. Historical upstream releases and Git history are not changed.
- **.NET and other toolchain runtimes** — self-contained distributions may include additional runtime components. Retain the notices supplied by the relevant runtime distribution.
- **Music** — source licenses do not grant rights to third-party music. Downloaded Ambermoon music is excluded from new Git additions by the ignore rules.
