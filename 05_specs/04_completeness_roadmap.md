# Banished Reconstructed — Roadmap de Completude (Fases 3 a 8)

Auditoria baseada nos **5.428 recursos de `data0.pkg`**, nos **4.920 exports de `Runtime-x64.dll`** e no estado entregue até a Fase 2 (commit `b4e4d02`).

---

## Cobertura Atual (Fases 1 e 2 Concluídas)
- **I/O & Assets:** LZF, `CompressedStream`, `.pkg`/`.pkm` v1/v2/v3 (12/12 mods reais), `251/251` malhas `GraphicsMesh` (estáticas, billboards e 4-bone skinned), `ImageBuffer` (RGBA8/BC1/BC3/cubemap), `AnimationGroup`, `SpriteSheet`, `Font`, `StringTable`, `SoundBuffer` (xWMA/`.str`), `TemplateLoader` (23 templates reais) e leitor do Bloco 1 `.sav` original (`Application-x64.exe`).
- **Gráficos & Áudio:** D3D11 com `shader_opaque_ps`, Shadow Map PCF `1024×1024`, terreno multi-camada `192×192`, água animada com cubemap, partículas 3D, folhagem outonal, chuva, 5 cursores nativos Win32 e XAudio2.
- **Jogabilidade:** 30 construções, 20 profissões, `WoodBridge`, `StoneRoad`, `StorageYard` com pilhas 3D, `SchoolHouse`, `Herbalist`, `Hospital`, `Pasture`, `TradingPost`, `TownHall` (Nômades), `Cemetery`, desastres, Dock em 7 categorias, Inspetor Flutuante, Minimapa GPU (`G`), Event Log (`L`) e Novo Jogo (`N`).

---

## Plano Faseado até 100% de Paridade

| Fase | Foco Principal | Entregáveis Principais | Verificação |
| :--- | :--- | :--- | :--- |
| **Fase 3** *(Concluída)* | **Áudio Completo, Status Icons 3D & Feedback Visual** | Playlist dinâmica das 16 músicas (`Audio\Music\*`), 9 SFX de UI (`Audio\UI\*`), 24 SFX de ferramentas (`Audio\Tool\*`) + 12 SFX de animais (`Audio\Animal\*`) posicionais 3D, ambiente espacial 3D (`RiverEffect`, `WindEffect`, `CrowdEffect`, `Rain`, `Fire`, `Tornado`) com controle de volume por canal; `StatusIcons` 3D (`16+12`) sobre edifícios e cidadãos; círculos de raio (`*_radius.crs`) e rotas de cidadãos (`UtilityPath` / `U`); tooltips ricos na barra; 8 `TiledDecals` reais no terreno. | `bani_tests8` (**PASS**) |
| **Fase 4** *(Concluída)* | **Economia Completa (42 Itens), 16 Culturas/Pomares & Drag-to-Resize** | Todas as 8 lavouras (`Bean`..`Wheat`) + 8 pomares (`Apple`..`Walnut`) + 5 coletáveis + `Birch01..04`/`Pine01..04`/`TreeAnims`; dieta em 4 grupos; `IronTool`/`SteelTool` e 3 tipos de casaco; arraste de dimensões livres (`CropField`, `Orchard`, `Pasture`, `Cemetery`, `StorageYard`); cercas, portões e lápides 3D individuais; upgrade `WoodHouse→StoneHouse`; minas/pedreiras finitas + Ferro/Carvão + `unlimited.pkm`; `StorageCart` (*Easy/Medium/Hard*). | `bani_tests9` (**PASS**) |
| **Fase 5** *(Concluída)* | **Logística Física, Cidadãos Detalhados, Túneis & Comércio Avançado** | Estoques individuais por casa/celeiro/mercado/posto; `Vendor` abastecendo o `Market` e casas no raio; 8 ferramentas 3D + `Barrow` nos ossos da mão; inspetor de cidadão + câmera `Follow` + skins de Nômades + crianças; **Túneis** em montanhas (`TileState::Tunnel` no A*); 12 doenças oficiais + `CropDisease`; 5 mercadores (*Seed*/*Livestock* unlocks), *Orders* e Auto-Compra; 8 ferramentas granulares de limpeza/prioridade + demolição por construtores. | `bani_tests10` (**PASS**) |
| **Fase 6** *(Concluída)* | **Prefeitura 5 Abas, Limites, Opções, Tutoriais & Conquistas** | `TownHall` completa (`B` — *Overview*, *Inventory*, *Production*, *Graphs* 1–100 anos, *Buildings/Nomads*); janela `UtilityLimits` editável (`I`); menu `Options` (`O` — volumes por canal, `°C/°F`, Sombras PCF, Auto-Save periódico); enciclopédia `F1` (`Game\Help\*`); 4 cenários de Tutorial guiados e 36 Conquistas oficiais (`V`, `StringTable_achievement.crs`). | `bani_tests11` (**PASS**) |
| **Fase 7** *(Concluída)* | **Motor em Escala Real (`512×512`), Frustum, LODs & Clima 3D** | Mapas *Quick/Small/Medium/Large* (`96`/`256`/`384`/`512`) com lagos naturais e splat limitado a `512×512`; **Frustum Culling 3D** de 6 planos + seleção automática **LOD0–LOD2**; temperatura real (`°C`/`°F`) com severidade de neve decompilada (`0.1`/`0.4`/`0.6`); neve/chuva 3D (`Environment\*`), `IronSmoke`, cúpula `SkyMesh`, `LakeWaterTexture` e `DamageTexture`. | `bani_tests12` (**PASS**) |
| **Fase 8** *(Concluída)* | **Motor 100% Data-Driven (Mods Customizados) & Save Bidirecional** | `TemplateLoader::discover_custom_buildings` carregando, posicionando (`Y`) e renderizando em 3D construções inéditas de mods `.pkm` complexos (**28 edifícios descobertos** em `DSSmallVillage.pkm`) + serializador bidirecional `BanishedSaveCodec::serialize_original_gamestate` / `write_original_world` (`F12`) compatível com o Bloco 1 `0xAAAAAAAA` nos dois sentidos. | `bani_tests13` (**PASS**) |
