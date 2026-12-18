# UE5.9 Landscape道路掘削方式の調査結果

## 結論

現在の`FLandscapeEditDataInterface::SetHeightData()`と`FHeightmapAccessor`で既存LandscapeのHeightmapを直接変更する方式は、今回の症状に対する主経路として採用しない。

UE5.9でLandscape Edit Layersを使用する道路変形は、Landscapeの合成処理へ入力する専用オブジェクトを持たせる必要がある。今回の第一候補は、UE5.9標準のLandscape Patchプラグインにある`ULandscapeTexturePatch`である。

Landscape Patchは、テクスチャまたはRender Targetを入力にしてLandscapeのHeightmapを編集レイヤーへ適用する。パッチは専用のPatch Edit Layerへ接続され、編集結果は最終Landscapeへベイクされる。したがって、直接Heightmapを書き換えた後に別レイヤー合成で元へ戻る問題を避けられる。

道路の中心線から高さテクスチャを生成し、次のような値をテクスチャへ格納する。

- 道路中央：道路表面の目標高さ
- 道路端：道路端の目標高さ
- 切削領域：道路面または切削面まで下げる高さ
- 法面領域：元地形へ戻すフォールオフ
- 盛土領域：道路面より低い場所だけを上げる高さ

Patchは`Min`、`Max`、`Alpha Blend`、`Additive`のブレンドモードを持つため、切削と盛土を別のパッチとして分離できる。

## 調査した方式

| 方式 | 公式性 | Edit Layer | 遠距離LOD・保存 | 今回の採用判断 |
|---|---|---|---|---|
| `FLandscapeEditDataInterface::SetHeightData()` | UE公式 | 指定可能 | 合成順序を誤ると元へ戻る | 主経路から外す |
| `FHeightmapAccessor::SetData()` | UE公式・Landscape編集用 | 現在層に依存 | `Flush()`後もレイヤー構成に依存 | 主経路から外す |
| Landscape Blueprint Brush | UE公式・Landmass | Brushの編集層 | 非破壊で再合成 | 有力だがBrush実装量が大きい |
| Landscape Spline | UE公式 | Spline Edit Layer必須 | 道路向けに安定 | 直線道路・メッシュ追従に有力 |
| Landscape Patch | UE公式Editorプラグイン | Patch Edit Layer専用 | 最終Landscapeへ適用・保存 | 第一候補 |
| 外部道路プラグイン方式 | 製品ごとに異なる | 多くはSpline/Brush | 実装詳細を利用できない | 参考のみ |

## 1. 直接Heightmap編集が今回失敗した理由

ログではHeightmap計算そのものは動作していた。

```text
変更頂点数=4554
Heightmap_0をビルド
Heightmap_1をビルド
```

それでも見た目が戻った理由は、Heightmap配列の変更結果がLandscapeの最終合成入力として管理されていなかった可能性が高い。特に、実機ログでは次の状態だった。

```text
Edit Layer指定=false
```

Landscape Edit Layersが有効なLandscapeへ直接Heightmapを書き込んだ場合、後続のレイヤー合成で元のレイヤーデータが優先されることがある。近距離で一時的に変化し、遠距離LODやLandscapeモードで戻るという今回の症状と一致する。

`SetHeightData()`を`FHeightmapAccessor::SetData()`へ変更しても、書き込み先とLandscapeの合成構造が一致しなければ根本的には解決しない。したがって、API呼び出しをさらに追加する方針は採用しない。

## 2. Landscape Blueprint Brush方式

Epic公式のLandscape Blueprint Brushは、ユーザー定義のBrushをEdit Layerへ積み重ねる非破壊方式である。LandmassのRiver BrushはSplineに沿って形状を押し出し、地形をその形状へ合わせる道路・河川向けの例である。

この方式の利点は次のとおり。

- Landscape Edit Layerの合成機構に直接参加できる
- Brushを移動・再計算できる
- 下位レイヤーの変更が上位Brushへ反映される
- Landscapeモード切替や視点距離でデータが別系統になりにくい

一方、今回のプラグインでは既存の`ARallyCourseActor`が通常の`AActor`である。Landscape Brushとして認識されるには、`ALandscapeBlueprintBrushBase`派生ActorまたはLandmass相当のBrush実装が必要になる。道路の全サンプルをBrushのRender処理へ渡すデータ経路も新設する必要がある。

そのため、将来的な非破壊Brush方式として保持するが、最初の確実な実装にはLandscape Patch方式を優先する。

## 3. Landscape Spline方式

Epic公式のLandscape Splineは、道路・パス・柵などの長い連続形状をLandscapeへ適用するための機能である。Spline Edit Layerを追加すると、Splineの幅、Side Falloff、Raise Terrain、Lower Terrainに基づいてHeightmapが変更される。

道路の地形接続だけなら非常に適している。ただし、今回の道路は既に`USplineComponent`と独自のSegment・Point・付属物データを持っている。Landscape Splineへ変換するには、次の処理が必要になる。

