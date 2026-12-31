# Auditoria & Novo Plano — Telas de Construções/Personagens, Economia/Eventos, Seleção 3D e Savegames (Fases 17 a 20)

> **Data:** 2026-12-31  
> **Base:** Inspeção direta dos assets descompilados em `data0.pkg` (`Dialog\*`, `Template\RawMaterial*_value.crs`, `Terrain\Selection*`), análise dos savegames reais do usuário (`Save0.sav` 512×512, `Auto.sav` 896×896 com 5 mods) e auditoria do código em `reconstructed/src/`.

---

## 1. Diagnóstico Detalhado (Por que cada item ainda difere do original)

### A. Por que os Savegames (`.sav`) não carregam perfeitamente?
A auditoria de [`banished_save.cpp`](file:///D:/projects/bani/reconstructed/src/io/banished_save.cpp), [`simulation.cpp`](file:///D:/projects/bani/reconstructed/src/game/simulation.cpp#L2573-L3019) e [`banished_game.cpp`](file:///D:/projects/bani/reconstructed/src/app/banished_game.cpp#L712-L728) revelou **6 bugs concretos**:
1. **Recorte forçado de `96×96` em mapas originais (`simulation.cpp:2902`):** `Save0.sav` tem grade **`512×512`** (`30.712` entidades) e `Auto.sav` tem **`896×896`** (`108.968` entidades, 5 mods), mas `load_banished_sav()` fixa `map_sz = 96`, cortando ~97% do mapa e perdendo quase toda a cidade.
2. **Dimensões reais `ob.fw`/`ob.fh` descartadas (`simulation.cpp:2978-2991`):** o parser lê `fw`/`fh` de `MapComponent`, mas não grava `b.width`/`b.height`, colapsando todos os campos, pomares, pastos e estoques (`CropField`, `Orchard`, `Pasture`, `StorageYard`, `Cemetery`) para o tamanho padrão mínimo.
3. **Estradas, pontes, túneis, árvores/pedras reais e edifícios de mods ignorados:** `map_template()` só mapeia 27 edifícios vanilla — ignora `DirtRoad`, `StoneRoad`, `WoodBridge`, `Tunnel`, árvores/pedras/ferro originais e edifícios de mods (como `DSSmallVillage` em `Auto.sav`), e depois gera uma floresta falsa aleatória por cima (`populate_forest_and_ore`).
4. **Ano, estoques e cidadãos sintéticos em saves originais:** `year_` fica fixo em `1`, estoques são sobrescritos por valores fixos (`120/60/900`), e a população é limitada a `48` cidadãos (mesmo quando `Auto.sav` possui `350`) distribuídos em grade artificial.
5. **Bug no fluxo de carga pelo Menu Principal (`banished_game.cpp:724`):** ao carregar um `.sav` a partir da tela inicial, `st.show_menu` é fechado mas `st.on_title_screen` **não é limpo**, voltando para o Menu Principal!
6. **Serialização `BSAV` nativa frágil (`simulation.cpp:2573`):** `push_pod(Building)` grava a struct bruta em memória — qualquer campo novo adicionado em `Building` (como `cost_logs`/`delivered_logs` na Fase 13) invalida saves antigos; além disso faltam `limits_`, `unlocked_*`, `trade_order`, `auto_purchase`, `livestock_`, `wildlife_`, `trader_boat_`, `home_id`, `educated`, `is_sick`, `TerrainStyle` e `town_name_`.

---

### B. Por que a Seleção de Terreno para Construções não fica fixa ao mover a câmera?
- Em [`banished_game.cpp:2977-2998`](file:///D:/projects/bani/reconstructed/src/app/banished_game.cpp#L2977-L2998), o arraste de área (`lmb_area_drag`) desenha um **retângulo 2D de tela** usando `st.drag_start_mx, st.drag_start_my` em pixels! Ao mover/rotacionar/dar zoom na câmera, o ponto inicial continua colado no pixel da tela em vez de ficar ancorado no tile 3D do terreno.
- Além disso, o original projeta **toda seleção em 3D sobre o relevo** usando `Terrain\SelectionTexture_resource.crs`, postes/moldura 3D no perímetro, **setas 3D de frente/estrada** no edifício e etiqueta de dimensões (`12 x 15`) projetada no mundo 3D.

---

### C. Telas de Construções e Personagens (`Dialog\*` em `data0.pkg`)
O Banished original não usa um inspector genérico único — ele compõe janelas especializadas a partir de blocos oficiais em `data0.pkg`:
- **Personagem (`Dialog\Citizen_*`):** ícone de gênero, idade, educação, roupa, ferramenta, 5 corações vermelhos, 5 estrelas douradas, ícones de alerta ativos (`Cold/Disease/Food/Home/Job/Tool`), ação atual localizada (`StringTable_citizenActions`), botão `Follow`, botão `Goto Home` e botão `Goto Profession`.
- **Obra (`Dialog\Build_*`):** barra de progresso (`Build_progress`), status de limpeza (`Build_clearItem`), tabela de materiais entregues (`Build_storageTable`), `Pause/Play` e `Cancel`.
- **Residência (`Dialog\Residence_*`):** abas `Occupants` (lista clicável de moradores com gênero, idade, profissão e botão `Goto`) e `Inventory` (comida/combustível local), + `Upgrade` (`WoodHouse → StoneHouse`).
- **Local de Trabalho (`Dialog\Work_*` + `Dialog\ConsumeProduce_*`):** contador individual de trabalhadores do prédio (`workers / max_workers` com `-`/`+`), produção da estação atual e ano anterior, limite de produção, seletor de receita (`Blacksmith`, `Tailor`, `Tavern`, `IronMine`), `Pause/Resume`.
- **Lavoura / Pomar / Pasto (`Dialog\Crop_*`, `Dialog\Orchard_*`, `Dialog\Pasture_*`):** seletor de cultura/muda/espécie, progresso de crescimento, botão `Harvest`, slider de limite de rebanho (`Pasture_slider`) e botão `Split`.
- **Armazéns (`Dialog\Storage_*`):** capacidade (`% Full`) + tabela detalhada de itens estocados no prédio.
- **Posto de Comércio (`Dialog\Trade_*`):** 4 abas oficiais (`Inventory`, `Trade` por valor em unidades com compra/venda simultânea + `Dismiss`, `Orders` com taxa `+25%`, `Purchase` automático).

---

### D. Eventos, Barcos de Comerciantes e Economia Real
- **Valores de troca oficiais (`Template\RawMaterial*_value.crs`):** hoje a janela de comércio usa 6 trocas fixas (`10 Lenha -> X`) em vez do sistema real de troca por **Valor em Unidades** (`Food=1`, `Log=2`, `Firewood=4`, `Herb=4`, `Iron=5`, `Coal=6`, `Stone=7`, `IronTool=8`, `Ale=8`, `SteelTool=10`, `Hide/WoolCoat=15`, `WarmCoat=20`, `Seeds=2500`, `Chicken=400`, `Sheep=600`, `Cattle=800`).
- **Estoque dedicado do `TradingPost`:** no original, os `Traders` levam itens da vila para o inventário do `TradingPost` conforme a aba `Inventory`, e a negociação usa esse estoque real; encomendas (`Orders`) cobram `+25%` do valor base.
- **Eventos (`Dialog\EventNotify_*` + `Dialog\EventLog_*`):** faltam pop-ups clicáveis que pulam a câmera diretamente para o local do evento (nascimento, morte, barco atracado, nômades, incêndio, doença, praga, tornado, armazém cheio) e os 5 filtros oficiais do `EventLog` (`Death`, `DeathOld`, `Disaster`, `Storage`, `Town`).
- **Economia real:** cada local de trabalho deve respeitar o limite de produção (`UtilityLimits`), capacidade de armazéns, trabalhadores por edifício e perda de lavouras por geada abaixo de `0 °C`.

---

## 2. Novo Plano de Execução (Fases 17 a 20)

### Fase 17 — Correção Completa de Savegames (`.sav` Original & `BSAV v9`)
1. **Serializador `BSAV v9` campo-a-campo (`simulation.cpp`):**
   - Substituir `push_pod(Building)`/`push_pod(NaturalObject)` por serialização explícita versionada (mantendo compatibilidade para frente) incluindo todos os campos: `cost_*`/`delivered_*`, `local_*`, `remaining_yield`, `graves_used`, `infested`, `limits_`, `unlocked_*`, `trade_order`, `auto_purchase`, `livestock_`, `wildlife_`, `trader_boat_`, `home_id`, `educated`, `is_student`, `is_sick`, `disease_id`, `warmth`, `food_meter`, `TerrainStyle` e `town_name_`.
2. **Carregamento Fiel de `.sav` Originais do Banished (`banished_save.cpp` + `simulation.cpp`):**
   - Carregar a grade real (suporte direto a `256/384/512`, e janela ampla `384×384`/`512×512` centrada na vila para mapas modded `896×896` como `Auto.sav`).
   - Preservar `ob.fw`/`ob.fh` exatos em todos os edifícios; mapear `DirtRoad`, `StoneRoad`, `WoodBridge`, `Tunnel`, `Tree*`/`Rock*`/`Iron*` reais (eliminando a floresta falsa!) e vincular edifícios de mods via `custom_buildings_`.
   - Extrair ano/estação reais, calibrar altura/nível da água do heightmap, spawnar cidadãos proporcionais nas casas reais (sem teto artificial de 48), e limpar `st.on_title_screen = false` + centralizar câmera na cidade ao carregar.
3. **Verificação (`bani_tests18`):** validar round-trip completo de `BSAV v9` + carga real de `Save0.sav` (`512×512`) e `Auto.sav` (`896×896`, 5 mods).

---

### Fase 18 — Seleção de Terreno 100% 3D e Fixa no Mundo
1. **Eliminar retângulo 2D de tela (`drag_start_mx/my`):**
   - Ancorar toda seleção exclusivamente em `(drag_start_tx, drag_start_ty) .. (hover_tx, hover_ty)`, atualizando o raycast em tempo real mesmo enquanto a câmera se move/gira/dá zoom.
2. **Visual 3D Autêntico (`Terrain\SelectionTexture` + Moldura + Setas de Frente):**
   - Grade 3D sobre o relevo por tile (verde/âmbar/ciano/vermelho), moldura 3D elevada acompanhando as alturas do terreno, **seta 3D de frente/estrada** no preview de construção (rotacionando com `R`), e etiqueta de dimensões (`W x H`) projetada em 3D sobre a área selecionada.
   - Suporte a arraste contínuo de estradas (`DirtRoad`/`StoneRoad`), pontes (`WoodBridge`) e túneis (`Tunnel`) com preview 3D tile-a-tile fixo no terreno.

---

### Fase 19 — Telas de Construções e Personagens Idênticas ao Original
1. **Janela de Personagem (`Dialog\Citizen`):**
   - Layout 9-slice idêntico com `Pin`/`Close`/`Follow`, gênero, idade, educação, roupa, ferramenta, 5 corações, 5 estrelas, ícones de alerta ativos, ação atual localizada (`StringTable_citizenActions`) e botões clicáveis `Home` e `Workplace`.
2. **Janelas Especializadas de Construções (arrastáveis e fixáveis `Pin`):**
   - `Dialog\Build` (obra: progresso, limpeza, entrega de materiais, pause, cancelar).
   - `Dialog\Residence` (2 abas: lista clicável de moradores + inventário local + upgrade pedra).
   - `Dialog\Work` / `ConsumeProduce` (trabalhadores do prédio `-`/`+`, produção atual/ano anterior, limite integrado, receita/produto, pause).
   - `Dialog\Crop` / `Orchard` / `Pasture` (cultura/muda/espécie, crescimento, `Harvest`, slider de rebanho + `Split`).
   - `Dialog\Storage` (barra `% Full` + tabela de estoque do prédio).
   - `Dialog\Trade` em 4 abas (`Inventory`, `Trade` por valor em unidades + `Dismiss`, `Orders` `+25%`, `Purchase`).

---

### Fase 20 — Eventos Clicáveis, Barcos de Comerciantes e Economia Original
1. **Economia por Valor Oficial (`RawMaterial*_value.crs`):**
   - Tabela de valores carregada dos `.crs`, inventário real do `TradingPost` abastecido por `Traders`, negociação livre `Buy Value <= Sell Value`, encomendas `+25%` e auto-compra real.
   - Respeito estrito a `UtilityLimits`, limites de capacidade de armazéns, alocação de trabalhadores por edifício e geada em lavouras (`< 0 °C`).
2. **Eventos com Notificação Clicável (`Dialog\EventNotify` + `Dialog\EventLog`):**
   - Cada evento armazena posição 3D `(wx, wy)` e categoria (`Death`, `DeathOld`, `Disaster`, `Storage`, `Town`).
   - Pop-ups clicáveis no canto pulam a câmera diretamente ao evento; `EventLog` exibe os 5 checkboxes oficiais de filtro.
3. **Verificação Final (`bani_tests19` + Capturas Ao Vivo):**
   - Suíte automatizada testando economia/trocas por valor/encomendas `+25%`/eventos com câmera/limites de produção + screenshots ao vivo das novas telas de construções, personagem, seleção 3D fixa e savegame original carregado!
