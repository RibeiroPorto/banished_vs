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
| **`F`** | Alternar variante do modelo (`WoodHouse 1/2/3`, `Trigo/Milho` em `CropField`, `Vacas/Ovelhas/Galinhas` em `Pasture`) |
| **`H` ou `F8`** | Ferramenta de Colheita/Limpeza (arraste com `LMB` para marcar área) |
| **`Espaço` ou `P`** | Pausar / Retomar simulação |
| **`+` / `-`** | Alterar velocidade (`1x`, `2x`, `5x`, `10x`) |
| **`F2`** | Abrir / Fechar **Janela de Profissões** (15 profissões clicáveis) |
| **`K`** | Abrir / Fechar **Janela de Comércio** (`TradingPost` + barco mercador) |
| **`F10` / `F11`** (ou `F5` / `F9`) | Salvar / Carregar rapidamente em `.sav` v2 |
| **`M`** | Alternar música de fundo |
| **`Esc`** | Cancelar ferramenta ou abrir **Menu Principal (Mods `.pkm`, Saves `.sav` e Desastres)** |

---

## Sistemas de Jogabilidade

- **Obras em 3 Estágios**: todas as construções evoluem visualmente de `Build01` (0–49%) → `Build02` (50–99%) → `Complete` (100%).
- **Profissões (`F2`)**: `Laborer`, `Builder`, `Woodcutter`, `Gatherer`, `Forester`, `Blacksmith`, `Fisherman`, `Tailor`, `Farmer`, `Cleric`, `Teacher`, `Herbalist`, `Physician`, `Herdsman` e `Trader`.
- **Educação (`SchoolHouse`)**: crianças de 10 a 17 anos tornam-se estudantes com um `Teacher` ativo; ao completar 18 anos graduam-se como educados, aumentando a produção em até **+50%**.
- **Saúde (`Herbalist` + `Hospital`)**: ervas medicinais (`Herbs`) mantêm a saúde elevada; o `Hospital` (`DoctorHouse`) com `Physician` cura rapidamente surtos de doença.
- **Agricultura (`CropField`) e Pecuária (`Pasture`)**: safras 3D de trigo/milho crescem da primavera ao outono; pastos mantêm e reproduzem rebanhos animados de vacas, ovelhas (produzem `Wool` para o `Tailor`) e galinhas.
- **Comércio Fluvial (`TradingPost` + Barco 3D)**: valores de escambo idênticos ao original (`Logs=2`, `Firewood=4`, `Food=1`, `Stone=7`, `Iron=5`, `Tools=8`, `Coats=15`, `Herbs=4`).
- **Desastres**: incêndios em edifícios são apagados automaticamente por poços (`Well`) próximos; tornados 3D atravessam o vale derrubando árvores em sua trajetória.
- **Saves Originais e Mods `.pkm`**: no menu `Esc`, você pode ativar/desativar mods `.pkm` da pasta `WinData` ao vivo e carregar tanto saves reconstruídos quanto saves reais (`.sav`) gerados pelo *Banished* original.
