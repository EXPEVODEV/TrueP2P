# 構成

## 1. 基本の考え方

プロトコルの判定ロジックを、UEから切り離します。  
通信もUObjectも時計も使わない、通常のC++の計算にします。

理由は3つあります。

- テストできる。シミュレートしたネットワーク上で、遅延、パケットロス、ネットワーク分断を任意の順序で起こし、毎回同じ結果になることを確かめられる。実機を何台も並べなくてよい
- 読みやすい。数十行ずつの、入力と出力がはっきりした関数になる
- 壊れにくい。エンジンのバージョンが変わっても、この部分は影響を受けない

## 2. モジュール

![モジュールの依存関係](../diagrams/09-modules.svg)

| モジュール | 種類 | 依存してよいもの | 内容 |
|---|---|---|---|
| `TrueP2PCore` | Runtime | UEの`Core`と`CoreUObject`だけ。`CoreUObject`は、Blueprintにも公開する値の型に`USTRUCT`を付けるためだけに使う。UObjectの派生クラスは作らない | プロトコルのロジック。3節 |
| `TrueP2P` | Runtime | `TrueP2PCore`、`Engine`、`NetCore`、`OnlineSubsystemUtils`、`DeveloperSettings`、`Sockets` | UEとの統合。4節 |
| `TrueP2PEditor` | Editor | `TrueP2P`、`TrueP2PCore`、`Engine`、エディタのモジュール | Playメニューと詳細パネル。[editor.md](editor.md) |
| `TrueP2PEOS` | Runtime。別のプラグイン。デフォルトで無効 | `TrueP2P`、EOSのプラグイン | EOSのNetDriverとソケット名。コネクター本体は未実装。[connector.md](connector.md) |
| `TrueP2PSteam` | Runtime。別のプラグイン。デフォルトで無効。Win64だけ | `TrueP2P`、`Engine`、`NetCore`、`PacketHandler`、`Sockets`、`OnlineSubsystem`、`SteamSockets`、`OnlineSubsystemSteam`、`SteamShared` | Steamのコネクター。SteamSocketsのNetDriverを継承し、相手のピアをSteamIDで表す。Steam Datagram RelayがNATを越える。[connector.md](connector.md) |

図の矢印と逆向きの依存は禁止しています。  
`TrueP2PCore`は`Engine`をインクルードせず、`TrueP2P`はEOSもSteamもインクルードしません。

プラグインの置き場所は、リポジトリ直下の`Plugins/TrueP2P/`、`Plugins/TrueP2PEOS/`、`Plugins/TrueP2PSteam/`です。

## 3. TrueP2PCore

`TrueP2PCore`は、状態を持つ構造体と純粋関数だけで書きます。  
入力は発生したイベントと現在の時刻で、出力は送信するメッセージと決定した内容です。  
通信と時計の読み取りは行いません。

| 構造体 | 入力 | 出力 | 設計の場所 |
|---|---|---|---|
| `FTrueP2PClockSync` | 問い合わせた時刻、相手の時刻、返信を受け取った時刻 | 全ピアで共有する時刻の推定値 | [client-to-client.md](client-to-client.md)の10節 |
| `FTrueP2PMembership` | 参加、離脱、キック | メンバーリストとそのバージョン、シート、代表ピア | 同8節 |
| `FTrueP2PQuorum` | 基準のメンバーリスト、各ピアから見えているピアの集合 | 継続するピア、外れるピア、次の代表ピア | 同9節 |
| `FTrueP2PIntegrity` | 検証の結果、照会、回答、時刻 | 送信する照会、送信する回答、キックの決定 | [integrity.md](integrity.md) |
| `FTrueP2PIntegrityValues` | 各ピアが提出した名前と値 | 少数派のピアについての違反の報告 | 同4.7節 |
| `FTrueP2PLatencyStats` | 計測値 | 件数、中央値、95パーセンタイル、最大値 | [measurement.md](measurement.md) |
| `FTrueP2PSession` | 接続のイベント | 現在のステート、呼び出せるAPI | 5節 |
| `FTrueP2PProtocol` | 上記すべてと、受信したメッセージ | 送信するメッセージ、決定した内容 | 6節 |

時刻同期、過半数の判定、違反の数え方、レイテンシの統計の4つは、短く、依存がない形を特に守ります。

## 4. UEとの統合

