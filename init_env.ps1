$Base = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Base

# Ativar .venv
$VenvActivate = Join-Path $Base ".venv\Scripts\Activate.ps1"
if (Test-Path $VenvActivate) {
    . $VenvActivate
    Write-Host "[OK] Ambiente virtual Python ativado." -ForegroundColor Green
} else {
    Write-Host "[FALTA] .venv nao encontrado. Execute o Passo 3." -ForegroundColor Yellow
}

# Adicionar utilitarios CLI portateis apenas nesta sessao
$SysInt = Join-Path $Base "tools\sysinternals"
if (Test-Path $SysInt) {
    if ($env:PATH -notlike "*$SysInt*") {
        $env:PATH = "$SysInt;$env:PATH"
    }
    Write-Host "[OK] Sysinternals disponivel na sessao." -ForegroundColor Green
} else {
    Write-Host "[AVISO] tools\sysinternals nao encontrado." -ForegroundColor DarkYellow
}

# Checagem rapida de ferramentas
$Checks = @(
    @{ Name = "Git";    Cmd = "git" },
    @{ Name = "Python"; Cmd = "python" },
    @{ Name = "Java";   Cmd = "java" }
)
foreach ($c in $Checks) {
    if (Get-Command $c.Cmd -ErrorAction SilentlyContinue) {
        Write-Host "[OK] $($c.Name) encontrado." -ForegroundColor Green
    } else {
        Write-Host "[FALTA] $($c.Name) nao encontrado no PATH." -ForegroundColor Red
    }
}

$GhidraBat = Join-Path $Base "tools\ghidra\ghidraRun.bat"
if (Test-Path $GhidraBat) {
    $env:GHIDRA_MAXMEM = "6G"
    Write-Host "[OK] Ghidra presente em tools\ghidra (GHIDRA_MAXMEM=6G)." -ForegroundColor Green
} else {
    Write-Host "[FALTA] ghidraRun.bat nao encontrado em tools\ghidra." -ForegroundColor Yellow
}
