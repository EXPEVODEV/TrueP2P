# アーキテクチャ

## プロトコルのロジックとUEの分離

プロトコルの判定ロジックは、UEから切り離して`TrueP2PCore`モジュールに実装しています。  
このモジュールは通信、UObject、時計を使用せず、通常のC++の計算だけで構成しています。

分離した理由は次のとおりです。

- シミュレートしたネットワーク上で、遅延、パケットロス、分断を任意の順序で発生させ、毎回同じ結果になることを確認できる。実機を何台も用意する必要がない
- 各関数が数十行に収まり、入力と出力が明確になる
- エンジンのバージョンが変わっても、このモジュールは影響を受けない

![全体の構成](diagrams/08-system.svg)

## モジュール

![モジュールの依存関係](diagrams/09-modules.svg)

| モジュール | 種類 | 依存してよいもの | 内容 |
|---|---|---|---|
| `TrueP2PCore` | Runtime | UEの`Core`と`CoreUObject`のみ | プロトコルのロジック。UObjectの派生クラスは作らない |
| `TrueP2P` | Runtime | `TrueP2PCore`、`Engine`、`NetCore`、`OnlineSubsystemUtils`、`DeveloperSettings`、`Sockets` | UEとの統合 |
| `TrueP2PEditor` | Editor | `TrueP2P`、`TrueP2PCore`、エディタのモジュール | Playメニューと詳細パネル |
| `TrueP2PSteam` | Runtime。別プラグイン | `TrueP2P`、SteamSockets | Steamのコネクター |
| `TrueP2PEOS` | Runtime。別プラグイン | `TrueP2P`、EOSのプラグイン | EOSのNetDriverとソケット名。コネクター本体は未実装 |

図の矢印と逆向きの依存は禁止しています。  
`TrueP2PCore`は`Engine`をインクルードせず、`TrueP2P`はSteamもEOSもインクルードしません。

SteamとEOSを別のプラグインにしたのは、本体に含めると、Steamを使わないゲームにもSteamのSDKへの依存が発生するためです。  
別のプラグインにしておくと、必要なものだけを有効にできます。

## TrueP2PCore

![TrueP2PCoreの入力と出力](diagrams/10-core.svg)

`TrueP2PCore`は、状態を持つ構造体と純粋関数だけで実装しています。  
入力は発生したイベントと現在の時刻で、出力は送信するメッセージと決定した内容です。  
通信と時計の読み取りは行いません。

| 構造体 | 入力 | 出力 | ファイル |
|---|---|---|---|
| `FTrueP2PClockSync` | 問い合わせた時刻、相手の時刻、返信を受けた時刻 | 全ピアで共有する時刻の推定値 | `TrueP2PClockSync.h` |
| `FTrueP2PMembership` | 参加、離脱、キック | メンバーリストとそのバージョン、シート、代表ピア | `TrueP2PMembership.h` |
| `FTrueP2PQuorum` | 基準のメンバーリスト、各ピアから見えているピアの集合 | 継続するピア、外れるピア、次の代表ピア | `TrueP2PQuorum.h` |
| `FTrueP2PIntegrity` | 検証の結果、照会、回答、時刻 | 送信する照会、送信する回答、キックの決定 | `TrueP2PIntegrity.h` |
| `FTrueP2PIntegrityValues` | 各ピアが提出した名前と値 | 少数派のピアについての違反の報告 | `TrueP2PIntegrityValues.h` |
| `FTrueP2PLatencyStats` | 計測値 | 件数、中央値、95パーセンタイル、最大値 | `TrueP2PLatencyStats.h` |
| `FTrueP2PSession` | 接続のイベント | 現在のステート、呼び出せるAPI | `TrueP2PSession.h` |
| `FTrueP2PProtocol` | 上記すべてと、受信したメッセージ | 送信するメッセージ、決定した内容 | `TrueP2PProtocol.h` |

`TrueP2PCore`のコードには次の制約があります。

- `Engine`をインクルードしない
- 時計を読まない。現在の時刻は引数で受け取る
- 乱数を自分で生成しない。シード値か乱数のソースを引数で受け取る
- 通信しない。送信するものは戻り値で返す
- グローバル変数を持たない
- 同じ入力に対して、必ず同じ出力を返す

## TrueP2Pモジュール

| クラス | 役割 |
|---|---|
| `UTrueP2PSubsystem` | APIを公開するGameInstance Subsystem。`TrueP2PCore`を呼び出し、その出力を実際の通信と操作に変換する |
| `ATrueP2PPeerBeaconHost`、`ATrueP2PPeerBeaconHostObject`、`ATrueP2PPeerBeaconClient` | リッスンと接続。接続1本ごとのBeaconで、制御メッセージを運ぶ |
| `FTrueP2PNetDriverHooks` | NetDriverのオーバーライドの共通の実装 |
| `UTrueP2PIpNetDriver`、`UTrueP2PIpConnection` | IPのNetDriverとNetConnection |
| `UTrueP2PPackageMap` | Actorへの参照を解決するPackageMap |
| `FTrueP2PLedger` | どのActorがどのピアのものかの記録 |
| `ITrueP2PConnector`、`UTrueP2PIpConnector` | コネクターのインターフェースと、IPの実装 |
| `ITrueP2PAuthorityListener` | オーナーの交代を知りたいActorが実装する、任意のインターフェース |
| `ATrueP2PLatencyProbe` | レイテンシ計測用のActor |
| `UTrueP2PSettings` | Project Settings。範囲外の値は、起動時にエラーを記録してデフォルトに戻す |

`UTrueP2PSubsystem`はAPIが多いため、クラスは1つのまま、実装のファイルを役割ごとに分けています。

