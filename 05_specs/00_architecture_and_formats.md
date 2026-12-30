# Banished Engine — Arquitetura e Formatos Binários (Especificação Clean-Room)

## 1. Visão Geral dos Binários (x64)

| Binário | Tamanho | Papel | Status |
| :--- | ---: | :--- | :--- |
| `Runtime-x64.dll` | 2,76 MB | Motor base (`System`, `Math`, `IO`, `Object`, `Audio`, `Video`, `Graphics`, `UI`, `Pathfinding`, `Collision2D`, `Picking`, `Save`, `Engine`) — **4.920 exports C++** | `CONFIRMADO` |
| `Application-x64.exe` | 1,95 MB | Lógica do jogo (importa 833 métodos de `Runtime-x64.dll` e apenas 66 de `KERNEL32.dll`) | `CONFIRMADO` |
| `VideoDX11-x64.dll` | 130 KB | Backend gráfico Direct3D 11 / DXGI (`CreateDeviceData`, `GetDeviceName`) | `CONFIRMADO` |
| `VideoDX9-x64.dll` | 122 KB | Backend gráfico Direct3D 9 (legado) | `CONFIRMADO` |

---

## 2. Compressão (`System::Compression::Decompress`, RVA `0xc4660`)
* **Status:** `CONFIRMADO`
* **Algoritmo:** **LZF** (blocos literais e referências retroativas):
  * Byte de controle `ctrl < 0x20`: copiar `ctrl + 1` bytes literais.
  * `ctrl >= 0x20`:
    * `len = ctrl >> 5`; se `len == 7`, `len += *ip++`.
    * `dist = ((ctrl & 0x1F) << 8) + 1 + (*ip++)`.
    * Copiar `len + 2` bytes a partir de `op - dist` (byte a byte para suportar sobreposição).

---

## 3. Fluxo Comprimido em Janelas (`IO::CompressedStream`, RVA `0xaa560`)
* **Status:** `CONFIRMADO`
* Cada janela descomprime até **32 KB (`0x8000`)**.
* Layout binário:
  * `uint32_t windowCount`
  * `WindowEntry[windowCount]`: `{ uint32_t offset; uint16_t compressedSize; uint16_t uncompressedSize; }`
  * Se `compressedSize == 0`, a janela está armazenada sem compressão (`uncompressedSize` bytes a partir de `offset`).
  * Caso contrário, descomprimir `compressedSize` bytes via LZF produzindo exatamente `uncompressedSize` bytes.

---

## 4. Formato de Pacotes `.pkg` / `.pkm` (`IO::PackageFile::ReadPackfile`, RVA `0xb46b0`)
* **Status:** `CONFIRMADO`
* Offset `0`: `uint32_t headerWord`
  * Bit 31 (`0x80000000`): flag de cabeçalho estendido.
  * Bits `0..30`: `directoryOffset` no arquivo `.pkg`.
* Em `directoryOffset`:
  * `uint32_t compressedDirSize`
  * `uint8_t compressedDir[compressedDirSize]` — um `IO::CompressedStream` contendo:
    * `uint32_t fileCount`, `version`, `minGameVersion`, `userVersion`, `priority`, `platform`
    * `uint8_t canOverride`
    * `uint32_t crc`, `iconWidth`, `iconHeight`, `uint8_t iconRGBA[iconWidth * iconHeight * 4]`
    * `uint32_t previewSize`, `uint8_t previewBytes[previewSize]`
    * 3 strings (`uint32_t len` + bytes NUL-terminated): `description`, `author`, `name`
    * `fileCount` entradas: `{ String path, uint32_t fileOffset, uint32_t fileSize }`
* Prioridade de montagem no VFS (`data0.pkg` = 200, `patch0.pkg` = 190, `patch1.pkg` = 120, `data1.pkg` = 100 — menor prioridade/patch sobrescreve conforme ordem definida pelo motor).

---

## 5. Formato de Recursos Compilados (`.crs`)
* **Status:** `CONFIRMADO`
* Todos os `.crs` dentro do `.pkg` são encapsulados em `IO::CompressedStream` (enquanto arquivos `.str` de streaming de música são armazenados brutos sem `CompressedStream`).
* Container `.crs` após descompressão:
  * Bloco externo: `uint32_t magic (0xAAAAAAAA)`, `uint32_t outerSize`, `uint32_t chunkVer`, `uint32_t outerTypeHash (0x5412a91f)`, `uint32_t concreteTypeHash`, `uint32_t fileVersion`, `uint32_t sourceCount`, `sourceCount * { String path, uint64_t filetime }`.
  * Bloco interno: `uint32_t magic (0xAAAAAAAA)`, `uint32_t innerSize`, `uint32_t innerVer`, payload específico da classe, marcador final de 4 bytes.
* Strings no `IO::BinaryReader`: `uint32_t header` — bit 31 = `1` para UTF-8 (comprimento = `header & 0x7FFFFFFF` bytes incluindo NUL), bit 31 = `0` para UTF-16LE (`len * 2` bytes).

### Classes de Asset Já Decodificadas (`CONFIRMADO`)
1. **`UI::StringTable` (`0xc03519e4`)**: `int32 count`, `count * { String key, String value }`.
2. **`Audio::SoundBuffer` (`0x15b34526`)**: `bool isLooping`, `bool isStreamed`, `String sourcePath`, `String streamPath`, `float durationSec`, `int32 dataLength`, `int32 wmaLength`, `uint8 wmaPacketTable[wmaLength]`, `WAVEFORMATEXTENSIBLE (40 bytes, tag 0x0161 = xWMA)`, `uint8 data[dataLength]`.
3. **`Video::ImageBuffer` (`0x84e6f2dd`)**: `int32 width`, `int32 height`, `uint32 format`, `uint32 usage`, 6 × `uint32` sampler/flags, `String sourcePath`, `int32 mipCount`, `mipCount * { int32 byteLen, uint8 bytes[byteLen] }` (RGBA8 para UI/fontes/cursores; BC1/BC3 para modelos 3D).

---

## 6. Roadmap Modular em C++17 (`reconstructed/`)
* **Entrega 1:** `bani_core` (LZF, `CompressedStream`, `PackageFile`, `VirtualFS`, `CrsReader`, `StringTable`, `SoundBuffer`, `ImageBuffer`) + `bani_tests`.
* **Entrega 2:** Motor gráfico **Direct3D 11** (`bani_video`) + motor de áudio **XAudio2** (`bani_audio`) + renderizador de `UI::Font`, `UI::SpriteSheet` e reprodução real das músicas/SFX do Banished.
* **Entrega 3:** Carregador de malhas 3D (`Graphics::GraphicsMesh`), materiais/shaders e câmera 3D interativa exibindo modelos reais do jogo.
* **Entrega 4:** Terreno procedural, rios, clima/estações, entidades/templates (`Template\*.crs`), interface/HUD e simulação de cidadãos/edifícios/economia.
