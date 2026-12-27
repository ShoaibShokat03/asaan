# powershell -File tests/window/device.ps1: photos, the microphone and sound of a phone app, with a real server (port 8127).
# Runs device.an, and presses the buttons of the windows of Windows, as a person would.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\..\.."; New-Item -ItemType Directory -Force build\window-device | Out-Null; Set-Location build\window-device
Copy-Item "$PSScriptRoot\device.an" device.an
Remove-Item photos,sounds -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item C:\Windows\Media\ding.wav ding.wav
$frame=New-Object byte[] 417; $frame[0]=0xFF; $frame[1]=0xFB; $frame[2]=0x90 # an mp3 of silence
$mp3=New-Object IO.MemoryStream; 1..80 | ForEach-Object { $mp3.Write($frame,0,417) }; [IO.File]::WriteAllBytes("$pwd\silent.mp3",$mp3.ToArray())
Add-Type -AssemblyName System.Drawing
$b=New-Object Drawing.Bitmap 3000,2000; $g=[Drawing.Graphics]::FromImage($b); $g.Clear([Drawing.Color]::Teal); $g.FillEllipse([Drawing.Brushes]::Orange,200,200,900,900); $g.Dispose(); $b.Save("$pwd\big.png"); $b.Dispose()
[IO.File]::WriteAllText("$pwd\bad.jpg",'no picture')
Add-Type @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class W {
  delegate bool P(IntPtr h, IntPtr l);
  [DllImport("user32")] static extern bool EnumWindows(P p, IntPtr l);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32", CharSet=CharSet.Unicode)] public static extern int GetDlgItemText(IntPtr h, int id, StringBuilder s, int n);
  [DllImport("user32")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
  [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, string l, uint f, uint t, out IntPtr r);
  [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public static List<string> Dialogs(HashSet<uint> of) {
    var all = new List<string>();
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); var c = new StringBuilder(100); GetClassName(h, c, 100);
      if (of.Contains(p) && Environment.GetEnvironmentVariable("SHOW") != null) Console.WriteLine("  window " + c + " " + IsWindowVisible(h)); if (c.ToString() == "#32770" && of.Contains(p)) { var t = new StringBuilder(200); GetWindowText(h, t, 200); all.Add(h.ToInt64() + "|" + t); } return true; }, IntPtr.Zero);
    return all;
  }
}
'@
$p=Start-Process ..\asaan.exe -ArgumentList 'run','device.an' -PassThru -WindowStyle Hidden -RedirectStandardOutput l1.txt -RedirectStandardError l2.txt
$answers=@('cancel',"$pwd\big.png","$pwd\bad.jpg",'ok','wait','ok','ok','ok'); $k=0; $asked=0; $seen=@{}
$until=(Get-Date).AddSeconds(45)
while((Get-Date) -lt $until -and -not $p.HasExited -and -not (Select-String -Quiet '^END|^Error' l1.txt,l2.txt)){
  $of=New-Object 'Collections.Generic.HashSet[uint32]'; $add=@($p.Id)
  while($add.Count){ $add|ForEach-Object{[void]$of.Add([uint32]$_)}; $add=@(Get-CimInstance Win32_Process | Where-Object { $of.Contains([uint32]$_.ParentProcessId) -and -not $of.Contains([uint32]$_.ProcessId) } | ForEach-Object ProcessId) }
  foreach($d in [W]::Dialogs($of)){
    $h,$title=$d.Split('|',2); if($seen[$h]){continue}; $seen[$h]=1; $old=$h; $h=[IntPtr][int64]$h
    Start-Sleep -Milliseconds 1200
    $file=[W]::GetDlgItem($h,0x47C)
    $what=if($title -eq 'Microphone'){'ok'}elseif($file -eq [IntPtr]::Zero){'ok'}else{$answers[$k++]}
    $t=New-Object Text.StringBuilder 300; [void][W]::GetDlgItemText($h,0xFFFF,$t,300)
    "dialog '$title' '$t' file=$($file -ne [IntPtr]::Zero) -> $(Split-Path -Leaf $what)"
    $r=[IntPtr]::Zero
    if([W]::GetDlgItem($h,6) -ne [IntPtr]::Zero){ $asked++; [void][W]::PostMessage($h,0x111,[IntPtr]$(if($asked -eq 2){7}else{6}),[IntPtr]0) } # Yes, No, Yes
    elseif($what -eq 'cancel'){ [void][W]::PostMessage($h,0x111,[IntPtr]2,[IntPtr]0) }
    else { if($file -ne [IntPtr]::Zero){ [void][W]::SendMessageTimeout($file,0xC,[IntPtr]0,$what,2,3000,[ref]$r) }; [void][W]::PostMessage($h,0x111,[IntPtr]$(if([W]::GetDlgItem($h,1) -eq [IntPtr]::Zero){2}else{1}),[IntPtr]0) }
  }
  Start-Sleep -Milliseconds 200
  $alive=@([W]::Dialogs($of) | ForEach-Object { $_.Split('|')[0] }); foreach($x in @($seen.Keys)){ if($alive -notcontains $x){ $seen.Remove($x) } }
}
if(-not (Select-String -Quiet "^END" l1.txt)){ $env:SHOW=1; "processes: $(@($of) -join " ")"; [void][W]::Dialogs($of); Get-Process -Id @($of) -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Id) $($_.Name)" } }
taskkill /T /F /PID $p.Id 2>$null | Out-Null
$all=@(Get-Content l1.txt,l2.txt); $bad=0
foreach($line in '1 nothing','2 true','3 1600 x 1067','4 nothing','5 true','6 true','7 true','8 false','9 31.5204 74.3587 20','Shared: Hello','Printed: Bill 12','END','There is no sound `none.wav`'){ if($all -notcontains $line){ "missing: $line"; $bad++ } }
if($all -match 'cannot be played'){ 'a sound could not be played'; $bad++ }
if(@(Get-ChildItem photos).Count -ne 1){ 'there must be one photo'; $bad++ }
if($bad){ $all }
"device: $bad bad"
exit $bad
