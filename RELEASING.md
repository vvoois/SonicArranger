# Publishing a GitHub release

The root `publish.ps1` builds local Release packages. GitHub Releases is the download page; no separate GitHub Pages deployment is needed. The existing tracker Pages workflow is unchanged.

## Requirements

- PowerShell 7 or later (`pwsh`), Git and a clean, committed checkout for tagged packages.
- Native player and Windows desktop SDK: Visual Studio 2026 (18.x), MSVC v145, C++20 and the Windows SDK; CMake 4.2+ for the desktop SDK.
- Managed components: the corresponding .NET SDK; .NET 6 is legacy and out of support.
- Target-machine testing is required, especially for ARM64 and the Windows GUI.

## 1. Prepare the source commit

Commit the updated publication script and any intended source changes first. Push that commit to your fork. Check `git status --short`: it should be empty. Choose a new release tag; the examples below do not set any version number inside an executable or a library.

## 2. Build the release assets

From the repository root in PowerShell 7:

```powershell
.\publish.ps1 -Target Native -Platform x64 -ReleaseTag native-v1.0.0
```

This produces a complete Windows native-player distribution. The release tag is a label for packaging, not an automatically generated Git tag or an assembly version. Replace the example with the version you intend to publish.

Other targets:

```powershell
.\publish.ps1 -Target DesktopSDK -Platform x64 -ReleaseTag sdk-desktop-v1.2.0
.\publish.ps1 -Target Net10 -Platform x64 -Standalone -ReleaseTag net10-v1.0.0
.\publish.ps1 -Target All -Platform x64 -ReleaseTag desktop-v1.0.0
```

`All` retains its existing meaning: current desktop components only (not the Amiga SDK or legacy .NET 6). Managed builds are framework-dependent unless `-Standalone` is specified. The Amiga SDK has its own toolchain and build procedure. Untagged invocations continue to work and create archives directly under `artifacts/publish/`, now with a quick-start README and build information.

To supply a reviewed changelog, use `-NotesFile` with the path to a Markdown file outside the checkout (or an already committed or Git-ignored file):

```powershell
.\publish.ps1 -Target Native -Platform x64 -ReleaseTag native-v1.0.0 -NotesFile 'D:\ReleaseNotes\native-v1.0.0.md'
```

The script does not infer a changelog or label untested builds as stable. Without `-NotesFile`, edit the generated notes before publication. A further successful invocation for the same tag and commit can add another target or architecture; a later commit must use a different release tag or a fresh local release directory. Do not mix manually created archives into the generated directory. Avoid concurrent builds into the same release directory.

## 3. Review the upload directory

Example:

```text
artifacts/publish/releases/native-v1.0.0/
    SonicPlayer-Native-x64-vs2026.zip
    SHA256SUMS.txt
    RELEASE-NOTES.md
    BUILD-COMMIT.txt
```

Temporary stages and SDK builds for tagged releases live under `artifacts/publish/work/`. Both locations are Git-ignored. Each archive contains a component-specific `README.md`, `BUILD-INFO.txt` and the applicable project/third-party notices. Native-player archives also contain the full player documentation, transition guide and Ultra Packed format description; the desktop SDK retains its CMake package, headers and installed documentation. Windows uses ZIP; Unix uses tar.gz to retain executable permissions and symlinks.

A successful build regenerates the checksums and release notes from the archives in the release directory. Their absence means the invocation did not finish. Check all packages and extract them to a separate test directory. For self-contained .NET releases, verify the applicable runtime redistribution notices as well; the script does not certify third-party runtime licensing. The checksum manifest is an integrity aid, not a digital signature.

For example, verify the hashes in PowerShell:

```powershell
$dir = 'artifacts/publish/releases/native-v1.0.0'
Get-Content (Join-Path $dir 'SHA256SUMS.txt') | ForEach-Object {
    $hash, $name = $_ -split '  ', 2
    $actual = (Get-FileHash -LiteralPath (Join-Path $dir $name) -Algorithm SHA256).Hash
    if ($actual -ine $hash) { throw "Checksum mismatch: $name" }
    Write-Host "OK: $name"
}
```

## 4. Publish manually on GitHub

1. Read `BUILD-COMMIT.txt` and verify that it is the intended commit on GitHub. Create the tag for that exact commit, not necessarily today's `main` tip. If using the command line, from the same commit:

   ```powershell
   git tag -a native-v1.0.0 -m 'SonicPlayer Native 1.0.0'
   git push origin native-v1.0.0
   ```

   If a correct tag already exists, do not recreate or move it. The script checks local tags only, not remote ones.
2. Open <https://github.com/vvoois/SonicArranger/releases/new> and choose the tag. Use a component-specific title, e.g. `SonicPlayer Native 1.0.0`.
3. Paste the contents of `RELEASE-NOTES.md` into the release description. Review the notes and verify that the download names match the intended assets.
4. Upload the ZIP or tar.gz files and `SHA256SUMS.txt` only. `BUILD-COMMIT.txt` is a local bookkeeping file. GitHub supplies the source archives automatically.
5. Save as a draft, check the assets, choose pre-release or stable status as appropriate, then publish. The download links in the generated notes become usable once the assets are available.

The script does not create Git tags, push commits, publish a release or change Pages/NuGet settings. Do not rebuild or replace an already published version; use a new version for subsequent changes.

## 5. Permanent link for the repository README

Add this section to the existing main README, without replacing the upstream historical information:

```markdown
## Binary downloads

Precompiled Windows players and SDK packages are available from the
[GitHub Releases page](https://github.com/vvoois/SonicArranger/releases).

See the [release and packaging guide](RELEASING.md) to build your own packages.
```

With separate release tags per component, prefer a link to the releases page or a specific tag. A `releases/latest/download/...` URL only works if the repository's single latest release contains that exact asset name.
