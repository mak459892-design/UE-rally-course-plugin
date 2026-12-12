# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグイン初期実装です。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

1. `Plugins/RallyCourseEditor` をUE5.4プロジェクトの `Plugins/` にコピーします。
2. `.uproject` を右クリックして **Generate Visual Studio project files** を実行します。
3. エディタ用ターゲットをビルドします。
4. UE5.4を起動し、プラグインを有効化します。`ProceduralMeshComponent` が有効であることを確認してください。
5. レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定します。
6. Actorの **Rebuild Course** を実行すると、Node列から中心線・道路メッシュ・独立車線メッシュを生成します。
7. Windowメニューの **Rally Course Editor** から専用タブを開けます。

## 現在の実装

- UE5.4プラグインのRuntime／Editorモジュール分離
- Node／Segment／Pointの独立データ構造とGUID管理
- Nodeの位置・接線からのCubic中心線計算
- Segment上のPoint追加とAlpha(0～1)拘束
- Point設定の道路幅、摩擦係数、凹凸、バンク角、クラウンの基本補間
- 道路本体メッシュの生成
- 道路本体とは別の車線メッシュ生成
- Editor専用のコース編集タブの登録
- `RebuildRoadOnly` と `RebuildLanesOnly` による独立再生成

## 未実装（次段階）

- 3Dビューポート上のNodeハンドル／Pointハンドル操作
- 点線パターンを考慮した車線セグメント分割
- 車線ごとの複数レイヤーとマテリアル割り当てUI
- クラウン断面プレビュー
- FBX／OBJ／glTF断面形状のインポートと付属物押し出し
- JSON外部入出力
- 道路の割れ目・ひび割れ（設計上の拡張余地のみ）
- 地形生成（仕様どおり実装していません）

UE5本体が存在しない環境では、UnrealHeaderToolと実コンパイルを実行できません。UE5.4プロジェクトへ導入後、最初にC++ EditorターゲットをビルドしてAPI差分を確認してください。
