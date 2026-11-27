using System.Globalization;

namespace JyutpingSettings;

internal static class Texts
{
    private static readonly string Language = CultureInfo.CurrentUICulture.Name;
    private static readonly bool IsCantonese = Language.StartsWith("yue", StringComparison.OrdinalIgnoreCase);
    private static readonly bool IsWrittenHongKongChinese = Language.Equals("zh-HK", StringComparison.OrdinalIgnoreCase) ||
        Language.Equals("zh-Hant-HK", StringComparison.OrdinalIgnoreCase);

    private static readonly Dictionary<string, (string Cantonese, string WrittenChinese)> Translations = new(StringComparer.Ordinal)
    {
        ["Jyutping Settings"] = ("粵拼設定", "粵拼設定"),
        ["General"] = ("一般", "一般"),
        ["Input Memory"] = ("輸入記憶", "輸入記憶"),
        ["About"] = ("關於", "關於"),
        ["Character variant"] = ("漢字字形", "漢字字形"),
        ["Traditional"] = ("繁體", "繁體"),
        ["Hong Kong"] = ("香港", "香港"),
        ["Taiwan"] = ("臺灣", "臺灣"),
        ["Simplified"] = ("簡體", "簡體"),
        ["Candidates per page"] = ("每頁候選項數目", "每頁候選項數量"),
        ["Candidate size"] = ("候選字大小", "候選字大小"),
        ["Number size"] = ("序號大小", "序號大小"),
        ["Jyutping size"] = ("粵拼大小", "粵拼大小"),
        ["Connecting to Jyutping"] = ("正在連接粵拼", "正在連接粵拼"),
        ["Jyutping settings are unavailable. The app will reconnect."] = ("暫時讀唔到粵拼設定。程式會重新連接。", "暫時無法讀取粵拼設定。應用程式將重新連接。"),
        ["The setting could not be saved."] = ("儲存唔到呢項設定。", "無法儲存此設定。"),
        ["Jyutping website"] = ("粵拼網站", "粵拼網站"),
        ["Clear Input Memory"] = ("清空輸入記憶", "清空輸入記憶"),
        ["Clear Input Memory?"] = ("清空所有輸入記憶？", "是否清空所有輸入記憶？"),
        ["This removes the words Jyutping has learned."] = ("呢個動作會移除粵拼已學嘅詞語。", "此操作會移除粵拼已學習的詞語。"),
        ["Clear"] = ("清空", "清空"),
        ["Cancel"] = ("取消", "取消"),
        ["Input memory cleared."] = ("已清空輸入記憶。", "已清空輸入記憶。"),
        ["Could not clear input memory."] = ("無法清空輸入記憶。", "無法清空輸入記憶。"),
        ["Import Input Memory"] = ("導入輸入記憶", "導入輸入記憶"),
        ["Export Input Memory"] = ("導出輸入記憶", "導出輸入記憶"),
        ["Jyutping memory file"] = ("粵拼輸入記憶檔案", "粵拼輸入記憶檔案"),
        ["Importing input memory…"] = ("正在導入輸入記憶…", "正在導入輸入記憶…"),
        ["Exporting input memory…"] = ("正在導出輸入記憶…", "正在導出輸入記憶…"),
        ["Input memory imported."] = ("已導入輸入記憶。", "已導入輸入記憶。"),
        ["Input memory exported."] = ("已導出輸入記憶。", "已導出輸入記憶。"),
        ["Memory transfer cancelled."] = ("已取消導入或導出。", "已取消導入或導出。"),
        ["Memory transfer failed."] = ("導入或導出失敗。", "導入或導出失敗。"),
    };

    internal static string Get(string english)
    {
        if ((IsCantonese || IsWrittenHongKongChinese) && Translations.TryGetValue(english, out var translated))
        {
            return IsCantonese ? translated.Cantonese : translated.WrittenChinese;
        }
        return english;
    }
}
