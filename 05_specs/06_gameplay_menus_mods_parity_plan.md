# Auditoria de Jogabilidade, Fluxo Inicial, Configurações e Extensões `.pkm` — Novo Plano (Fases 13 a 16)

> **Data:** 2026-12-30  
> **Origem:** Revisão funcional completa do código (`simulation.cpp`, `terrain.cpp`, `banished_game.cpp`, `mod_manager.cpp`, `package_file.cpp`, `template_loader.cpp`) comparada ao Banished original e às **12 extensões `.pkm` reais** presentes em `D:\projects\bani\Banished\Win64\WinData\`.

---

## 1. Diagnóstico Detalhado de Tudo que Ainda Difere do Jogo Original

### A. Regras de Construção e Posicionamento (`terrain.cpp` e `simulation.cpp`) — **BUGS CRÍTICOS CONFIRMADOS**
1. **Bloqueio indevido por falta de recursos (`simulation.cpp:627, 708`):**
   - `can_place_building()` e `can_place_rect_building()` chamam `if (!can_afford(type)) return false;`, impedindo demarcar construções sem ter madeira/pedra/ferro em estoque, e `place_building()` desconta todos os materiais na hora da marcação.
   - **No Banished original:** qualquer planta (*blueprint*) pode ser colocada mesmo com **0 recursos em estoque**. Os trabalhadores entregam `logs`, `stone` e `iron` gradualmente ao canteiro (`delivered_logs / cost_logs`, `delivered_stone / cost_stone`, `delivered_iron / cost_iron`) antes dos Construtores erguerem a obra.
2. **Bloqueio indevido por árvores, pedras e minério (`terrain.cpp:224`):**
   - `Terrain::can_place_footprint()` exige `s == TileState::Free`, bloqueando o posicionamento sobre `TileState::Tree`, `TileState::Stone` e `TileState::Iron`.
   - **No Banished original:** árvores, pedras e minérios **nunca bloqueiam** a demarcação de edifícios, campos, pomares, pastos ou estradas. Eles são automaticamente marcados para limpeza (*clearing*) e os `Laborers` removem os obstáculos (colhendo os recursos) antes da entrega de materiais e construção.
3. **Regras especiais de posicionamento de margem e montanha:**
   - **`FishingDock` e `TradingPost`** precisam permitir (e validar) sobreposição parcial com `TileState::Water` na margem do rio; hoje são bloqueados pela água.
   - **`IronMine` e `Tunnel`** precisam permitir encostar/sobrepor encostas `TileState::Steep` de montanha; hoje são bloqueados.
   - **Feedback visual por tile:** no preview de construção, tiles livres devem pintar em **verde**, tiles com árvores/pedras a limpar em **amarelo/âmbar**, e tiles realmente bloqueados (água/penhasco/outro edifício) em **vermelho**.
4. **Cancelamento de obra e reembolso de materiais:**
   - Cancelar uma obra em andamento deve devolver os recursos já entregues; demolir um edifício concluído deve devolver parte dos materiais ao estoque quando desmontado.

---

### B. Fluxo Inicial, Menu Principal e Telas de Configuração (`Dialog\MainMenu`, `NewGame`, `Options`, `SaveLoad`)
1. **Início do jogo direto no mapa em vez do Menu Principal:**
   - Hoje `bani_game.exe` entra direto na vila `AldeiaNova`.
   - **No Banished original (`Dialog\MainMenu_*`):** o jogo abre sobre uma cena 3D viva da vila em segundo plano (câmera orbitando suavemente) com o **Menu Principal vertical centralizado** (`New`, `Load`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit`; durante uma partida via `Esc`, exibe `Resume`, `New`, `Load`, `Save`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit to Menu`, `Quit`).
2. **Tela `New Game` (`Dialog\NewGame_*`) incompleta:**
   - Faltam edição por teclado do **Nome da Vila** (`editName` + botão gerador aleatório `NewName`), edição por teclado da **Map Seed** (`editSeed` + gerador `NewSeed`), seleção completa de **Terrain Type** (`Valleys`, `Mountains` + tipos extras vindos de mods como `newMaps.pkm`), **Terrain Size** (`Small`, `Medium`, `Large`), **Climate** (`Mild`, `Fair`, `Harsh`), **Disasters** (`On`/`Off`) e **Starting Conditions** (`Easy`, `Medium`, `Hard` + condições extras de mods como `MultipleStarts.pkm`).
3. **Tela `Options` (`Dialog\Options_*`) sem abas nem persistência:**
   - No original possui 4 abas oficiais (`Graphics`, `Sound`, `Game`, `Input`):
     - **Graphics:** Resolução (`1280×720`, `1600×900`, `1920×1080`, Borderless Fullscreen), VSync, Sombras On/Off.
     - **Sound:** Volumes Master, Music, SFX, Ambient.
     - **Game:** Temperatura (`Celsius`/`Fahrenheit`), Auto-Save (`Off / 5 / 10 / 15 min`), Auto-Pause ao abrir menu, Edge Scroll On/Off, Status Icons On/Off.
     - **Input:** Mapa de teclas completo e legível.
   - Persistência em arquivo local (`settings.cfg`) para salvar e restaurar opções automaticamente entre sessões.
4. **Tela dedicada `Save / Load` (`Dialog\SaveLoad_*`):**
   - Separar o diálogo de Salvar/Carregar do diálogo de Mods, com nome customizável de save, lista com miniatura + metadados (vila, ano, população, mods usados), botões `Save`, `Load` e `Delete`.

---

### C. Compatibilidade Real com Extensões `.pkm` do Banished Original
Foram inspecionadas as **12 extensões `.pkm` reais** presentes em `D:\projects\bani\Banished\Win64\WinData\`:
- `CheatMod.pkm` (18 KB), `ColonialCharterNF.pkm` (**552 MB**), `DSSmallVillage.pkm` (22 MB), `ExtensionPlus.pkm` (19 KB), `FishingDockBuff.pkm` (3 KB), `MegaMod.pkm` (**2,13 GB**), `MultipleStarts.pkm` (34 KB), `newMaps.pkm` (30 KB), `oneyearisoneyear.pkm` (85 KB), `Priority.pkm` (2 KB), `roadTest.pkm` (2 KB), `unlimited.pkm` (5 KB).

**Lacunas atuais encontradas em `ModManager` / `TemplateLoader` / `banished_game.cpp`:**
1. **Sem ordenação de prioridade (`Up` / `Down` / `Top`)** nem **detecção de conflitos** (destacar em vermelho mods habilitados que sobrescrevem o mesmo `.crs`, como no `Dialog\Mod` original).
2. **Sem exibição do ícone nativo do mod (`PackageMetadata::icon_rgba`), autor, versão e descrição** no painel de Mods.
3. **Sem persistência de mods ativos e ordem de carga (`mods.cfg`)** entre reinicializações.
4. **Recarga parcial ao clicar "Apply / Reload":** hoje recarrega apenas `VirtualFS` e `Templates`, mas **não recarrega** `LocalizationManager` (mods de tradução / nomes de novos prédios), `Toolbar` / categorias de mods, `StartConditions` (`MultipleStarts.pkm`), nem `TerrainTypes` (`newMaps.pkm`).
5. **Descoberta de recursos de mods grandes (`DSSmallVillage`, `ColonialCharterNF`, `MegaMod`):**
   - Garantir que `PackageFile::open()` e `VirtualFS` abram e naveguem todos os 12 `.pkm` (inclusive `MegaMod.pkm` de 2,13 GB!) com `uint64_t` seguro, sem travamentos e sem estouro de memória.
   - Integrar edifícios customizados descobertos em um submenu dedicado na `Toolbar` (com nomes lidos das `StringTable` do próprio mod + custos reais do `_build.crs`), em vez de depender apenas da tecla `Y`.
   - Aplicar overrides reais de mods de balanceamento (`unlimited.pkm`, `oneyearisoneyear.pkm`, `FishingDockBuff.pkm`, `CheatMod.pkm`, `ExtensionPlus.pkm`, `MultipleStarts.pkm`, `newMaps.pkm`).

---

## 2. Novo Plano de Implementação (Fases 13 a 16)

### Fase 13 — Construção Autêntica de Banished (Sem Bloqueio por Recursos/Árvores + 3 Estágios)
1. **Corrigir `Terrain::can_place_footprint()` e `VillageSimulation::can_place_building()` / `can_place_rect_building()`:**
   - Remover a exigência de `can_afford(type)` na demarcação (permitir colocar plantas com 0 recursos!).
   - Permitir posicionar sobre `TileState::Tree`, `TileState::Stone` e `TileState::Iron` (marcando automaticamente os objetos naturais da pegada para limpeza).
   - Adicionar regras específicas de terreno: `FishingDock` e `TradingPost` aceitam borda com `Water`; `IronMine` e `Tunnel` aceitam encosta `Steep`; `DirtRoad`/`StoneRoad` aceitam limpar obstáculos naturais no trajeto.
2. **Pipeline de Construção em 3 Estágios (`Building` em `simulation.h/.cpp`):**
   - Estágio 1 (**Clearing**): `Laborers` limpam árvores/pedras/minérios dentro da pegada (gerando recursos).
   - Estágio 2 (**Resource Delivery**): `delivered_logs`, `delivered_stone`, `delivered_iron` preenchidos gradualmente por `Laborers`/`Builders` conforme houver estoque disponível (sem nunca deixar recursos negativos).
   - Estágio 3 (**Building**): `Builders` constroem de `0% → 100%` após pegada limpa e materiais entregues.
   - Suporte a **Cancelar obra** (devolvendo materiais entregues) e **Preview colorido por tile** (verde = livre, amarelo = limpar árvore/pedra, vermelho = bloqueado).
3. **Verificação (`bani_tests16`):** testar colocação com 0 recursos, colocação sobre floresta/pedras com limpeza automática, entrega gradual de materiais, conclusão da obra, colocação de `FishingDock` na margem e `IronMine` na encosta.

---

### Fase 14 — Menu Principal na Inicialização, `New Game`, `Options` (4 Abas) e `Save/Load`
1. **Fluxo Inicial Autêntico (`AppScreen::MainMenu` → `Playing`):**
   - Iniciar `bani_game.exe` na tela de **Menu Principal** (câmera 3D orbitando a vila ao fundo + logo + botões verticais oficiais `New`, `Load`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit`; e durante o jogo via `Esc`: `Resume`, `New`, `Load`, `Save`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit to Menu`, `Quit`).
   - Adicionar suporte a flag `--play` para testes/screenshots entrarem direto no gameplay quando desejado.
2. **`Dialog\NewGame` Completo:**
   - Entrada de texto por teclado para **Town Name** (com botão randomizador) e **Map Seed** (com botão randomizador), além de seletores completos de `Terrain Type` (incluindo `newMaps.pkm`), `Terrain Size`, `Climate`, `Disasters` e `Starting Conditions` (incluindo `MultipleStarts.pkm`).
3. **`Dialog\Options` em 4 Abas (`Graphics`, `Sound`, `Game`, `Input`) + `settings.cfg`:**
   - Resolução/Fullscreen/VSync/Sombras, 4 canais de áudio, Celsius/Fahrenheit, Auto-Save, Auto-Pause, Edge-Scroll, Status Icons e tabela de atalhos — tudo persistido automaticamente em `settings.cfg`.
4. **`Dialog\SaveLoad` Dedicado:**
   - Diálogo próprio para Salvar (com nome editável) e Carregar/Excluir `.sav`, com miniatura, ano, população e mods.

---

### Fase 15 — Compatibilidade Completa com Extensões `.pkm` Originais
1. **Upgrade em `PackageFile` e `ModManager`:**
   - Garantir offsets `uint64_t` seguros e carregamento rápido em todos os 12 `.pkm` reais (`CheatMod`, `ColonialCharterNF` 552 MB, `DSSmallVillage`, `ExtensionPlus`, `FishingDockBuff`, `MegaMod` 2,13 GB, `MultipleStarts`, `newMaps`, `oneyearisoneyear`, `Priority`, `roadTest`, `unlimited`).
   - Adicionar **ordem de prioridade (`move_up`, `move_down`, `move_to_top`)**, **detecção de conflitos entre mods ativos** (`find_conflicts()`), **ícones nativos (`icon_rgba`)** e **persistência em `mods.cfg`**.
2. **Recarga Completa e Integração na UI (`Dialog\Mod`):**
   - Tela de Mods fiel ao original (checkbox, ícone do mod, nome, autor/versão/descrição, botões `Up`/`Down`/`Top`, aviso de conflito em vermelho, botão `OK / Reload`).
   - Ao recarregar mods: remontar `VirtualFS`, recarregar `LocalizationManager`, `TemplateLoader` (custos, capacidades, envelhecimento, yields), `StartConditions`, `TerrainTypes` e **submenu de Edifícios de Mods na Toolbar**.
3. **Verificação (`bani_tests17`):** suíte automatizada abrindo e validando **todos os 12 `.pkm` reais** em `Win64\WinData` (incluindo `ColonialCharterNF.pkm` e `MegaMod.pkm`!), verificando detecção de conflitos, ordenação, descoberta de `MultipleStarts`/`newMaps`/`DSSmallVillage` e aplicação de overrides (`oneyearisoneyear`, `unlimited`, `FishingDockBuff`).

---

### Fase 16 — Polimento Final de Jogabilidade, Regressão Completa e Capturas Ao Vivo
1. **Polimento de controles:** Edge-scrolling configurável, arraste suave no minimapa, reembolso parcial em demolição, e verificação de todas as janelas 9-slice.
2. **Verificação completa:** Compilar todos os alvos com `0` warnings `/W4`, executar todas as suítes (`bani_tests` até `bani_tests17`), capturar screenshots ao vivo do **Menu Principal**, **New Game**, **Mods** e **Gameplay com construção sobre floresta/sem recursos**, e subir tudo limpo para o GitHub.