| ファイル | 役割 |
|---|---|
| `TrueP2PSubsystem.cpp` | API、ステート、`TrueP2PCore`の出力の実行 |
| `TrueP2PSubsystemLinks.cpp` | リッスンと接続 |
| `TrueP2PSubsystemActors.cpp` | ActorのNetDriverへの登録と`FTrueP2PLedger` |
| `TrueP2PSubsystemHandover.cpp` | Authorityの引き継ぎ |
| `TrueP2PSubsystemReferences.cpp` | Actorへの参照の解決 |
| `TrueP2PSubsystemMeasure.cpp` | 計測 |

GameInstance Subsystemとして実装したのは、マップを移動しても破棄されないためです。  
エンジンはマップを移動すると、そのワールドのNetDriverをすべて破棄します。  
そのため、`UTrueP2PSubsystem`がメンバーリストと自分のIDを保持し、マップを開いた後に全ピアが再接続します。  
また、利用者が基底クラスを継承したり、GameInstanceの派生クラスを作成したりする必要もありません。

## セッションのステート

![セッションのステート遷移](diagrams/17-session-states.svg)

呼び出せるAPIはステートごとに決まっています。  
呼び出せないステートで呼んだAPIは、何もせずに`OnError`を発行します。

ステートが変わるたびに、決まった名前のログを1行出力します。

## 制御メッセージ

プラグイン自身の制御メッセージは、BeaconのActorのReliableなRPCで送信します。  
ゲームのRPCとは別の経路を使用します。

| メッセージ | 送信元と宛先 | 内容 |
|---|---|---|
| `Hello`、`Welcome`、`Reject` | 接続の最初 | プロトコルバージョン、モード、ピアの識別。拒否の理由 |
| `JoinRequest`、`JoinGrant` | 参加するピア、参加先のピア、代表ピア | 参加のリクエストと、割り当てたピアID |
| `MemberList`、`MemberListAck` | 代表ピアから全ピア | メンバーリストとそのバージョン |
| `JoinReady`、`JoinComplete` | 参加するピアと代表ピア | 全ピアとの接続完了、参加の完了 |
| `Leave` | 離脱するピアから全ピア | 離脱の通知 |
| `Visibility` | 全ピア | 自分から見えているピアの集合 |
| `Travel` | 代表ピアから全ピア | 移動先のマップと世代番号 |
| `TimeRequest`、`TimeReply` | 各ピアと代表ピア | 時刻同期 |
| `HandoverMap`、`HandoverAck` | 新しいオーナーと他のピア | 引き継ぎ時のNetGUIDのマッピング |
| `IntegrityInquiry`、`IntegrityAnswer`、`Kick` | 全ピア | 違反の照会、回答、キック |
| `IntegrityValues` | 全ピア | 照合する値 |
| `LevelVisibility` | 全ピア | 読み込んだレベル |
| `MeasureStart`、`MeasureStop` | 代表ピアから全ピア | 計測の開始と終了 |

メッセージの扱いには次のルールがあります。

- プロトコルバージョンは整数1つです。`Hello`で比較し、一致しなければ拒否します。メッセージの形式を変えたら必ず上げます
- 受信したメッセージは、すべて検証してから使います。長さ、範囲、ステートに合っているか、送信元がそのメッセージを送ってよい立場かを確認し、合わなければ破棄して決まったエラーを記録します
- 相手のピアから受信した値でクラッシュする処理は書きません。1つのピアが不正な値を送るだけで、全ピアのセッションがクラッシュするのを防ぐためです
- 配列には上限を付けます。ピアは12、名前は64文字、1メッセージは1000バイトです

## コネクター

プラグインはセッションの作成、検索、参加を行いません。  
接続方法は`ITrueP2PConnector`インターフェースとして分離しており、BlueprintでもC++でも実装できます。

| 作業 | 担当 |
|---|---|
| ロビーの作成、検索、招待、ログイン | ゲーム |
| 参加先のアドレスを1つ取得する | ゲーム。コネクターが補助する |
| ピア同士を接続する。メンバーリストと各ピアのアドレスを配布する | プラグイン |
| アドレスの文字列の形式、NetDriverの種類 | コネクター |

ゲームがプラグインに渡すのは、参加先のアドレスの文字列1つだけです。  
プラグインはこの文字列の内容を解釈せず、受け取ったまま他のピアに配布してコネクターに渡します。

| コネクター | アドレスの形式 | 用途 |
|---|---|---|
| IP | `IPアドレス:ポート` | LANと、同一PCでのテスト |
| Steam | `steam.<SteamID64>:<仮想ポート>` | Steam Datagram RelayによるNAT越え |
| EOS | ユーザーIDとソケット名の組 | シートごとにソケット名を分け、NetDriverごとに受信するチャンネルを区別する。NetDriverの実装のみで、実回線では未確認 |

新しい接続方法を追加する場合は、その方法のNetDriverを継承してオーバーライドを`FTrueP2PNetDriverHooks`に渡す派生クラスと、`ITrueP2PConnector`の実装を用意します。  
プラグイン本体を変更する必要はありません。  
インターフェースにはバージョン番号があるため、後から関数を追加しても、古いコネクターはそのまま動作します。

Steamのコネクターには制約があります。  
SteamSocketsのNetDriverではNetConnectionのクラスを差し替えられないため、PackageMapはNetDriverが受信の前に差し替えています。  
同じ理由で、受信中のNetConnectionを特定できるのは、NetConnectionが1本のNetDriverだけです。  
そのためSteamでは、3人以上のセッションで`GetRpcSender`が無効なIDを返します。

## スレッド

すべての処理をゲームスレッドで実行します。  
他のスレッドからUObjectにはアクセスしません。

詳しい設計は[spec/architecture.md](spec/architecture.md)を参照してください。
