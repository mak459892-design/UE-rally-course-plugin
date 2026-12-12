# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

`RallyCourseEditor` フォルダをUE5.4プロジェクトの `Plugins/` にコピーし、Visual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` が有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。

## 最新修正

分岐・閉路で順序が一意でない場合に対応するため、`URallyCourseData::TraversalSegmentOrder` を追加しました。この配列にSegment GUIDを指定すると、接続可能な範囲でその順序を優先し、未指定Segmentは接続関係、`TraversalStartSegmentId`、GUID文字列順の決定的フォールバックで補完します。未知GUID、重複、接続不整合は警告してフォールバックします。TSetの列挙順には依存しません。

物理マテリアルはRoadMesh全体の平均値で上書きしません。表示用RoadMeshはCollision無効とし、Segmentごとの非表示Collision ProceduralMeshを生成します。`FRallyRoadSettings::PhysicalMaterial` はSegment単位で解決し、Segment内に複数のPoint物理マテリアルを混在させる場合は、CollisionMeshへは最初に有効なアセットが適用されます。未指定の場合だけ、Segment内のFriction平均値からランタイム `UPhysicalMaterial` を生成します。Point位置ごとの数値摩擦は `GetFrictionAtSegmentAlpha` で取得できます。

付属物は断面三角形の3辺すべてを押し出す方式を廃止しました。断面頂点を位置溶接し、三角形エッジの出現回数を数えて、1回だけ現れる外周エッジだけをSegment沿いに押し出します。開始・終了位置では断面三角形をキャップとして追加し、`bGenerateEndCaps` で端面生成を切り替えられます。

断面三角形はインデックス範囲と面積を検証し、退化三角形を警告付きで除外します。外周頂点の次数を検証して閉じた多角形であることを確認し、2回出現する内部エッジ、3回以上出現する非多様体エッジ、閉路にならない断面は生成前に警告して拒否します。自己交差や複雑な非多様体を自動修復する機能ではないため、インポート前にクリーンな2D断面メッシュへ整理することを推奨します。

## 主な機能

車線の点線パターンは、Segment内だけでなく次Segmentへ進む累積距離も曲線弧長で加算します。クラウンは横断方向を分割した道路頂点へ適用し、Roughnessはコース全体の曲線実距離を入力にした決定的Perlin Noiseで生成します。道路と車線の三角形winding、法線、ローカル座標変換も統一しています。車線はSolid、Dashed、Double、車線幅、高さ、左右位置、点線長、点線間隔、マテリアル、車線数変更区間の連続的な境界移動に対応します。

最初のPointより手前では、SegmentのBaseSettings／Base LaneSettingsから最初のPointへ補間し、最後のPointより後ろは最後のPoint設定を維持します。付属物は `FRallyAccessorySettings` の `ImportedProfile` に指定したStatic MeshのLOD0断面を使用し、ProfileのYを道路横方向、Zを高さ方向として、左右、道路端からの距離、高さ、スケール、生成開始／終了位置、マテリアルを反映します。ただし現在の付属物生成は全カテゴリを断面のSegment沿い連続押し出しとして扱います。

## 対象外

道路周辺の地形生成と、割れ目・ひび割れの生成は今回も実装対象外です。断面形状のFBX／OBJ／glTFインポートUI、断面形状ライブラリ、3Dビューポート上のNode／Pointハンドルは次段階です。現在はUEへインポート済みのStatic Meshを断面アセットとして指定してください。

`Fence`、標識、反射ポールなどの離散配置型付属物は未完成です。現状のFenceは断面押し出しとして生成されるため、柱が道路方向に連続し、柱間隔、柱ごとの高さ・配置、柱単位のCollisionを表現できません。今後は `Sidewalk`／`RetainingWall`／`Curb`／連続レールを断面押し出し系、Fence等を弧長ベースのStatic Mesh配置系に分離し、PostMesh、RailMesh、PostSpacing、PostHeight、RailCount、RailHeight等を追加する予定です。

UE本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後はUE5.4のC++ EditorターゲットをビルドしてAPI差分を確認してください。