| クラス | 役割 |
|---|---|
| `UTrueP2PSubsystem` | APIを提供するGameInstance Subsystem。`TrueP2PCore`を駆動し、その出力を実際の通信と操作に変換する |
| `ATrueP2PPeerBeaconHost`、`ATrueP2PPeerBeaconHostObject`、`ATrueP2PPeerBeaconClient` | リッスンと接続。接続1本ごとのBeacon |
| `FTrueP2PNetDriverHooks` | NetDriverの5つのオーバーライドの共通の実装 |
| `UTrueP2PIpNetDriver` | IPのコネクター用のNetDriver |
| `UTrueP2PIpConnection` | IPのNetConnection。受信中のNetConnectionを記憶し、数字のIPアドレスなら名前解決をせずに接続する |
| `UTrueP2PPackageMap` | Actorへの参照を解決するPackageMap。他のピアのActorへの参照を、オーナーのピアIDとオーナー側のNetGUIDで送る |
| `FTrueP2PLedger` | どのActorがどのピアのものかの記録 |
| `UTrueP2PIpConnector` | IPのコネクター |
| `ITrueP2PConnector` | コネクターのインターフェース |
| `ITrueP2PAuthorityListener` | ゲームが実装する任意のインターフェース |
| `ATrueP2PLatencyProbe` | レイテンシ計測用のプローブ |
| `UTrueP2PSettings` | Project Settings |

Online Beaconは、ゲームのWorldとは別に接続を張るための、UE標準の機能です。  
リッスン、接続、その上でメッセージを送るActorがセットになっています。  
Online Beaconを使用するため、Worldの標準の通信を変更する必要がありません。

## 5. ステート

`FTrueP2PSession`が持つステートです。

![セッションのステート遷移](../diagrams/17-session-states.svg)

- Idle以外のどのステートからも、失敗と`LeaveSession`でIdleへ戻る。[reference.md](reference.md)の1.1節が、`StartSession`の失敗と、Idle以外での`LeaveSession`を定めているため
- ステートごとに、呼んでよいAPIが決まっている。呼べないステートで呼んだAPIは、何もせず`OnError`を発行する。一覧は[reference.md](reference.md)
- ステートが変わるたびに、決まった名前のログを1行出力する

## 6. 制御メッセージ

プラグイン自身のやり取りは、BeaconのActorのReliableなRPCで運びます。  
ゲームのイベントとは別の経路です。

| メッセージ | 送信元と宛先 | 内容 |
|---|---|---|
| `Hello`、`Welcome`、`Reject` | 接続の最初 | プロトコルバージョン、モード、ピアの識別。拒否の理由 |
| `JoinRequest`、`JoinGrant` | 参加するピア、参加先のピア、代表ピア | 参加のリクエストと、割り当てたピアID |
| `MemberList`、`MemberListAck` | 代表ピアから全ピア | メンバーリストとそのバージョン |
| `JoinReady` | 参加するピアから代表ピア | 全ピアと接続した。参加の完了の印がないメンバーリストを受け取ったピアも送り直す |
| `JoinComplete` | 代表ピアから全ピア | 参加の完了 |
| `Leave` | 離脱するピアから全ピア | 離脱の通知 |
| `Visibility` | 全ピア | 自分から見えているピアの集合 |
| `Travel` | 代表ピアから全ピア | 移動先のマップと世代番号 |
| `TimeRequest`、`TimeReply` | 各ピアと代表ピア | 時刻同期 |
| `HandoverMap`、`HandoverAck` | 新しいオーナーと他のピア | 引き継ぎ時のNetGUIDのマッピング |
| `IntegrityInquiry`、`IntegrityAnswer`、`Kick` | 全ピア | 違反の照会、回答、キック |
| `IntegrityValues` | 全ピア | 照合する値 |
| `LevelVisibility` | 全ピア | 読み込んだレベル |
| `MeasureStart`、`MeasureStop` | 代表ピアから全ピア | 計測 |

メッセージの扱いには、次のルールがあります。

- プロトコルバージョンは整数1つ。`Hello`で比較し、一致しなければ拒否する。メッセージの形式を変えたら必ず上げる
- 受信したメッセージは、すべて検証してから使う。長さ、範囲、ステートに合っているか、送信元がそのメッセージを送ってよい立場かを確認し、合わなければ破棄して決まったエラーを記録する。相手のピアから来た値でクラッシュする処理は書かない
- 配列には上限を付ける。ピアは12、名前は64文字、1メッセージは1000バイト

## 7. スレッド

すべての処理をゲームスレッドで実行します。  
他のスレッドからUObjectにはアクセスしません。
