# Arquitetura do Motor — Banished Reconstructed

Este documento descreve a organização modular do código C++17 em `reconstructed/src/`, os formatos binários reconstruídos a partir da análise de `Runtime-x64.dll` / `Application-x64.exe` / `VideoDX11-x64.dll` e o pipeline de renderização Direct3D 11.

---

## 1. Camadas da Biblioteca (CMake)

```mermaid
flowchart TD
    CORE["bani_core (I/O, LZF, VFS, .pkg/.pkm/.sav/.crs, Assets, Math)"]
    RUNTIME["bani_runtime (D3D11Renderer, WinCursor, XAudio2 AudioEngine)"]
    GAME["bani_game_core (Terrain, A* Pathfinder, VillageSimulation)"]
    APP_GAME["bani_game.exe (Jogo RTS 3D Completo)"]
    APP_PREV["bani_engine.exe (Visualizador de Modelos 3D)"]
    TESTS["bani_tests .. bani_tests6 (Suítes Automatizadas)"]

    CORE --> RUNTIME
    CORE --> GAME
    RUNTIME --> APP_GAME
    GAME --> APP_GAME
    RUNTIME --> APP_PREV
    CORE --> TESTS
    RUNTIME --> TESTS
    GAME --> TESTS
```

---

## 2. Subsistemas Principais

### 2.1 `src/system/` e `src/io/`
- **`compression.h/.cpp`**: implementação *clean-room* de LZF (descompressão + compressão com tabela hash) e `CRC32` IEEE.
- **`compressed_stream.h/.cpp`**: leitor e escritor do formato `IO::CompressedStream` (blocos de 32 KB com cabeçalho `[uint32 uncompressed_len, uint32 compressed_len]`).
- **`package_file.h/.cpp`**: leitura de arquivos `.pkg` e `.pkm` nas versões:
  - **v1**: strings UTF-16LE (comprimento em bytes), sem miniatura embutida.
  - **v2**: strings UTF-16LE + miniatura JPEG opcional.
  - **v3**: strings UTF-8 + sentinela `0xE1E1E1E1` quando não há preview.
- **`virtual_fs.h/.cpp` e `mod_manager.h/.cpp`**: sistema de arquivos virtual com resolução por prioridade (`patch1 > patch0 > data1 > data0`, sobrescrito dinamicamente pelos `.pkm` habilitados em ordem).
- **`banished_save.h/.cpp`**:
  - Contêiner `.sav` v2 (`magic = 0x80808080`, `CRC32`, tabela de blocos `CompressedStream`).
  - Bloco 0: `MetaData` (nome da vila, miniatura `172×128` RGBA, `gameVersion`, lista de `ModInfo`).
  - Bloco 1: suporta tanto o formato nativo reconstruído (`BSAV`) quanto a decodificação do `GameState` original (`0xAAAAAAAA`: tabela `ExternalFactory`, heightmap `Chunk[5]` `int16 / 512`, clima/estação `Chunk[12]` e entidades `MapComponent` em `Chunk[4]`).

### 2.2 `src/asset/`
- **`crs_reader.h/.cpp`**: parser do cabeçalho padrão `.crs` (`0xAAAAAAAA`, tabela de dependências, hash de tipo concreto e leitor binário `BinaryReader`).
- **`graphics_mesh.h/.cpp`**: decodifica o chunk DX11 de todas as **251/251** malhas 3D:
  - Posição: `int16[3] / 512.0` (sistema Z-up).
  - `uv_diffuse`: `int16[2] / 512.0` (`t0`).
  - `uv_ao`: `int16[2] / 8192.0` (`t3.r`).
  - Normal: `uint8[3] / 127.5 - 1.0` no offset `16` em todos os 3 layouts (`ModelLayout` 24B, `ModelBillboardLayout` 24B, `ModelSkinLayout` 32B).
  - `billboard`: `int16[2] / 8192.0` no offset `20` (quando `dot(ud, ud) >= 0.05`).
  - `weights[4]` e `bone_indices[4]` nos offsets `24..31` para malhas *skinned*, com `compute_skin_matrices(...)` combinando a hierarquia `MeshNode` e a pose amostrada de `AnimationGroup`.
