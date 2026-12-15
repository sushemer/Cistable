param(
    [Parameter(Mandatory=$true)][string]$Sesion,
    [Parameter(Mandatory=$true)][string]$Salida,
    [string]$Dependencias = "$env:USERPROFILE\.cache\codex-runtimes\codex-primary-runtime\dependencies",
    [string]$HerramientasExcel = "$env:USERPROFILE\.codex\plugins\cache\openai-primary-runtime\spreadsheets\26.1130.10127\skills\spreadsheets\container_tools"
)
$ErrorActionPreference = 'Stop'
$sessionPath = (Resolve-Path -LiteralPath $Sesion).Path.TrimEnd('\','/')
$sourceFolder = if (Test-Path -LiteralPath $sessionPath -PathType Leaf) { Split-Path -Parent $sessionPath } else { $sessionPath }
$outputPath = [IO.Path]::GetFullPath($Salida).TrimEnd('\','/')
if ($outputPath.Equals($sourceFolder,[StringComparison]::OrdinalIgnoreCase) -or $outputPath.StartsWith($sourceFolder + '\',[StringComparison]::OrdinalIgnoreCase)) {
    throw 'La salida debe estar fuera de la carpeta de registros originales.'
}
if ((Test-Path -LiteralPath $outputPath) -and (Get-ChildItem -LiteralPath $outputPath -Force | Select-Object -First 1)) {
    throw 'La carpeta de salida debe estar vacía o ser nueva. Use otro nombre para conservar análisis anteriores.'
}
$nodeExe = Join-Path $Dependencias 'node\bin\node.exe'
$pythonExe = Join-Path $Dependencias 'python\python.exe'
$nodePackages = Join-Path $Dependencias 'node\node_modules'
foreach ($required in @($nodeExe,$pythonExe,(Join-Path $nodePackages '@oai\artifact-tool'),(Join-Path $HerramientasExcel 'set_default_font.py'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Falta una dependencia del conversor: $required. Consulte README.md." }
}
$localPackages = Join-Path $PSScriptRoot 'node_modules'
if (!(Test-Path -LiteralPath $localPackages)) {
    New-Item -ItemType Junction -Path $localPackages -Target $nodePackages | Out-Null
}
New-Item -ItemType Directory -Path $outputPath -Force | Out-Null
$intermediatePath = Join-Path $outputPath '_intermedios'
New-Item -ItemType Directory -Path $intermediatePath | Out-Null
$dataPath = Join-Path $intermediatePath 'datos.json'
& $pythonExe (Join-Path $PSScriptRoot 'preparar_sesion.py') $sessionPath --output $dataPath
if ($LASTEXITCODE -ne 0) { throw 'Falló la lectura del CSV. Revise el archivo de sesión.' }
& $nodeExe (Join-Path $PSScriptRoot 'crear_excel.mjs') $dataPath (Join-Path $outputPath 'analisis.xlsx')
if ($LASTEXITCODE -ne 0) { throw 'Falló la creación del Excel.' }
$inspectPath = Join-Path $outputPath 'analisis.xlsx.inspect.ndjson'
if (Test-Path -LiteralPath $inspectPath -PathType Leaf) { Remove-Item -LiteralPath $inspectPath }
$layoutArgs = @((Join-Path $HerramientasExcel 'set_default_font.py'),(Join-Path $outputPath 'analisis.xlsx'),'--middle','--print-output','Resumen','--print-output','Graficas','--print-output','Recorrido')
foreach ($sheet in @('Calibracion','IMU_Frontal','IMU_Trasera','GPS','Agua','Resultados','Radio','Sistema','Eventos','Sesion')) { $layoutArgs += @('--print-input',$sheet) }
$windowsHelper = 'import os,runpy,sys; setattr(os,"fchmod",lambda *args:None) if not hasattr(os,"fchmod") else None; sys.argv=sys.argv[1:]; runpy.run_path(sys.argv[0],run_name="__main__")'
& $pythonExe -c $windowsHelper @layoutArgs
if ($LASTEXITCODE -ne 0) { throw 'Falló el formato final del Excel.' }
# Normaliza el orden de los nombres de impresión creados en la primera pasada.
& $pythonExe -c $windowsHelper @layoutArgs
if ($LASTEXITCODE -ne 0) { throw 'Falló la normalización de impresión.' }
& $pythonExe (Join-Path $PSScriptRoot 'completar_graficas_gps.py') (Join-Path $outputPath 'analisis.xlsx')
if ($LASTEXITCODE -ne 0) { throw 'Falló la preparación de las gráficas GPS para Excel.' }
Write-Host "Listo: $(Join-Path $outputPath 'analisis.xlsx')"
