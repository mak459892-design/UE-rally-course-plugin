# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

`RallyCourseEditor` フォルダをUE5.4プロジェクトの `Plugins/` にコピーし、`.uproject` のVisual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` が有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。Windowメニューから **Rally Course Editor** タブも開けます。

## 今回の修正内容

道路メッシュは横断方向を8分割して生成するよう変更しました。クラウンの有効状態、形状、頂点位置、高さ、傾斜、丸みを横断頂点へ適用し、バンク角とは別に同時適用します。RoughnessはSegment境界でリセットしない決定的なPerlin Noiseとして路面頂点を変形します。

車線はLaneCountに応じた車線境界を独立した帯として生成します。Solid、Dashed、Doubleを実際に処理し、点線の長さ・間隔はSegmentをまたいだ累積距離を基準にします。LaneSettings.Materialを生成セクションへ設定し、幅・高さ・左右位置にも反映します。

Point間の数値補間は項目ごとに設定されたInterpolation Mode、Strength、Influenceを使います。Linear、SmoothStep、Cubicを実処理し、離散値である車線数・車線種別・マテリアル・道路種別・クラウン形状は切り替え補間にしています。NodeのbAutoTangentが有効な場合は、前後Node位置から接線を毎回再計算します。

道路頂点はワールド座標で形状計算した後、RoadMesh／LaneMeshのコンポーネントローカル座標へ変換してから登録します。そのためActorの移動・回転・拡大縮小に対してメッシュ位置がずれない構造にしています。

## 付属物

歩道・柵・擁壁・ガードレール・縁石を表す `FRallyAccessorySettings` と、Segmentごとの付属物配列を追加しました。インポート元の `UStaticMesh`、カテゴリ、左右、道路端からの距離、高さ、倍率、生成区間、マテリアルを保持できます。

ただし、断面形状を読み込んでSegmentに沿って押し出す実生成処理はまだ未実装です。次段階ではProfileImporter、ProfileLibrary、AccessoryGeneratorを追加し、このデータを使って左右独立の連続メッシュを生成します。地形生成と道路の割れ目・ひび割れは今回の対象外です。

UE5本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後は、まずUE5.4のC++ EditorターゲットをビルドしてAPI差分を確認してください。
