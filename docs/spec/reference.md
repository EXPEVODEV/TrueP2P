# API、エラー、設定、ログの一覧

プラグインが公開しているAPI、エラー、設定、ログ、コンソールコマンドの一覧です。

## 1. API

`UTrueP2PSubsystem`はGameInstance Subsystemです。  
すべてBlueprintから呼び出せます。

### 1.1 関数

ステートは[architecture.md](architecture.md)の5節にあります。  
呼べないステートで呼ぶと、何もせずに`OnError`で`WrongState`を出します。  
戻り値は`bool`で、受け付けたら`true`を返します。  
結果は後からイベントで届きます。

| 関数 | 呼べるステート | 呼べるピア | 成功すると | 失敗すると |
|---|---|---|---|---|
| `StartSession(Mode, Connector)` | Idle | 全ピア | `OnSessionReady` | `OnError`、`OnSessionEnded` |
| `JoinSession(Mode, Connector, Address)` | Idle | 全ピア | `OnSessionReady` | `OnError`、`OnSessionEnded` |
| `LeaveSession()` | Idle以外 | 全ピア | 理由`Left`の`OnSessionEnded` | 失敗しない |
| `TravelToMap(Map, Options)` | Ready | 代表ピア | 全ピアで`OnSessionReady` | `OnError` |
| `ReportViolation(PeerId, Kind)` | Ready | 全ピア | 戻り値のみ | `OnError` |
| `ReportValid(PeerId, Kind)` | Ready | 全ピア | 戻り値のみ | `OnError` |
| `SubmitIntegrityValue(Name, Value)` | Ready | 全ピア | 戻り値のみ | `OnError` |
| `StartMeasurement(DurationSeconds)` | Ready | 代表ピア | 終了時に`OnMeasurementFinished` | `OnError` |
| `StopMeasurement()` | Ready | 代表ピア | `OnMeasurementFinished` | `OnError` |

引数のルールは次のとおりです。

- `Mode`に`Off`は渡せない
- `Connector`が無効なら`InvalidArgument`
- `Address`は、空か256文字を超えると`InvalidArgument`
- `Kind`と`Name`は、空か64文字を超えると`InvalidArgument`
- `Value`は64ビットの整数

### 1.2 問い合わせ

いつ呼んでもかまいません。  
セッションに入っていないときの戻り値も決まっています。

| 関数 | 戻り値 | セッションに入っていないとき |
|---|---|---|
| `GetNetMode()` | 現在のモード | `Off` |
| `GetSessionState()` | 現在のステート | `Idle` |
| `IsRepresentative()` | 自分が代表ピアか | `false` |
| `GetLocalPeerId()` | 自分のピアID | 無効なID |
| `GetRepresentativePeerId()` | 代表ピアのID | 無効なID |
| `GetPeers()` | メンバーリストのピアID。参加順 | 空 |
| `GetPeerIdOf(Actor)` | そのActorのオーナーのピアID | 無効なID |
| `GetRpcSender()` | ほかのピアから届いて実行中の`Run on Server`を呼んだピアのID。オーナー自身が呼び出してその場で実行されたときは、受信したNetConnectionが無いので無効なIDを返す。Steamでは、リッスン用のNetDriverにNetConnectionが複数あると無効なIDを返す | 無効なID |
| `GetSharedTimeSeconds()` | 全ピアで揃えた時刻 | ローカルの時刻 |
| `GetPingMs(PeerId)` | そのピアとの往復時間 | 負の値 |

ピアIDの型は`FTrueP2PPeerId`です。  
中身は32ビットの整数1つで、無効なIDは`-1`です。

### 1.3 イベント

