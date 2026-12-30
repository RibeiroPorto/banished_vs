# Auditoria de Paridade (Reconstruído vs Decompilado) e Plano de Correção

## Comparação Ponto a Ponto

| Subsistema | Estado Anterior (Entregas 1–5) | Comportamento Real Decompilado | Status de Correção |
| :--- | :--- | :--- | :--- |
| **UVs e Texturas 3D** | `uv_diffuse = uv1 / 2048`, `uv_ao = uv0 / 512` (invertido) | `shader_opaque_vs/ps`: `uv_diffuse = v1.xy / 512.0` (`t0`), `uv_ao = v1.zw / 8192.0` (`t3.r`) | **Concluído (Subtarefa 2)** — `GraphicsMesh` + shader 3D exatos |
| **Folhagem de Árvores** | Malha estática comum | `shader_billboard_vs`: `userData` (`int16[2]` offset 20) expande quads em Right/Up (`* 1/8192`) + vento `sin * 0.025` + normal de copa | **Concluído (Subtarefa 2)** — `OakTree` (160 vértices) e `AppleTree` |
| **Neve em Telhados & Neblina** | Sem neve em telhados, sem neblina | `OpaqueSnowMaterial` mistura `TerrainSnowTexture` em `N.z` no inverno + fog linear em `shader_opaque_ps` | **Concluído (Subtarefa 2)** — Detecção automática de `snow` + fog |
| **Animação Esquelética** | Apenas `bob_z` no cidadão | `shader_skin_vs`: 4-bone GPU skinning (`cb4`) com `MeshNode` bind pose + `AnimationGroup::sample_pose` | **Concluído (Subtarefa 2)** — `BoneCB` 64 ossos em cidadãos, galinhas e cervos |
| **Terreno & Estradas** | Textura única, estradas invisíveis | `shader_terrain_ps`: splatting Grama + Terra + Rocha tri-planar + Estrada + Neve (`N.z^4`) + cor de rio `(0.025,0.123,0.190)` | **Concluído (Subtarefa 3)** — Splat dinâmico `192x192` + shaders de terreno e água animada |
| **Mouse, Teclado & Cursores** | RMB girava câmera, sem `MMB`/`T`/`F`, cursor padrão Windows | `StringTable_gameKeys.crs`: `MMB` gira câmera, `LMB` ação/arraste, `RMB` cancelar, `R/T` girar, `F` variante (`WoodHouse1/2/3`), cursores `Cursor\*.crs`, `Camera0..4` | **Concluído (Subtarefa 4)** — 5 cursores Win32 + controles fiéis + barra `SpriteSheet` |
| **Jogabilidade & UI** | 10 cidadãos fixos, sem famílias/profissões/roupas/plantações | Profissões (`F2`), casas com famílias/nascimentos, desgaste de ferramentas/casacos, `Tailor`, `CropField` 3D (Trigo/Milho), `Build01→Build02→Complete`, menu `.pkm`/`.sav` (`Esc`) | **Concluído (Subtarefa 5)** — Simulação + janelas interativas clicáveis + miniaturas `.sav` |

---

## Itens do Backlog Concluídos (Subtarefas 6 a 10)
* **Bloco 1 (`GameState`) de `.sav` originais (`Application-x64.exe`):** decodificação completa da tabela `ExternalFactory` (`5.586` refs), `Chunk[5]` heightmap `1025×1025` (`int16 / 512`), `Chunk[12]` estação e `Chunk[4]` entidades `MapComponent` (`Save0.sav` `Winthrocktown`: `30.712` entidades; `Save1.sav` `Alpinewood`: `23.923` entidades), com carregamento direto em 3D pelo menu `Esc`.
* **Gráficos DX11 Avançados:** *Shadow Mapping* direcional PCF `1024×1024` (`D32_FLOAT` para malhas estáticas, *billboards* e *skinning*), reflexos no rio usando o cubemap real `Terrain\RiverReflectTexture_resource.crs` (`256×256 BC1`, 6×9 mips) e sistema de partículas 3D (fumaça `ChimneySmokeTexture`, fogo aditivo e funil 3D de tornado).
* **Sistemas Avançados de Jogabilidade:** `TradingPost` + `BoatMesh` navegando no rio + janela de escambo (`K`), `Pasture` com `CowMesh`/`SheepMesh`/`ChickenMesh` animados (`CowAnims`/`SheepAnims`/`ChickenAnims`), `SchoolHouse` (estudantes → graduados +50% produtividade), `Herbalist` + `Hospital` (`DoctorHouse`, ervas e cura de doenças), e desastres (`Fire` apagável por `Well` + `Tornado` 3D).
* **100% das malhas 3D de `data0.pkg`:** correção da ordem das subseções DX11 em `GraphicsMesh` atingindo **251/251 (100%)** das malhas do jogo (incluindo `BoatMesh_resource.crs`).

---

## Expansão Fase 2 Concluída (Subtarefas 11 a 15)
* **Subtarefa 11 — Catálogo Completo de 30 Construções & Infraestrutura:** adicionados `StoneHouse` (variantes 1/2/3), `Hostel` (`BoardingHouse`), `Market`, `TownHall`, `HunterLodge`, `Tavern`, `IronMine`, `Quarry`, `Cemetery`, `Orchard`, `StorageYard` (com pilhas 3D dinâmicas `StonePile2`, `IronPile2`, `CoalPile2`, `FirewoodPile2`), `StoneRoad` (bônus A* `0.56x`) e `WoodBridge` (cruzando rios no A* com bônus `0.80x`), além de mapeamento completo das 30 construções na importação de `.sav` originais (23 construções reais importadas de `Save0.sav` `Winthrocktown`).
* **Subtarefa 12 — Ciclo de Vida, Nômades & Economia Completa:** 20 profissões (`Hunter`, `Brewer`, `Miner`, `Stonecutter`, `Vendor` incluídas), mortalidade por velhice (`≥ 78`) + sepultamento em `Cemetery`, Nômades na `TownHall` (aceitar/recusar), pausa individual e demolição com reembolso de 50%, `ResourceLimits`, `Coal`/`Leather`/`Ale` e animações por tarefa (`Work`, `Chop`, `Build`, `Walk`).
* **Subtarefa 13 — UI Clássica Expandida:** Dock expansível de 7 categorias + 8 utilitários, janela `F2` em 2 colunas (20 profissões), Inspetor Flutuante de Edifícios, Minimapa 2D clicável na GPU (`G`), Histórico de Eventos (`L`) e Diálogo de Novo Jogo (`N` com Seed, *Valleys*/*Mountains*, Clima e Dificuldade).
* **Subtarefa 14 — Atmosfera & Áudio Ambiental:** folhagem dourada no outono, tempestades dinâmicas de chuva na primavera/outono e 4 efeitos sonoros reais xWMA (`RainEffect`, `FireEffect`, `TornadoEffect`, `TreeFallEffect`).
* **Subtarefa 15 — Verificação Integral:** nova suíte `bani_tests7.exe` validada junto às 6 anteriores e aos 2 smoke tests GPU (`bani_game --smoke-test` com 23 templates reais aplicados).
