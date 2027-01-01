# Builds this version and a newer test version, and lets the first update itself to the second.
# See .github/workflows/update-test.yml. Meant for a build server, not for your own PC.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$new = '99.0.0'; $base = 'http://127.0.0.1:8765'
$work = (New-Item -ItemType Directory -Force build/update_test).FullName
$site = (New-Item -ItemType Directory -Force "$work/site").FullName
$old = [regex]::Match((Get-Content CMakeLists.txt -Raw), 'ByteOn VERSION ([0-9.]+)').Groups[1].Value
$key = [System.Security.Cryptography.ECDsa]::Create([System.Security.Cryptography.ECCurve+NamedCurves]::nistP256)
$q = $key.ExportParameters($false).Q
$checker = 'src/core/UpdateChecker.cpp'
(Get-Content $checker -Raw) -replace '(kReleasesApi\[\] = )"[^"]+"', "`$1`"$base/releases`"" -replace '(kPublicKey\[\] = )"[^"]+"', "`$1`"$([Convert]::ToBase64String($q.X + $q.Y))`"" |
  Set-Content $checker -NoNewline

function Build($to) {
  cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DBYTEON_BUILD_SETUP=OFF | Out-Null
  cmake --build build --parallel --target ByteOn ByteOnUninstall ByteOnPacker
  New-Item -ItemType Directory -Force $to | Out-Null
  Copy-Item build/ByteOn.exe, build/ByteOnUninstall.exe, LICENSE $to
  build/ByteOnPacker.exe $to build/payload.bin
  cmake -B build -S . -DBYTEON_BUILD_SETUP=ON | Out-Null
  cmake --build build --target ByteOnSetup
  Copy-Item build/ByteOnSetup.exe "$to-setup.exe"
}
Build "$work/old"
$parts = $new.Split('.')
(Get-Content resources/resource.h -Raw).Replace($old, $new) -replace '(VERSION_MAJOR\s+)\d+', "`${1}$($parts[0])" -replace '(VERSION_MINOR\s+)\d+', "`${1}$($parts[1])" |
  Set-Content resources/resource.h -NoNewline
Build "$work/new"

$setup = "ByteOn-$new-win64-setup.exe"
Copy-Item "$work/new-setup.exe" "$site/$setup"
$list = "$((Get-FileHash "$site/$setup").Hash.ToLower())  $setup`n"
$signed = "${list}signature $([Convert]::ToBase64String($key.SignData([Text.Encoding]::UTF8.GetBytes($list), 'SHA256')))`n"
New-Item -ItemType Directory "$site/releases" | Out-Null
[IO.File]::WriteAllText("$site/SHA256SUMS.txt", $signed)
@{ tag_name = "v$new"; body = 'Test notes'; html_url = $base; assets = @($setup, 'SHA256SUMS.txt' | ForEach-Object { @{ name = $_; browser_download_url = "$base/$_"; size = 1 } }) } |
  ConvertTo-Json -Depth 4 | Set-Content "$site/releases/latest"