| イベント | いつ | 引数 |
|---|---|---|
| `OnSessionReady` | セッションの準備ができた。最初のピアはリッスンを開いた時点、参加するピアは全ピアと接続した時点、マップ移動の後は全ピアと再接続した時点。Actorの現在の値は、この後にReplicationで届く。ゲームの開始に必要な値が届いたかは、ゲーム側で確認する | なし |
| `OnPeerJoined` | ピアの参加が完了した | ピアID |
| `OnPeerLeft` | ピアが離脱した。そのピアのActorを破棄する前 | ピアID、理由 |
| `OnPeerKicked` | ピアが違反でキックされた | ピアID、`Kind` |
| `OnRepresentativeChanged` | 代表ピアが交代した | 前のピア、新しいピア |
| `OnIntegrityInquiryRejected` | 自分の報告が支持されなかった | ピアID、`Kind` |
| `OnMeasurementFinished` | 計測が終わった | 要約 |
| `OnSessionEnded` | 自分がセッションから外れた | 理由 |
| `OnError` | 失敗が起きた | エラー |

`OnSessionEnded`の理由は、`Left`、`Isolated`、`Kicked`、`IntegrityFailure`、`JoinFailed`、`ConnectionLost`です。

`OnPeerLeft`の理由は、`Left`、`Timeout`、`Isolated`、`Kicked`です。

### 1.4 ゲームが実装する任意のインターフェース

| インターフェース | 関数 | 用途 |
|---|---|---|
| `ITrueP2PConnector` | [connector.md](connector.md)の2節 | 接続手段 |
| `ITrueP2PAuthorityListener` | `OnAuthorityChanged(bHasAuthority)` | オーナーの交代をActorが知る |

## 2. エラー

すべての失敗は`OnError`で通知されます。  
`FTrueP2PError`は、番号、名前、説明の文、関係するピアのIDを持ちます。  
同じ内容を、ログにも`TRUEP2P_ERROR`の1行で出力します。

| 名前 | 場面 | セッションへの影響 | やり直せるか |
|---|---|---|---|
| `WrongState` | 呼べないステートでAPIを呼んだ | 変わらない | ステートが合えば可能 |
| `NotRepresentative` | 代表ピア専用のAPIを、ほかのピアが呼んだ | 変わらない | 不可 |
| `InvalidArgument` | 引数がルールに合わない | 変わらない | 引数を直せば可能 |
| `ListenFailed` | リッスンを開始できなかった | セッションに入れない | ポートを変えれば可能 |
| `ConnectFailed` | 参加先のアドレスに接続できなかった | セッションに入れない | 可能 |
| `VersionMismatch` | プロトコルバージョンが合わない | セッションに入れない | 不可 |
| `ModeMismatch` | モードが合わない | セッションに入れない | モードを合わせれば可能 |
| `SessionFull` | `MaxPlayers`の人数を超える | セッションに入れない | 空きができれば可能 |
| `Banned` | そのセッションでキックされたピアが戻ろうとした | セッションに入れない | 不可 |
| `MeshIncomplete` | 制限時間内に全ピアと接続できなかった | セッションに入れない | 可能 |
| `PeerTimeout` | 相手のピアからの受信が途絶えた | そのピアの離脱として続く | 自動 |
| `BadMessage` | 相手のピアから届いたメッセージが検証を通らなかった | そのメッセージを捨てて続く | 自動 |
| `HandoverFailed` | Authorityの引き継ぎで、相手のピアから返事が来なかった | そのピアの離脱として続く | 自動 |
| `TravelFailed` | マップを開けなかった | 自分がセッションから外れる | 可能 |
| `ConnectorError` | コネクターが失敗を返した | 場面による | 場面による |
| `SettingOutOfRange` | 設定が範囲外 | デフォルトの値で続く | 設定を直せば可能 |

## 3. 設定

`UTrueP2PSettings`はProject Settingsです。  
範囲外の値は、起動時に`SettingOutOfRange`を出してデフォルトに戻します。