- **`image_buffer.h/.cpp`**: decodifica `RGBA8`, `BC1/DXT1`, `BC3/DXT5`, mipmaps e cubemaps (`raw_format == 1`, `6 × mips`).
- **`animation_group.h/.cpp`**: parser de clipes esqueléticos com interpolação esférica/NLERP de quaternions (`sample_pose`).
- **`sprite_sheet.h/.cpp`, `font.h/.cpp`, `string_table.h/.cpp`, `material_instance.h/.cpp`, `template_loader.h/.cpp`, `sound_buffer.h/.cpp`**: parsers fiéis de UI, fontes, strings, materiais, templates de construção/cidadãos e buffers de áudio xWMA/`.str`.

---

## 3. Pipeline Direct3D 11 (`src/video/d3d11_renderer.cpp`)

Cada quadro de `bani_game.exe` executa 5 estágios na GPU:

1. **Shadow Pass (`1024×1024`, `D32_FLOAT`, `VSShadow`)**:
   - Renderiza edifícios, árvores (*billboard*) e personagens (*skinning*) sob projeção ortográfica direcional solar (`light_view_proj`).
2. **Terreno Multi-Camada (`VSTerrain` / `PSTerrain`)**:
   - Mistura `TerrainGrassTexture` (`t0`), `TerrainDirtTexture` (`t1`), `TerrainSnowTexture` (`t2`), `TerrainRockTexture` (`t3`, projeção **tri-planar** `|N.x|, |N.y|, |N.z|`), `RoadTileTexture` (`t4`), mapa dinâmico de *splatting* `192×192` (`t5`) e *Shadow Map* PCF `3×3` (`t6` + `s2`).
   - Aplica acumulação de neve `N.z^4 * snowAmount`, absorção submersa `(0.025, 0.123, 0.190)` e neblina linear.
3. **Malhas 3D Opacas & Alpha-Test (`VSMain3D` / `PSMain3D`)**:
   - Suporta *skinning* de 4 ossos (`cb1: BoneCB[64]`), expansão de folhagem *billboard* com vento e normal de copa, neve em telhados (`OpaqueSnowMaterial`), AO no canal `.r`, sombras PCF `3×3` e neblina atmosférica.
4. **Água Animada & Partículas 3D (`VSWater`/`PSWater` e `VSParticle`/`PSParticle`)**:
   - Água translúcida com `DepthWrite = ZERO`, fluxo duplo de `RiverWaterTexture`, reflexos de `RiverReflectTexture` (cubemap) e brilho especular solar.
   - Partículas *billboard* 3D em lote (blend alfa para fumaça de chaminés/tornado, blend aditivo para chamas de incêndio).
5. **Overlay 2D (`VSMain`/`PSMain`)**:
   - HUD superior, barra inferior clicável (`SpriteSheet`), caixas de seleção, janelas de Profissões (`F2`), Comércio (`K`) e Menu de Mods/Saves (`Esc`).

---

## 4. Simulação (`src/game/`)
- **`terrain.h/.cpp`**: geração procedural de vale com rio sinuoso, carregamento de heightmap real de `.sav` originais, raycast preciso e geração incremental do mapa de *splatting* RGBA8.
- **`pathfinding.h/.cpp`**: busca A* em 8 direções com desvio de edifícios/água e redução de custo em estradas (`TileState::Road`).
- **`simulation.h/.cpp`**: economia baseada em templates `.crs` (respeitando overrides `.pkm`), IA de construtores/coletores, 15 profissões, famílias e crescimento populacional, educação (`SchoolHouse`), saúde e doenças (`Herbalist`/`Hospital`), plantações sazonais (`CropField`), pecuária (`Pasture`), comércio fluvial (`TradingPost` + `TraderBoat`) e desastres (`Fire`, `Tornado`).
