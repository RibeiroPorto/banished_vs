# Controles e Mecânicas de Jogo

Os controles abaixo replicam os mapeamentos oficiais de `Dialog\StringTable_gameKeys.crs` do *Banished* original.

---

## Controles de Mouse e Câmera

| Comando | Ação |
| :--- | :--- |
| **Botão do Meio (`MMB`) + Arrastar** | Girar câmera (yaw e pitch) |
| **Scroll do Mouse** | Zoom In / Out |
| **`W` `A` `S` `D` ou Setas** | Mover câmera pelo mapa |
| **`Q` / `E`** | Girar câmera para esquerda / direita |
| **`PageUp` / `PageDown` (ou `Z` / `X`)** | Inclinar câmera para cima / baixo |
| **`Ctrl + 1..5`** | Salvar marcador de câmera (`Camera0..4`) |
| **`Shift + 1..5`** | Saltar para marcador de câmera salvo |
| **Botão Esquerdo (`LMB`)** | Clicar barra/janelas, colocar estrutura, inspecionar ou arrastar estradas/colheita |
| **Botão Direito (`RMB`)** | Cancelar ferramenta ativa (ou salvar câmera ao clicar com RMB no ícone de câmera) |

---

## Construção, Ferramentas e Atalhos

| Tecla | Ação |
| :--- | :--- |
| **`1` – `9`, `0`** | Atalhos diretos de construção (`WoodHouse` até `DirtRoad`) |
| **`R` / `T`** | Girar estrutura 90° à esquerda / direita |
| **`F`** | Alternar variante do modelo (`WoodHouse 1/2/3`, `StoneHouse 1/2/3`, `Trigo/Milho` em `CropField`, `Vacas/Ovelhas/Galinhas` em `Pasture`) |
| **`H` ou `F8`** | Ferramenta de Colheita/Limpeza (arraste com `LMB` para marcar área) |
| **`Espaço` ou `P`** | Pausar / Retomar simulação |
| **`+` / `-`** | Alterar velocidade (`1x`, `2x`, `5x`, `10x`) |
| **`F2`** | Abrir / Fechar **Janela de Profissões** (20 profissões clicáveis em 2 colunas) |
| **`K`** | Abrir / Fechar **Janela de Comércio** (`TradingPost` + barco mercador) |
| **`G`** | Abrir / Fechar **Minimapa 2D Clicável** no canto superior direito |
| **`L`** | Abrir / Fechar **Histórico de Eventos** (`Event Log`) |
| **`U`** | Ativar / Desativar **Visualizador de Rotas dos Cidadãos** (`UtilityPath`) |
| **`B`** | Abrir / Fechar **Prefeitura (`TownHall`) em 5 Abas** (*Overview*, *Inventory*, *Production*, *Graphs 1–100a*, *Buildings/Nomads*) |
| **`I`** | Abrir / Fechar **Limites de Produção (`UtilityLimits`)** editáveis |
| **`O`** | Abrir / Fechar **Menu de Opções** (volumes, `°C/°F`, Sombras PCF, Auto-Save, 4 Tutoriais) |
| **`V`** | Abrir / Fechar **Galeria das 36 Conquistas Oficiais** (`Achievement`) |
| **`F1`** | Abrir / Fechar **Enciclopédia & Ajuda** (`Game\Help\*`) |
| **`N`** | Abrir / Fechar **Diálogo de Novo Jogo** (Seed, *Valleys*/*Mountains*, Tamanho `96/256/384/512`, Clima, Dificuldade) |
| **`F10` / `F11`** (ou `F5` / `F9`) | Salvar / Carregar rapidamente em `.sav` v2 |
| **`F12`** | Exportar vila em formato **Bloco 1 Original (`0xAAAAAAAA`)** (`exported_original_block1.sav`) |
| **`Y`** | Ciclar e construir **Edifícios Customizados de Mods `.pkm`** descobertos automaticamente |
| **`M`** | Alternar música de fundo |
| **`Esc`** | Cancelar ferramenta, fechar janelas ou abrir **Menu Principal (Novo Jogo, Mods `.pkm`, Saves `.sav` e Desastres)** |

---

## Interface Clássica Expandida

- **Dock de 7 Categorias & Tooltips Ricos**: barra inferior expansível no estilo oficial do *Banished* agrupando todas as **30 construções** em `Housing`, `Transport`, `Storage`, `Services`, `Food`, `Resources` e `Remove`, além de botões utilitários (`Profissões`, `Minimapa`, `Eventos`, `Rotas [U]`, `Pausa`, `Velocidade`, `Câmera`, `Menu`). Passar o mouse exibe um cartão *Tooltip* com nome, custo de materiais, pegada e raio de influência.
- **Ícones Flutuantes de Status 3D & Feedback Visual**: ícones oficiais (`StatusIcons`) flutuam sobre edifícios (sem trabalhadores, pausado, limite atingido, sem lenha/comida) e cidadãos (doente, com frio, com fome, sem casa, sem ferramenta); círculos 3D mostram o raio de influência de `Forester`, `Gatherer`, `Hunter`, `Herbalist`, `Market`, `Chapel`, `Well` e `TownHall`; `TiledDecals` reais revestem o chão sob plantações, pomares, pastos, estoques, fundações e áreas de arraste.
- **Inspetor Flutuante de Edifícios**: clique com `LMB` em qualquer construção no mapa para ver progresso/status e executar ações diretas: **Pausar/Retomar Produção**, **Alternar Variante**, **Aceitar/Recusar Nômades** (na `TownHall`), **Abrir Comércio** (no `TradingPost`) ou **Demolir** (recuperando 50% dos materiais).
- **Minimapa 2D Interativo (`G`)**: renderizado dinamicamente na GPU com terreno, rio, estradas, pontes, edifícios e cidadãos; clique em qualquer ponto para mover a câmera instantaneamente.

---

## Sistemas de Jogabilidade

- **32 Construções, Túneis, Drag-to-Resize, Cercas & Upgrade**: todas as construções evoluem visualmente de `Build01` → `Build02` → `Complete`. Arraste livremente com `LMB` as dimensões (`W×H` ao vivo) de `CropField` (4×4..15×15), `Orchard` (4×4..15×15), `Pasture` (4×4..20×20, cercado com `WoodFence` + portão), `Cemetery` (4×4..20×20, cercado com `StoneFence` + portão + lápides 3D individuais) e `StorageYard` (2×2..10×10 com pilhas 3D). Arraste **`Mountain Tunnel`** (4 Pedra/bloco) para abrir túneis navegáveis pelo A* através de encostas íngremes. No inspetor de qualquer `WoodHouse` pronta, clique em **Upgr. Pedra** para convertê-la em `StoneHouse` no mesmo lote. O modo **Hard** inicia autenticamente apenas com a carroça `StorageCart`.
- **Inspetor de Cidadão, Ferramentas 3D, Doenças, Comércio & Remoção Granular**: clique em qualquer cidadão para abrir o **Inspetor de Cidadão** (cargo, idade, doença entre as 12 oficiais, saúde/calor, casa e botão **Seguir Câmera**); trabalhadores carregam **8 ferramentas 3D** nos ossos da mão ou **carrinhos `Barrow`**, crianças aparecem em escala reduzida e Nômades usam trajes próprios. A janela de comércio (`K`) suporta **5 perfis de mercadores**, compra/desbloqueio de **sementes e gado**, **Pedidos (`Orders`)** e **Auto-Compra**. A aba `Remove` oferece todas as 8 ferramentas granulares (`ClearAll`, `ClearTree`, `ClearStone`, `ClearIron`, `ClearRoad`, `ClearPriority`, `ClearCancel` e demolição por construtores).
- **Biodiversidade, Dieta em 4 Grupos & Tiers**: todas as **8 lavouras** (`Wheat`, `Corn`, `Beans`, `Cabbage`, `Pepper`, `Potato`, `Pumpkin`, `Squash`), **8 pomares** (`Apple`, `Cherry`, `Chestnut`, `Peach`, `Pear`, `Pecan`, `Plum`, `Walnut`), **5 coletáveis** (`Blueberry`, `Herb`, `Mushroom`, `Onion`, `Root`) e florestas de `Oak`/`Birch`/`Pine`. Manter os **4 grupos alimentares** (*Protein*, *Grain*, *Vegetable*, *Fruit*) concede bônus de saúde. `Blacksmith` alterna entre `IronTool` e `SteelTool` (2× durabilidade); `Tailor` produz `Leather`, `Wool` ou `WarmCoat` (2× aquecimento); `IronMine` (Ferro/Carvão, 400) e `Quarry` (300) possuem jazidas finitas (ilimitadas com `unlimited.pkm`).
- **Pontes e Estradas de Pedra**: arraste `WoodBridge` sobre o rio para construir pontes navegáveis pelo A*; estradas de terra (`DirtRoad`) e de pedra (`StoneRoad`) aceleram progressivamente o deslocamento dos cidadãos.
- **20 Profissões (`F2`)**: `Laborer`, `Builder`, `Woodcutter`, `Gatherer`, `Forester`, `Blacksmith`, `Fisherman`, `Tailor`, `Farmer`, `Cleric`, `Teacher`, `Herbalist`, `Physician`, `Herdsman`, `Trader`, `Hunter`, `Brewer`, `Miner`, `Stonecutter` e `Vendor`.
- **Ciclo de Vida, Cemitério & Nômades**: cidadãos envelhecem, formam famílias, geram filhos e morrem de velhice (≥ 78 anos) com sepultamento em `Cemetery` (preservando a felicidade). A `TownHall` atrai periodicamente grupos de **Nômades** que podem ser aceitos ou recusados pelo inspetor.
- **Economia Completa & Limites (`ResourceLimits`)**: cadeias de `Coal` (`IronMine` → ferramentas de aço/aquecimento), `Leather` (`HunterLodge` → casacos no `Tailor`), `Ale` (`Tavern` usando frutas do `Orchard`), `Market` (distribuição local), `Quarry` (pedra) e `Hostel` (abrigo coletivo).
- **Educação (`SchoolHouse`)**: crianças de 10 a 17 anos tornam-se estudantes com um `Teacher` ativo; ao completar 18 anos graduam-se como educados, aumentando a produção em até **+50%**.
- **Saúde (`Herbalist` + `Hospital`)**: ervas medicinais (`Herbs`) mantêm a saúde elevada; o `Hospital` (`DoctorHouse`) com `Physician` cura rapidamente surtos de doença.
- **Agricultura (`CropField` / `Orchard`) e Pecuária (`Pasture`)**: safras 3D de trigo/milho e pomares de macieiras (`AppleTree`) crescem da primavera ao outono; pastos mantêm e reproduzem rebanhos animados de vacas, ovelhas (`Wool`) e galinhas.
- **Comércio Fluvial (`TradingPost` + Barco 3D)**: valores de escambo idênticos ao original (`Logs=2`, `Firewood=4`, `Food=1`, `Stone=7`, `Iron=5`, `Tools=8`, `Coats=15`, `Herbs=4`).
- **Clima, Estações & Desastres**: folhagem dourada no outono, tempestades de chuva na primavera/outono com som real (`RainEffect`), neve no inverno, incêndios apagáveis por poços (`Well`) com som `FireEffect`, derrubada de árvores (`TreeFallEffect`) e tornados 3D (`TornadoEffect`).
- **Saves Originais e Mods `.pkm`**: no menu `Esc`, você pode ativar/desativar mods `.pkm` da pasta `WinData` ao vivo e carregar tanto saves reconstruídos (v6 com `StoneRoad` e `WoodBridge`) quanto saves reais (`.sav`) gerados pelo *Banished* original.