| 項目 | 型 | デフォルト | 範囲 |
|---|---|---|---|
| `MaxPlayers` | 整数 | 12 | 2から12 |
| `IpBasePort` | 整数 | 7790 | 1024から65519 |
| `JoinTimeoutSeconds` | 秒 | 20 | 5から120 |
| `PeerTimeoutSeconds` | 秒 | 4 | 1から30 |
| `PartitionGraceSeconds` | 秒 | 2 | 0.5から10 |
| `TimeSyncIntervalSeconds` | 秒 | 2 | 0.5から30 |
| `DepartedActorPolicy` | 列挙 | `Destroy` | `Destroy`、`RepresentativeTakesOver` |
| `DepartedActorPolicyOverrides` | クラスごとの上書き | 空 | |
| `IntegrityThreshold` | 整数 | 5 | 2から100 |
| `IntegrityGraceSeconds` | 秒 | 60 | 0から600 |
| `IntegrityAnswerSeconds` | 秒 | 2 | 1から10 |
| `IntegrityInquiryIntervalSeconds` | 秒 | 30 | 5から600 |
| `IntegrityValueIntervalSeconds` | 秒 | 5 | 1から60 |

エディタ設定の`UTrueP2PEditorSettings`には、`PlayNetMode`と`bAutoConnectInPIE`があります。  
詳細は[editor.md](editor.md)を参照してください。

## 4. ログ

カテゴリは`LogTrueP2P`です。  
イベントごとに、決まった名前で始まる1行を出力します。  
名前は一度決めたら変更しません。

| 名前 | いつ |
|---|---|
| `TRUEP2P_STATE` | ステートが変わった。前と後 |
| `TRUEP2P_LISTEN` | リッスンを開始した。ポート |
| `TRUEP2P_CONNECT`、`TRUEP2P_CONNECTED`、`TRUEP2P_DISCONNECTED` | 接続の試行、成功、切断。相手のピア |
| `TRUEP2P_STEAM` | Steamのコネクターの診断。リッスン、接続先、接続の状態、受けた相手のピア。`step=`で種類を分ける。Steamのコネクターを使うときだけ |
| `TRUEP2P_MEMBERS` | メンバーリストが変わった。バージョンと内容 |
| `TRUEP2P_READY` | 全ピアと接続した |
| `TRUEP2P_REPRESENTATIVE` | 代表ピアが交代した |
| `TRUEP2P_BIND` | Actorをバインドした。Actor、オーナー、置き換えた古いレプリカ。再接続で同じActorが送り直されたときだけ、古いレプリカの名前が入る |
| `TRUEP2P_REFERENCE_UNRESOLVED` | ほかのピアのActorへの参照が届いたが、そのActorがまだローカルに無く、空にした。オーナー、オーナー側のNetGUID。Verbose |
| `TRUEP2P_HANDOVER` | Authorityを引き継いだ。Actor、前のオーナー、新しいオーナー |
| `TRUEP2P_PARTITION` | 分断を判定した。続けるピア、外れるピア |
| `TRUEP2P_INTEGRITY` | 照会、回答、決定、キック |
| `TRUEP2P_MEASURE` | 計測の要約 |
| `TRUEP2P_ERROR` | エラー。名前と相手のピア |

重さのルールは次のとおりです。

- `Error`は、セッションを続けられないとき、またはAPIが失敗したとき
- `Warning`は、相手のピアや回線のせいで何かを捨てたとき
- `Display`は、上の表のイベント
- `Verbose`は、毎秒より多く出るもの

Shippingビルドでは、`Display`以上を残します。

`TRUEP2P_STEAM`の行にはSteamIDが、`TRUEP2P_MEASURE`の行にはCSVの絶対パスが含まれます。  
ログを公開の場に貼るときは注意してください。

## 5. コンソールコマンド

| コマンド | 内容 | Shippingビルド |
|---|---|---|
| `TrueP2P.Status` | ステート、モード、自分のピアID、代表ピア、Ledgerの件数、フレームごとの処理時間、ピアごとの往復時間とパケットロス | 入る |
| `TrueP2P.Measure.Start <秒>`、`TrueP2P.Measure.Stop` | 計測 | 入る |
| `TrueP2P.Disconnect <ピアID>` | そのピアとの接続だけを切る。テスト用 | 入らない |
| `TrueP2P.FakeViolation <ピアID> <Kind>` | 違反の報告を1回出す。テスト用 | 入らない |
