# Configuração do Ambiente REA (Reverse Engineering Analysis) + Antigravity

> **Objetivo:** Preparar um ambiente local leve, reproduzível e organizado no **Windows** para análise técnica de binários, formatos de arquivo e comportamento de software, produzindo documentação estruturada (`.md` / `.json`) pronta para consumo no **Antigravity**.
>
> **Perfil alvo:** Máquina Windows com recursos modestos (pouca RAM / vídeo integrado antigo), priorizando ferramentas portáteis, leves e execução sem máquinas virtuais pesadas por padrão.
>
> **Escopo operacional:** Utilize este ambiente apenas em softwares próprios, códigos-fonte/binários autorizados ou análises de interoperabilidade e documentação funcional (*clean-room*). Mantenha sempre uma cópia original intacta (somente leitura) e nunca versione binários proprietários no Git.

---

## 1. Requisitos e Recomendações de Hardware

* **Sistema operacional:** Windows 10/11 (ou Windows compatível com Python 3.x e Ghidra; versões antigas exigem builds específicos das ferramentas).
* **Espaço em disco:** Pelo menos **5 GB livres** para ferramentas portáteis, ambiente Python, cache e projetos de análise (evite pastas sincronizadas com OneDrive/Google Drive).
* **Memória RAM:** 8 GB atendem bem com ajustes no limite de heap do Ghidra; em máquinas com 4 GB, priorize ferramentas nativas leves (DiE, PE-bear, HxD, Cutter/radare2 ou análise em script Python) e ajuste o `MAXMEM` do Ghidra para evitar travamentos.
* **Caminho do workspace:** Use caminho curto, **sem espaços e sem acentos** (exemplo: `E:\rea_workspace` ou `C:\rea_workspace`), para evitar erros em scripts e ferramentas CLI.

### Isolamento para arquivos não confiáveis (opcional)
* Se for executar um binário desconhecido, prefira **Windows Sandbox** (disponível em edições Pro/Enterprise do Windows) ou uma VM isolada sem acesso à rede e sem pastas compartilhadas com escrita.
* Para análise **estática** (inspeção de cabeçalhos, strings, seções e descompilação sem executar o arquivo), o risco é muito menor e pode ser feito no host seguindo o fluxo de triagem abaixo.

---

## 2. Estrutura de Diretórios do Workspace

```text
E:\rea_workspace\
├── 00_inbox\            # Cópias originais SOMENTE LEITURA + manifestos SHA-256
├── 01_triage\           # Saídas automáticas (JSON, strings, headers PE, entropia)
├── 02_projects\         # Projetos do Ghidra, bancos do x64dbg e sessões por alvo
├── 03_scripts\          # Scripts Python e scripts do Ghidra para automação/exportação
├── 04_dumps\            # Estruturas, tabelas de símbolos, exports CSV/JSON filtrados
├── 05_specs\            # Especificações funcionais (.md) prontas para o Antigravity
├── tools\               # Ferramentas portáteis (sem instalador no sistema)
├── docs\                # Convenções, glossário e diário de análise
├── .venv\               # Ambiente virtual Python isolado
├── .gitignore
├── init_env.ps1         # Script de inicialização da sessão de terminal
├── requirements.txt     # Dependências Python do workspace
└── REA_ENV_SETUP.md     # Este guia
```

---

## 3. Stack de Ferramentas Recomendada

*Observação: evite versões fixas neste guia — baixe sempre a release estável compatível com o seu Windows diretamente dos sites ou repositórios oficiais.*

