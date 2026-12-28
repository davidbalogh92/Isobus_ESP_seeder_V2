using System.Text.Json.Nodes;
using SeederVT.Api;
using SeederVT.Core;

namespace SeederVT.Ui;

/// <summary>„Rendszer” fül: kapcsolat, program-beállítások, firmware (OTA), beállítások export / import, lábkiosztás.</summary>
public sealed class SystemPage : UserControl
{
    private readonly Link _link;
    private readonly AppSettings _settings;
    private readonly ComboBox _host = new() { Width = 220 };
    private readonly Label _info = Theme.Lbl("", true);
    private readonly Label _ota = Theme.Lbl("", true);
    private readonly ListView _pins = new() { Dock = DockStyle.Fill };
    private string _pinsBoard = "";
    public event Action<string>? ConnectRequested;

    public SystemPage(Link link, AppSettings settings)
    {
        _link = link;
        _settings = settings;
        Dock = DockStyle.Fill;
        BackColor = Theme.Bg;
        ForeColor = Theme.Text;

        _host.Items.AddRange(settings.Hosts.Cast<object>().ToArray());
        _host.Text = settings.LastHost;

        var conn = Theme.Bar();
        conn.Controls.Add(Theme.Lbl(L.N("Vezérlő címe:")));
        conn.Controls.Add(_host);
        conn.Controls.Add(Theme.Btn(L.N("Kapcsolódás"), (_, _) => ConnectRequested?.Invoke(_host.Text.Trim()), Theme.Go));
        conn.Controls.Add(Theme.Lbl(L.N("Ethernet: 192.168.5.130 (AgIO hálózat) · Wi-Fi: VETOGEP-xxxx → 192.168.4.1"), true));

        var opts = Theme.Bar();
        var sound = new CheckBox { Text = L.N("Riasztás hang"), Checked = settings.Sound, AutoSize = true, ForeColor = Theme.Text, Margin = new Padding(8) };
        sound.CheckedChanged += (_, _) => { settings.Sound = sound.Checked; settings.Save(); };
        var snap = new CheckBox { Text = L.N("Riasztáskor pillanatkép (Felvétel mappa)"), Checked = settings.AlarmSnapshots, AutoSize = true, ForeColor = Theme.Text, Margin = new Padding(8) };
        snap.CheckedChanged += (_, _) => { settings.AlarmSnapshots = snap.Checked; settings.Save(); };
        var poll = new NumericUpDown { Minimum = 100, Maximum = 2000, Increment = 50, Value = Math.Clamp(settings.PollMs, 100, 2000), Width = 80 };
        poll.ValueChanged += (_, _) => { settings.PollMs = (int)poll.Value; link.PollMs = settings.PollMs; settings.Save(); };
        opts.Controls.Add(sound);
        opts.Controls.Add(snap);
        opts.Controls.Add(Theme.Lbl(L.N("Lekérdezés (ms):")));
        opts.Controls.Add(poll);
        // nyelv: automatikus = a vezérlőé (a terminál nyelve vagy a vezérlő „Nyelv” beállítása szerint)
        var lang = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 230 };
        lang.Items.AddRange(new object[] { "Automatikus / Automatic", "Magyar", "English", "Русский" });
        lang.SelectedIndex = settings.Language == "hu" ? 1 : settings.Language == "en" ? 2 : settings.Language == "ru" ? 3 : 0;
        lang.SelectedIndexChanged += (_, _) =>
        {
            settings.Language = lang.SelectedIndex == 1 ? "hu" : lang.SelectedIndex == 2 ? "en"
                              : lang.SelectedIndex == 3 ? "ru" : "auto";
            settings.Save();
            if (settings.Language != "auto") L.Set(settings.Language);
            else if (_link.State?.S("lang") is "hu" or "en" or "ru") L.Set(_link.State.S("lang"));
        };
        opts.Controls.Add(Theme.Lbl(L.N("Nyelv / Language:")));
        opts.Controls.Add(lang);

        var fw = Theme.Bar();
        fw.Controls.Add(Theme.Btn(L.N("Firmware frissítés (OTA)…"), async (_, _) => await Ota()));
        fw.Controls.Add(Theme.Btn(L.N("Beállítások exportja…"), async (_, _) => await Export()));
        fw.Controls.Add(Theme.Btn(L.N("Beállítások importja…"), async (_, _) => await Import()));
        fw.Controls.Add(Theme.Btn(L.N("Vezérlő újraindítása"), async (_, _) =>
        {
            if (Ask(L.T("Újraindítod a vezérlőt?")) && _link.Client != null) Show2(await _link.Client.Restart());
        }));
        fw.Controls.Add(Theme.Btn(L.N("Gyári beállítások"), async (_, _) =>
        {
            if (Ask(L.T("Minden beállítás alapra áll (a számlálók megmaradnak). Folytatod?")) && _link.Client != null)
                Show2(await _link.Client.Factory());
        }, Theme.Stop));
        fw.Controls.Add(_ota);

