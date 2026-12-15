using System.Drawing;

namespace ClipboardGuard;

/// <summary>
/// 极轻量级状态与策略配置主窗体，按需创建，关闭时销毁释放内存回托盘。
/// </summary>
internal sealed class MainForm : Form
{
    private readonly ClipboardGuardEngine _engine;
    private readonly Icon _appIcon;
    private readonly Action _syncMenuStatesAction;
    private readonly bool _allowExit;

    private readonly Font _sectionFont;
    private readonly Font _labelFont;
    private readonly Font _valueFont;
    private readonly Font _smallFont;
    private readonly Font _buttonFont;

    private readonly ModernBadge _statusBadge;
    private readonly Label _lockProcValue;
    private readonly Label _ownerProcValue;
    private readonly Label _heldDurationValue;
    private readonly Label _recoveredCountValue;
    private readonly ModernButton _releaseButton;

    private readonly ModernToggle _guardToggle;
    private readonly ModernToggle _universalToggle;
    private readonly ModernToggle _autoStartToggle;
    private readonly NumericUpDown _baseTimeoutInput;
    private readonly NumericUpDown _maxGraceInput;

    private readonly BufferedListView _historyList;
    private readonly Label _emptyHistoryLabel;
    private readonly Label _footerStatusLabel;

    private bool _suppressSettingEvents;

