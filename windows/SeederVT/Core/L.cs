using System.Collections.Generic;
using System.Globalization;
using System.Runtime.CompilerServices;

namespace SeederVT.Core;

/// <summary>
/// A program nyelve (magyar / angol / orosz). A forrásban minden szöveg magyar, <c>L.T("…")</c>-be csomagolva;
/// angolul / oroszul a generált szótár (Core/I18nEn.cs, Core/I18nRu.cs, forrás: tools/i18n/{en,ru}_windows.py,
/// generátor: tools/gen_i18n.py) adja. Automatikus módban a vezérlő nyelvét követi (/api/state "lang": a
/// terminál nyelve vagy a „Nyelv” beállítás szerint), kapcsolat előtt a Windows nyelvét. Nyelvváltáskor az
/// <see cref="Apply"/> a már megjelent vezérlők szövegeit cseréli, a változó szövegek a következő frissítéskor
/// jönnek az új nyelven.
/// </summary>
public static class L
{
    private static string _lang = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName switch
    {
        "hu" => "hu",
        "ru" => "ru",
        _ => "en",
    };

    /// <summary>angol nyelv (visszafelé kompatibilis)</summary>
    public static bool En => _lang == "en";

    /// <summary>a program nyelve: "hu" / "en" / "ru"</summary>
    public static string Code => _lang;

    /// <summary>a nyelv megváltozott (a felület szövegeit újra kell rakni)</summary>
    public static event Action? Changed;

    private static Dictionary<string, string>? Table => _lang switch
    {
        "en" => I18nEn.Table,
        "ru" => I18nRu.Table,
        _ => null,
    };

    public static string T(string hu) => Table != null && Table.TryGetValue(hu, out var e) ? e : hu;

    /// <summary>Csak jelölés a szótár-generátornak: a vezérlő kezdő (magyar) felirata, amit az
    /// <see cref="Apply"/> fordít le (így nyelvváltáskor is tudja, mi volt az eredeti).</summary>
    public static string N(string hu) => hu;

    /// <summary>Formázott szöveg ({0}, {1:F1} … helyőrzők, mint a string.Format).</summary>
    public static string T(string hu, params object?[] args) =>
        string.Format(_lang == "ru" ? CultureInfo.GetCultureInfo("ru-RU")
                      : _lang == "en" ? CultureInfo.GetCultureInfo("en-GB")
                      : CultureInfo.GetCultureInfo("hu-HU"), T(hu), args);

    /// <summary>Nyelv beállítása ("hu" / "en" / "ru"). true: változott.</summary>
    public static bool Set(string code)
    {
        if (code != "hu" && code != "en" && code != "ru") code = "en";
        if (code == _lang) return false;
        _lang = code;
        Changed?.Invoke();
        return true;
    }

    // ---------------------------------------------------------------- a megjelent vezérlők szövegei
    private static readonly ConditionalWeakTable<object, string> Orig = new();

    private static string Original(object o, string current)
    {
        if (Orig.TryGetValue(o, out var s)) return s;
        Orig.Add(o, current);
        return current;
    }

    /// <summary>A felirat az aktuális nyelven – ha még a kezdő szöveg (vagy annak fordítása) van rajta; a
    /// futás közben átírt (változó) szöveget a saját frissítése cseréli.</summary>
    private static string Translate(object o, string current)
    {
        var orig = Original(o, current);
        var tr = T(orig);
        return current == orig || current == tr ? T(orig) : current;
    }

    /// <summary>A vezérlőfa feliratai (gomb, címke, jelölőnégyzet, fül, oszlopfej, súgószöveg) az aktuális
    /// nyelven. Az első híváskor megjegyzi a magyar eredetit; a felhasználói adat (szövegmező) nem változik.</summary>
    public static void Apply(Control root)
    {
        if (root is ButtonBase || root is Label || root is GroupBox || root is TabPage)
        {
            if (!string.IsNullOrEmpty(root.Text)) root.Text = Translate(root, root.Text);
        }
        if (root is TextBox tb && !string.IsNullOrEmpty(tb.PlaceholderText))
            tb.PlaceholderText = Translate(tb, tb.PlaceholderText);
        if (root is ListView lv)
            foreach (ColumnHeader c in lv.Columns)
                if (!string.IsNullOrEmpty(c.Text)) c.Text = Translate(c, c.Text);
        foreach (Control c in root.Controls) Apply(c);
    }
}