| Categoria | Ferramenta | Uso principal | Observação / Leveza |
| :--- | :--- | :--- | :--- |
| **Controle & CLI** | **Git** | Versionar `03_scripts/`, `05_specs/` e `docs/` | Essencial; nunca commitar binários |
| **Automação** | **Python 3.x** | Triagem, parsing, extração e scripts de apoio | Usar `.venv` local |
| **Triagem Estática** | **Detect It Easy (DiE)** | Detectar compilador, linguagem, empacotador (*packer*) e arquitetura | Muito leve (portátil) |
| **Cabeçalhos PE** | **PE-bear** | Inspecionar seções, imports, exports e recursos de `.exe`/`.dll` | Muito leve (portátil) |
| **Hexadecimal** | **HxD** | Visualizar/comparar bytes e formatos binários proprietários | Extremamente leve |
| **Sysinternals** | **Strings / Sigcheck / Procmon / Process Explorer** | Strings rápidas, assinatura digital e monitoramento de arquivos/registro | Portáteis (Microsoft) |
| **Strings Ofuscadas** | **FLOSS** *(opcional)* | Recuperar strings empilhadas/ofuscadas | CLI; usar sob demanda |
| **Descompilação (C/C++)** | **Ghidra** | Desmontagem e descompilação para pseudocódigo C | Exige JDK 64-bit compatível; ajustar RAM |
| **Alternativa mais leve** | **Cutter** *(interface para Rizin)* ou **IDA Free** | Análise rápida quando o Ghidra ficar pesado | Bom complemento |
| **Descompilação (.NET)** | **ILSpy** ou **dnSpyEx** *(opcional)* | Somente se o alvo for C# / VB.NET (CLR) | Leves e diretos |
| **Depuração Dinâmica** | **x64dbg** (`x32dbg` / `x64dbg`) | Executar passo a passo, inspecionar memória e chamadas no Windows | Usar `x32dbg` para 32-bit e `x64dbg` para 64-bit |
| **Utilitário de arquivos** | **7-Zip** | Extrair pacotes, instaladores e arquivos compactados | Essencial |
| **Orquestração IA** | **Antigravity** | Ler saídas estruturadas (`01_triage/`, `04_dumps/`) e gerar `05_specs/` | Abrir a pasta `E:\rea_workspace` como projeto |

---

## 4. Passo a Passo de Instalação e Configuração

