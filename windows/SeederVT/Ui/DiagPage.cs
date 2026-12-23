using System.Text.Json.Nodes;
using SeederVT.Api;
using SeederVT.Core;

namespace SeederVT.Ui;

/// <summary>
/// „Diagnosztika” fül: a vezérlő teljes élő állapota (/api/state) mezőnként, a változó értékek kiemelve,
/// szűrhetően; a fontos összefoglaló felül; ISOBUS újracsatlakozás, nyugtázás.
/// </summary>
public sealed class DiagPage : UserControl
{
    private readonly Link _link;
    private readonly ListView _list = new() { Dock = DockStyle.Fill };
    private readonly TextBox _filter = new() { Width = 260, PlaceholderText = L.N("Szűrés (pl. meter, aog, temp)") };
    private readonly Label _summary = new() { Dock = DockStyle.Top, AutoSize = false, Height = 112, Padding = new Padding(10) };
    private readonly Dictionary<string, (ListViewItem Item, string Value, DateTime Changed)> _rows = new();
    private bool _paused;

    public DiagPage(Link link)
    {
        _link = link;
        Dock = DockStyle.Fill;
        BackColor = Theme.Bg;
        ForeColor = Theme.Text;
        Theme.Style(_list);
        _list.Columns.Add(L.N("Mező"), 360);
        _list.Columns.Add(L.N("Érték"), 320);
        _list.Columns.Add(L.N("Változott"), 140);
        _summary.BackColor = Theme.Panel;
        _summary.ForeColor = Theme.Text;

        var bar = Theme.Bar();
        bar.Controls.Add(_filter);
        var pause = Theme.Btn(L.N("Megállítás"), (_, _) => { });
        pause.Click += (_, _) => { _paused = !_paused; pause.Text = _paused ? L.T("Folytatás") : L.T("Megállítás"); };
        bar.Controls.Add(pause);
        bar.Controls.Add(Theme.Btn(L.N("Riasztások nyugtázása"), async (_, _) => await _link.Cmd("ack")));
        bar.Controls.Add(Theme.Btn(L.N("ISOBUS újracsatlakozás"), async (_, _) =>
        {
            if (MessageBox.Show(this, L.T("Újra bejelentkezés a buszra, a VT és a TC kapcsolat újrakezdése. A vetés nem áll le. Folytatod?"),
                    L.T("ISOBUS újracsatlakozás"), MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
            {
                var r = await _link.Cmd("isobus_reconnect");
                MessageBox.Show(this, r.Ok ? L.T("Újracsatlakozás kérve.") : r.Error, "ISOBUS");
            }
        }));
        bar.Controls.Add(Theme.Btn(L.N("Másolás a vágólapra"), (_, _) =>
        {
            if (_link.State != null) Clipboard.SetText(_link.State.ToJsonString(new System.Text.Json.JsonSerializerOptions { WriteIndented = true }));
        }));
        _filter.TextChanged += (_, _) => { _list.Items.Clear(); _rows.Clear(); if (_link.State != null) Render(_link.State); };

        // AUX-N próba: a joystick gombjait helyettesíti (lenyomva tartva = gomb nyomva, felengedve = elengedve)
        var auxBar = Theme.Bar();
        auxBar.Controls.Add(Theme.Lbl(L.N("AUX-N próba:")));
        for (int i = 0; i < AuxNames.Length; ++i)
        {
            int id = 29000 + i;
            var b = Theme.Btn(AuxNames[i], (_, _) => { });
            b.MouseDown += async (_, _) => await AuxSend(id, 1);
            b.MouseUp += async (_, _) => await AuxSend(id, 0);
            auxBar.Controls.Add(b);
        }

        Controls.Add(_list);
        Controls.Add(_summary);
        Controls.Add(auxBar);
        Controls.Add(bar);
        link.StateReceived += st => { if (Visible && !_paused) Render(st); };
    }

    // a pool AUX funkcióinak sorrendje (tools/pool/generate_pool.py: AUX_FUNCS, ID 29000-től)
    private static readonly string[] AuxNames =
    {
        L.N("Vetés BE/KI"), L.N("Adagoló 1"), L.N("Adagoló 2"), L.N("Aut. szakasz"), L.N("Előírt +"), L.N("Előírt −"),
        L.N("Előírt 100%"), L.N("Leforgatás (tartva)"), L.N("Lámpa 1"), L.N("Lámpa 2"), L.N("Szelep"), L.N("Visszafúvás"),
        L.N("Nyugtázás"),
    };

    private System.Windows.Forms.Timer? _auxHeld;

    private async Task AuxSend(int id, int value)
    {
        // nyomva tartás alatt 200 ms-onként „tartva” (2), mint a valódi AUX eszköz
        _auxHeld?.Stop();
        _auxHeld?.Dispose();
        _auxHeld = null;
        if (value == 1)
        {
            _auxHeld = new System.Windows.Forms.Timer { Interval = 200 };
            _auxHeld.Tick += async (_, _) => { if (_link.Client != null) await _link.Client.VtEvent("aux", id, 0, 2); };
            _auxHeld.Start();
        }
        if (_link.Client == null) return;
        var r = await _link.Client.VtEvent("aux", id, 0, (uint)value);
        if (!r.Ok && value == 1) MessageBox.Show(this, r.Error, "AUX-N");
    }

    private void Render(JsonNode st)
    {
        var s = st["status"];
        var iso = st["isobus"];
        var aog = st.At("hw.aog");
        var aux = st["aux"];
        string yn(bool v) => v ? "OK" : L.T("nincs");
        var start = iso.B("started") ? L.T("elindult") : iso.D("start_in") > 0 ? L.T("még {0:F0} s", iso.D("start_in")) : L.T("nem fut");
        var aogText = aog == null ? "—" : !aog.B("enabled") ? L.T("kikapcsolva") : aog.B("connected") ? L.T("kapcsolódva") : L.T("nincs forgalom");
        _summary.Text =
            L.T("Vezérlő: {0} · {1} · üzemidő {2:F0} perc · válaszidő {3:F0} ms · lekérdezés {4} (hiba {5})",
                st.S("fw"), st.S("hw.board"), s.D("uptime") / 60, _link.LatencyMs, _link.Polls, _link.Errors) + "\n" +
            L.T("ISOBUS: cím {0} · VT {1} · TC {2} · indulás: {3} · bejelentkezés/újracsatl. {4}/{5} · CAN {6}",
                iso.B("claimed") ? "0x" + iso.I("address").ToString("X2") : "—", yn(iso.B("vt_connected")),
                yn(iso.B("tc_connected")), start, iso.I("announces"), iso.I("reconnects"), st.S("hw.can_state")) +
            L.T(" · VT nyelve: {0}, pool: {1}", iso.S("vt_lang", "—"), iso.B("pool_ready") ? iso.S("pool_lang") : "—") + "\n" +
            L.T("AgOpenGPS: {0} · IP {1} · sebesség {2} {3:F1} km/h · kerék {4:F1} · GPS {5} · csúszás {6}", aogText,
                aog.S("ip", "—"), s.S("speed_src"), s.D("speed"), s.D("wheel_kmh"),
                s.D("ref_kmh", -1) >= 0 ? s.D("ref_kmh").ToString("F1") : "—",
                s.D("slip", -1) >= 0 ? s.D("slip").ToString("F1") + " %" : "—") + "\n" +
            L.T("AUX-N (joystick): {0} funkció · {1} eszköz, {2} hozzárendelés · gombjelzés {3}, művelet {4} · mentés {5} · hiba {6}",
                aux.I("functions"), aux.I("devices"), aux.I("assigned"), aux.I("events"), aux.I("actions"), aux.I("stores"),
                aux.I("failures")) +
            (aux.I("failures") > 0 ? $" (0x{aux.I("last_failure"):X})" : "");

        var flat = new List<(string, string)>();
        Flatten(st, "", flat);
        var f = _filter.Text.Trim();
        var now = DateTime.Now;
        _list.BeginUpdate();
        foreach (var (path, value) in flat)
        {
            if (f.Length > 0 && !path.Contains(f, StringComparison.OrdinalIgnoreCase)) continue;
            if (!_rows.TryGetValue(path, out var row))
            {
                var it = new ListViewItem(new[] { path, value, "" }) { BackColor = Theme.Panel, ForeColor = Theme.Text };
                _list.Items.Add(it);
                _rows[path] = (it, value, DateTime.MinValue);
                continue;
            }
            if (row.Value != value)
            {
                row.Item.SubItems[1].Text = value;
                row.Item.SubItems[2].Text = now.ToString("HH:mm:ss.f");
                _rows[path] = (row.Item, value, now);
            }
            var age = (now - _rows[path].Changed).TotalSeconds;
            row.Item.BackColor = age < 1.5 ? Color.FromArgb(106, 84, 32) : Theme.Panel;
        }
        _list.EndUpdate();
    }

    public static void Flatten(JsonNode? n, string prefix, List<(string, string)> out_)
    {
        switch (n)
        {
            case JsonObject o:
                foreach (var kv in o) Flatten(kv.Value, prefix.Length == 0 ? kv.Key : prefix + "." + kv.Key, out_);
                break;
            case JsonArray a:
                if (a.All(x => x is JsonValue) && a.Count <= 8)
                {
                    out_.Add((prefix, string.Join(" | ", a.Select(x => x?.ToJsonString() ?? "null"))));
                    break;
                }
                for (int i = 0; i < a.Count; ++i) Flatten(a[i], prefix + "." + i, out_);
                break;
            case null:
                out_.Add((prefix, "null"));
                break;
            default:
                out_.Add((prefix, n.ToJsonString().Trim('"')));
                break;
        }
    }
}
