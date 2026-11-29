# TrueP2P

![Unreal Engine](https://img.shields.io/badge/Unreal%20Engine-5.7-0e1128?logo=unrealengine&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Win64-blue)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

日本語 | [English](README_en.md)

TrueP2Pは、Dedicated ServerもListen Serverも使わずにマルチプレイを動かす、Unreal Engine 5向けのP2Pネットワーキングプラグインです。

カジュアルなTPSのパーティーシューター[The Suitcase Agents](https://store.steampowered.com/app/4665640/)のために開発し、実際に使用しています。  
このゲームでは、全員が同じ条件で対戦できることと、誰かが途中で抜けても試合が続くことが必要でした。  
Dedicated Serverにはサーバー費用がかかります。  
Listen Serverにホストマイグレーションを組み合わせる方式では、ホストだけレイテンシがない不公平さが残ります。  
さらに、ホストが抜けたときに試合が中断します。  
TrueP2Pは全ピアが対等に接続する構成で、サーバー費用をかけずにこの2つを実現します。

全ピアが相互に接続する構成で、10人程度までの利用を想定しています。  
エンジンは改変しておらず、ReplicationとRPCはUE標準の書き方のまま使用できます。  
ただし、Actorごとにオーナーが権限を持つ前提でゲームを設計するため、プロジェクトの最初から導入することを想定しています。

現在のバージョンは0.1.0-alphaです。  
APIは今後変わる可能性があります。

AIに読ませるためのドキュメントも用意しています。  
AIにこのプラグインを使うコードを書かせるときは、[AI向けガイド](docs/spec/ai-guide.md)を読ませてください。

## 特徴

- サーバーが不要です。全ピアが相互に接続するフルメッシュ構成で動作します
- `Replicated`変数、`Multicast`、`Run on Server`、`HasAuthority`はUE標準の書き方のまま使用できます
- 自分のActorのAuthorityは自分のピアが持つため、自分の操作に通信の往復が発生しません
- セッションを作成したピアが離脱しても、残りのピアでセッションが継続します
- セッションの途中からの参加と、`TravelToMap`によるマップ移動に対応しています
- ピア間の接続が一部だけ切れたときは、過半数がいる側のグループがセッションを継続します。同数のときは、参加が最も古いピアを含む側が継続します
- ゲームが報告した違反をプラグインが全ピアで集計し、不正なピアを多数決でキックします
- 接続方法はコネクターとして本体から分離しており、IPとSteam Datagram Relayに対応しています
- Listen Serverと比較するためのレイテンシ計測機能があります

## 他の方式との比較

| | Dedicated Server | Listen Server | TrueP2P |
|---|---|---|---|
| サーバー費用 | 必要 | 不要 | 不要 |
| 自分のActorの更新に必要な通信の往復 | 必要 | ホストのみ不要 | 全員不要 |
| 他のプレイヤーへの到達 | 2ホップ | 2ホップ | 1ホップ |
| 1人が離脱したとき | 継続 | ホストなら終了 | 継続。通知なしの切断には条件あり |
| チート耐性 | 高い | ホストに依存 | 低い。多数決で補完 |

ホップ数は、ゲームのホストを経由するかどうかで数えています。  
Steam Datagram Relayなどのリレーは含めていません。

## 仕組み

通常のUEでは、サーバーがすべてのActorのAuthorityを持ちます。  
TrueP2Pでは、ActorごとにAuthorityを持つピアを1つ決めます。  
このピアをオーナーと呼びます。  
オーナーは、そのActorに対してサーバーとして動作します。

自分のPawn、PlayerState、自分がスポーンしたActorは、自分がオーナーです。  
GameStateやレベルに配置したActorのようにセッション内で共有するActorは、代表ピアがAuthorityを持ちます。  
代表ピアが離脱すると、残りのピアから次の代表ピアが自動で選ばれ、Authorityを引き継ぎます。

![Listen ServerとTrueP2PでのAuthorityの配置](docs/diagrams/01-server-role.svg)

Listen Serverでは、クライアントの操作はホストを経由して他のクライアントに届きます。  
TrueP2Pでは、オーナーが自分のActorをその場で更新し、他のピアに直接複製します。

![Listen ServerとTrueP2Pのレイテンシ](docs/diagrams/06-latency.svg)

UEでは、ActorのNet Modeはワールド単位ではなく、そのActorが属するNetDriverで決まります。  
TrueP2Pでは、各ピアがリッスン用のNetDriverと、他のピアへ接続するNetDriverを持ちます。  
自分のActorはリッスン用のNetDriverに、他のピアのActorのレプリカは接続用のNetDriverに登録します。  
オーバーライドしているのはエンジンが公開している仮想関数だけで、エンジンのソースは変更していません。

詳細は[アーキテクチャ](docs/02-architecture.md)と[エンジンへの統合](docs/03-engine-integration.md)を参照してください。

## 動作環境

- Unreal Engine 5.7.4の公式配布版
- Windows 64bit
- Visual Studio 2022
- C++プロジェクト
- Replicationは従来の方式が対象です。Irisには対応していません

## インストール

1. このリポジトリをクローンするか、ZIPでダウンロードします。
2. プロジェクトのルートに`Plugins`フォルダを作成します。
3. `Plugins/TrueP2P`フォルダをプロジェクトの`Plugins`フォルダにコピーします。
4. Steamで接続する場合は、`Plugins/TrueP2PSteam`もコピーし、**Edit > Plugins**で有効にします。デフォルトでは無効です。
5. `.uproject`を開き、プラグインをビルドします。
6. **Edit > Plugins**で`TrueP2P`が有効になっていることを確認します。

Blueprintのみのプロジェクトは、C++クラスを1つ追加してC++プロジェクトに変換してください。

## クイックスタート

エディタのPIEで、2人の接続を確認できます。

1. Playボタンの横のメニューを開き、**Net Mode**で`Play As Client to Client`を選択します。**Run Under One Process**は有効のままにします。
2. **Number of Players**を2に設定します。
3. Playを実行します。
4. Output Logの`LogTrueP2P`カテゴリに、次の2行が出力されれば接続完了です。参加した側の`TRUEP2P_READY peer=1`の行に`peers=2`、開始した側の`TRUEP2P_MEMBERS peer=0`の行に`members=0,1`が付きます。

PIEではマップが開いた後に接続するため、レベルに配置したActorの`BeginPlay`は全ピアでAuthorityを持った状態で実行されます。  
実際のゲームでは、セッションに参加してからゲーム用のマップを開いてください。

サンプルマップ`/TrueP2P/Example/ExampleMap`には、Blueprintだけで実装した対戦のサンプルがあります。

## 使い方

### セッションの開始と参加

APIは、GameInstance Subsystemの`UTrueP2PSubsystem`にまとめています。  
BlueprintとC++のどちらからでも呼び出せます。

| 操作 | 関数 | 完了イベント |
|---|---|---|
| セッションの開始 | `StartSession(Mode, Connector)` | `OnSessionReady` |
| セッションへの参加 | `JoinSession(Mode, Connector, Address)` | `OnSessionReady` |
| セッションからの離脱 | `LeaveSession()` | `OnSessionEnded` |
| マップの移動 | `TravelToMap(Map, Options)` | `OnSessionReady` |

エラーは`OnError`で通知されます。

ロビーの作成、検索、招待はプラグインの対象外です。  
接続先のアドレスはゲーム側がSteamなどのロビー機能で取得し、`JoinSession`に渡してください。

### Replicationの動作

UE標準のReplicationの記述は、TrueP2Pでは次のように動作します。

| 記述 | TrueP2Pでの動作 |
|---|---|
| `Replicated`変数 | オーナーの値が、そのActorがRelevantな全ピアに複製されます |
| `Multicast` RPC | オーナーが呼び出すと、そのActorがRelevantな全ピアで実行されます |
| `Run on Server` RPC | オーナーのピアで実行されます。どのピアからでも呼び出せます |
| `HasAuthority` | オーナーのピアで`true`を返します |
| `Is Server` | 全ピアで`true`を返すので、使用しません |

### 実装時の注意

- `Run on Server`は、標準のUEと違い、そのActorを所有していないピアからも呼び出せます。受け付ける条件はゲーム側で確認します
- Relevancyの判定はUE標準のままです。`bAlwaysRelevant`や`NetCullDistanceSquared`の設定がそのまま有効です
- GameModeは各ピアに1つずつ存在し、複製されません。ゲームの進行はGameStateに実装します
- 異なるピアが送信したRPCの到着順序は、ピア間で一致しません。順序が重要な処理は、1つのオーナーに集約します
- 途中参加したピアには、その時点の`Replicated`変数だけが届きます。過去のRPCは届きません
- 離脱したピアのActorは、デフォルトで破棄されます。Project Settingsの`Departed Actor Policy`で、代表ピアへの引き継ぎに変更できます

APIの一覧は[リファレンス](docs/spec/reference.md)、詳しい手順は[使い方](docs/spec/usage.md)を参照してください。

## コネクター

接続方法は、`ITrueP2PConnector`インターフェースを実装したコネクターとして分離しています。  
そのため、プラグイン本体はSteamやEOSのSDKに依存しません。

| コネクター | プラグイン | 用途 | 状態 |
|---|---|---|---|
| `UTrueP2PIpConnector` | TrueP2P | LAN、同一PCでのテスト | 対応。別々のPCのLANでは未検証 |
| `UTrueP2PSteamConnector` | TrueP2PSteam | Steam Datagram RelayによるNAT越え | 対応。3人以上のセッションでは`GetRpcSender`が無効 |
| EOS | TrueP2PEOS | Epic Online Services | 未対応。NetDriverの実装のみ |

Steamのコネクターは、パッケージしたビルドでのみ動作します。  
設定の手順は[使い方](docs/spec/usage.md)を参照してください。

## 向いているジャンル

サーバーを置かない方式のため、チート耐性は高くありません。  
ジャンルごとの適性は次のとおりです。

| ジャンル | 適性 | 理由 |
|---|---|---|
| パーティーゲーム | 向いている | フレンド同士で遊ぶ場面が多く、チートの影響が小さい |
| 協力アクション、協力シューター | 向いている | 対戦相手がいないため、チートの影響が小さい |
| 協力ホラー、脱出ゲーム | 向いている | 少人数のフレンド同士のセッションで完結する |
| 協力サバイバル、クラフト | 向いている | 10人程度までのセッションで遊ぶ形式に合う。ワールドの保存はゲーム側で実装する |
| カジュアルな対戦シューター、対戦アクション | 条件付き | エイムボットとウォールハックは防げない。ランクのないマッチ向け |
| レース | 条件付き | 自分の車は遅延なく操作できるが、車同士の接触は正確に解決できない |
| ターン制ストラテジー、カード、ボードゲーム | 条件付き | 動作するが、レイテンシが小さい利点を活かせない。進行の順序は1つのオーナーに集約する |
| 非対称対戦、かくれんぼ | 条件付き | 相手の位置が全ピアに届くため、位置を隠すルールはチートに弱い |
| ランクのある対人戦、eスポーツ | 向いていない | 結果を保証するサーバーがなく、過半数のピアが結託した不正を防げない |
| 格闘ゲーム | 向いていない | 格闘ゲームで一般的なロールバック方式とは、同期の方式が異なる |
| RTS | 向いていない | RTSで一般的なロックステップ方式とは、同期の方式が異なる |
| MOBA | 向いていない | ランクが前提のジャンルで、視界の制限もサーバーなしでは守れない |
| スポーツ、物理演算で押し合うゲーム | 向いていない | ボールのように全員が同時に触るActorは1つのピアが持つため、他のピアには遅延が残る |
| バトルロイヤル、大人数の対戦 | 向いていない | 想定は10人程度まで。それを超える人数での動作は保証しない |
| MMO、常設のワールド | 向いていない | 参加者がいる間だけ続くセッション方式で、データを保持するサーバーがない |
| アイテムや通貨を取引するゲーム | 向いていない | オーナーが自分の値を書き換えられるため、資産の正しさを保証できない |

不正なピアを多数決でキックする仕組みは用意しています。  
詳細は[チート対策](docs/04-integrity.md)を参照してください。

## 制限事項

- 10人程度までの利用を想定しています。10人を超える人数での動作は保証しません。全ピアが相互に接続するため、接続数は人数の2乗で増加します
- 設定できる人数の最大値は12人です。12人の接続は同一PCの12プロセスで確認したもので、実回線では未確認です
- 最大値は、`TrueP2PMessages.h`の`TrueP2P::MaxPeers`、`TrueP2PMembership.h`の`MaxPeers`、`UTrueP2PSettings`の`MaxPlayers`の範囲を変更すると増やせます。変更した状態は未検証で、動作は保証しません。15人以上では制御メッセージが1メッセージの上限1000バイトを超えるため、定数の変更だけでは動作しません
- 通知なしに切断したピアがいる場合は、過半数のピアが残っている側だけがセッションを継続します。ちょうど半数のときは、参加が最も古いピアを含む側だけが継続します。そのため、2人のセッションで参加が古い方のピアが通知なしに切断すると、残った1人のセッションも終了します
- 対応プラットフォームはWindowsのみです
- EOSのコネクターは未完成です
- Steamのコネクターでは、3人以上のセッションで`GetRpcSender`が無効なIDを返します
- インターネット越しの実測値は未取得です。現在の計測値は、同一PC上でレイテンシをシミュレートした結果です

## パフォーマンス

同一PCのマルチプロセスで、エンジンのネットワークエミュレーションを使って計測しました。  
計測したのは、計測用のActorを変更するリクエストを出してから、自分のピアで結果が出るまでの時間です。  
Listen Serverのクライアントでは、ホストとの往復が50msの条件で、中央値58から66msでした。  
TrueP2Pでは、別の回の計測で、最大0.003msでした。  
自分がAuthorityを持つActorは、通信の往復を待たずに同じフレームで更新されるためです。

プラグインの処理時間は、12ピアのとき1フレームあたり中央値0.42から0.46ms、95パーセンタイル0.69から0.82msでした。

パフォーマンスには改善の余地があり、現在開発中です。

計測方法は[パフォーマンス](docs/05-measurement.md)を参照してください。

## リポジトリの構成

```
Plugins/TrueP2P/        プラグイン本体
Plugins/TrueP2PSteam/   Steamのコネクター
Plugins/TrueP2PEOS/     EOSのコネクター。未完成
docs/                   ドキュメント
```

## ドキュメント

- [概要](docs/01-overview.md): 背景、設計方針、向いているジャンル
- [アーキテクチャ](docs/02-architecture.md): モジュール構成、依存関係
- [エンジンへの統合](docs/03-engine-integration.md): NetDriverのオーバーライド、Authorityの引き継ぎ、分断の判定、時刻同期
- [チート対策](docs/04-integrity.md): 違反の報告とキックの仕組み
- [パフォーマンス](docs/05-measurement.md): 計測方法と結果
- [FAQ](docs/06-faq.md): よくある質問と、答えが書いてある場所

## ライセンス

[MIT License](LICENSE)

## 作者

[EXPEVODEV](https://github.com/EXPEVODEV)
