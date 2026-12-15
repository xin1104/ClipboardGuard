namespace ClipboardGuard;

internal static class Program
{
    private const string SingleInstanceMutexName = @"Local\ClipboardGuard_SingleInstance_Mutex";
    private const string WakeUpEventName = @"Local\ClipboardGuard_WakeUp_Event";

    [STAThread]
    private static void Main(string[] args)
    {
        bool startSilent = args.Any(a =>
            a.Equals("--silent", StringComparison.OrdinalIgnoreCase) ||
            a.Equals("--minimized", StringComparison.OrdinalIgnoreCase) ||
            a.Equals("-silent", StringComparison.OrdinalIgnoreCase));

        using var mutex = new Mutex(initiallyOwned: true, SingleInstanceMutexName, out bool createdNew);
        if (!createdNew)
        {
            if (!startSilent)
            {
                try
                {
                    using EventWaitHandle existingWake = EventWaitHandle.OpenExisting(WakeUpEventName);
                    existingWake.Set();
                }
                catch
                {
                    // 已有实例正在初始化或退出时静默返回
                }
            }
            return;
        }

        EventWaitHandle? wakeEvent = null;
        try
        {
            wakeEvent = new EventWaitHandle(false, EventResetMode.AutoReset, WakeUpEventName);
        }
        catch
        {
            // 若事件创建受限则降级正常运行
        }

        ApplicationConfiguration.Initialize();

        using (wakeEvent)
        using (var context = new TrayApplicationContext(startSilent, wakeEvent))
        {
            Application.Run(context);
        }
    }
}