$server = Start-Process python -ArgumentList '-m', 'http.server', '8765', '--bind', '127.0.0.1', '--directory', "`"$site`"" -PassThru -NoNewWindow

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
function Shot($name) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $i = [System.Drawing.Bitmap]::new($b.Width, $b.Height)
  [System.Drawing.Graphics]::FromImage($i).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
  $i.Save("$work/$name.png")
}
function Running { Get-Process ByteOn -ErrorAction SilentlyContinue }
function Wait($what, [scriptblock]$test, $seconds = 60) {
  for ($i = 0; $i -lt $seconds * 2; $i++) { if (& $test) { "ok: $what"; return }; Start-Sleep -Milliseconds 500 }
  Shot 'failed'; Get-ChildItem $data -Recurse -Include *.log, state.json | Get-Content; throw "Timed out: $what"
}
# Portable copies keep their settings next to ByteOn.exe, so each case starts clean.
function Reset($name, $settings) {
  Running | Stop-Process -Force; Start-Sleep 1
  $script:dir = "$work/$name"; $script:exe = "$dir/ByteOn.exe"; $script:data = "$dir/data"
  Copy-Item "$work/old" $dir -Recurse
  Remove-Item "$dir/ByteOnUninstall.exe"
  'portable' | Set-Content "$dir/portable.flag"
  New-Item -ItemType Directory "$data/updates" | Out-Null
  if ($settings) { $settings | Set-Content "$data/updates/state.json" }
}
function Is($version) { (Get-FileHash $exe).Hash -eq (Get-FileHash "$work/$($version -eq $new ? 'new' : 'old')/ByteOn.exe").Hash }
function Ready { (Test-Path "$data/updates/state.json") -and (Get-Content "$data/updates/state.json" -Raw) -match '"ready": *"99.0.0"' }
Add-Type -Namespace Win -Name Api -MemberDefinition '[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string c, string t); [DllImport("user32.dll")] public static extern bool PostThreadMessageW(uint id, uint msg, IntPtr w, IntPtr l); [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);'
# WM_QUIT is what the Exit command of ByteOn posts.
function Quit { $n = [uint32]0; $t = [Win.Api]::GetWindowThreadProcessId([Win.Api]::FindWindowW('ByteOnAppCoordinatorClass', 'ByteOn Coordinator'), [ref]$n); [void][Win.Api]::PostThreadMessageW($t, 0x12, 0, 0) }

try {
  '--- The question comes first, and nothing goes online before the answer'
  Reset 'question' $null
  Start-Process $exe; Start-Sleep 12; Shot 'question'
  if (Ready) { throw 'It went online without an answer' }

  '--- It installs when ByteOn closes'
  Reset "it's closed" '{"internet":1}'
  Start-Process $exe
  Wait 'the update is downloaded' { Ready }
  Start-Sleep 2; Shot 'ready'
  if (-not (Is $old)) { throw 'It changed ByteOn while it was in use' }
  Quit
  Wait 'the new version is in place' { (Is $new) -and -not (Running) }
  Start-Sleep 1
  if (Get-ChildItem $dir -Recurse -Include *.old, .update, update-probe.tmp, ByteOnUninstall.exe) { throw 'It left files behind' }
  Start-Process $exe '--page settings'; Start-Sleep 6; Shot 'updated'
  if (-not (Running)) { throw 'The new version does not stay open' }
  if (Get-ChildItem "$data/updates" -Filter *.exe) { throw 'The download was not removed' }

  '--- It installs at the next start after Windows was shut down'
  Reset 'start' '{"internet":1}'
  Start-Process $exe '--minimized'
  Wait 'the update is downloaded' { Ready }
  Running | Stop-Process -Force; Start-Sleep 1
  Start-Process $exe '--minimized'
  Wait 'the new version runs' { (Is $new) -and (Running) }

  '--- The switches turned off, and a release that is not ours'
  $cases = [ordered]@{ off = '{"internet":1,"automatic":false}'; offline = '{"internet":0}'; unsigned = '{"internet":1}' }
  foreach ($name in $cases.Keys) {
    if ($name -eq 'unsigned') { [IO.File]::WriteAllText("$site/SHA256SUMS.txt", " $signed") }
    Reset $name $cases[$name]
    Start-Process $exe '--minimized'; Start-Sleep 10; Quit; Start-Sleep 5
    if (-not (Is $old)) { throw "It updated although: $name" }
    "ok: no update when $name"
  }

  '--- The setup that older versions start keeps the folder and the start with Windows'
  Running | Stop-Process -Force
  $home1 = "$env:LOCALAPPDATA/Programs/ByteOn"; $run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
  (Start-Process "$work/old-setup.exe" '/S /STARTUP /NOSTART' -PassThru).WaitForExit()
  (Start-Process "$work/new-setup.exe" '/S /NOMINIMIZED' -PassThru).WaitForExit() # Not -Wait, which also waits for ByteOn.
  if (-not (Get-ItemProperty $run).ByteOnSystemMonitor) { throw 'It no longer starts with Windows' }
  if ((Get-FileHash "$home1/ByteOn.exe").Hash -ne (Get-FileHash "$work/new/ByteOn.exe").Hash) { throw 'The setup did not update ByteOn' }
  'ok: the update from older versions'
} finally { Running | Stop-Process -Force; $server | Stop-Process -Force }
