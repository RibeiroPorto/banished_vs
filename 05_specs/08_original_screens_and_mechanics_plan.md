# Mapeamento Completo das Telas Originais, Funcionalidades Faltantes e Plano de Implementação (Fases 21 a 25)

> **Data:** 2026-12-31  
> **Fontes de Evidência:**
> - **23 prints detalhados do usuário** em `D:\projects\bani\prints\` (`Capturar.PNG` a `Capturar23.PNG`)
> - **17 capturas ao vivo** do executável original (`Application-x64.exe` v1.0.6 Build 160521) em `scratch/orig_screens/`
> - **Assets oficiais** em `data0.pkg` (`Dialog\*`, `UI\SpriteSheet*`, `UI\ResourceIcon*`, `Template\RawMaterial*`, `StringTable_*.crs`)
> - **Auditoria linha-a-linha** de [`simulation.cpp`](file:///D:/projects/bani/reconstructed/src/game/simulation.cpp) e [`banished_game.cpp`](file:///D:/projects/bani/reconstructed/src/app/banished_game.cpp)

---

## 1. Inventário Completo dos 23 Prints (`D:\projects\bani\prints\`) e Lacunas Descobertas

| Print | Tela / Componente | Elementos Visuais & Funcionalidades Observadas (que faltavam no plano anterior) |
|---|---|---|
| `Capturar.PNG` | **Main Menu (botões)** | Card translúcido escuro envolvendo os 7 botões (`New`, `Load`, `Tutorials`, `Achievements`, `Options`, `Mods`, `Exit`) com ícones alinhados à esquerda. |
| `Capturar2.PNG` | **Town Hall → Overview** | `Status` (`Year`, `Season`, `Homes`, `Families`, `Citizens`, `Adults`, `Students`, `Children`, `Clothed %`, `Educated %`, 5 corações, 5 estrelas) + tabela `Professions` (`[Ícone] Profession | Assigned ^v | Jobs | Locations | Goto >`). |
| `Capturar3.PNG` | **Town Hall → Production** | **NOVO:** Dropdown `Display [1/2/5/10/25/50/100 Years]`; tabela com **ícone por recurso**, spinner **`Limit ^v`** inline, `Current`, `Used`, `Produced`, `Used (Nyrs)`, `Produced (Nyrs)` cobrindo 11 categorias (`Logs`, `Stone`, `Iron`, `Fuel`, `Tools`, `Food`, `Herbs`, `Clothes`, `Alcohol`, `Coal`, **`Textiles`**). |
| `Capturar4.PNG` | **Town Hall → Inventory** | **NOVO:** Dropdowns `Sort [By quantity / By name]` e `Display [Items in Storage / Items in Homes / Items in Trade Posts / All Items]`; **grade de 3 colunas** listando **cada item individual** (`Beef`, `Leather`, `Venison`, `Eggs`, `Fish`, `Chicken`, `Mutton`, `Iron`, `Herbs`, `Walnut`, `Wool`, `Chestnut`, `Iron Tool`, `Hide Coat`, `Stone`, `Warm Coat`, `Coal`, `Log`, `Berries`, `Firewood`, `Pear`, `Ale`, `Bean`, `Mushroom`, `Onions`, `Potato`, `Roots`, `Squash`, etc.) com **pequeno ícone próprio** + quantidade exata. |
| `Capturar5.PNG` | **Town Hall → Graphs** | **NOVO:** **Gráfico de linhas multi-séries real** com eixo Y + grade horizontal, eixo X (`N Years .. Now`), chips clicáveis de legenda com cor (`Population` amarelo, `Adults` verde, `Students` azul, `Children` vermelho), dropdown `Time Range [1..100 Years]` e dropdown `Graph [Population / Food / Logs / Fuel / Stone / Iron / Coal / Tools / Clothes / Herbs / Alcohol / Health & Happiness]`. |
| `Capturar6.PNG` | **Town Hall → Nomads** | **NOVO:** Mensagem centralizada (`There are no nomads requesting citizenship at this time.` ou contagem chegando) + 2 botões grandes com ícones **`[X Deny]`** e **`[+Pessoa Allow]`** (desabilitados quando não há nômades). |
| `Capturar7.PNG` | **Town Hall → Trade Items** | **NOVO:** Título `Acquired Seeds and Livestock` + **grade de 7 colunas** com cards quadrados para todas as sementes e animais (8 lavouras + 8 pomares + 3 animais): silhueta branca + nome quando adquiridos, **`?`** escuro quando bloqueados. |
| `Capturar8.PNG` | **Storage Barn** | **NOVO:** Aba `[Inventory]` + barra dourada **`99% full`** + grade **3 colunas** com ícone e quantidade real estocada **naquele armazém específico**. |
| `Capturar9.PNG` | **Market** | **NOVO:** Cabeçalho com `[VendorIcon 4 of 12 ^v]` + `[4 ^v]`, aba `[Inventory]` + barra **`26% full`** + botão **`[Work]`** à direita + grade **3 colunas** com ícones dos itens no mercado. |
| `Capturar10.PNG` | **Fishing Dock** | Cabeçalho padrão (`[FishIcon 4 of 4 ^v]` + `[12 ^v]` + **`[Cycle ⟳]`** `[Target]` `[Pin]` `[X]`), botão `[Work]` + `[FoodIcon] Food Limit [500000 ^v]`. |
| `Capturar11.PNG` | **Trading Post → Inventory** | **CORREÇÃO:** Ordem real das abas: **`Inventory | Trade | Purchase | Orders`** + botão **`[Work]`** à direita; sub-barra com `Sort [By name / By quantity]` + barra dourada **`49% full`**; **tabela dupla (2 colunas)** `[Ícone] Item | Desired ^v | Count`. |
| `Capturar12.PNG` | **Trading Post → Trade** | **CORREÇÃO:** Layout **LADO A LADO** (Esquerda: Mercador `Count | Item | Cost | Trade ^v | Total`; Direita: Trading Post `Count | [Ícone] Item | Value | Trade ^v | Total`) + botões `[Trade]` e `[Dismiss]` embaixo à esquerda. Valores individuais reais (ex.: `Beef=3`, `Squash=1`, `Stone=7`, `Iron=5`, `Iron Tool=8`, `Hide Coat=15`). |
| `Capturar13.PNG` | **Trading Post → Purchase** | **NOVO:** Dropdown `Auto Purchase [Never / When a merchant arrives / When a merchant leaves]` + tabela com **setas de prioridade (`^`/`v`) na extrema esquerda**, ícone + categoria (`Logs`, `Stone`, `Iron`, `Fuel`, `Coal`, `Tools`, `Textiles`, `Clothes`, `Grains`, `Meats`, `Fruits`, `Vegetables`, `Alcohol`, `Herbs`) e **`Count ^v`** à direita. |
| `Capturar14.PNG` | **Trading Post → Orders** | **NOVO:** Dropdown `[Never / Once / Every Visit]` + **grade de 4 colunas** listando os itens/sementes/animais disponíveis para encomenda (+25%) quando há mercador atracado. |
| `Capturar15.PNG` | **Crop Field** | Cabeçalho padrão + `[Select Crop]` + `[Harvest]` + `[Work]` + barra dourada **`41% yield`** + `[FoodIcon] Food Limit ^v`. |
| `Capturar16.PNG` | **Barra de Notificações na Toolbar** | **NOVO:** Dock de **ícones quadrados coloridos acoplado à ESQUERDA da toolbar principal** (ex.: azul barco = mercador atracou; vermelho copo vazio = estoque baixo de comida/lenha/ferramentas/etc.), clicáveis para pular a câmera ou abrir o prédio. |
| `Capturar17.PNG` | **Sub-Toolbar de Velocidade** | **NOVO:** Acima do relógio: `[<<]` `[||]` `[>]` **`[10x]`** `[>>]` (controle de velocidade `1x / 2x / 5x / 10x` + pausa). |
| `Capturar18.PNG` | **Sub-Toolbar Tools & Reports** | **NOVO:** 9 botões: `General Status`, `Event Log`, `Town Map`, `Professions`, `Resource Limits`, **`Pathing`** (inspecionar setas 3D de trajeto casa↔trabalho), **`Camera`** (5 bookmarks de câmera salvos), **`Town Hall ->`** (pular direto para a Prefeitura), `Help`. |
| `Capturar19.PNG` | **Stock Pile** | **NOVO:** Mesmo layout de armazenamento (`[Inventory]` + barra **`16% full`** + grade **3 colunas** `[Ícone] Firewood/Iron/Log/Stone`) com pilhas 3D visuais correspondentes no chão. |
| `Capturar20.PNG` | **Pasture** | Cabeçalho (`[CowIcon 2 of 2 ^v]` + `[21 ^v]` + `[Cycle]` `[Target]` `[Pin]` `[X]`), 4 botões (`[Select Animal]`, `[Empty]`, `[Split]`, `[Work]`), slider de limite **`68 of 66`**, `[FoodIcon] Food Limit ^v`. |
| `Capturar21.PNG` | **Dialog\Build (Obra)** | **CORREÇÃO IMPORTANTE:** Cabeçalho (`[HammerIcon 2 of 2 ^v]` + `[50 ^v]` + `[Cycle]` `[Target]` `[Pin]` `[X]`); **5 cards horizontais com ícones**: `[Tree] Remove (21 of 39)`, `[Log] Log (0 of 76)`, `[CrossedTools] Build (0 of 76)` (+ `Stone`/`Iron` quando exigidos); rodapé com barra dourada **`11% complete`** + botão **`[||]` Pause** à direita! |
| `Capturar22.PNG` | **Quarry (e Mine)** | **NOVO:** Cabeçalho (`[PickIcon 5 of 15 ^v]` + `[10 ^v]`), botão `[Work]`, barra dourada **`89% remaining`** (depósito restante!) + `[StoneIcon] Stone Limit [20000 ^v]`. |
| `Capturar23.PNG` | **Citizen** | **CORREÇÃO:** Cabeçalho com **`[Home]` `[Workplace]` `[Target]` `[Pin]` `[X]`**; **2 abas (`Details` e `Inventory`)** + botão **`[Follow]`** à direita; grade 4 colunas (`Name / Gender ♀♂`, `Health ♥ / Happiness ★`, `Age / Job`, `Clothing / Educated`, `Tool`) + linha inferior de ação (`Dolorian is working.`). |

---

## 2. Funcionalidades Ainda Não Desenvolvidas (Identificadas nos Prints)

Além da reconstrução visual fiel e dos ícones de recursos em toda a interface, os prints revelam **8 sistemas/funcionalidades de simulação e UI** que ainda não existem (ou estão incompletos) e agora entram formalmente no plano:

1. **Sistema de Inventário Itemizado & Capacidade Real por Prédio:**
   - Substituir a contagem genérica (`food_protein/grain/veg/fruit`) por um catálogo real de **itens individuais** (`Beef`, `Venison`, `Chicken`, `Mutton`, `Eggs`, `Fish`, `Berries`, `Mushroom`, `Onions`, `Roots`, `Bean`, `Wheat`, `Corn`, `Cabbage`, `Pepper`, `Potato`, `Pumpkin`, `Squash`, `Apple`, `Cherry`, `Chestnut`, `Peach`, `Pear`, `Pecan`, `Plum`, `Walnut`, `Log`, `Firewood`, `Stone`, `Iron`, `Coal`, `Herbs`, `Ale`, `Leather`, `Wool`, `Iron Tool`, `Steel Tool`, `Hide Coat`, `Wool Coat`, `Warm Coat`), cada um com seu **ícone oficial** e **valor de troca oficial** (`Beef=3`, `Mutton=3`, `Venison=3`, `Fish=1`, `Squash=1`, `Log=2`, `Firewood=4`, `Iron=5`, `Coal=6`, `Stone=7`, `Iron Tool=8`, `Steel Tool=10`, `Hide/Wool Coat=15`, `Warm Coat=20`, etc.).
   - Estoque real **por prédio** (`StorageBarn`, `StockPile`, `Market`, `TradingPost`, `Houses`, e bolso/inventário do `Citizen`) com cálculo real de **`% full`** e filtro `Items in Storage / Homes / Trade Posts / All Items` na aba `Town Hall → Inventory`.
2. **Histórico Multi-Ano de Produção, Consumo e Demografia (`Production` & `Graphs`):**
   - Gravar amostras periódicas (sazonais/anuais) de `Population`, `Adults`, `Students`, `Children`, `Health`, `Happiness` e `Used / Produced` por categoria (`Logs`, `Stone`, `Iron`, `Fuel`, `Tools`, `Food`, `Herbs`, `Clothes`, `Alcohol`, `Coal`, `Textiles`) para suportar janelas `1 / 2 / 5 / 10 / 25 / 50 / 100 Years` tanto na tabela `Town Hall → Production` quanto no **gráfico de linhas interativo** `Town Hall → Graphs` (com legenda clicável para ligar/desligar séries!).
3. **Motor Real de Profissões, Alocação por Prédio e Regra `0 trabalhadores = 0 produção`:**
   - Pool automático de `Laborers`, `reconcile_workforce()` distribuindo `c.workplace_id` e `b.assigned_workers`, colunas `Assigned / Jobs / Locations / Goto >`, e paralisação total de qualquer campo/pomar/pasto/oficina com `assigned_workers == 0`.
4. **Currais Vazios & Compra de Animais Vivos no Trading Post:**
   - Remover spawn automático de animais ao construir `Pasture`; curral nasce vazio (`0 animais`) e só recebe animais via compra no `TradingPost` (`Livestock Merchant`) ou `Split` de outro pasto; suporte completo a `Empty`, `Split`, `Select` e slider `X of Max`.
5. **Resumo de Produção por Prédio (Botão `Cycle ⟳` no cabeçalho):**
   - Todo prédio produtor (`WoodCutter`, `Blacksmith`, `CropField`, `Orchard`, `Pasture`, `FishingDock`, `Quarry`, `Mine`, `Gatherer`, `Hunter`, `Forester`, `Herbalist`, `Tailor`, `Tavern`) exibe o botão `Cycle ⟳` no cabeçalho que abre a sub-janela de produção `Current Season` / `Previous Season` daquele prédio.
6. **Ferramenta `Pathing` (Inspeção de Trajetos 3D) e `Camera` Bookmarks (`Capturar18.PNG`):**
   - **`Pathing`:** clicar em uma casa ou local de trabalho desenha setas/linhas 3D coloridas no mapa ligando os moradores aos seus locais de trabalho (e trabalhadores às suas casas).
   - **`Camera`:** painel com 5 slots (`1..5`) para salvar e restaurar posições/ângulos de câmera com um clique.
   - **`Town Hall ->`:** botão na sub-toolbar que centraliza a câmera e abre a Prefeitura instantaneamente.
7. **Dock de Notificações de Eventos na Toolbar (`Capturar16.PNG`) + Sub-Toolbar de Velocidade (`Capturar17.PNG`):**
   - Ícones quadrados coloridos acoplados à esquerda da barra inferior (`Mercador atracado`, `Estoque baixo`, `Incêndio`, `Doença`, `Nômades`, `Armazém cheio`), clicáveis para focar o alvo.
   - Sub-toolbar de velocidade `<< | || | > | 1x/2x/5x/10x | >>` flutuando acima do relógio.
8. **Catálogo Unificado de Ícones Gráficos (`UiIcons`):**
   - Carregar e mapear **todos os sprites de recursos, profissões, abas, botões de ação e alertas** dos sprite sheets oficiais em `data0.pkg` (`UI\SpriteSheet*` / `UI\ResourceIcon*` / `Dialog\*`) para que **nenhum recurso, aba ou ação fique sem ícone** em toda a interface.

---

## 3. Plano de Implementação Completo (Fases 21 a 25)

### Fase 21 — Catálogo de Ícones, Profissões Reais, Currais Vazios e Obra (5 Cards)
1. **Catálogo Unificado de Ícones (`src/video/ui_chrome.h/.cpp`):**
   - Mapear sprites oficiais para todos os **~40 itens/recursos**, **20 profissões**, **abas**, **ações** (`Work`, `Harvest`, `Cut`, `Empty`, `Split`, `Follow`, `Cycle`, `Target`, `Pin`, `Home`, `Workplace`, `Pause`, `Deny`, `Allow`) e **alertas**.
   - Garantir que todas as tabelas, spinners de limite e listas renderizem `[Ícone] Nome` como nos prints.
2. **Motor de Profissões e Alocação (`simulation.h/.cpp`):**
   - Adicionar `b.assigned_workers`, `c.workplace_id` e `reconcile_workforce()`.
   - Iniciar novos jogos com colonos como `Laborers` (preenchendo apenas prédios iniciais reais).
   - Implementar `profession_job_slots(job)`, `profession_location_count(job)` e exigir **`b.assigned_workers > 0`** em toda produção, plantio, colheita, curral, comércio, escola e hospital.
   - Reconstruir janela `Professions` (`F2` e `TownHall → Overview`) com `Profession [ícone] | Assigned ^v | Jobs | Locations | Goto >`.
3. **Currais Vazios & Tela de Obra `Dialog\Build` (`Capturar21.PNG`):**
   - Remover `spawn_pasture_livestock` automático; implementar `empty_pasture()`, `split_pasture()` e entrega de animais comprados no `TradingPost` para pastos vazios/compatíveis.
   - Reconstruir `Dialog\Build` exatamente como `Capturar21.PNG`: cabeçalho com `[Hammer X of Y ^v | Total ^v]`, **5 cards horizontais** (`Remove`, `Log`, `Stone`, `Iron`, `Build` com `entregue of necessário`), barra dourada `% complete` e botão `[||] Pause`.

---

### Fase 22 — Inventário Itemizado por Prédio, Histórico Multi-Ano e Town Hall Completo (6 Abas + Graphs)
1. **Inventário Itemizado & Armazenamento por Prédio (`simulation.h/.cpp`):**
   - Criar `enum class ItemId` (~38 itens individuais com nome, categoria, ícone e valor oficial de troca) e `Building::inventory` + `Building::capacity` para `StorageBarn`, `StockPile`, `Market`, `TradingPost`, `Houses` e `Citizen::inventory`.
   - Calcular `% full` real em cada armazém e sincronizar com os totais da vila.
2. **Histórico Multi-Ano para `Production` e `Graphs` (`simulation.h/.cpp`):**
   - Expandir `HistorySample` com `adults`, `students`, `children`, `used[11]`, `produced[11]` (incluindo `Textiles`) com retenção de até **100 anos**.
3. **Town Hall em 6 Abas Fiéis a `Capturar2..7`:**
   - **Overview:** `Status` + `Professions` (`Goto >`).
   - **Production (`Capturar3`):** `Display [1..100 Years]`, 11 linhas com ícones, spinners **`Limit ^v`** inline, `Current / Used / Produced / Used(Nyrs) / Produced(Nyrs)`.
   - **Inventory (`Capturar4`):** `Sort [By quantity / By name]`, `Display [Storage / Homes / Trade Posts / All]`, grade **3 colunas** com ícone de cada item.
   - **Graphs (`Capturar5`):** widget de **gráfico de linhas 2D multi-séries** com grade/eixos, `Time Range`, seletor `Graph` e legenda colorida clicável.
   - **Nomads (`Capturar6`):** mensagem centralizada + `[X Deny]` e `[+ Allow]`.
   - **Trade Items (`Capturar7`):** grade **7 colunas** `Acquired Seeds and Livestock` (ícones vs `?`).

---

### Fase 23 — Menus Iniciais, Configurações (4 Abas), Mods, Save/Load 3×2 e Ferramentas da Toolbar
1. **Menus e Configurações Fiéis aos Prints:**
   - **Main Menu (`orig_01`, `Capturar.PNG`):** vinheta rasgada, logo `Banished`, card translúcido com 7 botões com ícones, rodapé Shining Rock.
   - **New Game (`orig_02`):** `Town Name` + dado, `Map Seed` + dado, `Terrain Type`, `Terrain Size`, `Climate`, `Disasters`, `Starting Conditions` + caixa de descrição.
   - **Options (`orig_03_tab1..4`):** 4 abas (`Game`, `Video`, `Audio`, `Input`) com todos os checkboxes, dropdowns, sliders e tabela de atalhos + persistência `settings.cfg`.
   - **Mods (`orig_04`) & Achievements (`orig_bldg_buildsite` Pass 3) & Load/Save (`orig_06`):** tabela 3 colunas com ícones `48×48`, cards de conquistas e grade `3×2` de saves com borda branca de seleção.
2. **Novas Ferramentas da Toolbar (`Capturar16..18`):**
   - **Dock de Notificações (`Capturar16`):** ícones quadrados coloridos à esquerda da toolbar (barco mercador, recurso baixo, desastre, nômades), clicáveis.
   - **Sub-Toolbar de Velocidade (`Capturar17`):** `[<<] [||] [>] [1x..10x] [>>]` acima do relógio.
   - **Sub-Toolbar Reports (`Capturar18`):** adicionar **`Pathing`** (setas 3D casa↔trabalho), **`Camera`** (5 bookmarks salváveis) e **`Town Hall ->`**.

---

### Fase 24 — Telas Especializadas de Construções e Cidadão (Fiéis a `Capturar8..10, 15, 19..23`)
1. **Cabeçalho Universal & Resumo `Cycle ⟳`:**
   - `[Título] | [Ícone X of Y ^v] [Global ^v] [Cycle ⟳] [Target ◎] [Pin 📌] [X]` + contorno 3D amarelo no prédio/cidadão selecionado.
   - Sub-janela `Cycle ⟳` exibindo produção `Current Season / Previous Season`.
2. **Telas Especializadas:**
   - **Storage Barn / Stock Pile / Market (`Capturar8, 9, 19`):** aba `[Inventory]`, barra dourada `% full`, grade **3 colunas** com ícones dos itens (+ `[Work]` e vendedores no `Market`).
   - **Work / ConsumeProduce (`WoodCutter`, `Blacksmith`, `FishingDock`, `Quarry`, `Mine`, etc. — `Capturar10, 22`, `orig_bldg_center_bottom`):** `[Work]`, `[Inventory]` expansível, limite com ícone (`Fuel/Tool/Food/Stone Limit ^v`), dropdown `Product`, e barra **`% remaining`** em `Quarry`/`Mine`.
   - **Crop Field / Orchard / Pasture (`Capturar15, 20`, `orig_bldg_orchard`):** botões grandes (`Select`, `Harvest`, `Work`, `Cut` no Orchard; `Select`, `Empty`, `Split`, `Work` + slider `X of Max` no Pasture) + barra `% yield` + `Food Limit`.
   - **Residence & Hospital & School:** 2 abas `Occupants`/`Inventory` + `Upgrade` em casas; `X patients` no Hospital; `X students` na School.
   - **Citizen (`Capturar23`):** cabeçalho `[Home] [Workplace] [Target] [Pin] [X]`, 2 abas **`Details`** (tabela 4 colunas `Name/Gender`, `Health/Happiness`, `Age/Job`, `Clothing/Educated`, `Tool` + ação) e **`Inventory`**, + botão **`[Follow]`**.

---

### Fase 25 — Trading Post em 4 Abas Fiéis (`Capturar11..14`) + Testes & Validação Visual
1. **Trading Post (`Inventory | Trade | Purchase | Orders` + `[Work]`):**
   - **Inventory (`Capturar11`):** `Sort [By name / By quantity]`, barra `% full`, tabela **2 colunas** `[Ícone] Item | Desired ^v | Count`, abastecida fisicamente pelos `Traders` atribuídos.
   - **Trade (`Capturar12`):** tabela **lado a lado** (`Merchant Goods` à esquerda × `Trading Post Stock` à direita), valores individuais reais (ex.: `Beef=3`, `Squash=1`, `Seeds=2500`, `Chicken=400`, `Sheep=600`, `Cattle=800`), `Total` em cada lado, botões `[Trade]` e `[Dismiss]`. Comprar animais vivos envia o rebanho diretamente para um `Pasture` vazio/compatível!
   - **Purchase (`Capturar13`):** `Auto Purchase [Never / When arrives / When leaves]` + lista com **setas de prioridade `^`/`v` à esquerda**, ícones por categoria e `Count ^v`.
   - **Orders (`Capturar14`):** `[Never / Once / Every Visit]` + **grade 4 colunas** de itens/sementes/animais sob encomenda (+25%) para o mercador atual.
2. **Verificação Automatizada (`bani_tests20` + `--smoke-test` + Capturas Lado a Lado):**
   - Testar inventário itemizado por prédio e `% full`, histórico multi-ano (`Production` & `Graphs`), `0 trabalhadores = 0 produção`, curral vazio + compra de gado, `Dialog\Build` 5 cards, `Pathing` + `Camera` bookmarks, `TradingPost` 4 abas e `Citizen` 2 abas.
   - Gerar capturas ao vivo do nosso jogo e comparar diretamente com `D:\projects\bani\prints\`.
