using System.Diagnostics;

namespace ClipboardGuard;

/// <summary>
/// 简洁的内置适配范围查看与自定义进程规则管理弹窗。
/// </summary>
internal sealed class ProcessRulesForm : Form
{
    private readonly ClipboardGuardEngine _engine;
    private readonly List<ProcessRuleItem> _workingRules;

    private readonly Font _sectionFont;
    private readonly Font _labelFont;
    private readonly Font _smallFont;
    private readonly Font _buttonFont;

    private readonly ComboBox _processCombo;
    private readonly ComboBox _kindCombo;
    private readonly BufferedListView _rulesList;
    private readonly Label _emptyLabel;
    private readonly Label _hintLabel;

    internal ProcessRulesForm(ClipboardGuardEngine engine, Icon appIcon)
    {
        _engine = engine;
        _workingRules = engine.Settings.CustomRules
            .Select(r => new ProcessRuleItem { ProcessName = r.ProcessName, Kind = r.Kind })
            .ToList();

        Text = "进程规则管理";
        Icon = appIcon;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        MinimizeBox = false;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.CenterParent;
        BackColor = Color.FromArgb(245, 247, 250);
        AutoScaleMode = AutoScaleMode.None;
        DoubleBuffered = true;

        _sectionFont = new Font("Microsoft YaHei UI", 10F, FontStyle.Bold, GraphicsUnit.Point);
        _labelFont = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);
        _smallFont = new Font("Microsoft YaHei UI", 8.5F, FontStyle.Regular, GraphicsUnit.Point);
        _buttonFont = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);

        int margin = S(16);
        int cardGap = S(12);
        int cardWidth = S(432);
        int innerPad = S(16);
        int contentWidth = cardWidth - innerPad * 2;

        // ===== 卡片 1：内置已适配范围 =====
        var builtInCard = new ModernCard
        {
            Left = margin,
            Top = margin,
            Width = cardWidth,
            Height = S(122),
            CornerRadius = S(10)
        };

        var builtInTitle = new Label
        {
            Text = "内置已适配范围",
            Font = _sectionFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoSize = true,
            Left = innerPad,
            Top = S(14)
        };
        builtInCard.Controls.Add(builtInTitle);

        int colW = (contentWidth - S(12)) / 2;
        for (int i = 0; i < ProcessClassifier.BuiltInSupportedGroups.Length; i++)
        {
            int col = i % 2;
            int row = i / 2;
            var itemLbl = new Label
            {
                Text = "· " + ProcessClassifier.BuiltInSupportedGroups[i],
                Font = _smallFont,
                ForeColor = Color.FromArgb(55, 65, 81),
                AutoEllipsis = true,
                Left = innerPad + col * (colW + S(12)),
                Top = S(46) + row * S(22),
                Width = colW,
                Height = S(20)
            };
            builtInCard.Controls.Add(itemLbl);
        }

        // ===== 卡片 2：自定义规则 =====
        var customCard = new ModernCard
        {
            Left = margin,
            Top = builtInCard.Bottom + cardGap,
            Width = cardWidth,
            Height = S(268),
            CornerRadius = S(10)
        };

        var customTitle = new Label
        {
            Text = "自定义规则",
            Font = _sectionFont,
            ForeColor = Color.FromArgb(17, 24, 39),
            AutoSize = true,
            Left = innerPad,
            Top = S(14)
        };
        customCard.Controls.Add(customTitle);

        int inputY = S(46);
        int addBtnW = S(60);
        int kindW = S(96);
        int gap = S(8);
        int procW = contentWidth - kindW - addBtnW - gap * 2;

        _processCombo = new ComboBox
        {
            DropDownStyle = ComboBoxStyle.DropDown,
            Font = _labelFont,
            Left = innerPad,
            Top = inputY,
            Width = procW
        };
        PopulateRunningProcesses();

        _kindCombo = new ComboBox
        {
            DropDownStyle = ComboBoxStyle.DropDownList,
            Font = _labelFont,
            Left = _processCombo.Right + gap,
            Top = inputY,
            Width = kindW
        };
        _kindCombo.Items.Add("自动解锁");
        _kindCombo.Items.Add("排除保护");
        _kindCombo.SelectedIndex = 0;

        var addButton = new ModernButton
        {
            Text = "添加",
            Font = _buttonFont,
            IsPrimary = true,
            CornerRadius = S(6),
            Left = _kindCombo.Right + gap,
            Top = inputY - S(1),
            Width = addBtnW,
            Height = S(27)
        };
        addButton.Click += OnAddRuleClick;

        _rulesList = new BufferedListView
        {
            View = View.Details,
            FullRowSelect = true,
            MultiSelect = false,
            GridLines = false,
            HeaderStyle = ColumnHeaderStyle.Nonclickable,
            BorderStyle = BorderStyle.FixedSingle,
            BackColor = Color.White,
            ForeColor = Color.FromArgb(31, 41, 55),
            Font = _smallFont,
            Left = innerPad,
            Top = S(84),
            Width = contentWidth,
            Height = S(130)
        };
        _rulesList.Columns.Add("进程名称", contentWidth - S(116));
        _rulesList.Columns.Add("处理策略", S(112));

        _emptyLabel = new Label
        {
            Text = "暂无自定义规则",
            Font = _smallFont,
            ForeColor = Color.FromArgb(156, 163, 175),
            BackColor = Color.White,
            TextAlign = ContentAlignment.MiddleCenter,
            Left = innerPad + S(2),
            Top = S(118),
            Width = contentWidth - S(4),
            Height = S(76)
        };

        var removeButton = new ModernButton
        {
            Text = "移除选中",
            Font = _smallFont,
            IsPrimary = false,
            CornerRadius = S(6),
            Left = innerPad,
            Top = S(224),
            Width = S(84),
            Height = S(28)
        };
        removeButton.Click += OnRemoveRuleClick;

        _hintLabel = new Label
        {
            Text = string.Empty,
            Font = _smallFont,
            ForeColor = Color.FromArgb(107, 114, 128),
            TextAlign = ContentAlignment.MiddleRight,
            AutoEllipsis = true,
            Left = removeButton.Right + S(10),
            Top = S(226),
            Width = contentWidth - removeButton.Width - S(10),
            Height = S(24)
        };

        customCard.Controls.Add(_processCombo);
        customCard.Controls.Add(_kindCombo);
        customCard.Controls.Add(addButton);
        customCard.Controls.Add(_rulesList);
        customCard.Controls.Add(_emptyLabel);
        customCard.Controls.Add(removeButton);
        customCard.Controls.Add(_hintLabel);
        _emptyLabel.BringToFront();

        // ===== 底部完成按钮 =====
        int bottomY = customCard.Bottom + S(12);
        var doneButton = new ModernButton
        {
            Text = "完成",
            Font = _buttonFont,
            IsPrimary = true,
            CornerRadius = S(6),
            Width = S(84),
            Height = S(30),
            Left = margin + cardWidth - S(84),
            Top = bottomY
        };
        doneButton.Click += (_, _) => Close();

        Controls.Add(builtInCard);
        Controls.Add(customCard);
        Controls.Add(doneButton);

        ClientSize = new Size(cardWidth + margin * 2, doneButton.Bottom + margin);
        RefreshRulesList();
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        NativeMethods.EnableRoundedCorners(Handle);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            _sectionFont.Dispose();
            _labelFont.Dispose();
            _smallFont.Dispose();
            _buttonFont.Dispose();
        }

        base.Dispose(disposing);
    }

    private void PopulateRunningProcesses()
    {
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        try
        {
            foreach (Process proc in Process.GetProcesses())
            {
                try
                {
                    if (!NativeMethods.IsCurrentUserSession((uint)proc.Id))
                    {
                        continue;
                    }

                    string exeName = proc.ProcessName + ".exe";
                    if (!ProcessClassifier.IsSystemCritical(exeName))
                    {
                        names.Add(exeName);
                    }
                }
                catch
                {
                    // 忽略无权限访问的瞬态进程
                }
                finally
                {
                    proc.Dispose();
                }
            }
        }
        catch
        {
            // 忽略枚举异常
        }

        foreach (string n in names.OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
        {
            _processCombo.Items.Add(n);
        }
    }

    private void OnAddRuleClick(object? sender, EventArgs e)
    {
        string normalized = GuardSettings.NormalizeProcessName(_processCombo.Text);
        if (string.IsNullOrEmpty(normalized))
        {
            _hintLabel.Text = "请输入进程名称";
            return;
        }

        if (ProcessClassifier.IsSystemCritical(normalized))
        {
            _hintLabel.Text = "系统核心进程不可修改规则";
            return;
        }

        CustomRuleKind kind = _kindCombo.SelectedIndex == 1
            ? CustomRuleKind.Exclude
            : CustomRuleKind.AutoRecover;

        string targetBase = Path.GetFileNameWithoutExtension(normalized);
        _workingRules.RemoveAll(r =>
            Path.GetFileNameWithoutExtension(r.ProcessName).Equals(targetBase, StringComparison.OrdinalIgnoreCase));

        _workingRules.Add(new ProcessRuleItem
        {
            ProcessName = normalized,
            Kind = kind
        });

        PersistAndRefresh($"已添加 {normalized}");
        _processCombo.Text = string.Empty;
    }

    private void OnRemoveRuleClick(object? sender, EventArgs e)
    {
        if (_rulesList.SelectedItems.Count == 0)
        {
            _hintLabel.Text = "请先选择要移除的规则";
            return;
        }

        string targetName = _rulesList.SelectedItems[0].Text;
        string targetBase = Path.GetFileNameWithoutExtension(targetName);
        _workingRules.RemoveAll(r =>
            Path.GetFileNameWithoutExtension(r.ProcessName).Equals(targetBase, StringComparison.OrdinalIgnoreCase));

        PersistAndRefresh($"已移除 {targetName}");
    }

    private void PersistAndRefresh(string hint)
    {
        _engine.UpdateCustomRules(_workingRules
            .Select(r => new ProcessRuleItem { ProcessName = r.ProcessName, Kind = r.Kind })
            .ToList());
        RefreshRulesList();
        _hintLabel.Text = hint;
    }

    private void RefreshRulesList()
    {
        _rulesList.BeginUpdate();
        try
        {
            _rulesList.Items.Clear();
            foreach (ProcessRuleItem item in _workingRules.OrderBy(r => r.ProcessName, StringComparer.OrdinalIgnoreCase))
            {
                var row = new ListViewItem(item.ProcessName);
                row.SubItems.Add(item.Kind == CustomRuleKind.Exclude ? "排除保护" : "自动解锁");
                _rulesList.Items.Add(row);
            }
        }
        finally
        {
            _rulesList.EndUpdate();
        }

        _emptyLabel.Visible = _workingRules.Count == 0;
    }

    private int S(int px) => (int)Math.Round(px * DeviceDpi / 96.0);
}