1. 独自Node/PointをLandscapeSplineControlPointへ変換
2. Segment接続をLandscapeSplineSegmentへ変換
3. Road幅をHalf-Widthへ変換
4. 切削幅をSide Falloffへ変換
5. 道路面の高さをSplineのElevationへ変換
6. 分岐・交差点・付属物端部をSpline接続へ変換
7. 不要になった旧Splineデータを削除

Landscape Splineは道路メッシュもSpline Meshとして生成できるが、現在の独自道路メッシュ、車線、Collision、付属物との二重管理になる。まず地形変形だけに使うと、表示道路と地形用Splineがズレる可能性がある。

## 4. Landscape Patch方式

Landscape PatchはUE5.9のEditorプラグインで、テクスチャパッチコンポーネントを使ってLandscapeのHeightmapとWeightmapを手続き的に変更する。

Epic公式仕様で確認できる重要点は次のとおり。

- PatchはLandscapeへ専用のPatch Edit Layerを通して適用する
- Patch Edit Layerは手続き生成専用である
- PatchはテクスチャまたはRender Targetを入力にできる
- Height EncodingにWorld Unitsがある
- `Min`は既存地形より低い値だけを適用できる
- `Max`は既存地形より高い値だけを適用できる
- `Alpha Blend`は目標高さとフォールオフを適用できる
- Patch結果は最終Landscapeへベイクされる
- PatchはEditor専用で、実行時のLandscape編集を目的にしない
- `AssignToLandscape()`でLandscapeとEdit Layerへバインドできる
- `RequestLandscapeUpdate()`で再計算を要求できる

この性質は今回の要件に合う。道路切削パッチは`Min`または`Alpha Blend`、盛土パッチは`Max`または`Alpha Blend`として分けられる。再生成時は同じPatchコンポーネントのテクスチャを更新して再計算する。

## 5. 採用する実装設計

### 5.1 専用Patch Actor

`ARallyLandscapePatchActor`を新設する。これは道路の地形変形だけを担当し、道路表示メッシュを担当する`ARallyCourseActor`とは分離する。

保持する内容は次のとおり。

- 対象Landscape
- Patch Edit Layer名
- 切削用`ULandscapeTexturePatch`
- 盛土用`ULandscapeTexturePatch`
- 生成したHeight TextureまたはRender Target
- Patch範囲のLandscape座標
- コースData Assetへの参照
- コース生成用のバージョン番号

`ARallyCourseActor`はこのActorを生成・更新・削除するだけにする。直接Heightmapを書き換える処理は削除する。

### 5.2 高さテクスチャ

最初の実装では、毎回の描画パスを複雑にしないため、Editor用のTransient `UTexture2D`を生成する。Textureの解像度は対象LandscapeのVertex間隔と道路範囲から決める。

TextureにはWorld Units形式で道路の目標高さを格納する。これにより、LandscapeのActor ZやZ Scaleを手動で32768へ変換する処理を避ける。

Patch側は次の設定を使う。

- Height Source Mode：Texture Asset
- Height Encoding：World Units
- Zero Height Meaning：Landscape ZまたはWorld Zero
- Blend Mode：切削はMinまたはAlpha Blend、盛土はMax
- Unscaled Coverage：対象範囲のWorldサイズ
- Patch Transform：対象Landscape座標へ一致

### 5.3 切削と盛土を分離

切削と盛土を同じHeightmap配列へ混ぜない。

- 切削Patch：道路より高い場所だけを道路切削面へ下げる
- 盛土Patch：道路より低い場所だけを道路面へ上げる
- 接続Patch：道路端からLandscapeへ戻る法面をAlpha Blendで生成

切削と盛土を分離すると、`Min`と`Max`の意味を保ったまま再生成できる。道路設定変更時も該当Patchのみを更新できる。

### 5.4 World Partition

Landscape PatchはLandscapeのPatch Edit Layerへバインドされる。World PartitionのLandscape Proxyが未ロードの場合は、今回と同じように表示が欠落する可能性がある。そのため、実装では対象範囲を確認し、未ロード範囲をOutput Logへ出す。

初期実装では、道路のPatch範囲に対応するLandscape Proxyがロード済みであることを前提にする。未ロードのまま処理を続けず、次をログへ出す。

```text
RallyCourse: Landscape Patch対象範囲に未ロードProxyがあります
```

### 5.5 保存

Patch ActorとPatch TextureをTransientだけで保持すると再起動後に失われる。そのため、最終実装では次のどちらかを選ぶ。

1. `/Game/RallyCourse/LandscapePatches/`へTexture Assetを保存する
2. PatchのTexture Backed Render Targetを使用し、Patch内部データとして保存する

最初の検証では、再生成の確実性を優先してTexture Assetを使用する。成功後にRender Target方式へ移行する。

## 6. 必須のプロジェクト設定

Landscape Patch方式では、UE5.9のLandscape Patchプラグインを有効化する必要がある。LandscapeにはEdit Layersを有効にして作成する必要がある。

