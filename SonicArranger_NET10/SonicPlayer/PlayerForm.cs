using NAudio.Wave;
using Module = SonicArranger.SonicArrangerFile;

namespace SonicPlayer;

internal sealed class PlayerForm : Form
{
    private readonly Button open = new() { Text = "Open SA…", AutoSize = true };
    private readonly Button play = new() { Text = "Play", AutoSize = true };
    private readonly Button pause = new() { Text = "Pause", AutoSize = true };
    private readonly Button stop = new() { Text = "Stop", AutoSize = true };
    private readonly Button compare = new() { Text = "Compare PCM…", AutoSize = true };
    private readonly Button selfTest = new() { Text = "Buffer self-test", AutoSize = true };
    private readonly Button cancelCompare = new() { Text = "Cancel comparison", AutoSize = true };
    private readonly ComboBox songs = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
    private readonly ComboBox rates = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 90 };
    private readonly ComboBox modes = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 125 };
    private readonly CheckBox pal = new() { Text = "PAL", Checked = true, AutoSize = true };
    private readonly CheckBox filter = new() { Text = "Amiga LPF", Checked = true, AutoSize = true };
    private readonly CheckBox interpolate = new() { Text = "Interpolate", AutoSize = true };
    private readonly CheckBox repeat = new() { Text = "Repeat whole song", AutoSize = true };
    private readonly TrackBar volume = new() { Minimum = 0, Maximum = 100, Value = 100, TickFrequency = 25, Width = 120, AutoSize = false, Height = 32 };
    private readonly Label time = new() { Text = "00:00.0", AutoSize = true, Font = new Font("Consolas", 16, FontStyle.Bold) };
    private readonly Label name = new() { Text = "No module loaded", AutoEllipsis = true, Dock = DockStyle.Fill, Font = new Font("Segoe UI", 14, FontStyle.Bold), TextAlign = ContentAlignment.MiddleLeft };
    private readonly Label details = new() { Text = "Open an editable SOAR or packed Sonic Arranger module.", Dock = DockStyle.Fill, AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft };
    private readonly Label status = new() { Text = "Ready", Dock = DockStyle.Fill, AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft };
    private readonly TextBox log = new() { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = false, Dock = DockStyle.Fill, Font = new Font("Consolas", 10) };
    private readonly ListView instruments = new() { View = View.Details, FullRowSelect = true, Dock = DockStyle.Fill };
    private readonly System.Windows.Forms.Timer timer = new() { Interval = 100 };
    private WaveOutEvent? output;
    private PlaybackSource? source;
    private Module? module;
    private string? path;
    private bool stopping, closing, busy;
    private CancellationTokenSource? comparison;

    public PlayerForm(string? initialPath)
    {
        Text = "SonicPlayer | Sonic Arranger 1.11 replay";
        ClientSize = new Size(1000, 640); MinimumSize = new Size(820, 540);
        StartPosition = FormStartPosition.CenterScreen;
        Font = new Font("Segoe UI", 10); AllowDrop = true; KeyPreview = true;
        var root = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(12), ColumnCount = 1, RowCount = 7 };
        root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        foreach (int height in new[] { 38, 35, 44, 44, 34 }) root.RowStyles.Add(new RowStyle(SizeType.Absolute,height));
        root.RowStyles.Add(new RowStyle(SizeType.Percent,100)); root.RowStyles.Add(new RowStyle(SizeType.Absolute,30));
        Controls.Add(root);
        root.Controls.Add(name,0,0); root.Controls.Add(details,0,1);
        root.Controls.Add(Row(open, play, pause, stop, time, LabelFor("Volume"), volume, repeat),0,2);
        root.Controls.Add(Row(LabelFor("Song"), songs, LabelFor("Hz"), rates, modes, pal, filter, interpolate),0,3);
        root.Controls.Add(Row(compare, cancelCompare, selfTest, new Label { Text = "Compare uses replay settings, not output volume.", AutoSize = true, Margin = new Padding(12,7,0,0) }),0,4);
        var tabs = new TabControl { Dock = DockStyle.Fill };
        var instrumentTab = new TabPage("Instruments"); var logTab = new TabPage("Diagnostics");
        foreach (var column in new (string,int)[] {("No.",55),("Name",260),("Type",80),("Volume",75),("Length (words)",120),("Repeat (words)",120),("Wave FX",180)}) instruments.Columns.Add(column.Item1,column.Item2);
        instrumentTab.Controls.Add(instruments); logTab.Controls.Add(log); tabs.TabPages.Add(instrumentTab); tabs.TabPages.Add(logTab);
        root.Controls.Add(tabs,0,5); root.Controls.Add(status,0,6);
        rates.Items.AddRange([22050,44100,48000,96000]); rates.SelectedItem = 44100;
        modes.Items.AddRange(["Stereo LRRL","Mono"]); modes.SelectedIndex = 0;
        open.Click += (_,_) => OpenDialog(); play.Click += (_,_) => Start(); pause.Click += (_,_) => PauseResume(); stop.Click += (_,_) => RequestStop();
        compare.Click += async (_,_) => await CompareAsync(); cancelCompare.Click += (_,_) => comparison?.Cancel();
        selfTest.Click += (_,_) => { try { string result = PlaybackTests.Run(); Append(result); MessageBox.Show(this,result,"Buffer self-test"); } catch (Exception ex) { Error("Buffer self-test",ex); } };
        volume.ValueChanged += (_,_) => { if (source != null) source.Gain = volume.Value; };
        songs.SelectedIndexChanged += (_,_) => UpdateDetails();
        timer.Tick += (_,_) => UpdateTime(); timer.Start();
        DragEnter += (_,e) => { if (!busy && output == null && e.Data?.GetDataPresent(DataFormats.FileDrop) == true) e.Effect = DragDropEffects.Copy; };
        DragDrop += (_,e) => { if (!busy && output == null && e.Data?.GetData(DataFormats.FileDrop) is string[] files && files.Length > 0) LoadPath(files[0]); };
        KeyDown += (_,e) => { if (e.Control && e.KeyCode == Keys.O && open.Enabled) { OpenDialog(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.F9) { if (output != null) RequestStop(); else if (play.Enabled) Start(); e.SuppressKeyPress = true; } };
        Shown += (_,_) => { if (!string.IsNullOrWhiteSpace(initialPath)) LoadPath(initialPath); };
        FormClosing += (_,_) => { closing = true; timer.Stop(); comparison?.Cancel(); CloseOutput(); };
        UpdateControls();
    }

    private static Label LabelFor(string text) => new() { Text = text, AutoSize = true, Margin = new Padding(4,8,2,0) };
    private static FlowLayoutPanel Row(params Control[] controls)
    {
        var row = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false, AutoScroll = true, Margin = Padding.Empty };
        row.Controls.AddRange(controls); return row;
    }
    private static OpenFileDialog FileDialog(string title) => new() { Title = title, Filter = "Sonic Arranger modules (*.sa;*.soar)|*.sa;*.soar|All files (*.*)|*.*", CheckFileExists = true, Multiselect = false };
    private void OpenDialog() { using var dialog = FileDialog("Open Sonic Arranger module"); if (dialog.ShowDialog(this) == DialogResult.OK) LoadPath(dialog.FileName); }
    private void Append(string text) => log.AppendText($"[{DateTime.Now:HH:mm:ss}] {text}{Environment.NewLine}");
    private void Error(string stage, Exception ex)
    {
        status.Text = $"{stage}: {ex.Message}"; Append($"{stage}{Environment.NewLine}{ex}");
        if (!closing) MessageBox.Show(this, ex.ToString(), stage, MessageBoxButtons.OK, MessageBoxIcon.Error);
    }
    private void LoadPath(string filename)
    {
        if (busy || output != null) return;
        try
        {
            var loaded = ModuleIO.Load(filename); string kind = ModuleIO.Kind(filename);
            module = loaded; path = Path.GetFullPath(filename);
            name.Text = $"{Path.GetFileName(path)} — {kind}";
            songs.Items.Clear(); for (int i = 0; i < loaded.Songs.Length; i++) songs.Items.Add($"Song {i}"); songs.SelectedIndex = 0;
            instruments.BeginUpdate();
            try
            {
                instruments.Items.Clear();
                for (int i=0; i<loaded.Instruments.Length; i++)
                {
                    var inst=loaded.Instruments[i];
                    instruments.Items.Add(new ListViewItem([(i+1).ToString("D2"), inst.Name ?? "", inst.SynthMode?"Synth":"PCM", inst.Volume.ToString(),inst.Length.ToString(),inst.Repeat.ToString(),inst.EffectNumber.ToString()]));
                }
            }
            finally { instruments.EndUpdate(); }
            time.Text = "00:00.0"; status.Text = "Module loaded. F9 starts/stops playback.";
            Append($"Loaded {path} | {kind} | {loaded.Songs.Length} songs, {loaded.Voices.Length/4} positions, {loaded.Notes.Length} notes, {loaded.Instruments.Length} instruments");
            UpdateDetails();
        }
        catch (Exception ex) { Error("Load module",ex); }
        UpdateControls();
    }
    private void UpdateDetails()
    {
        if (module == null || songs.SelectedIndex < 0) return;
        var song = module.Songs[songs.SelectedIndex];
        details.Text = $"Positions {song.StartPos}–{song.StopPos}  |  Repeat {song.RepeatPos}  |  {song.PatternLength} rows  |  Speed {song.SongSpeed}  |  IRQ {song.NBIrqps}  |  {song.InitialBPM} BPM (initial)";
    }
    private RenderSettings Settings() => new(songs.SelectedIndex, (int)rates.SelectedItem!, modes.SelectedIndex==0,pal.Checked,filter.Checked,interpolate.Checked);
    private void Start()
    {
        if (module == null || output != null || busy || closing) return;
        WaveOutEvent? device = null;
        try
        {
            var settings = Settings();
            var provider = new PlaybackSource(settings.Create(module),settings) { Gain = volume.Value };
            device = new WaveOutEvent { DesiredLatency = 250, NumberOfBuffers = 3 };
            device.Init(provider);
            device.PlaybackStopped += PlaybackStopped;
            output = device; source = provider; stopping = false;
            time.Text = "00:00.0";
            device.Play();
            Append($"Playback: song {settings.Song}, {settings.Rate} Hz, {settings.Channels} channels, {(settings.Pal?"PAL":"NTSC")}, LPF={settings.Filter}, interpolation={settings.Interpolate}");
            status.Text = "Playing (native C# replay, default Windows audio device)";
        }
        catch (Exception ex)
        {
            if (device != null) { device.PlaybackStopped -= PlaybackStopped; try { device.Dispose(); } catch { } }
            output=null; source=null; Error("Start playback",ex);
        }
        UpdateControls();
    }
    private void PauseResume()
    {
        if (output == null || stopping) return;
        try
        {
            if (output.PlaybackState == PlaybackState.Playing) { output.Pause(); status.Text = "Paused"; }
            else if (output.PlaybackState == PlaybackState.Paused) { output.Play(); status.Text = "Playing"; }
        }
        catch (Exception ex) { Error("Pause / resume",ex); RequestStop(); }
        UpdateControls();
    }
    private void RequestStop()
    {
        if (output == null || stopping) return;
        stopping = true; status.Text = "Stopping…";
        try { output.Stop(); }
        catch (Exception ex) { CloseOutput(); Error("Stop playback",ex); }
        UpdateControls();
    }
    private void PlaybackStopped(object? sender, StoppedEventArgs e)
    {
        // Always enqueue to UI, even if NAudio already captured the UI context.
        if (closing || IsDisposed || !IsHandleCreated) return;
        try { BeginInvoke((Action)(() => CompletePlayback(sender,e.Exception))); }
        catch (InvalidOperationException) { }
    }
    private void CompletePlayback(object? sender, Exception? error)
    {
        if (closing || output == null || !ReferenceEquals(sender,output)) return;
        UpdateTime(); bool restart = !stopping && error == null && repeat.Checked;
        bool manuallyStopped = stopping; CloseOutput();
        if (error != null) Error("Replay / audio output",error);
        else { status.Text = manuallyStopped?"Stopped":"End of song"; Append(status.Text); }
        UpdateControls(); if (restart) Start();
    }
    private void CloseOutput()
    {
        var device=output; output=null; source=null; stopping=false;
        if (device == null) return;
        device.PlaybackStopped -= PlaybackStopped;
        try { device.Dispose(); } catch (Exception ex) { if (!closing) Append($"Audio dispose: {ex}"); }
    }
    private void UpdateTime()
    {
        if (output == null || source == null) return;
        try
        {
            double seconds = (double)output.GetPosition()/source.WaveFormat.AverageBytesPerSecond;
            var t=TimeSpan.FromSeconds(seconds); time.Text=$"{(int)t.TotalMinutes:00}:{t.Seconds:00}.{t.Milliseconds/100}";
        }
        catch { /* Audio device may have been reset; actual failures arrive via PlaybackStopped. */ }
    }
    private async Task CompareAsync()
    {
        if (path == null || busy || output != null) return;
        using var dialog = FileDialog("Select second module for exact PCM comparison");
        if (dialog.ShowDialog(this) != DialogResult.OK) return;
        string first=path, second=dialog.FileName; var settings=Settings();
        using var cts = new CancellationTokenSource(); comparison=cts; busy=true; UpdateControls();
        status.Text="Rendering both modules for PCM comparison…";
        Append($"PCM compare: {first} vs {second}; {settings}");
        try
        {
            var result=await Task.Run(() => (A:ModuleIO.RenderDigest(first,settings,cts.Token),B:ModuleIO.RenderDigest(second,settings,cts.Token)),cts.Token);
            if (closing) return;
            bool equal=result.A==result.B;
            string summary=$"{(equal?"IDENTICAL PCM":"DIFFERENT PCM")}\r\nA: {result.A.Frames:N0} frames ({(double)result.A.Frames/settings.Rate:F3} s)\r\nSHA-256: {result.A.Hash}\r\nB: {result.B.Frames:N0} frames ({(double)result.B.Frames/settings.Rate:F3} s)\r\nSHA-256: {result.B.Hash}";
            status.Text=equal?"Identical PCM":"Different PCM"; Append(summary); MessageBox.Show(this,summary,"PCM comparison",MessageBoxButtons.OK,MessageBoxIcon.Information);
        }
        catch (OperationCanceledException) { if (!closing) status.Text="Comparison cancelled"; }
        catch (Exception ex) { if (!closing) Error("PCM comparison",ex); }
        finally { comparison=null; busy=false; if (!closing) UpdateControls(); }
    }
    private void UpdateControls()
    {
        bool idle=output==null && !busy;
        open.Enabled=idle; play.Enabled=idle && module!=null; compare.Enabled=play.Enabled;
        pause.Enabled=output!=null && !stopping; stop.Enabled=pause.Enabled;
        pause.Text=output?.PlaybackState==PlaybackState.Paused?"Resume":"Pause";
        songs.Enabled=idle && module!=null; rates.Enabled=modes.Enabled=pal.Enabled=filter.Enabled=interpolate.Enabled=idle;
        cancelCompare.Enabled=busy; selfTest.Enabled=idle;
    }
}
