# UE5.9 / PCG / World Partition 確認事項

確認日: 2026-12-12

## 公式ソース

- UE5.9 Release Notes: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-release-notes
- Using PCG with World Partition: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-pcg-with-world-partition-in-unreal-engine
- World Partition: https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine
- PCG Overview: https://dev.epicgames.com/documentation/en-us/unreal-engine/procedural-content-generation-overview

## 確認した内容

UE5.9公式リリースノートでは、PCGにConcave Hullノード、Mesh PartitionのPCG連携改善、World PartitionのBlueprint機能拡張、Data Layerノードの子Layer対応などが記載されている。現行プラグインの5.4実装を5.9へ移行する際は、PCG/World Partition APIを5.9の実Engineで確認する必要がある。

Epic公式のPCGとWorld Partition連携資料では、PCGアセットをWorld PartitionのData LayerとHLOD Layerへ割り当てると、PCGが生成するActorも同じData Layer/HLOD Layerへ割り当てられる。Data Layer/HLOD Layerを使って植生、岩、小物などを分割生成・ストリーミングする設計に利用できる。

Epic公式World Partition資料では、大規模ワールドを単一の永続Level内のGrid Cellへ分割し、Streaming Sourceからの距離に応じてCellをロード・アンロードする仕組みと説明されている。Open World template、Data Layers、HLOD、One File Per Actorと連携する。小規模Levelでは追加コストがあるため、道路周辺地形生成はWorld Partition前提の大規模ワールドで有効化する方針とする。

## 実装方針

1. Node/Segmentグラフの分岐・T字・十字接続とJunctionMeshをUE5.4側で安定化する。
2. UE5.9実Engine上でupluginのEngineVersion、Build.cs依存、ProceduralMesh API、Editor APIを検証して移行する。
3. UE5.9のPCG FrameworkとWorld Partition Data Layer/HLOD連携を使い、道路周辺の植生・岩・小物を生成する。
4. Landscape生成・編集はPCG散布とは別系統として設計し、Landscape/heightmap入力、道路沿いマスク、World Partitionストリーミングを追加する。

## Landscape heightmap / road cutting API調査

追加確認日: 2026-12-12

- Landscape Technical Guide: https://dev.epicgames.com/documentation/en-us/unreal-engine/landscape-technical-guide-in-unreal-engine
- UE5.9 `FHeightmapAccessor` API例: https://gist.github.com/sengchor/3712fdbe54ee8de29b0409d11e0ee267
- UE5.9 `ULandscapeInfo::ModifyObject`: https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Landscape/ULandscapeInfo/ModifyObject

確認事項:

- Landscape heightmapは16-bit値で保持され、LandscapeのZ scaleによりワールド高さへ変換される。公式Technical Guideでは有効なheightmapサイズはLandscape Componentのquads/sectionsに依存し、16-bit grayscale PNG/R16/RAWを扱えると説明されている。
- Editor C++では`ULandscapeInfo`と`FHeightmapAccessor<false>`を使い、`GetDataFast(MinX, MinY, MaxX, MaxY, Data)`、`SetData(...)`、`Flush()`でheightmap範囲を取得・変更できる実装例がある。
- 本プラグインは`LandscapeEditLayers`を暗黙変更せず、非レイヤーLandscapeだけを対象とする安全側の方針。Landscapeローカル座標へ変換し、X/YのLandscape scaleを使ってグリッド範囲・ワールド距離を計算する。
- Landscape変更は`FScopedTransaction`とActor/Landscapeの`Modify()`を使用する。UE5.9実Engineがないためheightmap texture/Component単位のUndo挙動は実機検証が必要。
