# Guia de Compilação, Execução e Testes

## Pré-requisitos (Windows x64)
1. **Cópia legal de *Banished*** instalada localmente (ex.: GOG ou Steam), contendo a pasta `Win64\WinData` (`data0.pkg`, `data1.pkg`, `patch0.pkg`, `patch1.pkg` e opcionais `.pkm`).
2. **Visual Studio 2019/2022 ou Build Tools for Visual Studio** com workload *Desenvolvimento para desktop com C++* (`cl.exe` x64, Windows 10/11 SDK com Direct3D 11, DXGI, D3DCompiler e XAudio2).
3. **CMake >= 3.16** e **Ninja** (já incluídos no Visual Studio Build Tools).
4. *(Opcional — apenas para scripts de análise em `03_scripts/`)* Python 3.11+ com `pip install -r requirements.txt`.

---

## Compilação (PowerShell)

> **Importante (Windows em pt-BR + Ninja):** quando o MSVC está em português, o Ninja pode não rastrear automaticamente edições em arquivos `.h`. Sempre use `--clean-first` após alterar cabeçalhos `.h`.

```powershell
# Ajuste o caminho do vcvars64.bat conforme sua versão do Visual Studio / Build Tools
$vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmake  = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'

# 1. Configurar CMake + Ninja
& cmd /c "`"$vcvars`" && `"$cmake`" -S reconstructed -B reconstructed\build -G Ninja"

# 2. Compilar todos os alvos (limpo)
& cmd /c "`"$vcvars`" && `"$cmake`" --build reconstructed\build --clean-first -- -j 1"
```

---

## Executáveis Gerados (`reconstructed\build\`)

| Executável | Função |
| :--- | :--- |
| `bani_game.exe` | Jogo RTS 3D reconstruído completo (Direct3D 11 + XAudio2 + Mods `.pkm` + Saves `.sav`) |
| `bani_engine.exe` | Galeria/Visualizador 3D interativo de modelos individuais do Banished |
| `bani_tests.exe` .. `bani_tests12.exe` | 12 suítes automatizadas cobrindo I/O, áudio completo, 251/251 malhas, GPU, StatusIcons, TiledDecals, 32 edifícios, TownHall/Conquistas/Tutoriais, mapas `512×512`/Frustum/Clima 3D, mods `.pkm` e `.sav` |

---

## Opções de Linha de Comando (`bani_game.exe`)

```powershell
# Executar apontando para sua pasta WinData:
.\reconstructed\build\bani_game.exe "C:\Games\Banished\Win64\WinData"

# Carregar um ou mais mods .pkm na inicialização (também configurável no menu Esc):
.\reconstructed\build\bani_game.exe "C:\Games\Banished\Win64\WinData" --mod oneyearisoneyear.pkm

# Inspecionar metadados (Bloco 0) e mundo (Bloco 1) de qualquer savegame .sav:
.\reconstructed\build\bani_game.exe --inspect-save "$env:USERPROFILE\Documents\Banished\Save\Save0.sav"

# Smoke test headless (inicializa D3D11 + XAudio2 + renderiza 1 quadro completo e encerra):
.\reconstructed\build\bani_game.exe --smoke-test
```

---

## Executando Todas as Suítes de Testes

```powershell
$b = '.\reconstructed\build'
& "$b\bani_tests.exe"
& "$b\bani_tests2.exe"
& "$b\bani_tests3.exe"
& "$b\bani_tests4.exe"
& "$b\bani_tests5.exe"
& "$b\bani_tests6.exe"
& "$b\bani_tests7.exe"
& "$b\bani_tests8.exe"
& "$b\bani_tests9.exe"
& "$b\bani_tests10.exe"
& "$b\bani_tests11.exe"
& "$b\bani_tests12.exe"
& "$b\bani_engine.exe" --smoke-test
& "$b\bani_game.exe"   --smoke-test
```

Todas as 12 suítes imprimem `ALL MILESTONE X TESTS PASSED!` ao concluir com sucesso.
