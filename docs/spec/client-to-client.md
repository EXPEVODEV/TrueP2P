# Client to Clientの設計

プロトコル全体の設計は[core.md](core.md)にあります。  
この文書は、Client to Clientモードを、エンジンのどの関数でどう実現するかまで説明します。  
行番号はUE 5.7.4の`Engine\`からの相対です。

各項目に、根拠の種類を示す印を付けています。

| 印 | 意味 |
|---|---|
| 検証済み | テストで動作を確認した |
| ソースの読解のみ | エンジンのソースを読んで確認した。後ろに、根拠にしたソースの場所を示す |

## 1. 基本の考え方

通常のUEにはサーバーがいて、すべてのActorのAuthorityを持ちます。  
Client to Clientにはサーバーが存在しません。  
そのため、Actorごとにオーナーとなるピアを1つ決め、オーナーがそのActorのサーバーとして動作します。

UEはこの形を最初から許しています。  
Actorが自分をサーバー側と見るかクライアント側と見るかは、Worldではなく、そのActorが属するNetDriverで決まります。  
ソースの読解のみ。`Source/Runtime/Engine/Private/Actor.cpp:5367-5383`

| Actor | 属するNetDriver | Actorから見たNet Mode | 役割 |
|---|---|---|---|
| 自分がオーナーのActor | 自分のリッスン用NetDriver | `NM_ListenServer` | Authority |
| 他のピアがオーナーのActorのレプリカ | そのオーナーへ接続するNetDriver | `NM_Client` | SimulatedProxy |

表の2行のとおりに登録されていれば、Replicated、RepNotify、Multicast、Run on Server、Run on owning Client、`HasAuthority`は、エンジンの既存の処理のまま動作します。  
プラグインが追加する処理は、大きく分けて次の3つです。

1. 届いたレプリカを、届いたNetConnectionのNetDriverへ結び付ける。3.2節
2. オーナーではないピアからのRun on Serverを、オーナーへ送る。受信側では拒否しない。4節
3. Relevancyの基準の位置を、相手のピアのビュー位置に合わせる。5節

## 2. 接続の構成

![ピア間の接続](../diagrams/11-mesh.svg)

- 各ピアはリッスンを1つ開き、他のすべてのピアへ接続を1本ずつ張る。12人なら、1ピアあたり受ける接続が11本、張る接続が11本
- リッスンと接続には、UEのOnline Beaconを使う。検証済み
- WorldのNet Modeは`NM_Standalone`のまま。GameNetDriverは作らない。検証済み

Online Beaconを使用するのは、Worldの標準の接続処理がGameNetDriverの存在を前提にしているためです。  
標準の処理はPlayerControllerを生成してログインさせますが、Beaconは独自の接続処理を持つため、Worldに影響しません。

### 2.1 クラス

| クラス | 親 | 役割 |
|---|---|---|
| `ATrueP2PPeerBeaconHost` | `AOnlineBeaconHost` | リッスン。NetDriverの定義名を差し替える |
| `ATrueP2PPeerBeaconHostObject` | `AOnlineBeaconHostObject` | 受けた接続ごとにBeaconのActorをスポーンする |
| `ATrueP2PPeerBeaconClient` | `AOnlineBeaconClient` | 接続1本ごとのBeacon。制御メッセージを運び、Relevancyの基準の位置も持つ |
| `UTrueP2PIpNetDriver` | `UIpNetDriver` | IPのコネクター用のNetDriver。3節の5つのオーバーライドを持つ |
| `UTrueP2PEOSNetDriver` | EOSのNetDriver | EOSのコネクター用。`TrueP2PEOS`モジュールに置く。コネクター本体は未実装 |

Beaconは、作成するNetDriverを定義名で選びます。  
定義名は`AOnlineBeacon::NetDriverDefinitionName`で、派生クラスから差し替えられます。  
ソースの読解のみ。`Plugins/Online/OnlineSubsystemUtils/Source/OnlineSubsystemUtils/Private/OnlineBeacon.cpp:19-25`、`Public/OnlineBeacon.h:123`

## 3. NetDriverのオーバーライド

NetDriverの派生クラスを、トランスポートごとに1つ作ります。  
オーバーライドする関数は5つで、中身はトランスポートによらず同じです。  
そのため、共通の処理を`FTrueP2PNetDriverHooks`に置き、各派生クラスはそれを呼ぶだけにします。

| オーバーライドする関数 | 内容 | 節 |
|---|---|---|
| `NotifyActorChannelOpen` | 届いたレプリカを、届いたNetConnectionのNetDriverへ結び付ける | 3.2 |
| `ProcessRemoteFunction` | オーナーではないピアのRun on Serverを、オーナーへのNetConnectionで送る | 4.1 |
| `ShouldCallRemoteFunction` | 届いたRun on Serverを、所有のチェックで拒否しない | 4.2 |
| `ShouldClientDestroyActor` | NetConnectionが閉じただけなら、`FTrueP2PLedger`にあるレプリカを残す | 7 |
| `InitBase` | NetConnectionごとのスロットリングを止め、受信中のNetConnectionを記憶するクラスにする | 4.3 |

5つとも`virtual`で公開されています。  
ソースの読解のみ。`Source/Runtime/Engine/Classes/Engine/NetDriver.h:1616, 2047, 2053`

`UTrueP2PIpConnection`は、IPのNetConnectionのクラスで、次の2つも行います。

| オーバーライドする箇所 | 内容 | 節 |
|---|---|---|
| 作成時 | Actorへの参照を解決するPackageMapを`UTrueP2PPackageMap`にする | 3.4 |
| `InitLocalConnection` | 接続先が数字のIPアドレスなら、名前解決をせずにすぐ最初のハンドシェイクを送る。名前解決を待つ間にハンドシェイクが消え、接続1本ごとに1秒待っていたため | 2 |

NetDriverの派生クラスを作らない方法は採用していません。  
`ShouldCallRemoteFunction`は受信したNetConnectionのNetDriverでしか呼び出されず、派生クラスがないと所有のチェックを変更できないためです。  
ソースの読解のみ。`Source/Runtime/Engine/Private/DataReplication.cpp:1387`

### 3.1 自分のActorを複製する側

- 自分のピアでスポーンした複製対象のActorを、自分のリッスン用NetDriverへ結び付ける。`AActor::SetNetDriverName`を使う。スポーンの後から呼んでも、WorldのReplicationの対象一覧が付け替わる
- 対象は、`bReplicates`が真で、`TrueP2P Replication`が有効なActor。スポーンの検知は`UWorld::AddOnActorSpawnedHandler`で行う
- 結び付けた後は、エンジン標準のReplicationが、リッスンに接続している全ピアへ複製する。検証済み
- PlayerControllerは結び付けない。複製すると、受信した側のローカルプレイヤーのPlayerControllerが差し替わる

ソースの読解のみ。`Actor.cpp:5390-5407`

### 3.2 レプリカを受ける側

- レプリカは、届いた時点ではデフォルトのGameNetDriverの名前を持つ。エンジンはActorのNetDriverの名前を複製しない。このままだとレプリカはStandalone扱いになり、Run on Serverが無視される。ソースの読解のみ。`Actor.cpp:5463-5476`
- `NotifyActorChannelOpen`は、ActorChannelが開いたときに、プロセスにあるすべてのNetDriverへ通知される。ソースの読解のみ。`Source/Runtime/Engine/Private/DataChannel.cpp:2870-2886`
- オーバーライドの中では、ActorChannelのNetConnectionが自分のNetDriverのものであるときだけ処理する。レプリカのNetDriverの名前を自分の名前にし、`FTrueP2PLedger`に、このActorはどのピアのもので、そのピアの側ではどのNetGUIDかを記録する

スポーンと`PostInitializeComponents`は、この通知より前に実行されます。  
その間だけ、レプリカはStandalone扱いになります。  
`BeginPlay`は通知より後なので、影響しません。  
検証済み。届いたレプリカの結び付けのログが、`BeginPlay`のログより先に出ました。

### 3.3 Ledger

各ピアは、Actorごとに次の記録を持ちます。  
クラスは`FTrueP2PLedger`です。  
Authorityの引き継ぎと、離脱したピアのActorの後始末に使います。

| 項目 | 内容 |
|---|---|
| Actor | ローカルのActorへの弱い参照 |
| オーナー | ピアID |
| オーナー側のNetGUID | レプリカを受けたActorChannelの`ActorNetGUID` |
| 種類 | 個人のActor、共有のActor |
| 離脱したときの扱い | 破棄、代表ピアへ引き継ぎ |

オーナーのピアIDと、オーナー側のNetGUIDの組が、全ピアで共通のActorの識別子になります。  
基底クラスもコンポーネントも追加せずに、全ピアが同じActorを指せます。

### 3.4 Actorへの参照

NetGUIDはNetDriverごとに割り当てられます。  
自分のActorは自分のリッスン用NetDriverで、他のピアのActorはそのピアへ接続するNetDriverで届くので、標準の形式の参照は、受信したピアの別のNetDriverでは解決できません。

- NetConnectionが参照の読み書きに使うPackageMapを、`UTrueP2PPackageMap`に差し替える。NetConnectionの`PackageMapClass`で差し替える
- 送信するNetDriverで解決できない参照は、オーナーのピアIDと、オーナー側のNetGUIDの組で書き込む。マップに置いたActorは名前で解決できるので、標準の形式のまま
- 受信した側は、オーナーが自分なら自分のリッスン用NetDriverで、他のピアならそのピアへ接続するNetDriverで、NetGUIDからローカルのActorを引く
- RPCの引数、Replicatedの変数、新しいActorの初期値のどれでも有効。参照先のActorがまだ届いていなければ空になり、後から引き直さない

検証済み。サンプルマップのBlueprintが撃たれたピアのActorを参照で送り、3ピアでヒットポイントがヒット数だけ減りました。

## 4. Run on Server

### 4.1 送信する側

オーナーではないピアが、レプリカに対してRun on Serverを呼んだときの流れです。

1. `AActor::GetFunctionCallspace`が`Remote`を返す。レプリカのNet Modeが`NM_Client`、NetRoleがSimulatedProxy、`RemoteRole`がAuthorityのため。ソースの読解のみ。`Actor.cpp:5412-5611`
2. `AActor::CallRemoteFunction`が、レプリカのNetDriverの名前と同じ名前のNetDriverの`ProcessRemoteFunction`を呼ぶ。ソースの読解のみ。`Actor.cpp:5613-5633`、`NetDriver.cpp:8201-8204`
3. 標準の`ProcessRemoteFunction`は、Actorを所有するNetConnectionを探す。他のピアのレプリカには所有するNetConnectionがないので、警告を出して破棄する。ソースの読解のみ。`NetDriver.cpp:8053-8066`
4. オーバーライドでは、関数がRun on Serverで、自分がクライアント側のNetDriverであるとき、所有するNetConnectionを探さず、`ServerConnection`を渡して`InternalProcessRemoteFunction`を呼ぶ。`InternalProcessRemoteFunction`は`protected`の`virtual`で、派生クラスから呼べる。ソースの読解のみ。`NetDriver.h:802-812`
5. それ以外の呼び出しは、親クラスの処理へそのまま渡す

検証済み。3プロセスで、各プロセスが他の2つのピアのActorのレプリカに対してRun on Serverを呼び、オーナーのピアで1回ずつ実行されました。

オーナーが自分のActorに対してRun on Serverを呼んだときは、エンジンがその場で実行します。  
サーバー側がサーバーの関数を呼んだ扱いになるためです。  
ソースの読解のみ。`Actor.cpp:5526-5532`

### 4.2 受信する側

- エンジンは、届いたRPCを実行する前に`ShouldCallRemoteFunction`を問い合わせる。標準の答えは、自分がクライアント側か、送信してきたNetConnectionがそのActorを所有しているときだけ真。ソースの読解のみ。`NetDriver.cpp:8242-8245`
- オーナーのピアでは、キャラクターを所有するのはオーナー自身のPlayerControllerなので、他のピアのNetConnectionは所有者にならず、標準では拒否される
- オーバーライドでは、関数がRun on Serverで、対象のActorで`TrueP2P Replication`が有効なら真を返す。`bIgnoreRPCs`が立っているときは、標準どおり偽
- 受信したRPCは、エンジンがオーナーのピアでそのまま実行する。検証済み

### 4.3 RPCの送信元

Run on Serverを受けた側は、どのピアが呼んだのかを知りたいことが多くあります。  
ダメージなら、撃ったピアです。

- プラグインは、RPCの実行中だけ有効な送信元を`UTrueP2PSubsystem::GetRpcSender`で返す。実行中でないときは無効なIDを返す
- 実現方法は、受信中のNetConnectionを記憶し、そのNetConnectionのBeaconのActorからピアIDを引くこと。`ShouldCallRemoteFunction`にはNetConnectionが渡されないので、`UTrueP2PIpConnection`が`ReceivedRawPacket`の間だけ自分を受信中のNetConnectionとして記憶する。RPCの実行はこの呼び出しの中で続くので、取り違えは起きない
- Steamでは、リッスン用のNetDriverにNetConnectionが複数あるとき、`GetRpcSender`は無効なIDを返す
- 引数に自分のIDを入れて送る書き方は勧めない。偽装できるため

検証済み。RPCを呼んだピアのシートがすべて一致しました。

## 5. Relevancy

エンジンは、Actorを相手に送るかどうかを、相手のビュー位置からの距離で決めます。  
BeaconのNetConnectionにはPlayerControllerがないので、ビュー位置はBeaconのActorの位置になります。  
ソースの読解のみ。`NetDriver.cpp:4916-4936`

そのままではBeaconのActorが原点にあるため、原点から150mより遠いActorが相手に届きません。

対策として、リッスンする側は、受けたNetConnectionごとのBeaconのActorを、相手のビュー位置へ移動します。  
相手のビュー位置は、相手のピアが自分のBeaconのActorのUnreliableなRPCで、毎秒10回送ります。  
BeaconのActorには、位置を持たせるためのコンポーネントを付けます。

- エンジン標準の距離の判定が、相手の実際の位置を基準に動く。`bAlwaysRelevant`や`NetCullDistanceSquared`など、ゲームが設定した値もそのまま有効
- BeaconのActorを動かしても、ゲームには見えない。コリジョンも描画も持たない

検証済み。原点から300m離れた場所の3ピアのPawnとPlayerStateが、全ピアのWorldにレプリカとして現れました。

サブレベルについては次のとおりです。  
Beaconの接続は、永続レベルしか見えていると登録しません。  
そこで、各ピアは自分が読み込んだレベルを相手に知らせ、受信した側が`UNetConnection::UpdateLevelVisibility`を呼びます。

- レベルの名前は、PIEの接頭辞`UEDPIE_数字_`を除いて送る。受信した側は、ローカルのレベルと突き合わせ、ローカルのレベルの名前で登録する
- World Partitionのセルは、画面ごとに自分の周りだけを読み込む。相手から見えているセルをローカルでまだ読み込んでいなければ、覚えておき、ローカルで読み込んだときに登録する
- 検証済み。保存していないWorld Partitionのマップで3ピアをPIEで起動し、レベルの可視性の警告もプラグインのエラーも出なかった

## 6. Actorごとのオーナー

WorldがStandaloneなので、各ピアのGameModeは、シングルプレイのゲームと同じように、自分のPlayerController、PlayerState、Pawn、GameStateをスポーンします。  
プラグインはこれを次のように扱います。

| Actor | 扱い | 確かさ |
|---|---|---|
| 自分のPawn、PlayerState | 自分のリッスン用NetDriverへ結び付けて複製する。他のピアにレプリカが現れる | 検証済み |
| 自分が実行中にスポーンしたActor | 同じ | 検証済み |
| 自分のPlayerController | 複製しない | ソースの読解のみ |
| GameMode | 複製しない。全ピアがローカルに持つ | ソースの読解のみ |
| GameState | 代表ピアのものを複製する。6.1節 | 検証済み |
| マップに配置したActor | 代表ピアのものを複製する。6.2節 | 検証済み |

PlayerStateのレプリカは、受信したピアのGameStateの`PlayerArray`に自動で入ります。  
エンジンが、PlayerStateの初期化とGameStateの初期化の両方で登録するためです。  
ソースの読解のみ。`Source/Runtime/Engine/Private/GameStateBase.cpp:54-75`

`PlayerId`は使いません。  
各ピアが同じ番号から割り当てるので、重なるためです。  
ピアの区別には、プラグインのピアIDを使います。  
`UTrueP2PSubsystem::GetPeerIdOf(Actor)`で、Actorのオーナーのピアを引けます。

### 6.1 GameState

- 代表ピアは、自分のGameStateをリッスン用NetDriverへ結び付けて複製する
- 代表ピアではないピアには、ローカルでスポーンしたGameStateと、代表ピアから届いたレプリカの2つができる。エンジンは、GameStateが初期化されるたびに`World->SetGameState`を呼ぶので、後から届いたレプリカがWorldのGameStateになる。ソースの読解のみ。`GameStateBase.cpp:58-59`
- 代表ピアではないピアのローカルのGameStateは、レプリカが届いた時点でプラグインが破棄する。破棄の前に、ローカルのGameModeの`GameState`の参照をレプリカへ付け替える
- 検証済み。代表ピアではないピアのWorldのGameStateが代表ピアのレプリカに替わり、代表ピアが書いた値が届いた。`PlayerArray`は3人

### 6.2 マップに配置したActor

- マップに配置したActorは、全ピアのローカルに同じ名前で存在する。名前で特定できるので、代表ピアから複製された値は、エンジンがローカルの同じActorに当てる。追加の仕組みは要らない
- そのままでは、全ピアが自分をオーナーだと判断する。たとえば`BeginPlay`で`HasAuthority`を確認して敵をスポーンする処理があると、敵が人数分スポーンされる
- 対策として、セッションに参加した状態でマップを開いたとき、代表ピアではないピアは、Actorの初期化が終わって`BeginPlay`が始まる前に、対象のActorのNetRoleをSimulatedProxyへ下げる。タイミングは`FWorldDelegates::OnWorldInitializedActors`
- このため、ゲームのマップは、セッションに参加してから`TravelToMap`で開く。8節
- セッションに参加した時点で開いていたマップでは、`BeginPlay`が先に実行し終えている。そのマップに配置したActorの`BeginPlay`は、全ピアでオーナーとして実行された後になる。参加前に開くマップには、オーナーだけが行う処理を置かない。[usage.md](usage.md)を参照

### 6.3 代表ピアではないピアのGameMode

GameModeは複製されないので、全ピアのローカルで動きます。  
プレイヤーのスポーンのような、各ピアが自分のActorを作る処理は、全ピアで動いてかまいません。  
ゲームの進行は、代表ピアだけが行います。

- ゲームの進行は、GameStateかマップに配置したActorに書くことを勧める。`HasAuthority`が代表ピアでだけ真になるので、通常のUEと同じ書き方で1つのピアだけが進める
- GameModeに書く場合は、`IsRepresentative`で囲む
- プラグインがGameModeの処理を自動で止めることはしない。止める範囲をプラグインが決められないため

## 7. Authorityの引き継ぎ

引き継ぎが起きる場面は次の2つです。

- 代表ピアが離脱して、共有のActorのオーナーが替わるとき
- 個人のActorを「離脱したら代表ピアへ引き継ぐ」設定にしていて、オーナーが離脱したとき

NetConnectionが閉じても、届いていたレプリカは破棄しません。  
`FTrueP2PLedger`を見て、プラグインが後始末をします。  
`ShouldClientDestroyActor`をオーバーライドし、受信したパケットの処理の外で呼ばれたとき、または現在のオーナーではないピアのNetConnectionから閉じられたときは、`FTrueP2PLedger`にあるレプリカを残します。  
NetConnection自体の後始末でも、閉じた理由は破棄になるため、理由では見分けません。  
ソースの読解のみ。`NetDriver.h:2050`、`DataChannel.cpp:2322, 2701`、`NetConnection.cpp`の`UNetConnection::CleanUp`  
検証済み。代表ピアのプロセスが離脱した後も、レプリカが残りました。

手順です。  
新しいオーナーをN、他のピアをCとします。

1. 全ピアが、`FTrueP2PLedger`から引き継ぐActorの一覧を作る。一覧は全ピアで同じになる
2. Nは、ローカルのレプリカのNetRoleをAuthorityへ上げ、自分のリッスン用NetDriverへ結び付ける。ただし、まだ複製を始めない
3. Nは、Actorごとに、自分のリッスン用NetDriverでのNetGUIDを先に割り当て、元の名前から新しいNetGUIDへのマッピングを、BeaconのActorのReliableなRPCで全ピアへ送る。元の名前は、3.3節の、元のオーナーのピアIDとNetGUIDの組
4. Cは、マッピングを受け取ったら、Nへの接続のNetGUIDのキャッシュに、新しいNetGUIDとローカルのActorの組を登録し、受け取ったことをNへ返す。`FNetGUIDCache::RegisterNetGUID_Client`は公開されている。ソースの読解のみ。`Source/Runtime/Engine/Classes/Engine/PackageMapClient.h:232`
5. Nは、Cから返信が来たら、そのCへ向けて複製を始める
6. Cでは、Nから届いたActorChannelが、登録済みのローカルのActorに結び付く。エンジンは、届いたNetGUIDのActorがローカルにあれば、スポーンしない。ソースの読解のみ。`Source/Runtime/Engine/Private/PackageMapClient.cpp:491-560`
7. ローカルのActorはそのまま続く。`BeginPlay`は再び呼ばれない

マップに配置したActorは名前で特定できるので、3から5は不要です。  
Nは、NetRoleを上げて複製を始めるだけです。

引き継ぎを、Actor自身が知るための関数も用意しています。  
インターフェース`ITrueP2PAuthorityListener`の`OnAuthorityChanged`です。  
Blueprintでも実装できます。  
新しいオーナーのピアで、NetRoleを上げた直後に呼ばれます。

引き継ぎで失われるものがあります。  
Replicatedではない変数、動いていたタイマー、AIControllerです。  
新しいオーナーのローカルには、複製されていた値しかないためです。  
そのため、ゲーム側の書き方として次の2つを決めています。

- 引き継ぎで失われると困る値はReplicatedにする
- 終了時刻は、タイマーではなく、全ピアで共有している時刻の値で持つ。`OnAuthorityChanged`で残り時間からタイマーを掛け直す

検証済み。代表ピアが離脱した後、次の代表ピアがマップに配置したActorとGameStateを引き継ぎ、他のピアで同じActorのまま`BeginPlay`が再び呼ばれず、新しい代表ピアが書いた値が届きました。  
GameStateは実行中にスポーンしたActorなので、3から5のマッピングの手順を通りました。

## 8. 参加、離脱、マップ移動

### 8.1 ピアID

- ピアIDは、最初のピアが0で、参加の順に代表ピアが1ずつ増やして割り当てる。離脱したピアのIDは再利用しない
- 代表ピアは、メンバーリストを持つ。項目は、ピアID、参加先のアドレス、参加した順番。メンバーリストにはバージョン番号があり、変わるたびに1増える
- メンバーリストは、BeaconのActorのReliableなRPCで全ピアへ配布する。全ピアが同じバージョンのメンバーリストを持ったことを、返信で確かめる

### 8.2 参加の手順

![参加の手順](../diagrams/14-join.svg)

- 参加先のピアは、代表ピアでなくてよい。リクエストを代表ピアへ回す
- 全ピアと接続した時点で、各オーナーから現在の状態が届く。エンジンのReplicationは、新しい接続へ現在の値を送る。過去のRPCは届かない
- 参加の完了で、全ピアが`OnPeerJoined`を受け取る。参加したピアは`OnSessionReady`を受け取る
- 決まった時間のうちに全ピアと接続できなければ、参加は失敗する。代表ピアはそのピアを外したバージョンのメンバーリストを配布し、参加するピアは`OnError`と`OnSessionEnded`を受け取る。時間のデフォルトは20秒
- 満員のとき、プロトコルバージョンが合わないとき、プラグインのモードが合わないときは、ハンドシェイクの時点で拒否する

### 8.3 離脱

- `LeaveSession`を呼んだピアは、離脱の通知を全ピアへ送ってから接続を閉じる
- 通知なしに接続が切れた場合は、9節の監視で検知する
- 離脱したピアのActorは、`FTrueP2PLedger`の「離脱したときの扱い」に従う。破棄するActorは、`OnPeerLeft`を発行した後に破棄する
- 離脱したのが代表ピアなら、次の代表ピアが7節の引き継ぎを行い、全ピアが`OnRepresentativeChanged`を受け取る

### 8.4 マップ移動

エンジンは、マップを移動すると、そのWorldのNetDriverをすべて破棄します。  
接続はマップをまたげません。

- 呼び出す関数は`UTrueP2PSubsystem::TravelToMap`。シグネチャは`TravelToMap(Map, Options)`の2引数。呼べるのは代表ピアだけ
- 代表ピアは、移動先と世代番号を全ピアへ送る。全ピアが同じマップをローカルで開く
- `UTrueP2PSubsystem`はGameInstance Subsystemなので、マップをまたいで残る。メンバーリストと自分のIDを持ち越し、マップを開いた後に、全ピアが再接続する
- 全ピアと再接続できたら、`OnSessionReady`を発行する
- マップをまたいで持ち越したい値は、ゲームがGameInstanceに持つ。PlayerStateの値は持ち越されない
- 移動の通知は、参加の済んだピアにしか届かない。代表ピアは、参加の完了の通知に、最後に移動したマップと世代番号を入れる。参加の途中だったピアと、移動した後に参加したピアは、それを受けて同じマップへ移動する
- ピアIDをもらう前のピアは、代表ピアが移動して参加先が閉じても、5秒の間は再接続を試みて参加を続ける
- 代表ピアは、再接続したピアへ現在のメンバーリストを送り直す。移動の間に失われた受信確認を取り戻すため

検証済み。4プロセスで、移動と同じころに参加したピアと、移動した後に参加したピアも、ゲームのマップでそろいました。

移動した後に参加したピアが、1つのピアだけで代表ピアのマップへ移動する間は、接続がすべて閉じます。  
他のピアは、参加の完了の通知から参加のタイムアウトの時間が過ぎるまで、そのピアを見えているピアとして扱い、ネットワーク分断の判断で外しません。  
マップを開くのにネットワーク分断の猶予より長くかかっても、戻ってきたら全ピアがそろいます。

## 9. 切断とネットワーク分断

### 9.1 監視

- 各ピアは、接続ごとに、相手のピアから最後に何かを受信した時刻を見る。決まった時間を過ぎたら、その相手のピアを見えないものとする。時間のデフォルトは4秒
- 見えないピアができたら、自分から見えているピアの集合を全ピアへ送る

### 9.2 継続するピアの決め方

基準は、最後に全ピアで確かめたバージョンのメンバーリストです。

1. 各ピアは、他のピアから届いた見えているピアの集合と自分の集合から、互いに全員が見えている最大のグループを求める
2. 自分がそのグループに入っていて、グループの人数がメンバーリストの過半数なら継続する
3. ちょうど半数のときは、参加が一番古いピアを含む側が継続する
4. 継続できないピアは、`OnSessionEnded`を理由`Isolated`で受け取る
5. 継続する側は、外れたピアをメンバーリストから除いた新しいバージョンを作り、8.3節の離脱として扱う

代表ピアが外れた場合は、継続する側の中で参加が一番古いピアが次の代表ピアになります。  
代表ピアを名乗ってよいのは、2か3を満たしたピアだけです。  
この条件により、代表ピアが同時に2人存在することはありません。

判断には猶予を置きます。  
見えないピアができてから、決まった時間だけ集合の報告を集め、それから1から5を行います。  
時間のデフォルトは2秒です。

自分が外れる結果になり、見えないピアの最後の報告がまだ自分を見えているピアに入れているときは、その報告は見えなくなる前のものです。  
そのため、他のピアが気づくまで待ちます。  
離脱したピアの古い報告で、残ったピアが外れないようにするためです。

### 9.3 1組だけが切れたとき

ピアAとピアBの間だけが切れ、他は全員と接続している場合です。  
9.2節の1で、最大のグループにAとBの両方は入れません。  
グループの大きさが同じになるときは、参加が古い方を残します。  
残らなかった方は、`Isolated`で外れます。

## 10. 時刻同期

- 全ピアで共有する時刻は、代表ピアの時計を基準にする
- 各ピアは、代表ピアとのBeaconで、決まった間隔ごとに時刻を問い合わせる。往復時間の半分を引いて、代表ピアの時刻を推定する。間隔のデフォルトは2秒
- 直近8回のうち、往復時間が最も短かった回の推定値を採用する。回線のジッターの影響を最も受けていない回だから
- 推定値が変わっても、時刻を飛ばさない。1秒あたり最大5%の速さで、新しい推定値へ近づける。差が1秒を超えたときだけ、その場で合わせる
- 代表ピアが替わったら、新しい代表ピアは自分の推定した値から続ける。他のピアは、新しい代表ピアに合わせ直す

## 11. 回線の量

12人で、1ピアが持つActorの状態が1回あたり100バイト、毎秒30回送る場合を考えます。

- 1ピアの送信は、100バイト×30回×11ピアで、毎秒33KB
- 1ピアの受信も、同じく毎秒33KB

更新の頻度は、Actorごとの`NetUpdateFrequency`で決まります。  
プラグインは値を変えません。

プラグインが足すNetDriverは、1ピアあたりリッスン1つと接続11本の、合わせて12個です。  
それぞれが毎フレーム処理を実行します。  
負荷は12プロセスで測ります。

## 12. 押し合いと物理

- 自分のキャラクターは、Listen Serverのホストのキャラクターと同じ経路で動く。入力の遅れがない
- 他のピアのキャラクターはレプリカなので、体でぶつかっても動かない
- 他のピアのキャラクターを動かしたいときは、そのキャラクターに対してRun on Serverを呼び、相手のピアで動かしてもらう

## 13. 診断

- コンソールコマンド`TrueP2P.Status`。メンバーリスト、代表ピア、接続ごとの往復時間とパケットロス、`FTrueP2PLedger`の件数を出力する
- コンソールコマンド`TrueP2P.Disconnect <ピアID>`。その相手のピアとの接続だけを切る。9節の動作を確かめるためのもので、Shippingビルドには入れない
- ログのカテゴリーは`LogTrueP2P`。イベントごとに決まった名前の1行を出力する
