# Especificação — Mods `.pkm`, Savegames `.sav`, Templates e Animações Esqueléticas

## 1. Pacotes e Mods `.pkg` / `.pkm` (v1, v2, v3 — `IO::PackageFile`)
* **Status:** `CONFIRMADO` (validado em 4 `.pkg` base + **12/12** `.pkm` reais incluindo `ColonialCharterNF.pkm` e `MegaMod.pkm`)
* Cabeçalho do arquivo: `uint32_t headerWord` → bit 31 = diretório comprimido, bits `0..30` = `dirOffset`.
* Em `dirOffset`: `uint32_t compDirSize` + `IO::CompressedStream` contendo:
  * `uint32_t fileCount, version, gameVersion, userVersion, priority, platform`
  * `uint8_t canOverride`
  * `uint32_t crc, iconWidth, iconHeight` + `uint8_t iconRGBA[iconWidth * iconHeight * 4]`
  * Se `version >= 2`: `uint32_t previewSize` (se `previewSize == 0xE1E1E1E1`, sem preview; senão `previewBytes[previewSize]`, ex. JPEG em `ColonialCharterNF.pkm`).
  * 3 strings (`name`, `author`, `description`) seguidas de `fileCount * { String path, uint32_t offset, uint32_t size }`.
  * **Codificação de strings no diretório:** o `uint32_t` prefixo é sempre **tamanho em bytes**; para `version <= 2` os bytes são **UTF-16LE**, e para `version >= 3` são **UTF-8**.
* **Ordem de prioridade (`IO::Modification`):** mods `.pkm` habilitados montam acima dos pacotes base (`data0.pkg` / `data1.pkg`), sobrescrevendo qualquer `.crs` de mesmo caminho virtual (ex.: `oneyearisoneyear.pkm` sobrescreve `Template\Citizen_citizen.crs`).

## 2. Formato Nativo de Savegame `.sav` (`Save::SaveLoad` + `IO::Persistence`)
* **Status:** `CONFIRMADO` (validado em `Save0.sav`, `Save1.sav`, `Save2.sav` e `Auto.sav`)
* Cabeçalho (12 bytes):
  * `uint16_t version` (`2`)
  * `uint16_t blockCount` (`2`)
  * `uint32_t magic` (`0x80808080`)
  * `uint32_t crc` (CRC32 dos blocos)
* Tabela de blocos (`blockCount * 12 bytes`): `{ uint32_t id, uint32_t offset, uint32_t size }`.
* **Bloco 0 (`id = 0`, MetaData):** encapsulado em `IO::CompressedStream`, iniciando com bloco `0xAAAAAAAA` (`ver = 3`):
  * `String townName`
  * `int32_t thumbWidth, thumbHeight` (`172 × 128`) + `uint8_t thumbRGBA[w * h * 4]`
  * `int32_t gameVersion`
  * `int32_t modCount` × `ModInfo { String modName, String pkmPath, uint32_t crc, uint32_t version, uint32_t userVersion }`
* **Bloco 1 (`id = 1`, GameState):** encapsulado em `IO::CompressedStream`, contendo o estado serializado do mundo.

## 3. Templates de Entidades (`Template\*.crs`)
* **Status:** `CONFIRMADO`
* `Template\<Edificio>_build.crs`: `int32 reqCount`, `reqCount * { int32 count, ExtRef material }`, `int32 workRequired`, `bool`.
* `Template\<Edificio>_map.crs`: `int32 rows`, `String gridMask` (linhas separadas por espaço com `#`, `_`, `.`).
* `Template\<Edificio>_residence.crs`: `int32 maxFamilies`, `int32 maxOccupants`, `float warmth`, `float fuelCap`.
* `Template\Citizen_citizen.crs`: bloco de parâmetros `float` (índice `0` = taxa/fator de idade, alterado de `2.0` para `1.2` por `oneyearisoneyear.pkm`).

## 4. Animação Esquelética (`Graphics::AnimationGroup` `0x99a746df` + `Graphics::Animation`)
* **Status:** `CONFIRMADO` (validado em `ChickenAnims_resource.crs` e `CitizenAnims_resource.crs`)
* `int32 animCount` × `Animation`:
  * `String name, meshName, sourceName`
  * `int32 startTime, endTime`, `float rate`, `bool looping`, `int32 instanceCount, boneCount`, `bool isInstanced`
  * Keyframe table: `int32 flags, int32 frameCount, float fps, float frameDuration, int32 numBones, int32 totalTransforms` (`frameCount * numBones`), `totalTransforms * { float q[4], float t[3] }`.
