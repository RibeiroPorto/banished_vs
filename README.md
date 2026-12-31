# Banished Reconstructed (Clean-Room C++17 / Direct3D 11 / XAudio2)

[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://isocpp.org/)
[![Direct3D 11](https://img.shields.io/badge/Graphics-Direct3D%2011-0078D4.svg)](https://learn.microsoft.com/windows/win32/direct3d11)
[![Audio](https://img.shields.io/badge/Audio-XAudio2%20(xWMA)-107C10.svg)](https://learn.microsoft.com/windows/win32/xaudio2)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

Reconstrução *clean-room* em **C++17** do motor gráfico, subsistema de áudio, carregador de pacotes/mods/savegames e simulação jogável do jogo **Banished**, desenvolvida a partir de análise estática e engenharia reversa documentada dos formatos binários e shaders DXBC oficiais.

> **Aviso Legal (Clean-Room):** Este repositório contém **apenas código-fonte C++17 reconstruído, especificações técnicas, scripts de análise e documentação**. **Nenhum arquivo proprietário do jogo original** (`.exe`, `.dll`, `.pkg`, `.pkm`, texturas, malhas, áudio ou `.sav`) é incluído ou distribuído aqui. Para executar o motor ou os testes, você precisa possuir uma cópia legal de *Banished* instalada localmente e apontar para a pasta `WinData`.

---

## Principais Funcionalidades Implementadas

### 1. Subsistema de Arquivos, Mods e Savegames (`bani_core`)
- **Compressão LZF & `IO::CompressedStream`**: descompressão e compressão idênticas ao formato de janelas de 32 KB do motor original + checksum `CRC32`.
- **Pacotes `.pkg` e Mods `.pkm` (v1, v2 UTF-16LE + preview JPEG, v3 UTF-8 + sentinela `0xE1E1E1E1`)**: `VirtualFS` com camadas de prioridade, sobrescrita dinâmica de `Template\*.crs` e **descoberta 100% *data-driven* de edifícios inéditos de mods** (`TemplateLoader::discover_custom_buildings` — ex.: **28 construções customizadas** descobertas e renderizadas em 3D diretamente de `DSSmallVillage.pkm`, selecionáveis com a tecla `Y`).
- **Savegames Nativos `.sav` v2 (`0x80808080`) — Leitura & Escrita Bidirecional**:
  - Leitura e escrita do contêiner v2 completo (Bloco 0 `MetaData` com nome da vila, miniatura `172×128` RGBA e `ModInfo[]`, + Bloco 1 `GameState`).
  - **Decodificador & Serializador Bidirecional do Bloco 1 original (`0xAAAAAAAA`)**: lê e exporta (`F12`) tabela `ExternalFactory`, heightmap real (`2*grid+1`, `int16 / 512`), estação e grafo de entidades `MapComponent` (`0xF0DB0FC9`), permitindo importar vilas do *Banished* original e exportar vilas reconstruídas no mesmo formato binário.
- **Carregadores de Assets `.crs`**:
  - `Graphics::GraphicsMesh`: **251/251 (100%)** das malhas 3D de `data0.pkg` decodificadas com UVs exatos (`v1.xy / 512` difuso, `v1.zw / 8192` AO), normais, `userData` de *billboards* e pesos/índices de 4 ossos para *skinning* (incluindo malhas mistas estático+skinned como `BoatMesh_resource.crs`).
  - `Video::ImageBuffer`: `RGBA8`, `BC1/DXT1`, `BC3/DXT5`, cadeias de mipmaps e **cubemaps** (`6 × 9` mips como `Terrain\RiverReflectTexture_resource.crs`).
  - `Graphics::AnimationGroup` (NLERP), `MaterialInstance`, `SpriteSheet` (549 sprites), `Font` (`FrancophilSans` com métricas ABC), `StringTable`, `TemplateLoader` e `SoundBuffer` (xWMA `0x0161` + streams `.str`).

### 2. Renderizador Direct3D 11 & Áudio XAudio2 (`bani_runtime`)
- **Iluminação e Materiais fiéis aos Shaders DXBC originais**:
  - `shader_opaque_ps`: AO no canal vermelho (`.r`), iluminação direcional + wrap ambiental e neblina atmosférica linear.
  - **Skinning GPU de 4 ossos** (`BoneCB`, 64 ossos) para cidadãos, vacas, ovelhas, galinhas e cervos.
  - **Folhagem Billboard** (`shader_billboard_vs`) com balanço ao vento e normal esférica de copa (`OakTree`, `AppleTree`).
  - **Neve em Telhados** (`OpaqueSnowMaterial`) modulada por `N.z` no inverno.
- **Shadow Mapping Dinâmico PCF (`1024×1024`, `D32_FLOAT`)**: projeção solar ortográfica com amostragem PCF `3×3` aplicada em terreno e malhas (estáticas, *billboards* e *skinned*).
- **Terreno Multi-Camada (`shader_terrain_ps`), TiledDecals & Água Animada**:
  - Mapa dinâmico de *splatting* `192×192` (`R=AO`, `G=Rocha`, `B=Terra`, `A=Estrada`), projeção **tri-planar** de rochas em encostas, estradas visíveis (`RoadTileTexture`), neve `N.z^4` e absorção submersa `(0.025, 0.123, 0.190)`.
  - **8 TiledDecals Reais** (`Terrain\TiledDecals\*Texture`) projetados sobre o relevo sob `CropField`, `Orchard`, `Pasture`, `StorageYard`, fundações (`BuildingFootprint1/7`), seleção (`SelectArea`) e limpeza (`ClearArea`), além de **anéis 3D de raio de influência** e **visualizador de rotas de cidadãos (`U`)**.
  - Água translúcida com fluxo duplo de UVs (`RiverWaterTexture`) e reflexos (`RiverReflectTexture`).
- **Escala Real (`256/384/512`), Frustum Culling, Multi-LOD & Clima 3D**: suporte a mapas *Quick* (`96×96`), *Small* (`256×256`), *Medium* (`384×384`) e *Large* (`512×512`) com lagos naturais, *splatting* limitado a `512×512`, **Frustum Culling 3D de 6 planos** (`math::Frustum`), seleção automática de **LOD0/LOD1/LOD2**, **Cúpula de Céu (`Models\Sky\SkyMesh`)**, partículas 3D reais de **Chuva (`Environment\RainTexture`)**, **Neve (`Environment\SnowTexture`)** e **Fumaça Industrial (`IronSmokeTexture`)**, escurecimento por dano em incêndios (`DamageTexture`) e temperatura real em `°C`/`°F` segundo `Game\Climate\Mild/Fair/Harsh` (`0.1 / 0.4 / 0.6`).
- **Partículas 3D Billboard, Clima & Outono**: fumaça de chaminés (`ChimneySmokeTexture`), chamas aditivas de incêndios, funil 3D de tornado, folhagem dourada no outono e tempestades dinâmicas.
- **Ícones de Status 3D Flutuantes (`StatusIcons\*`)**: projeção 3D→2D dos 16 ícones oficiais de edifícios (`WorkersUnavailable`, `WorkDisabled`, `LimitProduction`, `BuildingNoFuel`, `BuildingNoFood`, `BuildPaused`) e 12 ícones de cidadãos (`CitizenDisease`, `CitizenCold`, `CitizenFood`, `CitizenHome`, `CitizenTool`).
- **Cursores Nativos Win32**: 5 cursores convertidos diretamente de `Cursor\Arrow`, `Place`, `Move`, `Query` e `Hand_resource.crs`.
- **Áudio XAudio2 Completo**: mistura por canais (`Master`, `Music`, `Sfx`, `Ambient`), **playlist dinâmica com todas as 16 músicas sazonais/de evento** (`Audio\Music\*`), **9 SFX de UI** (`Audio\UI\*`), **24 SFX posicionais 3D de ferramentas** (`AxeChop`, `Hammer`, `PickAxe`, `Saw`, `Hoe`, `Anvil` × 4 variações), **12 SFX posicionais 3D de animais** (`Cow`, `Sheep`, `Chicken` × 4 variações) e **6 loops ambientais espaciais 3D** (`River`, `Wind`, `Crowd`, `Rain`, `Fire`, `Tornado`).

### 3. Simulação Jogável & Interface (`bani_game_core` + `bani_game`)
- **32 Tipos de Construção e Infraestrutura (Catálogo Completo + `StorageCart` + `Tunnel`)** com obras em 3 estágios (`Build01 → Build02 → Complete`), **Drag-to-Resize livre** com dimensões `W×H` ao vivo para `CropField` (4×4..15×15), `Orchard` (4×4..15×15), `Pasture` (4×4..20×20), `Cemetery` (4×4..20×20) e `StorageYard` (2×2..10×10), **cercas/portões 3D** em pastos e cemitérios, **lápides individuais (`TombstoneMesh_grave01..04`)**, **upgrade no lote `WoodHouse → StoneHouse`**, **Pontes de Madeira (`WoodBridge`)** cruzando rios e **Túneis de Montanha (`Tunnel`)** cruzando encostas rochosas no A*, **Estradas de Pedra (`StoneRoad`)**, **`StorageCart`** inicial por dificuldade (*Easy*/*Medium*/*Hard*) e **Pátio de Estoque (`StorageYard`)** com pilhas 3D de recursos.
- **Logística Local, Cidadãos Detalhados, Doenças & Comércio Avançado**: estoques individuais por casa, `Market` (`Vendor`) e `TradingPost` (`Trader`); **8 ferramentas 3D** (`ToolAxe`..`ToolBucket`) e **carrinhos `Barrow`** anexados aos ossos da mão durante as animações; **Inspetor Individual de Cidadão + Câmera `Follow`**, escala de crianças (`0.62×`) e texturas oficiais de Nômades (`Male/FemaleNomadTexture`); **12 doenças reais (`Game\Disease\*`)** + pragas **`CropDisease`** com partículas 3D; **5 perfis de mercadores** (*General Goods*, *Resource*, *Food*, *Seed*, *Livestock*) com desbloqueio de sementes/gado, **Pedidos (`Orders`)** e **Auto-Compra**; e **8 ferramentas granulares de remoção/prioridade** (`ClearAll`, `ClearTree`, `ClearStone`, `ClearIron`, `ClearRoad`, `ClearPriority`, `ClearCancel`, demolição por construtores).
- **Biodiversidade & Economia em Tiers**: **todas as 8 lavouras 3D** (`Wheat`, `Corn`, `Bean`, `Cabbage`, `Pepper`, `Potato`, `Pumpkin`, `Squash`), **todos os 8 pomares 3D** (`Apple`, `Cherry`, `Chestnut`, `Peach`, `Pear`, `Pecan`, `Plum`, `Walnut`), **5 coletáveis da floresta** (`Blueberry`, `Herb`, `Mushroom`, `Onion`, `Root`), florestas mistas (`Oak`, `Birch01..04`, `Pine01..04`), **dieta balanceada em 4 grupos** (*Protein*, *Grain*, *Vegetable*, *Fruit*), ferramentas **`IronTool` vs `SteelTool` (2× durabilidade)**, **3 tiers de casaco** (`Leather`, `Wool`, `WarmCoat`), e **minas/pedreiras finitas** (`400`/`300`) com suporte ao mod `unlimited.pkm`.
- **20 Profissões Atribuíveis (`F2` em 2 colunas)** com ícones originais da `SpriteSheet`, pathfinding A* com bônus em estradas de terra/pedra e pontes, e ciclos sazonais completos (12 meses/estações).
- **Sistemas Completos**: famílias, nascimentos, envelhecimento/mortalidade e sepultamento no `Cemetery`; **Nômades na Prefeitura (`TownHall`)**; demolição com reembolso de 50% e pausa individual de produção; limites de estoque (`ResourceLimits`) e economia completa (`Coal`, `Leather`, `Ale`, `Tavern`, `Market`, `HunterLodge`, `IronMine`, `Quarry`, `Orchard`, `Hostel`); educação (`SchoolHouse`, +50% produtividade); saúde/doenças (`Herbalist` + `Hospital`); comércio fluvial (`TradingPost` + barco 3D + janela `K`); desastres (`Fire` + `Well` + `Tornado` 3D); e animações específicas por tarefa (`Work`, `Chop`, `Build`, `Walk`).
- **Interface Clássica Completa & Meta-Jogo**: **Dock expansível em 7 categorias**, **Prefeitura (`TownHall`, `B`) em 5 abas** (*Overview*, *Inventory*, *Production* produzido vs usado, *Graphs* histórico de 1–100 anos e *Buildings/Nomads*), **Limites de Produção editáveis (`I`)**, **Menu de Opções (`O`)** (volumes por canal, `°C`/`°F`, Sombras PCF, **Auto-Save periódico** e **4 Tutoriais guiados**), **Galeria das 36 Conquistas oficiais (`V`)** lidas de `StringTable_achievement.crs`, **Enciclopédia/Ajuda (`F1`)**, **Inspetor Flutuante de Edifícios e Cidadãos (`Follow`)**, **Minimapa 2D Clicável (`G`)**, **Event Log (`L`)**, **Diálogo de Novo Jogo (`N`)** e **Menu Principal (`Esc`)**.

---

## Estrutura do Repositório

```text
.
├── README.md                  # Este arquivo
├── LICENSE                    # Licença MIT (código-fonte clean-room)
├── CONTRIBUTING.md            # Diretrizes de contribuição e segurança
├── REA.md                     # Protocolo de engenharia reversa utilizado
├── init_env.ps1               # Script de preparação do ambiente local de análise
├── requirements.txt           # Dependências Python para scripts de análise
├── docs/
│   ├── ARCHITECTURE.md        # Arquitetura detalhada da engine C++17 e pipeline D3D11
│   ├── BUILD_AND_RUN.md       # Guia completo de compilação, CLI e execução dos testes
│   └── CONTROLS_AND_GAMEPLAY.md # Referência completa de controles, profissões e mecânicas
├── 01_triage/                 # Relatórios JSON de triagem PE (sem binários)
├── 03_scripts/                # Scripts Python de inspeção de formatos e disassembly DXBC
├── 05_specs/                  # Especificações técnicas dos formatos binários e auditoria
└── reconstructed/             # Código-fonte C++17 reconstruído
    ├── CMakeLists.txt
    ├── src/
    │   ├── system/            # LZF + CRC32
    │   ├── io/                # CompressedStream, PackageFile, VirtualFS, ModManager, BanishedSaveCodec, CRS
    │   ├── asset/             # GraphicsMesh, ImageBuffer, AnimationGroup, SpriteSheet, Font, SoundBuffer, Templates
    │   ├── math/              # Vec2/3/4, Mat4 (LH, ortho, quat, rigid invert, raycast)
    │   ├── video/             # D3D11Renderer (3D, Shadow Map PCF, Terrain Splat, Water, Particles, 2D) + WinCursor
    │   ├── audio/             # AudioEngine (XAudio2 xWMA)
    │   ├── game/              # Terrain, Pathfinder (A*), VillageSimulation
    │   └── app/               # banished_game.cpp (jogo jogável) e banished_preview.cpp (galeria 3D)
    └── tests/                 # 13 suítes de testes automatizados (test_milestone1..13.cpp)
```

---

## Início Rápido

Consulte o guia detalhado em [docs/BUILD_AND_RUN.md](docs/BUILD_AND_RUN.md). Resumo para Windows x64 com MSVC Build Tools + CMake + Ninja:

```powershell
# 1. Configurar e compilar (a partir de um prompt Developer x64 / vcvars64)
cmake -S reconstructed -B reconstructed/build -G Ninja
cmake --build reconstructed/build

# 2. Executar o jogo reconstruído apontando para sua instalação legal de Banished\Win64\WinData
.\reconstructed\build\bani_game.exe "C:\Caminho\Para\Banished\Win64\WinData"

# 3. (Opcional) Iniciar já com um mod .pkm ativado
.\reconstructed\build\bani_game.exe "C:\Caminho\Para\Banished\Win64\WinData" --mod oneyearisoneyear.pkm

# 4. (Opcional) Inspecionar qualquer .sav original (Bloco 0 + Bloco 1)
.\reconstructed\build\bani_game.exe --inspect-save "$env:USERPROFILE\Documents\Banished\Save\Save0.sav"

# 5. Executar o visualizador 3D de modelos isolados
.\reconstructed\build\bani_engine.exe "C:\Caminho\Para\Banished\Win64\WinData"
```

---

## Suítes de Testes Automatizados

O projeto possui **13 suítes de verificação** (`bani_tests` até `bani_tests13`) mais *smoke tests* GPU *headless*:
- **Milestone 1 (`bani_tests`)**: `.pkg`, LZF, `StringTable`, xWMA/música, `ImageBuffer`, 216 `.crs`.
- **Milestone 2 (`bani_tests2`)**: `SpriteSheet`, `Font`, D3D11 2D + XAudio2.
- **Milestone 3 (`bani_tests3`)**: **251/251 malhas 3D**, UV/AO, `OakTree` billboard, `RoofSnow`, Shadow Map PCF, `RiverReflectTexture` cubemap, partículas 3D.
- **Milestone 4 (`bani_tests4`)**: terreno procedural, A*, obras, `CropField`, famílias, 5/5 cursores nativos Win32, splatting `192×192` + água animada.
- **Milestone 5 (`bani_tests5`)**: 12/12 mods `.pkm`, override de templates, leitura/importação do Bloco 1 de `Save0.sav` (23 construções importadas), escrita/leitura `.sav` v2, `AnimationGroup`.
- **Milestone 6 (`bani_tests6`)**: `SchoolHouse`, `Herbalist`, `Hospital`, `Pasture` (`Cow`/`Sheep`), doenças, `TradingPost` + `BoatMesh` + escambo, `Fire` + `Well`, `Tornado` 3D.
- **Milestone 7 (`bani_tests7`)**: todos os 15 novos modelos 3D (`StoneHouse`, `Hostel`, `Market`, `TownHall`, `HunterLodge`, `Tavern`, `IronMine`, `Quarry`, `Cemetery`, `Orchard`, `WoodBridge` e 4 `ResourcePiles`), 4 SFX ambientais, ponte de madeira cruzando o rio no A*, `StoneRoad`, pausa/demolição, Nômades, `EventLog` e Minimapa GPU `96×96`.
- **Milestone 8 (`bani_tests8`)**: áudio completo da Fase 3 (16 músicas, 9 SFX de UI, 24 SFX de ferramentas, 12 SFX de animais, 3 loops ambientais espaciais no XAudio2), `StatusIcons` (`16+12` sprites), 8 `TiledDecals`, projeção `world_to_screen` e renderização GPU `draw_world_tris`.
- **Milestone 9 (`bani_tests9`)**: 40 novas malhas 3D da Fase 4 (8 lavouras, 8 pomares, 5 coletáveis, `Birch01..04`, `Pine01..04`, 6 cercas/portões, 4 lápides, `StorageCart`) + `TreeAnims`, início Hard com `StorageCart`, *drag-to-resize* (`9×7` lavoura, `8×6` pomar, `3×3` estoque), upgrade `WoodHouse→StoneHouse`, dieta `4/4` e minas finitas/ilimitadas.
- **Milestone 10 (`bani_tests10`)**: 13 novas malhas 3D da Fase 5 (`Tunnel` + 8 ferramentas + 2 `Barrow`), texturas de Nômades e `CropDisease`, 22 matrizes de ossos animadas, escavação de túnel + rota A*, *Seed Merchant* com Auto-Compra, estoque local em casas, pragas e demolição por construtores.
- **Milestone 11 (`bani_tests11`)**: Fase 6 — 36 Conquistas oficiais (`StringTable_achievement.crs`), 4 Tutoriais guiados, histórico anual `TownHall` (1–100 anos) + `YearlyFlow`, `ResourceLimits` editáveis, `Game\Help\*` e `AutoSave.sav`.
- **Milestone 12 (`bani_tests12`)**: Fase 7 — mapas em escala real `512×512` com lagos e *splat* `512×512`, `math::Frustum` 6 planos, Multi-LOD, clima `°C/°F` (`0.1/0.4/0.6`), `SkyMesh`, chuva/neve 3D (`Environment\*`), `IronSmoke` e `DamageTexture`.
- **Milestone 13 (`bani_tests13`)**: Fase 8 — descoberta *data-driven* de **28 construções customizadas** em `DSSmallVillage.pkm` (carregadas, posicionadas e renderizadas em 3D na GPU) + exportação/reimportação bidirecional do Bloco 1 `.sav` (`0xAAAAAAAA`).

---

## Documentação Adicional
- [Arquitetura do Motor e Pipeline D3D11](docs/ARCHITECTURE.md)
- [Guia de Compilação, CLI e Testes](docs/BUILD_AND_RUN.md)
- [Controles e Mecânicas de Jogo](docs/CONTROLS_AND_GAMEPLAY.md)
- [Especificações dos Formatos Binários (`05_specs/`)](05_specs/00_architecture_and_formats.md)