### Passo 1 — Criar a estrutura de diretórios
Abra o PowerShell na unidade desejada (ex.: `E:\`) e execute:

```powershell
$Base = "E:\rea_workspace"
$Dirs = @(
    "00_inbox",
    "01_triage",
    "02_projects",
    "03_scripts",
    "04_dumps",
    "05_specs",
    "tools",
    "docs"
)

New-Item -ItemType Directory -Force -Path $Base | Out-Null
foreach ($d in $Dirs) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Base $d) | Out-Null
}
Set-Location $Base
```

**Verificação:** execute `Get-ChildItem $Base` e confirme que as 8 pastas (`00_inbox` até `docs`) foram criadas sem erros.

---

### Passo 2 — Instalar base do sistema (Git, Python 3 e JDK para o Ghidra)
Você pode baixar pelos sites oficiais ou localizar os pacotes exatos via `winget`:

```powershell
# Opcional: confirmar IDs exatos antes de instalar via winget
winget search Git.Git
winget search Python.Python
winget search EclipseAdoptium.Temurin
```

* **Git:** `git-scm.com` (marcar opção para adicionar ao PATH).
* **Python 3.x:** `python.org` (marcar **"Add Python to PATH"** no instalador).
* **JDK 64-bit:** verifique no `README` / `GettingStarted.html` da versão do **Ghidra** baixada qual versão do JDK é exigida (geralmente LTS recente) e instale o build 64-bit correspondente.

Feche e reabra o PowerShell após instalar.

**Verificação:**
```powershell
git --version
python --version
java -version
```
Todos os três comandos devem exibir a versão instalada sem mensagem de comando não reconhecido.

---

### Passo 3 — Criar o ambiente virtual Python (`.venv`) e instalar bibliotecas
Crie o arquivo `E:\rea_workspace\requirements.txt`:

```text
pefile
capstone
lief
rich
```

*(Opcional: adicione `r2pipe` se for automatizar radare2/rizin via Python.)*

Crie e popule o ambiente virtual:

```powershell
Set-Location "E:\rea_workspace"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install --upgrade pip
pip install -r requirements.txt
```

**Verificação:**
```powershell
python -c "import pefile, capstone, lief, rich; print('Python REA OK')"
```
O terminal deve exibir exatamente `Python REA OK`.

---

### Passo 4 — Organizar ferramentas portáteis em `tools\`
Extraia cada ferramenta portátil em sua própria subpasta dentro de `E:\rea_workspace\tools\`:

```text
tools\
├── die\             # Detect It Easy
├── pe-bear\         # PE-bear
├── hxd\             # HxD
├── sysinternals\    # Strings, Sigcheck, Procmon, Process Explorer
├── x64dbg\          # Contém release\x32\x32dbg.exe e release\x64\x64dbg.exe
├── ghidra\          # Extraído do .zip oficial
└── ilspy\           # Opcional (apenas para alvos .NET)
```

**Verificação:** confirme que `tools\ghidra\ghidraRun.bat` e `tools\x64dbg\release\x64\x64dbg.exe` (ou caminho equivalente da release) existem antes de seguir.

---

### Passo 5 — Otimizar o Ghidra para PC mais modesto
Antes de abrir um binário grande, ajuste o consumo máximo de memória do Ghidra para evitar travamento ou uso excessivo de arquivo de paginação (*swap*):

1. Abra o arquivo `tools\ghidra\support\launch.properties` em um editor de texto (confira o nome exato da variável na release baixada).
2. Ajuste `MAXMEM` conforme a RAM total da máquina (exemplos típicos):
   * PC com **4 GB RAM**: `MAXMEM=1536M`
   * PC com **8 GB RAM**: `MAXMEM=3G`
   * PC com **16 GB RAM**: `MAXMEM=6G`
3. No primeiro uso, ao importar um binário grande, **desative analisadores pesados desnecessários** (ou teste primeiro com as opções padrão mínimas) e só habilite análises extras (como *Decompiler Parameter ID* ou buscas agressivas) em áreas específicas.
4. Salve os projetos sempre em `E:\rea_workspace\02_projects\`.

**Verificação:** execute `tools\ghidra\ghidraRun.bat`. A janela inicial do *Project Manager* deve abrir sem erro de JDK ou falta de memória. Crie um projeto de teste em `02_projects\` e feche normalmente.

---

### Passo 6 — Criar o script de inicialização rápida (`init_env.ps1`)
Salve como `E:\rea_workspace\init_env.ps1`. Ele ativa o `.venv` e adiciona temporariamente `tools\sysinternals` ao `PATH` apenas nesta janela de terminal (sem alterar o registro do Windows):

```powershell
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
    Write-Host "[OK] Ghidra presente em tools\ghidra." -ForegroundColor Green
} else {
    Write-Host "[FALTA] ghidraRun.bat nao encontrado em tools\ghidra." -ForegroundColor Yellow
}
```

**Uso diário (sem alterar política global do Windows):**
```powershell
powershell -NoExit -ExecutionPolicy Bypass -File E:\rea_workspace\init_env.ps1
```

**Verificação:** todas as checagens obrigatórias (`Git`, `Python`, `Java`, `.venv`, `Ghidra`) devem aparecer marcadas como `[OK]`.

---

### Passo 7 — Criar o script de triagem automática (`03_scripts\triage_binary.py`)
Este script faz uma inspeção **somente leitura** em um arquivo PE (`.exe` / `.dll`), calcula hashes, mede entropia de cada seção (útil para suspeitar de compressão/empacotamento), lista DLLs importadas e gera um JSON limpo em `01_triage\` pronto para o Antigravity analisar.

Salve como `E:\rea_workspace\03_scripts\triage_binary.py`:

```python
import hashlib
import json
import math
import sys
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path

import pefile


def compute_hashes(file_path: Path) -> dict:
    sha256 = hashlib.sha256()
    md5 = hashlib.md5()
    with file_path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            sha256.update(chunk)
            md5.update(chunk)
    return {
        "sha256": sha256.hexdigest(),
        "md5": md5.hexdigest(),
    }


def shannon_entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = Counter(data)
    length = len(data)
    return round(
        -sum((c / length) * math.log2(c / length) for c in counts.values()),
        4,
    )


def decode_c_str(raw: bytes) -> str:
    return raw.rstrip(b"\x00").decode("latin-1", errors="replace")


