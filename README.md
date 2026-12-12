# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

`RallyCourseEditor` フォルダをUE5.4プロジェクトの `Plugins/` にコピーし、Visual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` が有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。

## 最新修正

Segmentの接続順は、`URallyCourseData::TraversalStartSegmentId` が指定されていればそのSegmentから開始します。未指定時はSegment GUIDを文字列順に並べた決定的な順序を使用し、分岐では接続先のGUID順、閉路では残りのGUID順を選択します。TSetの列挙順には依存しません。

FrictionはSegmentごとに生成する非表示のCollision ProceduralMeshへ個別のランタイム `UPhysicalMaterial` として適用します。RoadMesh本体は表示専用にしてCollisionを無効化し、各Segment CollisionMeshが評価済みFrictionを持ちます。車両側で現在位置の値を使う場合は `GetFrictionAtSegmentAlpha` を呼び出せます。

付属物は断面三角形の3辺すべてを押し出す方式を廃止しました。断面頂点を位置溶接し、三角形エッジの出現回数を数えて、1回だけ現れる外周エッジだけをSegment沿いに押し出します。開始・終了位置では断面三角形をキャップとして追加し、`bGenerateEndCaps` で端面生成を切り替えられます。

断面三角形はインデックス範囲と面積を検証し、退化三角形を警告付きで除外します。2回出現する内部エッジは除外し、3回以上出現する非多様体エッジは警告して押し出し対象から除外します。有効な三角形や外周が残らない断面は生成せず警告します。自己交差や複雑な非多様体を自動修復する機能ではないため、インポート前にクリーンな2D断面メッシュへ整理することを推奨します。

付属物の押し出し頂点はリング間で共有し、隣接面の法線を各頂点へ累積して正規化します。最初のPointより手前では、SegmentのBaseSettings／Base LaneSettingsから最初のPointへ補間し、最後のPointより後ろは最後のPoint設定を維持します。

## 主な機能

クラウンは横断方向を分割した道路頂点へ適用し、Roughnessはコース全体の曲線実距離を入力にした決定的Perlin Noiseで生成します。道路と車線の三角形winding、法線、ローカル座標変換も統一しています。車線はSolid、Dashed、Double、車線幅、高さ、左右位置、点線長、点線間隔、マテリアル、車線数変更区間の連続的な境界移動に対応します。

付属物は `FRallyAccessorySettings` の `ImportedProfile` に指定したStatic MeshのLOD0断面を使用します。ProfileのYを道路横方向、Zを高さ方向として、左右、道路端からの距離、高さ、スケール、生成開始／終了位置、マテリアルを反映します。歩道・柵・擁壁・ガードレール・縁石・カスタムカテゴリを同じ仕組みで扱えます。

## 対象外

道路周辺の地形生成と、割れ目・ひび割れの生成は今回も実装対象外です。断面形状のFBX／OBJ／glTFインポートUI、断面形状ライブラリ、3Dビューポート上のNode／Pointハンドルは次段階です。現在はUEへインポート済みのStatic Meshを断面アセットとして指定してください。

UE本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後はUE5.4のC++ EditorターゲットをビルドしてAPI差分を確認してください。
