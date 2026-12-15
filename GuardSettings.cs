using System.Text.Json;
using Microsoft.Win32;

namespace ClipboardGuard;

internal enum CustomRuleKind
{
    AutoRecover = 0,
    Exclude = 1
}

internal sealed class ProcessRuleItem
{
    public string ProcessName { get; set; } = string.Empty;
    public CustomRuleKind Kind { get; set; }
}

internal sealed class GuardSettings
{
    public bool GuardEnabled { get; set; } = true;
    public bool UniversalBackgroundGuard { get; set; } = true;
    public int BaseTimeoutSeconds { get; set; } = 3;
    public int MaxGraceSeconds { get; set; } = 10;
    public int TotalRecoveredCount { get; set; }
    public List<ProcessRuleItem> CustomRules { get; set; } = new();

    public void Normalize()
    {
        BaseTimeoutSeconds = Math.Clamp(BaseTimeoutSeconds, 2, 30);
        MaxGraceSeconds = Math.Clamp(MaxGraceSeconds, 3, 60);
        if (MaxGraceSeconds < BaseTimeoutSeconds)
        {
            MaxGraceSeconds = BaseTimeoutSeconds;
        }

        if (TotalRecoveredCount < 0)
        {
            TotalRecoveredCount = 0;
        }

        CustomRules ??= new List<ProcessRuleItem>();
        var dedup = new Dictionary<string, ProcessRuleItem>(StringComparer.OrdinalIgnoreCase);
        foreach (ProcessRuleItem item in CustomRules)
        {
            string normalized = NormalizeProcessName(item.ProcessName);
            if (string.IsNullOrEmpty(normalized))
            {
                continue;
            }

            string baseKey = Path.GetFileNameWithoutExtension(normalized);
            dedup[baseKey] = new ProcessRuleItem
            {
                ProcessName = normalized,
                Kind = item.Kind
            };
        }

        CustomRules = dedup.Values.ToList();
    }

    internal static string NormalizeProcessName(string? raw)
    {
        if (string.IsNullOrWhiteSpace(raw))
        {
            return string.Empty;
        }

        string name = Path.GetFileName(raw.Trim().Trim('"'));
        if (string.IsNullOrWhiteSpace(name))
        {
            return string.Empty;
        }

        if (!name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
        {
            name += ".exe";
        }

        return name;
    }
}

internal sealed class RecoveryRecord
{
    public string Timestamp { get; set; } = string.Empty;
    public string ProcessName { get; set; } = string.Empty;
    public double HeldSeconds { get; set; }
    public string Result { get; set; } = string.Empty;
}

internal static class SettingsStore
{
    private const int MaxHistoryItems = 100;

    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        WriteIndented = true
    };

    private static string AppDataDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "ClipboardGuard");

    private static string SettingsFilePath => Path.Combine(AppDataDir, "settings.json");
    private static string HistoryFilePath => Path.Combine(AppDataDir, "history.json");

    internal static GuardSettings LoadSettings(out bool isFirstRun)
    {
        isFirstRun = !File.Exists(SettingsFilePath);
        if (isFirstRun)
        {
            var initial = new GuardSettings();
            initial.Normalize();
            SaveSettings(initial);
            return initial;
        }

        try
        {
            string json = File.ReadAllText(SettingsFilePath);
            var settings = JsonSerializer.Deserialize<GuardSettings>(json) ?? new GuardSettings();
            settings.Normalize();
            return settings;
        }
        catch
        {
            var fallback = new GuardSettings();
            fallback.Normalize();
            return fallback;
        }
    }

    internal static void SaveSettings(GuardSettings settings)
    {
        try
        {
            settings.Normalize();
            Directory.CreateDirectory(AppDataDir);
            string json = JsonSerializer.Serialize(settings, JsonOptions);
            File.WriteAllText(SettingsFilePath, json);
        }
        catch
        {
            // 忽略磁盘偶发占用异常，保证守护稳定运行
        }
    }

    internal static List<RecoveryRecord> LoadHistory()
    {
        if (!File.Exists(HistoryFilePath))
        {
            return new List<RecoveryRecord>();
        }

        try
        {
            string json = File.ReadAllText(HistoryFilePath);
            var list = JsonSerializer.Deserialize<List<RecoveryRecord>>(json);
            return list ?? new List<RecoveryRecord>();
        }
        catch
        {
            return new List<RecoveryRecord>();
        }
    }

    internal static void SaveHistory(IReadOnlyList<RecoveryRecord> records)
    {
        try
        {
            Directory.CreateDirectory(AppDataDir);
            var trimmed = records.Count > MaxHistoryItems
                ? records.Take(MaxHistoryItems).ToList()
                : records.ToList();
            string json = JsonSerializer.Serialize(trimmed, JsonOptions);
            File.WriteAllText(HistoryFilePath, json);
        }
        catch
        {
            // 忽略磁盘偶发占用异常
        }
    }
}

internal static class StartupManager
{
    private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string ValueName = "ClipboardGuard";

    private static string BuildCommandLine()
    {
        string? exePath = Environment.ProcessPath;
        if (string.IsNullOrWhiteSpace(exePath))
        {
            return string.Empty;
        }

        return $"\"{exePath}\" --silent";
    }

    internal static bool IsAutoStartEnabled()
    {
        try
        {
            using RegistryKey? key = Registry.CurrentUser.OpenSubKey(RunKeyPath, false);
            string? value = key?.GetValue(ValueName) as string;
            if (string.IsNullOrWhiteSpace(value))
            {
                return false;
            }

            string? exePath = Environment.ProcessPath;
            if (string.IsNullOrWhiteSpace(exePath))
            {
                return true;
            }

            return value.Contains(exePath, StringComparison.OrdinalIgnoreCase);
        }
        catch
        {
            return false;
        }
    }

    internal static bool SetAutoStart(bool enable)
    {
        try
        {
            using RegistryKey? key = Registry.CurrentUser.OpenSubKey(RunKeyPath, true);
            if (key is null)
            {
                return false;
            }

            if (enable)
            {
                string cmd = BuildCommandLine();
                if (string.IsNullOrEmpty(cmd))
                {
                    return false;
                }

                key.SetValue(ValueName, cmd, RegistryValueKind.String);
            }
            else
            {
                key.DeleteValue(ValueName, false);
            }

            return true;
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// 若某受管程序生前无显式启动参数，尝试从当前用户自启注册表读取其官方静默启动参数。
    /// </summary>
    internal static string TryGetRegisteredStartupArguments(string exePath)
    {
        if (string.IsNullOrWhiteSpace(exePath))
        {
            return string.Empty;
        }

        try
        {
            using RegistryKey? key = Registry.CurrentUser.OpenSubKey(RunKeyPath, false);
            if (key is null)
            {
                return string.Empty;
            }

            foreach (string name in key.GetValueNames())
            {
                if (key.GetValue(name) is not string rawCmd || string.IsNullOrWhiteSpace(rawCmd))
                {
                    continue;
                }

                if (rawCmd.Contains(exePath, StringComparison.OrdinalIgnoreCase))
                {
                    return NativeMethods.ExtractArgumentsFromCommandLine(rawCmd, exePath);
                }
            }
        }
        catch
        {
            // 忽略注册表读取异常
        }

        return string.Empty;
    }
}