def triage_pe(target: Path, output_dir: Path) -> Path:
    if not target.is_file():
        raise FileNotFoundError(f"Arquivo nao encontrado: {target}")

    report = {
        "file_name": target.name,
        "size_bytes": target.stat().st_size,
        "hashes": compute_hashes(target),
        "analyzed_at_utc": datetime.now(timezone.utc).isoformat(),
        "is_pe": False,
    }

    pe = None
    try:
        pe = pefile.PE(str(target), fast_load=True)
        pe.parse_data_directories(
            directories=[
                pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
                pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"],
            ]
        )

        machine = pe.FILE_HEADER.Machine
        arch_map = {
            0x014C: "x86 (32-bit)",
            0x8664: "x64 (64-bit)",
            0x01C0: "ARM",
            0xAA64: "ARM64",
        }
        ts = pe.FILE_HEADER.TimeDateStamp
        compile_ts = datetime.fromtimestamp(ts, tz=timezone.utc).isoformat()

        sections = []
        for sec in pe.sections:
            raw_data = sec.get_data()
            entropy = shannon_entropy(raw_data)
            sections.append(
                {
                    "name": decode_c_str(sec.Name),
                    "virtual_size": sec.Misc_VirtualSize,
                    "raw_size": sec.SizeOfRawData,
                    "entropy": entropy,
                    "high_entropy_flag": entropy > 7.2,
                    "characteristics": hex(sec.Characteristics),
                }
            )

        imports = []
        for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
            dll_name = decode_c_str(entry.dll)
            funcs = []
            for imp in entry.imports:
                if imp.name:
                    funcs.append(imp.name.decode("latin-1", errors="replace"))
                else:
                    funcs.append(f"ordinal_{imp.ordinal}")
            imports.append(
                {
                    "dll": dll_name,
                    "count": len(funcs),
                    "sample_functions": funcs[:25],
                }
            )

        exports = []
        if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") and pe.DIRECTORY_ENTRY_EXPORT:
            for sym in pe.DIRECTORY_ENTRY_EXPORT.symbols[:50]:
                if sym.name:
                    exports.append(sym.name.decode("latin-1", errors="replace"))
                else:
                    exports.append(f"ordinal_{sym.ordinal}")

        report.update(
            {
                "is_pe": True,
                "architecture": arch_map.get(machine, hex(machine)),
                "subsystem": pe.OPTIONAL_HEADER.Subsystem,
                "compile_timestamp_utc": compile_ts,
                "entry_point_rva": hex(pe.OPTIONAL_HEADER.AddressOfEntryPoint),
                "sections": sections,
                "imports": imports,
                "exports_sample": exports,
            }
        )
    except pefile.PEFormatError as exc:
        report["pe_error"] = str(exc)
    finally:
        if pe is not None:
            pe.close()

    output_dir.mkdir(parents=True, exist_ok=True)
    out_file = output_dir / f"{target.stem}_triage.json"
    out_file.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    return out_file


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Uso: python 03_scripts\\triage_binary.py <caminho_do_binario>")
        sys.exit(1)

    target_path = Path(sys.argv[1])
    base_dir = Path(__file__).resolve().parent.parent
    out = triage_pe(target_path, base_dir / "01_triage")
    print(f"[OK] Relatorio gerado em: {out}")
