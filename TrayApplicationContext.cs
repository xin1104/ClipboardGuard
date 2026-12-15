namespace ClipboardGuard;

/// <summary>
/// 无窗体托盘驻留上下文：静默启动时不实例化主窗体，按需弹出并管理单实例唤醒。
/// </summary>
internal sealed class TrayApplicationContext : ApplicationContext
{
    private readonly ClipboardGuardEngine _engine;
    private readonly TrayIconSet _icons;
    private readonly NotifyIcon _notifyIcon;
    private readonly ContextMenuStrip _menu;
    private readonly ToolStripMenuItem _guardMenuItem;
    private readonly ToolStripMenuItem _universalMenuItem;
    private readonly ToolStripMenuItem _autoStartMenuItem;
    private readonly Control _uiMarshalHost;
    private readonly RegisteredWaitHandle? _wakeRegistration;

    private MainForm? _mainForm;
    private GuardVisualState _lastTrayState;
    private string _latestStatusMessage;
    private bool _exiting;

    internal TrayApplicationContext(bool startSilent, EventWaitHandle? wakeEvent)
    {
        GuardSettings settings = SettingsStore.LoadSettings(out bool isFirstRun);
        if (isFirstRun)
        {
            StartupManager.SetAutoStart(true);
        }

        List<RecoveryRecord> history = SettingsStore.LoadHistory();
        _engine = new ClipboardGuardEngine(settings, history);
        _icons = new TrayIconSet();
        _latestStatusMessage = settings.GuardEnabled ? "守护运行中" : "守护已暂停";

        // 轻量不可见句柄宿主，用于在未打开主窗体时将跨线程唤醒信号安全投递至 UI 线程
        _uiMarshalHost = new Control();
        _uiMarshalHost.CreateControl();

        _menu = new ContextMenuStrip
        {
            Renderer = new ModernMenuRenderer(),
            Font = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point),
            ShowImageMargin = true
        };

        var openItem = new ToolStripMenuItem("打开主界面")
        {
            Font = new Font("Microsoft YaHei UI", 9F, FontStyle.Bold, GraphicsUnit.Point)
        };
        openItem.Click += (_, _) => ShowMainWindow();

        var releaseItem = new ToolStripMenuItem("立即释放占用");
        releaseItem.Click += (_, _) => _engine.TryManualRelease(_mainForm);

        _guardMenuItem = new ToolStripMenuItem("自动解锁守护")
        {
            CheckOnClick = false
        };
        _guardMenuItem.Click += (_, _) =>
        {
            _engine.SetGuardEnabled(!_engine.Settings.GuardEnabled);
            SyncMenuStates();
            _mainForm?.SyncControlsFromSettings();
        };

        _universalMenuItem = new ToolStripMenuItem("通用后台守护")
        {
            CheckOnClick = false
        };
        _universalMenuItem.Click += (_, _) =>
        {
            _engine.SetUniversalGuardEnabled(!_engine.Settings.UniversalBackgroundGuard);
            SyncMenuStates();
            _mainForm?.SyncControlsFromSettings();
        };

        _autoStartMenuItem = new ToolStripMenuItem("开机自动启动")
        {
            CheckOnClick = false
        };
        _autoStartMenuItem.Click += (_, _) =>
        {
            bool target = !StartupManager.IsAutoStartEnabled();
            StartupManager.SetAutoStart(target);
            SyncMenuStates();
            _mainForm?.SyncControlsFromSettings();
        };

        var exitItem = new ToolStripMenuItem("退出");
        exitItem.Click += (_, _) => ExitApplication();

        _menu.Items.Add(openItem);
        _menu.Items.Add(releaseItem);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(_guardMenuItem);
        _menu.Items.Add(_universalMenuItem);
        _menu.Items.Add(_autoStartMenuItem);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(exitItem);
        _menu.Opening += (_, _) => SyncMenuStates();

        _lastTrayState = _engine.CurrentSnapshot.State;
        _notifyIcon = new NotifyIcon
        {
            Icon = _icons.GetForState(_lastTrayState),
            Text = GetTrayTooltip(_lastTrayState),
            ContextMenuStrip = _menu,
            Visible = true
        };
        _notifyIcon.MouseClick += (_, e) =>
        {
            if (e.Button == MouseButtons.Left)
            {
                ShowMainWindow();
            }
        };
        _notifyIcon.DoubleClick += (_, _) => ShowMainWindow();

        _engine.SnapshotUpdated += OnSnapshotUpdated;
        _engine.StatusMessageChanged += msg => _latestStatusMessage = msg;

        if (wakeEvent is not null)
        {
            _wakeRegistration = ThreadPool.RegisterWaitForSingleObject(
                wakeEvent,
                (_, _) =>
                {
                    if (!_exiting && _uiMarshalHost.IsHandleCreated)
                    {
                        try
                        {
                            _uiMarshalHost.BeginInvoke(ShowMainWindow);
                        }
                        catch
                        {
                            // 退出期间忽略句柄销毁竞态
                        }
                    }
                },
                null,
                Timeout.Infinite,
                executeOnlyOnce: false);
        }

        SyncMenuStates();
        _engine.Start();

        if (!startSilent)
        {
            ShowMainWindow();
        }
    }

    private void OnSnapshotUpdated(ClipboardSnapshot snapshot)
    {
        if (snapshot.State == _lastTrayState)
        {
            return;
        }

        _lastTrayState = snapshot.State;
        _notifyIcon.Icon = _icons.GetForState(snapshot.State);
        _notifyIcon.Text = GetTrayTooltip(snapshot.State);
    }

    private void SyncMenuStates()
    {
        _guardMenuItem.Checked = _engine.Settings.GuardEnabled;
        _universalMenuItem.Checked = _engine.Settings.UniversalBackgroundGuard;
        _autoStartMenuItem.Checked = StartupManager.IsAutoStartEnabled();
    }

    private void ShowMainWindow()
    {
        if (_exiting)
        {
            return;
        }

        if (_mainForm is null || _mainForm.IsDisposed)
        {
            _mainForm = new MainForm(_engine, _icons.WindowIcon, SyncMenuStates, _latestStatusMessage);
            _mainForm.FormClosed += (_, _) =>
            {
                _mainForm?.Dispose();
                _mainForm = null;
            };
            _mainForm.Show();
        }
        else
        {
            if (_mainForm.WindowState == FormWindowState.Minimized)
            {
                _mainForm.WindowState = FormWindowState.Normal;
            }
            _mainForm.Show();
        }

        _mainForm.Activate();
    }

    private void ExitApplication()
    {
        if (_exiting)
        {
            return;
        }

        _exiting = true;
        _notifyIcon.Visible = false;
        _mainForm?.Close();
        _mainForm?.Dispose();
        _mainForm = null;
        ExitThread();
    }

    private static string GetTrayTooltip(GuardVisualState state) => state switch
    {
        GuardVisualState.Occupied => "剪贴板守护 - 检测到占用",
        GuardVisualState.TransferGrace => "剪贴板守护 - 传输宽限中",
        GuardVisualState.Paused => "剪贴板守护 - 已暂停",
        _ => "剪贴板守护 - 运行中"
    };

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            _wakeRegistration?.Unregister(null);
            _notifyIcon.Visible = false;
            _notifyIcon.Dispose();
            _menu.Dispose();
            _engine.Dispose();
            _icons.Dispose();
            _uiMarshalHost.Dispose();
        }

        base.Dispose(disposing);
    }
}