    internal MainForm(ClipboardGuardEngine engine, Icon appIcon, Action syncMenuStatesAction, string latestStatus)
    {
        _engine = engine;
        _appIcon = appIcon;
        _syncMenuStatesAction = syncMenuStatesAction;
        _allowExit = false;

        Text = "剪贴板守护";
        Icon = appIcon;
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        MinimizeBox = true;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Color.FromArgb(245, 247, 250);
        AutoScaleMode = AutoScaleMode.None;
        DoubleBuffered = true;

        _sectionFont = new Font("Microsoft YaHei UI", 10F, FontStyle.Bold, GraphicsUnit.Point);
        _labelFont = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);
        _valueFont = new Font("Microsoft YaHei UI", 9.5F, FontStyle.Bold, GraphicsUnit.Point);
        _smallFont = new Font("Microsoft YaHei UI", 8.5F, FontStyle.Regular, GraphicsUnit.Point);
        _buttonFont = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);

        int margin = S(16);
        int cardGap = S(12);
        int cardWidth = S(448);
        int innerPad = S(16);
        int contentWidth = cardWidth - innerPad * 2;
        int colWidth = (contentWidth - S(16)) / 2;

        // ===== 卡片 1：剪贴板状态 =====
        var statusCard = new ModernCard
        {
            Left = margin,
            Top = margin,
            Width = cardWidth,
            Height = S(178),
            CornerRadius = S(10)
        };

        var statusTitle = new Label
        {
            Text = "剪贴板状态",
            Font = _sectionFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoSize = true,
            Left = innerPad,
            Top = S(14)
        };

        _statusBadge = new ModernBadge
        {
            Font = _smallFont,
            Width = S(96),
            Height = S(26),
            Left = cardWidth - innerPad - S(96),
            Top = S(12)
        };

        int gridTop1 = S(50);
        int gridTop2 = S(92);
        int rightColX = innerPad + colWidth + S(16);

        _lockProcValue = CreateMetricBlock(statusCard, "占用进程", innerPad, gridTop1, colWidth);
        _ownerProcValue = CreateMetricBlock(statusCard, "当前所有者", rightColX, gridTop1, colWidth);
        _heldDurationValue = CreateMetricBlock(statusCard, "占用时长", innerPad, gridTop2, colWidth);
        _recoveredCountValue = CreateMetricBlock(statusCard, "累计恢复", rightColX, gridTop2, colWidth);

        _releaseButton = new ModernButton
        {
            Text = "立即释放占用",
            Font = _buttonFont,
            IsPrimary = true,
            CornerRadius = S(6),
            Left = innerPad,
            Top = S(134),
            Width = S(124),
            Height = S(32)
        };
        _releaseButton.Click += OnReleaseButtonClick;

        statusCard.Controls.Add(statusTitle);
        statusCard.Controls.Add(_statusBadge);
        statusCard.Controls.Add(_releaseButton);

        // ===== 卡片 2：守护设置 =====
        var settingsCard = new ModernCard
        {
            Left = margin,
            Top = statusCard.Bottom + cardGap,
            Width = cardWidth,
            Height = S(238),
            CornerRadius = S(10)
        };

        var settingsTitle = new Label
        {
            Text = "守护设置",
            Font = _sectionFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoSize = true,
            Left = innerPad,
            Top = S(14)
        };
        settingsCard.Controls.Add(settingsTitle);

        int toggleW = S(42);
        int toggleH = S(22);
        int rightToggleX = cardWidth - innerPad - toggleW;

        int row1Y = S(48);
        int row2Y = S(78);
        int row3Y = S(108);
        int row4Y = S(138);
        int row5Y = S(170);
        int row6Y = S(200);

        AddRowLabel(settingsCard, "自动解锁守护", innerPad, row1Y);
        _guardToggle = new ModernToggle
        {
            Left = rightToggleX,
            Top = row1Y,
            Width = toggleW,
            Height = toggleH
        };
        _guardToggle.CheckedChanged += OnGuardToggleChanged;
        settingsCard.Controls.Add(_guardToggle);

        AddRowLabel(settingsCard, "通用后台守护", innerPad, row2Y);
        _universalToggle = new ModernToggle
        {
            Left = rightToggleX,
            Top = row2Y,
            Width = toggleW,
            Height = toggleH
        };
        _universalToggle.CheckedChanged += OnUniversalToggleChanged;
        settingsCard.Controls.Add(_universalToggle);

        AddRowLabel(settingsCard, "开机自动启动", innerPad, row3Y);
        _autoStartToggle = new ModernToggle
        {
            Left = rightToggleX,
            Top = row3Y,
            Width = toggleW,
            Height = toggleH
        };
        _autoStartToggle.CheckedChanged += OnAutoStartToggleChanged;
        settingsCard.Controls.Add(_autoStartToggle);

        AddRowLabel(settingsCard, "受管进程名单", innerPad, row4Y);
        var manageRulesButton = new ModernButton
        {
            Text = "管理",
            Font = _smallFont,
            IsPrimary = false,
            CornerRadius = S(6),
            Width = S(68),
            Height = S(25),
            Left = cardWidth - innerPad - S(68),
            Top = row4Y - S(1)
        };
        manageRulesButton.Click += OnManageRulesClick;
        settingsCard.Controls.Add(manageRulesButton);

        int unitW = S(22);
        int numW = S(68);
        int numX = cardWidth - innerPad - unitW - numW - S(4);

        AddRowLabel(settingsCard, "基础超时时间", innerPad, row5Y);
        _baseTimeoutInput = CreateNumberInput(numX, row5Y - S(2), numW, 2, 30, _engine.Settings.BaseTimeoutSeconds);
        _baseTimeoutInput.ValueChanged += OnTimeoutInputChanged;
        settingsCard.Controls.Add(_baseTimeoutInput);
        AddUnitLabel(settingsCard, "秒", cardWidth - innerPad - unitW, row5Y);

        AddRowLabel(settingsCard, "传输宽限上限", innerPad, row6Y);
        _maxGraceInput = CreateNumberInput(numX, row6Y - S(2), numW, 5, 60, _engine.Settings.MaxGraceSeconds);
        _maxGraceInput.ValueChanged += OnTimeoutInputChanged;
        settingsCard.Controls.Add(_maxGraceInput);
        AddUnitLabel(settingsCard, "秒", cardWidth - innerPad - unitW, row6Y);

        // ===== 卡片 3：恢复记录 =====
        var historyCard = new ModernCard
        {
            Left = margin,
            Top = settingsCard.Bottom + cardGap,
            Width = cardWidth,
            Height = S(162),
            CornerRadius = S(10)
        };

        var historyTitle = new Label
        {
            Text = "恢复记录",
            Font = _sectionFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoSize = true,
            Left = innerPad,
            Top = S(14)
        };

        var clearButton = new ModernButton
        {
            Text = "清空",
            Font = _smallFont,
            IsPrimary = false,
            CornerRadius = S(6),
            Width = S(52),
            Height = S(24),
            Left = cardWidth - innerPad - S(52),
            Top = S(12)
        };
        clearButton.Click += (_, _) => _engine.ClearHistory();

        _historyList = new BufferedListView
        {
            View = View.Details,
            FullRowSelect = true,
            GridLines = false,
            HeaderStyle = ColumnHeaderStyle.Nonclickable,
            BorderStyle = BorderStyle.FixedSingle,
            BackColor = Color.White,
            ForeColor = Color.FromArgb(31, 41, 55),
            Font = _smallFont,
            Left = innerPad,
            Top = S(44),
            Width = contentWidth,
            Height = S(104)
        };
        _historyList.Columns.Add("时间", S(108));
        _historyList.Columns.Add("进程", S(128));
        _historyList.Columns.Add("占用时长", S(74));
        _historyList.Columns.Add("处理结果", contentWidth - S(314));

        _emptyHistoryLabel = new Label
        {
            Text = "暂无恢复记录",
            Font = _smallFont,
            ForeColor = Color.FromArgb(156, 163, 175),
            BackColor = Color.White,
            TextAlign = ContentAlignment.MiddleCenter,
            Left = innerPad + S(2),
            Top = S(76),
            Width = contentWidth - S(4),
            Height = S(58)
        };

        historyCard.Controls.Add(historyTitle);
        historyCard.Controls.Add(clearButton);
        historyCard.Controls.Add(_historyList);
        historyCard.Controls.Add(_emptyHistoryLabel);
        _emptyHistoryLabel.BringToFront();

        // ===== 底部极简状态栏 =====
        int footerTop = historyCard.Bottom + S(10);
        _footerStatusLabel = new Label
        {
            Text = latestStatus,
            Font = _smallFont,
            ForeColor = Color.FromArgb(107, 114, 128),
            AutoEllipsis = true,
            Left = margin + S(2),
            Top = footerTop,
            Width = S(360),
            Height = S(20)
        };

        var versionLabel = new Label
        {
            Text = "v1.1.0",
            Font = _smallFont,
            ForeColor = Color.FromArgb(156, 163, 175),
            TextAlign = ContentAlignment.TopRight,
            Left = margin + cardWidth - S(72),
            Top = footerTop,
            Width = S(70),
            Height = S(20)
        };

        Controls.Add(statusCard);
        Controls.Add(settingsCard);
        Controls.Add(historyCard);
        Controls.Add(_footerStatusLabel);
        Controls.Add(versionLabel);

        ClientSize = new Size(cardWidth + margin * 2, footerTop + S(28));

        SyncControlsFromSettings();
        ApplySnapshot(_engine.CurrentSnapshot);
        RefreshHistory();

        _engine.SnapshotUpdated += OnSnapshotUpdated;
        _engine.HistoryChanged += OnHistoryChanged;
        _engine.StatusMessageChanged += OnStatusMessageChanged;
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        NativeMethods.EnableRoundedCorners(Handle);
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (!_allowExit && e.CloseReason == CloseReason.UserClosing)
        {
            // 关闭窗口即销毁释放 UI 资源，保留后台托盘常驻
            base.OnFormClosing(e);
            return;
        }

        base.OnFormClosing(e);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            _engine.SnapshotUpdated -= OnSnapshotUpdated;
            _engine.HistoryChanged -= OnHistoryChanged;
            _engine.StatusMessageChanged -= OnStatusMessageChanged;

            _sectionFont.Dispose();
            _labelFont.Dispose();
            _valueFont.Dispose();
            _smallFont.Dispose();
            _buttonFont.Dispose();
        }

        base.Dispose(disposing);
    }

    internal void SyncControlsFromSettings()
    {
        _suppressSettingEvents = true;
        try
        {
            _guardToggle.SetCheckedSilently(_engine.Settings.GuardEnabled);
            _universalToggle.SetCheckedSilently(_engine.Settings.UniversalBackgroundGuard);
            _autoStartToggle.SetCheckedSilently(StartupManager.IsAutoStartEnabled());
            _baseTimeoutInput.Value = Math.Clamp(_engine.Settings.BaseTimeoutSeconds, 2, 30);
            _maxGraceInput.Value = Math.Clamp(_engine.Settings.MaxGraceSeconds, 5, 60);
        }
        finally
        {
            _suppressSettingEvents = false;
        }
    }

    private void OnSnapshotUpdated(ClipboardSnapshot snapshot)
    {
        if (IsDisposed || !IsHandleCreated)
        {
            return;
        }

        if (InvokeRequired)
        {
            BeginInvoke(() => ApplySnapshot(snapshot));
            return;
        }

        ApplySnapshot(snapshot);
    }

    private void OnHistoryChanged()
    {
        if (IsDisposed || !IsHandleCreated)
        {
            return;
        }

        if (InvokeRequired)
        {
            BeginInvoke(RefreshHistory);
            return;
        }

        RefreshHistory();
    }

    private void OnStatusMessageChanged(string message)
    {
        if (IsDisposed || !IsHandleCreated)
        {
            return;
        }

        if (InvokeRequired)
        {
            BeginInvoke(() => _footerStatusLabel.Text = message);
            return;
        }

        _footerStatusLabel.Text = message;
    }

    private void ApplySnapshot(ClipboardSnapshot snapshot)
    {
        switch (snapshot.State)
        {
            case GuardVisualState.Normal:
                _statusBadge.SetState(
                    "正常",
                    Color.FromArgb(236, 253, 245),
                    Color.FromArgb(5, 150, 105),
                    Color.FromArgb(16, 185, 129));
                break;
            case GuardVisualState.Occupied:
                _statusBadge.SetState(
                    "占用中",
                    Color.FromArgb(255, 251, 235),
                    Color.FromArgb(180, 83, 9),
                    Color.FromArgb(245, 158, 11));
                break;
            case GuardVisualState.TransferGrace:
                _statusBadge.SetState(
                    "传输宽限中",
                    Color.FromArgb(239, 246, 255),
                    Color.FromArgb(29, 78, 216),
                    Color.FromArgb(59, 130, 246));
                break;
            default:
                _statusBadge.SetState(
                    "已暂停",
                    Color.FromArgb(243, 244, 246),
                    Color.FromArgb(107, 114, 128),
                    Color.FromArgb(156, 163, 175));
                break;
        }

        _lockProcValue.Text = snapshot.LockProcessName;
        _ownerProcValue.Text = snapshot.OwnerProcessName;
        _heldDurationValue.Text = $"{snapshot.HeldSeconds:0.0} 秒";
        _recoveredCountValue.Text = $"{_engine.Settings.TotalRecoveredCount} 次";
    }

    private void RefreshHistory()
    {
        _historyList.BeginUpdate();
        try
        {
            _historyList.Items.Clear();
            foreach (RecoveryRecord rec in _engine.History)
            {
                var item = new ListViewItem(rec.Timestamp);
                item.SubItems.Add(rec.ProcessName);
                item.SubItems.Add($"{rec.HeldSeconds:0.0} 秒");
                item.SubItems.Add(rec.Result);
                _historyList.Items.Add(item);
            }
        }
        finally
        {
            _historyList.EndUpdate();
        }

        _emptyHistoryLabel.Visible = _engine.History.Count == 0;
        _recoveredCountValue.Text = $"{_engine.Settings.TotalRecoveredCount} 次";
    }

    private void OnReleaseButtonClick(object? sender, EventArgs e)
    {
        (_, string msg) = _engine.TryManualRelease(this);
        _footerStatusLabel.Text = msg;
    }

    private void OnGuardToggleChanged(object? sender, EventArgs e)
    {
        if (_suppressSettingEvents)
        {
            return;
        }

        _engine.SetGuardEnabled(_guardToggle.Checked);
        _syncMenuStatesAction();
    }

    private void OnUniversalToggleChanged(object? sender, EventArgs e)
    {
        if (_suppressSettingEvents)
        {
            return;
        }

        _engine.SetUniversalGuardEnabled(_universalToggle.Checked);
        _syncMenuStatesAction();
    }

    private void OnAutoStartToggleChanged(object? sender, EventArgs e)
    {
        if (_suppressSettingEvents)
        {
            return;
        }

        bool target = _autoStartToggle.Checked;
        bool ok = StartupManager.SetAutoStart(target);
        if (!ok)
        {
            _suppressSettingEvents = true;
            _autoStartToggle.SetCheckedSilently(StartupManager.IsAutoStartEnabled());
            _suppressSettingEvents = false;
            _footerStatusLabel.Text = "开机自启设置失败";
            return;
        }

        _footerStatusLabel.Text = target ? "已开启开机自动启动" : "已关闭开机自动启动";
        _syncMenuStatesAction();
    }

    private void OnManageRulesClick(object? sender, EventArgs e)
    {
        using var dialog = new ProcessRulesForm(_engine, _appIcon);
        dialog.ShowDialog(this);
    }

    private void OnTimeoutInputChanged(object? sender, EventArgs e)
    {
        if (_suppressSettingEvents)
        {
            return;
        }

        int baseSec = (int)_baseTimeoutInput.Value;
        int graceSec = (int)_maxGraceInput.Value;
        if (graceSec < baseSec)
        {
            graceSec = baseSec;
            _suppressSettingEvents = true;
            _maxGraceInput.Value = graceSec;
            _suppressSettingEvents = false;
        }

        _engine.UpdateTimeouts(baseSec, graceSec);
    }

    private Label CreateMetricBlock(Control parent, string title, int x, int y, int width)
    {
        var titleLbl = new Label
        {
            Text = title,
            Font = _smallFont,
            ForeColor = Color.FromArgb(107, 114, 128),
            Left = x,
            Top = y,
            Width = width,
            Height = S(16)
        };

        var valLbl = new Label
        {
            Text = "无",
            Font = _valueFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoEllipsis = true,
            Left = x,
            Top = y + S(17),
            Width = width,
            Height = S(20)
        };

        parent.Controls.Add(titleLbl);
        parent.Controls.Add(valLbl);
        return valLbl;
    }

    private void AddRowLabel(Control parent, string text, int x, int y)
    {
        var lbl = new Label
        {
            Text = text,
            Font = _labelFont,
            ForeColor = Color.FromArgb(31, 41, 55),
            AutoSize = true,
            Left = x,
            Top = y + S(2)
        };
        parent.Controls.Add(lbl);
    }

    private void AddUnitLabel(Control parent, string text, int x, int y)
    {
        var lbl = new Label
        {
            Text = text,
            Font = _labelFont,
            ForeColor = Color.FromArgb(107, 114, 128),
            AutoSize = true,
            Left = x,
            Top = y + S(2)
        };
        parent.Controls.Add(lbl);
    }

    private NumericUpDown CreateNumberInput(int x, int y, int width, int min, int max, int value)
    {
        return new NumericUpDown
        {
            Left = x,
            Top = y,
            Width = width,
            Font = _labelFont,
            Minimum = min,
            Maximum = max,
            Value = Math.Clamp(value, min, max),
            TextAlign = HorizontalAlignment.Right,
            BorderStyle = BorderStyle.FixedSingle
        };
    }

    private int S(int px) => (int)Math.Round(px * DeviceDpi / 96.0);
}