```

**Verificação:** teste em um executável do próprio sistema apenas para leitura (ex.: `python 03_scripts\triage_binary.py C:\Windows\System32\notepad.exe`) e confirme se `01_triage\notepad_triage.json` foi gerado com `hashes`, `architecture`, `sections` e `imports`.

---

### Passo 8 — Configurar `.gitignore` e inicializar o Git
Salve como `E:\rea_workspace\.gitignore` para impedir que binários, dumps pesados ou projetos locais entrem no repositório:

```gitignore
# Nunca versionar binarios ou ferramentas
00_inbox/*
tools/*
.venv/
02_projects/*
04_dumps/*

# Ignorar artefatos temporarios do Python
__pycache__/
*.pyc
*.pyo

# Manter apenas arquivos de documentacao de pasta se existirem
!00_inbox/.gitkeep
!01_triage/*.json
!05_specs/*.md
!03_scripts/*.py
```

Inicialize o repositório:

```powershell
Set-Location "E:\rea_workspace"
git init
git status
```

**Verificação:** `git status` deve listar apenas scripts, documentos e `.gitignore`, sem listar conteúdo de `tools\`, `.venv\` ou `00_inbox\`.

---

## 5. Regras de Integração com o Antigravity

Ao abrir `E:\rea_workspace` no Antigravity, adote estas regras em `05_specs\` e nos prompts aos agentes:

1. **Nunca envie binários ou dumps inteiros de assembly ao agente.** Forneça apenas:
   * `01_triage\<alvo>_triage.json`
   * Recortes filtrados de strings/imports em `04_dumps\`
   * Uma função ou estrutura por vez para documentar hipóteses
2. **Marque o grau de confiança de cada descoberta:**
   * `CONFIRMADO` — validado diretamente em evidência estática/dinâmica.
   * `INFERIDO` — hipótese plausível baseada em nomes de API, constantes ou fluxo de controle.
   * `PENDENTE` — exige validação adicional.
3. **Use um template padrão de ficha técnica em `05_specs\`:**

```markdown
### Componente / Função: `<nome_provisorio_ou_endereco>`
* **Status:** INFERIDO | CONFIRMADO | PENDENTE
* **Assinatura / Entradas:** ...
* **Saída / Efeito colateral:** ...
* **Evidências:** (strings, chamadas de API, offsets, comportamento observado)
* **Especificação funcional (clean-room):**
  Descrição clara da regra em alto nível para reimplementação limpa em código próprio.
```

---

## 6. Fluxo Padrão de Sessão REA (Resumo Operacional)

1. Copie o alvo autorizado para `00_inbox\` e defina como **Somente leitura** (Propriedades → Atributos → Somente leitura).
2. Rode `.\03_scripts\triage_binary.py 00_inbox\<alvo>` para registrar SHA-256, arquitetura, seções, entropia e imports.
3. Abra no **DiE** e no **PE-bear** para confirmar linguagem, compilador, recursos e eventual empacotador.
4. Extraia strings relevantes apenas se necessário (`strings64.exe -nobanner -n 6 00_inbox\<alvo> > 04_dumps\strings.txt`).
5. Abra no **Ghidra** (ou **ILSpy** se for `.NET`) criando projeto em `02_projects\`. Use **x32dbg / x64dbg** apenas se precisar validar comportamento em execução em ambiente controlado.
6. Registre cada descoberta estruturada em `05_specs\` e só então acione o Antigravity para implementar/testar o módulo correspondente em código próprio.

---

## 7. Checklist Final de Prontidão

- [ ] Pasta `E:\rea_workspace` criada sem espaços e sem acentos, fora da nuvem.
- [ ] `git --version`, `python --version` e `java -version` respondendo normalmente.
- [ ] `.venv` criado e `import pefile, capstone, lief, rich` retornando `Python REA OK`.
- [ ] Ferramentas portáteis (`DiE`, `PE-bear`, `HxD`, `Sysinternals`, `x64dbg`, `Ghidra`) em `tools\`.
- [ ] `MAXMEM` do Ghidra ajustado para a RAM disponível da máquina.
- [ ] `init_env.ps1` executando com `[OK]` nos itens principais.
- [ ] `triage_binary.py` testado gerando JSON válido em `01_triage\`.
- [ ] `.gitignore` ativo e `git status` limpo de binários e arquivos pesados.

---

## 8. Solução Rápida de Problemas Comuns

* **Ghidra não abre ou reclama do JDK:** confirme que o JDK é **64-bit** e compatível com a versão específica do Ghidra; verifique se a variável `JAVA_HOME` aponta para a pasta do JDK ou selecione manualmente no primeiro prompt do `ghidraRun.bat`.
* **Ghidra fecha sozinho ou deixa o PC travando:** reduza `MAXMEM` em `tools\ghidra\support\launch.properties` e feche navegador/IDEs pesadas durante a autoanálise inicial.
* **Erro no x64dbg ao carregar executável:** confira `architecture` no `*_triage.json` — alvos `x86 (32-bit)` exigem **x32dbg**; alvos `x64 (64-bit)` exigem **x64dbg**.
* **PowerShell bloqueia `Activate.ps1` ou `init_env.ps1`:** rode com `powershell -ExecutionPolicy Bypass -File .\init_env.ps1`, que aplica a exceção apenas à janela atual.
* **Alerta de antivírus ao extrair ferramentas:** ferramentas como `x64dbg`, `FLOSS` e `Sysinternals` às vezes geram falso positivo; baixe sempre dos repositórios oficiais e confira o hash divulgado pelo autor antes de abrir.