プラグイン記述子には次の依存関係を追加する。

```json
{
  "Name": "LandscapePatch",
  "Enabled": true
}
```

Editorビルド時にはRuntimeモジュールのEditor依存関係へ`LandscapePatch`を追加する。Patch APIはEditorプラグインにあるため、ゲーム実行時のRuntimeコードから直接使用しない。

## 7. 採用しない修正

次の修正は、今回の症状に対する主解決策として採用しない。

- `ReregisterAllComponents()`の追加だけで解決する
- `MarkRenderStateDirty()`をさらに増やす
- `ForceUpdateLayersContent()`を呼ぶ回数を増やす
- `Heightmap_0`と`Heightmap_1`を名前で直接操作する
- Landscape Proxyの配列だけを更新する
- 保存処理を追加するだけで表示問題を解決しようとする

これらは表示キャッシュの更新には使えるが、Landscape合成の入力データを正しいEdit Layerへ登録する問題を解決しない。

## 8. 実装前の受入条件

次の条件をすべて満たしてから実装完了とする。

1. Landscape Patchプラグインが無効な場合、処理を開始せず理由をOutput Logへ出す。
2. Edit Layersが無効なLandscapeでは、Patch方式を開始せず、必要な操作を表示する。
3. `RallyCourse`用Patch Edit Layerを1回だけ作成する。
4. 同じコースを再生成してもPatchが増殖しない。
5. 道路付近の地形が掘削される。
6. 道路より低い場所だけ盛土される。
7. 道路端から元地形まで法面が連続する。
8. 保存前でもEditor表示が変わる。
9. 視点を遠ざけても地形が戻らない。
10. Landscapeモードへ切り替えても地形が戻らない。
11. Unreal Editor再起動後もPatchと地形が残る。
12. Patchの編集対象Landscapeと範囲をOutput Logで確認できる。

## 参考資料

- [Epic: Landscape Patch System](https://dev.epicgames.com/documentation/en-us/unreal-engine/landscape-patch-system?lang=en-US)
- [Epic: ULandscapeTexturePatch API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ULandscapeTexturePatch?lang=en-US)
- [Epic: ULandscapePatchComponent API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ULandscapePatchComponent?lang=en-US)
- [Epic: Landscape Blueprint Brushes](https://dev.epicgames.com/documentation/en-us/unreal-engine/landscape-blueprint-brushes-in-unreal-engine)
- [Epic: ALandscapeBlueprintBrushBase API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Editor/LandscapeEditor/ALandscapeBlueprintBrushBase)
- [Epic: Landscape Splines](https://dev.epicgames.com/documentation/en-us/unreal-engine/landscape-splines-in-unreal-engine)
- [Epic: FHeightmapAccessor API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Landscape/FHeightmapAccessor?lang=en-US)


## 実装に使用するUE5.9 Patch API

UE5.9公式APIで次の列挙値と関数を確認した。

- `ELandscapeTexturePatchSourceMode::TextureAsset`
- `ELandscapeTexturePatchBlendMode::Min`
- `ELandscapeTexturePatchBlendMode::Max`
- `ELandscapeTexturePatchBlendMode::AlphaBlend`
- `ULandscapePatchComponent::AssignToLandscape(ALandscape*, FName)`
- `ULandscapePatchComponent::RequestLandscapeUpdate(bool)`
- `ULandscapeTexturePatch::SetHeightSourceMode(...)`
- `ULandscapeTexturePatch::SetHeightTextureAsset(UTexture*)`
- `ULandscapeTexturePatch::SetHeightEncodingMode(...)`
- `ULandscapeTexturePatch::SetUnscaledCoverage(FVector2D)`
- `ULandscapeTexturePatch::SetBlendMode(...)`

出典：

- [ULandscapeTexturePatch API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ULandscapeTexturePatch?lang=en-US)
- [ULandscapePatchComponent API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ULandscapePatchComponent?lang=en-US)
- [ELandscapeTexturePatchSourceMode API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ELandscapeTexturePatchSourceMode?lang=en-US)
- [ELandscapeTexturePatchBlendMode API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/LandscapePatch/ELandscapeTexturePatchBlendMode?lang=en-US)

## 掘削後の通常Landscape編集

Landscape Patch Edit Layerは、UE公式仕様上、Landscape Sculpt/Paintツールで直接編集できない。そこで掘削Patchは有効なまま保持し、掘削後に通常の`ULandscapeEditLayerBase`レイヤー（既定名`RallyCourseSculpt`）を作成してアクティブにする。これにより、Patchによる道路掘削結果を保持しながら、通常レイヤーへスカルプト・ペイントを追加できる。

この切り替えは`RebuildLandscapeHeightmap()`のPatch更新後に自動実行し、必要な場合はDetailsパネルの「掘削後に地形編集を有効化」でも再実行できる。Patch Edit Layerそのものを編集可能に変換するのではなく、Patchを保持したまま通常Layerをアクティブにする設計である。
