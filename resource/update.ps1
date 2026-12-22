$ErrorActionPreference = 'Stop'
# 只更新包内列出的文件，避免覆盖便携目录里的其他数据。
$stage = (Get-Location).Path
$Target = Split-Path $stage -Parent
if ((Split-Path $stage -Leaf) -notmatch '^\.mistbridge-[A-Za-z0-9]{6}$' -or
    $ClientPid -le 0) { exit 1 }
$source = Join-Path $stage 'bin'
$backup = Join-Path $stage 'backup'
$installed = @()
Get-Process -Id $ClientPid -ErrorAction SilentlyContinue | Wait-Process
try {
    foreach ($file in Get-ChildItem -LiteralPath $source -Recurse -File) {
        $relative = $file.FullName.Substring($source.Length + 1)
        $dest = Join-Path $Target $relative
        $old = Join-Path $backup $relative
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
        if ([IO.File]::Exists($dest)) {
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($old)) | Out-Null
            [IO.File]::Move($dest, $old)
        }
        $installed += $relative
        [IO.File]::Move($file.FullName, $dest)
    }
    Start-Process -FilePath (Join-Path $Target 'MistBridge.exe') -WorkingDirectory $Target
} catch {
    # 文件被占用等错误发生时，恢复已经移动的文件。
    foreach ($relative in $installed) {
        $dest = Join-Path $Target $relative
        $old = Join-Path $backup $relative
        [IO.File]::Delete($dest)
        if ([IO.File]::Exists($old)) { [IO.File]::Move($old, $dest) }
    }
    Start-Process -FilePath (Join-Path $Target 'MistBridge.exe') -WorkingDirectory $Target -ArgumentList '--update-failed'
}
Set-Location -LiteralPath $Target
Remove-Item -LiteralPath $stage -Recurse -Force
