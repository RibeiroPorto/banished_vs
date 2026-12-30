# Especificação 3D — `Graphics::GraphicsMesh` e `Graphics::MaterialInstance`

## 1. `Graphics::MaterialInstance` (`0x2ebeed54`)
* **Status:** `CONFIRMADO`
* Layout binário (bloco interno):
  1. `ExtRef baseMaterial` (ex.: `Material\Opaque\OpaqueMaterial.rsc:resource`)
  2. `int32 textureParamCount` × `{ String name, ExtRef imageBuffer }` (ex.: `"diffuse"` → `Models\...\*Texture.rsc:resource`)
  3. `int32 vectorParamCount` × `{ String name, float[4] value }`

## 2. `Graphics::GraphicsMesh` (`0xe61c2ffe`)
* **Status:** `CONFIRMADO`
* Sistema de coordenadas: **Z-up** (plano horizontal `X, Y`, altura `Z`).
* Layout binário (bloco interno):
  1. `String sourceFbx`, `float[3] boundsMin`, `float[3] boundsMax`, `int32`, `float`, `float`
  2. `int32 lodCount` × `{ float lodDistance, String lodName, ExtRef aoImageBuffer }`
  3. `int32 materialSetCount` × `{ int32 count, ExtRef materialInstance[count] }`
  4. `int32 nodeCount` × `{ String name, int32 parent, float[4] q1, float[3] t1, float[4] q2, float[3] t2 }`
  5. `float[3] aabbMin`, `float[3] aabbMax`
  6. `PlatformSerialize`: dois sub-blocos `0xAAAAAAAA` sequenciais (**DX9** seguido de **DX11**; o tamanho do cabeçalho inclui o marcador final `0xBBBBBBBB`).
* Bloco **DX11** (quando `innerVer >= 1`):
  * `int32 headerFlag`
  * Para cada LOD (`0..lodCount-1`):
    * `int32 triangleListCount` × `TriangleList` (`6 * int32`: `materialIndex, vertexCount, startVertex, indexCount, startIndex, boneIndex`)
    * 4 buffers sequenciais `{ uint8 flag, int32 byteLength, uint8 data[byteLength] }`:
      1. `staticIB` (`uint16` índices de triângulos)
      2. `staticVB` (**24 bytes/vértice** — `ModelLayout`)
      3. `skinIB` (`uint16` índices para malhas com esqueleto)
      4. `skinVB` (**32 bytes/vértice** — `ModelSkinLayout`)
    * `int32 extraFlags`

## 3. Formato Compactado de Vértices (Confirmado via `MeshLayout` e constantes HLSL DXBC)
* **Posição** (offset `0`, `int16[4]`): `pos = (x, y, z) / 512.0f`
* **TexCoord** (offset `8`, `int16[4]`):
  * `uvAO = (u0, v0) / 512.0f` (mapa de Ambient Occlusion `[0..1]`)
  * `uvDiffuse = (u1, v1) / 2048.0f` (textura difusa com suporte a tiling)
* **Normal (estáticos, stride 24)** (offset `16`, `uint8[4]`): `n = (b / 127.5f) - 1.0f`
* **Skinning (animados, stride 32)**: offsets `16..31` contêm `weightA`, `indexA`, `weightB`, `indexB` (`uint8[4]` cada); normais são recalculadas por suavização de faces quando não presentes no stream.