        var infoBar = Theme.Bar();
        infoBar.Controls.Add(_info);

        Theme.Style(_pins);
        _pins.Columns.Add(L.N("Láb / csatlakozó"), 260);
        _pins.Columns.Add(L.N("Funkció"), 360);
        _pins.Columns.Add(L.N("Bekötés, megjegyzés"), 420);

        Controls.Add(_pins);
        Controls.Add(infoBar);
        Controls.Add(fw);
        Controls.Add(opts);
        Controls.Add(conn);
        link.StateReceived += st => { if (Visible) Render(st); };
    }

    private bool Ask(string q) =>
        MessageBox.Show(this, q, L.T("Vetőgép"), MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes;

    private void Show2(SeederClient.Result r) =>
        MessageBox.Show(this, r.Ok ? L.T("Kész.") : r.Error, L.T("Vetőgép"));

    public void RememberHost(string host)
    {
        _settings.LastHost = host;
        if (!_settings.Hosts.Contains(host)) { _settings.Hosts.Insert(0, host); _host.Items.Insert(0, host); }
        _settings.Save();
    }

    private void Render(JsonNode st)
    {
        _info.Text = L.T("Firmware: {0} · Wi-Fi: {1} · Panel: {2} · Szabad memória: {3:F0} kB (min {4:F0} kB) · Object pool: {5:F0} bájt",
                         st.S("fw"), st.S("ssid"), st.S("hw.board"), st.D("hw.heap") / 1024, st.D("hw.heap_min") / 1024, st.D("hw.pool"));
        var board = st.S("hw.io.board");
        if (board == _pinsBoard) return;
        _pinsBoard = board;
        _pins.Items.Clear();
        foreach (var row in st.Arr("hw.io.pins"))
            if (row is JsonArray a && a.Count >= 3)
                _pins.Items.Add(new ListViewItem(new[] { a[0]?.GetValue<string>() ?? "", a[1]?.GetValue<string>() ?? "", a[2]?.GetValue<string>() ?? "" })
                { BackColor = Theme.Panel, ForeColor = Theme.Text });
    }

    private async Task Ota()
    {
        var c = _link.Client;
        if (c == null) return;
        using var d = new OpenFileDialog { Filter = L.T("OTA firmware (*_OTA.bin)|*_OTA.bin|Minden .bin|*.bin") };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        if (d.FileName.Contains("FULL", StringComparison.OrdinalIgnoreCase))
        {
            MessageBox.Show(this, L.T("A FULL_0x0.bin csak USB-s első telepítéshez való. Az _OTA.bin fájlt válaszd."), "OTA");
            return;
        }
        if (!Ask(L.T("Feltöltöd: {0}? Utána a vezérlő újraindul. A vetés legyen KI.", Path.GetFileName(d.FileName)))) return;
        _ota.Text = L.T("Feltöltés… ne kapcsold ki a tápot.");
        var r = await c.Ota(d.FileName, new Progress<string>(s => _ota.Text = s));
        _ota.Text = r.Ok ? (r.Error ?? L.T("Kész – újraindul")) : L.T("Hiba: {0}", r.Error);
    }

    private async Task Export()
    {
        var c = _link.Client;
        if (c == null) return;
        using var d = new SaveFileDialog { FileName = $"vetogep-beallitasok_{DateTime.Now:yyyyMMdd}.json", Filter = "JSON|*.json" };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        try { await File.WriteAllTextAsync(d.FileName, await c.ConfigText()); }
        catch (Exception e) { MessageBox.Show(this, e.Message, L.T("Hiba")); }
    }

    private async Task Import()
    {
        var c = _link.Client;
        if (c == null) return;
        using var d = new OpenFileDialog { Filter = "JSON|*.json" };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        var r = await c.ImportConfig(await File.ReadAllTextAsync(d.FileName));
        MessageBox.Show(this, r.Ok ? L.T("Importálva: {0:F0} beállítás", r.Body.D("applied")) : r.Error, "Import");
    }
}
