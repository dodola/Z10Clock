# Run with Windows PowerShell or PowerShell 7 on Windows. No network or clipboard access.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()
$target = Join-Path $PSScriptRoot 'WifiLocal.h'

function ConvertTo-ClockLiteral([string]$text) {
    # Escape each UTF-8 byte separately so quotes, slashes and non-ASCII names survive compilation.
    $bytes = [Text.Encoding]::UTF8.GetBytes($text)
    return '"' + (($bytes | ForEach-Object { '\x{0:X2}' -f $_ }) -join '') + '"'
}

function New-ClockField([string]$type, [int]$x, [int]$y, [int]$w, [int]$h, [string]$label) {
    $control = New-Object ("System.Windows.Forms." + $type)
    $control.SetBounds($x, $y, $w, $h)
    $control.Text = $label
    $window.Controls.Add($control)
    return $control
}

$window = New-Object System.Windows.Forms.Form
$window.Text = 'Z10 时钟 · 固定 Wi-Fi'
$window.Font = New-Object System.Drawing.Font('Microsoft YaHei UI', 10)
$window.ClientSize = New-Object System.Drawing.Size(495, 376)
$window.StartPosition = 'CenterScreen'
$window.FormBorderStyle = 'FixedDialog'
$window.MaximizeBox = $false
$window.AutoScaleMode = 'Dpi'
$window.AutoScaleDimensions = New-Object System.Drawing.SizeF(96, 96)
$null = New-ClockField Label 22 18 450 29 '请填写时钟要连接的 2.4 GHz Wi-Fi。'
$null = New-ClockField Label 22 56 450 24 '网络名称（SSID）'
$network = New-ClockField TextBox 22 81 448 29 ''
$null = New-ClockField Label 22 123 450 24 'Wi-Fi 密码'
$key = New-ClockField TextBox 22 148 448 29 ''
$key.UseSystemPasswordChar = $true
$open = New-ClockField CheckBox 22 182 420 30 '这是一个无需密码的开放网络'
$open.Add_CheckedChanged({ $key.Enabled = -not $open.Checked })
$explain = New-ClockField Label 22 225 450 52 '保存到本项目的 WifiLocal.h，编译时写入固件。请勿分享此文件或含密码的固件。'
$explain.ForeColor = [Drawing.Color]::DimGray
$status = New-ClockField Label 22 278 450 32 ''
$status.ForeColor = [Drawing.Color]::Firebrick
$cancel = New-ClockField Button 215 318 105 37 '取消'
$save = New-ClockField Button 332 318 138 37 '保存到本地'
$window.AcceptButton = $save
$window.CancelButton = $cancel
$cancel.DialogResult = 'Cancel'
$save.Add_Click({
    $ssid = $network.Text
    $pass = if ($open.Checked) { '' } else { $key.Text }
    if (-not $ssid.Length -or [Text.Encoding]::UTF8.GetByteCount($ssid) -gt 32 -or $ssid -match '[\x00-\x1F\x7F]') {
        $status.Text = '网络名称须为 1 至 32 个 UTF-8 字节。'
        return
    }
    if (-not $open.Checked -and $pass -cnotmatch '^[\x20-\x7E]{8,63}$|^[0-9a-fA-F]{64}$') {
        $status.Text = '密码应为 8 至 63 个可打印 ASCII 字符，或 64 位十六进制。'
        return
    }
    try {
        $content = @(
            '// Private. Keep this header and compiled firmware local.'
            '#pragma once'
            ('#define Z10_FIXED_SSID ' + (ConvertTo-ClockLiteral $ssid))
            ('#define Z10_FIXED_PASSWORD ' + (ConvertTo-ClockLiteral $pass))
        )
        [IO.File]::WriteAllLines($target, [string[]]$content, [Text.Encoding]::ASCII)
        $window.DialogResult = 'OK'
    } catch {
        $status.Text = '写入失败，请检查项目目录是否可写。'
    }
})
$window.Add_Shown({ $window.Activate(); $null = $network.Focus() })
try {
    $result = $window.ShowDialog()
    if ($result -eq 'OK') { Write-Output 'Wi-Fi header saved locally.' }
    else { Write-Output 'No changes.' }
} finally {
    $key.Clear()
    $window.Dispose()
}
