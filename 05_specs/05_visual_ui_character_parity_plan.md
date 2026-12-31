# Auditoria de Paridade Visual, UI, Textos e Personagens — Novo Plano (Fases 9 a 12)

> **Data:** 2026-12-30  
> **Base de comparação:** Execução ao vivo de `bani_game.exe` (captura D3D11 1280×720) × `Application-x64.exe` (Banished original) × assets descompilados de `data0.pkg` (`data0_manifest.json`) + código-fonte atual em `reconstructed/src/`.

---

## 1. Diagnóstico Completo das Diferenças Encontradas (Evidência Real)

### A. Renderização e Animação de Personagens (`Models\Citizen\*`) — **PRIORIDADE CRÍTICA**
1. **Skinning de cidadãos explodido/corrompido (confirmado na captura ao vivo):**
   - Na execução atual de `bani_game.exe`, os cidadãos caminhando pela estrada aparecem como **polígonos esticados/pontiagudos**, enquanto malhas estáticas (casas, celeiro, poço, árvores, carrinho) e animais menores renderizam intactos.
   - **Causa raiz localizada em [`graphics_mesh.cpp`](file:///D:/projects/bani/reconstructed/src/asset/graphics_mesh.cpp#L204-L269):** `compute_skin_matrices()` assume que `anim_pose[i]` está indexado 1:1 com `nodes_`, em espaço local, usando `nd.q1`/`nd.t1` como *bind pose* e aplicando `inv_bind * anim_world` sem verificar `nd.q0`/`nd.t0`, remapeamento de ossos (`bone_indices` vs `nodes_`) nem convenção de multiplicação/espaço dos keyframes de `CitizenAnims_resource.crs`.
2. **Nomes de clipes de animação inexistentes em `banished_game.cpp`:**
   - `CitizenAnims_resource.crs` contém exatamente: `Idle`, `Walk`, `WalkTool`, `WalkLongTool`, `WalkInventory`, `WalkBarrow`, `AnvilWork`, `AxeWork`, `BendDown`, `FishingWork`, `GenericWork`, `HammerWork`, `HoeWork`, `PickAxeWork`, `SawWork`, `ScytheWork`, `StandUp`.
   - O código atual buscava `"Work"`, `"Chop"` e `"Build"` (que não existem), fazendo trabalhadores caírem em `Walk` em vez da animação específica da ferramenta/profissão.
3. **Osso da mão errado para ferramentas 3D (`banished_game.cpp:1697-1700`):**
   - Os ossos reais em `CitizenMaleMesh_resource.crs` são `root_male`, `rootBone`, `spine01..03`, `leftShoulder/UpperArm/LowerArm/Hand/UpperLeg/LowerLeg/Foot` e `rightShoulder/UpperArm/LowerArm/Hand/UpperLeg/LowerLeg/Foot`.
   - O código busca `find_node_index("rhand")` (falha) e cai no fallback `find_node_index("hand")`, que retorna **`leftHand`** em vez de **`rightHand`**!
4. **Falta de colorização individual de roupas (`OpaqueCharacterMaterial`):**
   - `citizen_resource.crs` e `citizenf_resource.crs` usam `Material\OpaqueSkin\OpaqueCharacterMaterial_resource.crs`, que aplica uma cor de túnica/vestido distinta por cidadão (usando máscara/canal de cor na textura), evitando que todos os aldeões pareçam clones idênticos.
5. **Personagens, animais e barco não projetam sombra:**
   - O shadow pass (`begin_shadow_pass`) desenha apenas edifícios e árvores próximas; cidadãos, gado, animais silvestres e barco mercante não entram no mapa de sombras.

---

### B. Fontes, Baseline e Textos (`Font\*` e 42 `Dialog\StringTable_*.crs`) — **ALTA PRIORIDADE**
1. **Baseline vertical das letras "pulando" (confirmado na captura ao vivo):**
   - Em [`d3d11_renderer.cpp`](file:///D:/projects/bani/reconstructed/src/video/d3d11_renderer.cpp#L1860-L1866), `draw_text()` calcula `cy + gm.y_offset * scale` de cima para baixo, fazendo letras com ascendentes/descendentes (`A`, `d`, `y`, `p`, `e`, `o`) desalinharem verticalmente entre si em 3–6 px.
   - **Correção:** Alinhar pela linha de base real da fonte (`Font_resource.crs` métricas `bearing_left`, `bearing_right`, `advance`, `y_offset`, `line_gap`) e suportar *kerning*/espaçamento consistente.
2. **Apenas 1 fonte carregada e reescalada em vez das 4 fontes oficiais:**
   - `data0.pkg` fornece 4 fontes pré-rasterizadas nítidas: `Font\FontSmall_resource.crs`, `Font\FontMedium_resource.crs`, `Font\Font_resource.crs` e `Font\FontLarge_resource.crs`.
   - Atualmente carregamos apenas `Font_resource.crs` e aplicamos escalas fracionárias (`0.72f`–`0.85f`), borrando textos pequenos.
3. **Textos hardcoded misturando PT-BR/EN em vez das 42 `StringTable_*.crs` oficiais:**
   - `data0.pkg` possui 42 tabelas oficiais (`StringTable_mainMenu`, `StringTable_gameDialogs`, `StringTable_toolBar`, `StringTable_professions`, `StringTable_rawMaterial`, `StringTable_citizenActions`, `StringTable_events`, `StringTable_diseases`, `StringTable_climate`, `StringTable_terrainSize`, `StringTable_terrainType`, `StringTable_startConditions`, `StringTable_objects`, `StringTable_merchant`, etc.).
   - Usar um `LocalizationManager` carregado das `StringTable_*.crs` garante 100% de fidelidade textual ao Banished original **e** compatibilidade automática com mods de tradução `.pkm` (incluindo tradução PT-BR da comunidade).

---

### C. Menus, Posições, Chrome 9-Slice e Janelas (`Dialog\*` e `SpriteSheet`) — **ALTA PRIORIDADE**
1. **Caixas retangulares planas em vez do chrome 9-slice oficial de Banished:**
   - `Dialog\SpriteSheet_resource.crs` contém todos os sprites 9-slice oficiais:
     - Bordas: `Dialog\Sprite\Borders\Dialog.png`, `Raised.png`, `Sunken.png`, `Dark.png`, `Tab.png`, `ToolTip.png`, `Save.png`, `SaveHighlight.png`.
     - Botões de 4 estados: `ButtonUpperLeft/Center/Right`, `ButtonMid*`, `ButtonLower*` nas variações `En` (Enabled), `Hi` (Highlight/Hover), `Pr` (Pressed) e `Di` (Disabled).
   - Atualmente toda a UI desenha `draw_rect` sólido sem molduras, sem relevo e sem estados visuais reais de botão.
2. **Layout da HUD completamente diferente do original (confirmado na captura ao vivo):**
   - **Nosso jogo hoje:** barra preta de ponta a ponta no topo (`0..1280`, 60px) com texto cru (`Logs:60 Stone:30...`), barra preta de ponta a ponta embaixo com ícones brancos gigantes e linha amarela de atalhos (`[F2] Profissoes...`) sobrepondo o 3D.
   - **Banished original (`Dialog\StatusBar_*`, `Dialog\Toolbar_*`):**
     - **Sem barra preta de ponta a ponta** no topo nem na base!
     - **Canto superior esquerdo:** janela compacta flutuante `StatusBar` (2 colunas compactas com ícones reais do `SpriteSheet`: `LogSmall`, `StoneSmall`, `IronSmall`, `CoalSmall`, `FirewoodSmall`, `FoodSmall`, `ToolSmall`, `CoatSmall`, `HerbSmall`, `AleSmall`, corações de saúde, estrelas de felicidade, estação/clima e população `Adultos/Estudantes/Crianças`).
     - **Base central/inferior:** dock compacto de `Toolbar` flutuante com submenus que abrem logo acima do botão clicado e tooltip estilizado (`ToolTipToolBar` com nome, descrição, atalho e custos de recursos com ícones!).
     - **Janelas flutuantes arrastáveis e fixáveis (`Pin`):** `MiniMap`, `EventLog`, `Professions`, `TownHall`, `Citizen`, `Building Inspector`, `TradingPost`, `Limits`, cada uma com barra de título, botão `Pin`, `Center Camera` e `Close` (`X`) do `SpriteSheet`.
3. **Ausência da Tela de Menu Principal (`Dialog\MainMenu_*`):**
   - O original abre diretamente sobre uma cena 3D viva da vila com o menu vertical centralizado `Dialog\MainMenu` (`Resume`, `New`, `Load`, `Save`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit`), enquanto o nosso entra direto no gameplay.

---

### D. Gráficos 3D: Estradas, Água, Terreno, Iluminação e Sombras — **ALTA PRIORIDADE**
1. **Estrada de terra renderizando como listra preta com pontos brancos (confirmado na captura ao vivo):**
   - **Causa raiz localizada em [`banished_game.cpp:1407`](file:///D:/projects/bani/reconstructed/src/app/banished_game.cpp#L1407) e [`d3d11_renderer.cpp:328`](file:///D:/projects/bani/reconstructed/src/video/d3d11_renderer.cpp#L328):** `Terrain\RoadTileTexture_resource.crs` é uma **máscara de cobertura** (preto/branco), e está sendo usada diretamente como cor difusa (`roadCol`)!
   - **Correção:** Misturar `TerrainDirtTexture` (para `DirtRoad`) e textura de pedra/paralelepípedo (para `StoneRoad`) modulada pela máscara `RoadTileTexture` com bordas suaves contra a grama.
2. **Rio com aparência opaca e sem borda suave/reflexos ricos (confirmado na captura ao vivo):**
   - No Banished original (visível no fundo do launcher `Application-x64.exe`), a água possui ondulações normais suaves, reflexo especular do céu/nuvens, transparência nas margens rasas revelando o leito arenoso/barrento e sombras projetadas sobre a superfície.
   - No nosso shader `PSWater`, a água está opaca/fosca com corte seco contra a margem verde.
3. **Transição brusca nas fundações de edifícios e iluminação/sombras:**
   - Os decals de `BuildingFootprint1/7` e `StorageYard` têm bordas quadradas duras; suavizar alpha nas bordas e ajustar o balanço de luz solar quente + PCF 16-tap (ou 2048×2048) + sombras de personagens/animais.
4. **Janela Win32 GUI + Resize Dinâmico:**
   - Compilar `bani_game.exe` como subsistema `WIN32` (sem abrir console atrás da janela) e tratar `WM_SIZE` com `IDXGISwapChain::ResizeBuffers` + recálculo de projeção e layout responsivo da UI para qualquer resolução (1280×720, 1920×1080, 2560×1440, fullscreen borderless).

---

## 2. Novo Plano de Execução — Paridade Visual, UI e Personagens (Fases 9 a 12)

### Fase 9 — Correção Crítica de Personagens, Estradas e Fontes (Impacto Visual Imediato)
> **Objetivo:** Eliminar 100% dos artefatos visuais visíveis na captura ao vivo (`recon_game_d3d.png`).

1. **Corrigir Skinning 3D de Cidadãos e Animais (`graphics_mesh.cpp`, `animation_group.cpp`, `d3d11_renderer.cpp`):**
   - Inspecionar o layout exato de `ModelSkinLayout`, os nós (`q0/t0` vs `q1/t1`), remapeamento de ossos e espaço dos keyframes em `CitizenMaleMesh_resource.crs` / `CitizenFemaleMesh_resource.crs` / `CitizenAnims_resource.crs`.
   - Validar em teste unitário (`bani_tests14`) que os vértices transformados de um cidadão ficam dentro da bounding box humana esperada (`height ≈ 1.6..1.85m`, `width < 0.9m`, sem vértices `NaN` ou fora de `[-2, +2]`).
   - Mapear todos os 17 clipes reais de `CitizenAnims` (`Idle`, `Walk`, `WalkTool`, `WalkLongTool`, `WalkInventory`, `WalkBarrow`, `AxeWork`, `HammerWork`, `PickAxeWork`, `SawWork`, `HoeWork`, `ScytheWork`, `FishingWork`, `AnvilWork`, `GenericWork`, `BendDown`, `StandUp`) para o estado/profissão de cada aldeão.
   - Corrigir osso da mão para `rightHand` (match exato) + orientação da ferramenta e suporte a `WalkBarrow` / `WalkInventory`.
   - Implementar colorização de roupa por cidadão (`OpaqueCharacterMaterial` tint no shader 3D) e incluir cidadãos, animais e barco no shadow pass (`VSShadow`).
2. **Corrigir Textura/Blending de Estradas (`DirtRoad` e `StoneRoad`):**
   - Usar `RoadTileTexture` corretamente como máscara de mistura sobre `TerrainDirtTexture` (estrada de terra) e textura de pedra (estrada de pedra), removendo o padrão preto-e-branco pontilhado.
3. **Corrigir Baseline de Fontes + Carregar as 4 Fontes Oficiais:**
   - Corrigir o cálculo vertical em `D3D11Renderer::draw_text()` com base nas métricas reais de `Font_resource.crs` para que todas as letras fiquem perfeitamente alinhadas na linha de base.
   - Carregar `FontSmall`, `FontMedium`, `Font` e `FontLarge` em escala nativa `1.0f` (sem downscaling borrado).
4. **Verificação Visual:** Capturar nova screenshot de `bani_game.exe` via `PrintWindow` e confirmar cidadãos humanos perfeitos andando/trabalhando, estradas de terra naturais e texto perfeitamente alinhado.

---

### Fase 10 — Sistema de UI 9-Slice Oficial + Localização (`StringTable_*.crs`)
> **Objetivo:** Substituir caixas planas e textos hardcoded pelo visual autêntico de janelas/botões/textos do Banished.

1. **Motor de UI 9-Slice (`src/video/ui_chrome.h/.cpp`):**
   - Carregar os sprites oficiais de bordas (`Dialog`, `Raised`, `Sunken`, `Dark`, `Tab`, `ToolTip`, `Save`, `SaveHighlight`) e botões 4-estados (`En`, `Hi`, `Pr`, `Di`) do `Dialog\SpriteSheet_resource.crs`.
   - Implementar helpers reutilizáveis: `draw_panel_9slice()`, `draw_button_9slice()` (com estados normal/hover/pressed/disabled + som `ButtonDown`/`ButtonUp`), `draw_window_frame()` (barra de título + ícones `Pin`, `Center`, `Close`), `draw_tooltip_9slice()`.
   - Suporte a **arrastar (`drag`) e fixar (`pin`) janelas flutuantes** simultâneas sem bloquear a câmera ou seleção do mapa.
2. **Gerenciador de Localização (`src/asset/localization.h/.cpp`):**
   - Carregar automaticamente todas as 42 `Dialog\StringTable_*.crs` de `data0.pkg` (com override automático por mods `.pkm` de tradução!).
   - Migrar todos os rótulos de menus, profissões, edifícios, recursos, estações, climas, ações de cidadãos, eventos e doenças para consultas na `StringTable` oficial.
3. **Verificação:** Teste unitário (`bani_tests15`) validando carregamento das 42 `StringTable_*.crs`, sprites 9-slice e captura visual das janelas com molduras oficiais.

---

### Fase 11 — Layout Autêntico da HUD, Tela de Menu Principal e Janelas do Jogo
> **Objetivo:** Deixar o layout de tela, posições e fluxo de menus fiel ao Banished original.

1. **Tela de Menu Principal (`Dialog\MainMenu`):**
   - Ao abrir `bani_game.exe`, iniciar em modo `MainMenu` com câmera 3D orbitando suavemente sobre a vila viva e o painel vertical centralizado oficial (`Resume` quando em jogo, `New`, `Load`, `Save`, `Tutorial`, `Achievements`, `Mods`, `Options`, `Quit`) + logo `Banished` (`Dialog\Sprite\*`).
   - Tela dedicada de `New Game` (Seed, Nome da Vila, Tipo de Terreno, Tamanho, Clima, Desastres, Condição Inicial) estilizada em 9-slice.
2. **HUD Autêntica (sem barras pretas full-width):**
   - **Top-Left `StatusBar` compacto (flutuante/arrastável):** ícone da vila, nome, estação/ano/temperatura, população (`A/S/C`), saúde (5 corações do `SpriteSheet`), felicidade (5 estrelas do `SpriteSheet`) e grade compacta de recursos com seus ícones oficiais (`LogSmall`, `StoneSmall`, `IronSmall`, `CoalSmall`, `FirewoodSmall`, `FoodSmall`, `ToolSmall`, `CoatSmall`, `HerbSmall`, `AleSmall`).
   - **Bottom-Center `Toolbar` compacto:** barra flutuante 9-slice com categorias oficiais, submenus pop-up alinhados acima do botão pai e `ToolTipToolBar` completo (ícone, título, descrição, atalho e custo de madeira/pedra/ferro com ícones).
   - **Janelas flutuantes padronizadas:** `MiniMap` (com moldura e controles), `EventLog`, `Professions`, `TownHall` (5 abas com `Tab` 9-slice), `Citizen Inspector` (com retrato/ícones de gênero, educação, saúde, felicidade, ação atual, botão `Follow` e `Home`), `Building Inspector` e `Trading Post`.
3. **Janela Win32 GUI + Resize Dinâmico:**
   - Alternar `bani_game` para `WIN32` (sem console aberto ao fundo) e implementar `resize(w, h)` completo no `D3D11Renderer` (`ResizeBuffers` + RTV/DSV + projeção + ancoragem responsiva de toda a HUD).

---

### Fase 12 — Polimento Gráfico 3D (Água, Iluminação, Sombras, Terreno e Verificação Lado a Lado)
> **Objetivo:** Aproximar a qualidade fotográfica da cena 3D à do Banished original.

1. **Shader de Água Aprimorado (`PSWater`):**
   - Adicionar profundidade por distância até a margem (`alpha` suave nas bordas rasas revelando o leito do rio), ondulações em duas frequências com especular solar dinâmico, Fresnel com `RiverReflectTexture` e recebimento de sombras de pontes/árvores/edifícios.
2. **Iluminação, Sombras e Terreno:**
   - Elevar shadow map para `2048×2048` com PCF suave, melhorar contraste solar quente (primavera/verão/outono) × frio (inverno), suavizar alpha das bordas dos decals de fundação (`BuildingFootprint1/7`, `StorageYard`) e ajustar cor/saturação do terreno e folhagem sazonal conforme `Environment_resource.crs`.
3. **Comparação Final Lado a Lado:**
   - Capturar screenshots ao vivo de `bani_game.exe` (Menu Principal, Gameplay em zoom próximo nos cidadãos trabalhando, HUD completa, janelas abertas e visão geral do rio/vila) e documentar o comparativo final com todos os testes (unitários + GPU) verdes.
