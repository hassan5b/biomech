param([string]$Method)
$ErrorActionPreference='Stop'
$dll='C:\Program Files\SOLIDWORKS Corp\SOLIDWORKS\api\redist\SolidWorks.Interop.sldworks.dll'
Add-Type -Path $dll
Add-Type -ReferencedAssemblies @($dll,'System.Core') -Path "$PSScriptRoot\cad_work.cs"
[CadWork]::$Method()
