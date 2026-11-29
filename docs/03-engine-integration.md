# エンジンへの統合

TrueP2Pはエンジンのソースを変更せず、公開されている仮想関数のオーバーライドと、公開されている登録用のAPIだけを使用しています。  
このドキュメントでは、どの関数で何をオーバーライドし、標準の動作と何が違うかを説明します。  
エンジンの関数名とファイル名はUE 5.7.4のものです。

## NetDriverとNetRole

UEのActorが自分をサーバー側と見るかクライアント側と見るかは、ワールドのNet Modeではなく、そのActorが属するNetDriverで決まります。  
該当するのは`Actor.cpp`の`AActor::InternalGetNetMode`です。

| Actor | 属するNetDriver | Actorから見たNet Mode | NetRole |
|---|---|---|---|
| 自分がオーナーのActor | 自分のリッスン用NetDriver | `NM_ListenServer` | Authority |
| 他のピアがオーナーのActorのレプリカ | そのオーナーへ接続するNetDriver | `NM_Client` | SimulatedProxy |

この2つの登録によって、`Replicated`、RepNotify、`Multicast`、`Run on Server`、`HasAuthority`はエンジンの既存の処理のまま動作します。  
ワールドのNet Modeは`NM_Standalone`のままです。

![ピア間の接続](diagrams/11-mesh.svg)

リッスンと接続にはUEのOnline Beaconを使っています。  
Online Beaconは、ゲームのワールドとは別に接続を張るための、エンジン標準の機能です。  
ワールドの標準の接続処理はPlayerControllerを生成してログインさせますが、Beaconは独自の接続処理を持つため、ワールドに影響しません。

## オーバーライドした5か所

![オーバーライドした5つの関数](diagrams/12-engine-hooks.svg)

| 関数 | 標準の動作 | オーバーライドの内容 | 実装 |
|---|---|---|---|
| `NotifyActorChannelOpen` | レプリカはデフォルトのNetDriverの名前を持つ。エンジンはNetDriverの名前を複製しないので、レプリカはStandalone扱いになり、`Run on Server`が無視される | 届いたレプリカのNetDriverの名前を、届いたNetConnectionのNetDriverにする。`FTrueP2PLedger`にオーナーとNetGUIDを記録する | `FTrueP2PNetDriverHooks::NotifyActorChannelOpen` |
| `ProcessRemoteFunction` | Actorを所有するNetConnectionを探す。他のピアのレプリカにはないので、警告を出して破棄する | 関数が`Run on Server`で、所有するNetConnectionがないとき、オーナーへのNetConnectionで送信する | `FTrueP2PNetDriverHooks::ShouldSendToServerConnection` |
| `ShouldCallRemoteFunction` | 送信してきたNetConnectionがそのActorを所有しているときだけ通す | プラグインが複製しているActorの`Run on Server`は、所有のチェックで拒否しない | `FTrueP2PNetDriverHooks::ShouldCallRemoteFunction` |
| `ShouldClientDestroyActor` | NetConnectionが閉じると、そのNetConnectionで届いていたレプリカを破棄する | パケットの受信処理の外で呼ばれたとき、または現在のオーナーではないピアのNetConnectionから閉じられたときは、`FTrueP2PLedger`にあるレプリカを残す | `FTrueP2PNetDriverHooks::ShouldClientDestroyActor` |
| `InitBase` | NetConnectionを順番に回してスロットリングする。リッスンのポートが使用中なら、512個先まで自動で試す | スロットリングを止める。ポートの再試行はプラグインが16回で打ち切る。NetConnectionのクラスを、受信中のNetConnectionを記憶する派生クラスにする | `UTrueP2PIpNetDriver::InitBase` |

オーバーライドの処理は`FTrueP2PNetDriverHooks`にまとめています。  
IP、Steam、EOSのNetDriverの派生クラスは、この関数を呼び出すだけです。  
そのため、トランスポートを追加するときに判定の処理をコピーする必要はありません。

```cpp
// Plugins/TrueP2P/Source/TrueP2P/Private/TrueP2PIpNetDriver.cpp
void UTrueP2PIpNetDriver::ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject)
{
	if (FTrueP2PNetDriverHooks::ShouldSendToServerConnection(this, Actor, Function))
	{
		InternalProcessRemoteFunction(Actor, SubObject, ServerConnection, Function, Parameters, OutParms, Stack, false);
		return;
	}
	Super::ProcessRemoteFunction(Actor, Function, Parameters, OutParms, Stack, SubObject);
}
```

NetDriverの派生クラスを作らない方法は採用していません。  
`ShouldCallRemoteFunction`は受信したNetConnectionのNetDriverでしか呼び出されず、派生クラスがないと所有のチェックを変更できないためです。

## Run on Serverの経路

![Run on Serverがオーナーに届くまで](diagrams/13-run-on-server.svg)

1. オーナーではないピアが、レプリカに対して`Run on Server`を呼び出します。レプリカのNet Modeは`NM_Client`なので、`AActor::GetFunctionCallspace`が`Remote`を返します。
2. `AActor::CallRemoteFunction`が、レプリカのNetDriverの`ProcessRemoteFunction`を呼び出します。オーバーライドが、オーナーへのNetConnectionで送信します。
3. オーナーのピアで、オーバーライドした`ShouldCallRemoteFunction`が所有のチェックを通します。
4. エンジンが、オーナーのピアでそのまま実行します。

オーナーが自分のActorに対して`Run on Server`を呼び出したときは、エンジンがその場で実行します。  
サーバー側がサーバーの関数を呼んだ扱いになるため、通信の往復は発生しません。

### RPCの送信元

RPCを受けた側は、どのピアが送ってきたかを`UTrueP2PSubsystem::GetRpcSender()`で取得できます。  
引数に自分のIDを入れて送る方法は、偽装できるため推奨しません。

`GetRpcSender`は、NetConnectionの派生クラス`UTrueP2PIpConnection`が、`ReceivedRawPacket`の間だけ自分を受信中のNetConnectionとして記憶することで実現しています。  
RPCはこの呼び出しの中で実行されるため、別のNetConnectionと取り違えることはありません。  
送信元のIDは、受信したNetConnectionに対応するピアIDから決まります。  
オーナー自身が呼び出してその場で実行されたときは、受信したNetConnectionが無いため、`GetRpcSender`は無効なIDを返します。  
その場合の呼び出し元は自分です。

Steamのコネクターには制限があります。  
SteamSocketsのNetDriverはNetConnectionのクラスを差し替えられないので、受信中のNetConnectionを特定できるのは、NetConnectionが1本のNetDriverだけです。  
リッスン用のNetDriverにNetConnectionが複数ある3人以上のセッションでは、`GetRpcSender`は無効なIDを返します。

## Actorへの参照

NetGUIDはNetDriverごとに割り当てられます。  
自分のActorは自分のリッスン用NetDriverで、他のピアのActorはそのピアへ接続するNetDriverで届くので、標準の形式の参照は、受信したピアの別のNetDriverでは解決できません。

そのため、次の方法で参照を解決しています。

- NetConnectionが参照の読み書きに使うPackageMapを、`UTrueP2PPackageMap`に差し替える
- 送信するNetDriverで解決できない参照は、オーナーのピアIDと、オーナー側のNetGUIDの組で書き込む
- 受信した側は、オーナーが自分なら自分のリッスン用NetDriverで、他のピアならそのピアへ接続するNetDriverで、NetGUIDからローカルのActorを引く

この組が、全ピアで共通のActorの識別子になります。  
基底クラスやコンポーネントを追加しなくても、全ピアが同じActorを参照でき、RPCの引数に他のピアのキャラクターをそのまま渡せます。

## Relevancy

エンジンは、Actorを相手に送るかどうかを、相手のビュー位置からの距離で決めます。  
BeaconのNetConnectionにはPlayerControllerがないので、ビュー位置はBeaconのActorの位置になります。  
そのままではBeaconのActorが原点にあるため、原点から150mより遠いActorが届きません。

対策として、相手のピアが自分のビュー位置をUnreliableなRPCで毎秒10回送信し、リッスンしている側がBeaconのActorをその位置に移動します。  
これにより、エンジン標準の距離の判定が、相手の実際の位置を基準に行われます。  
`bAlwaysRelevant`や`NetCullDistanceSquared`など、ゲームが設定した値もそのまま有効です。

## Actorごとのオーナー

ワールドがStandaloneなので、各ピアのGameModeは、シングルプレイのゲームと同じように自分のPlayerController、PlayerState、Pawn、GameStateを生成します。

| Actor | 扱い |
|---|---|
| 自分のPawn、PlayerState、実行中にスポーンしたActor | 自分のリッスン用NetDriverに登録して複製する |
| 自分のPlayerController | 複製しない。複製すると、受信した側のローカルプレイヤーのPlayerControllerが差し替わってしまう |
| GameMode | 複製しない。全ピアがローカルに持つ |
| GameState | 代表ピアのものを複製する。他のピアのローカルのGameStateは、レプリカが届いた時点で破棄する |
| レベルに配置したActor | 代表ピアのものを複製する。名前で特定できるので、エンジンがローカルの同じActorに対応付ける |

レベルに配置したActorは、そのままでは全ピアが自分をオーナーだと判断します。  
たとえば`BeginPlay`で`HasAuthority`を確認して敵をスポーンする処理があると、敵が人数分スポーンされます。  
これを防ぐために、代表ピアではないピアは、Actorの初期化が終わって`BeginPlay`が始まる前に、NetRoleをSimulatedProxyに下げます。  
タイミングは`FWorldDelegates::OnWorldInitializedActors`です。

この処理が有効なのは、セッションに参加した後で開いたマップだけです。  
参加する前から開いていたマップでは、`BeginPlay`が全ピアで実行された後にNetRoleが下がります。  
PIEの自動接続はこの順序になるので、ゲーム用のマップはセッションに参加してから開いてください。

## Authorityの引き継ぎ

代表ピアが離脱すると、次の代表ピアが共有のActorのオーナーになります。  
このとき、Actorはスポーンし直さず、ローカルのレプリカをAuthorityに切り替えます。

![代表ピアが離脱したとき](diagrams/04-representative-leaves.svg)

![Authorityの引き継ぎの手順](diagrams/15-handover.svg)

エンジンは、届いたNetGUIDのActorがローカルにあれば、新しくスポーンしません。  
該当するのは`PackageMapClient.cpp`の`UPackageMapClient::SerializeNewActor`です。  
この動作を利用して、新しいオーナーが複製を始める前に、他のピアが新しいNetGUIDとローカルのActorの組を登録しておきます。  
登録に使う`FNetGUIDCache::RegisterNetGUID_Client`は公開されている関数です。

引き継ぎでは、`Replicated`ではない変数、動作中のタイマー、AIControllerが失われます。  
新しいオーナーのローカルには、複製されていた値しか存在しないためです。  
ゲーム側では、次の2点に注意して実装してください。

- 引き継ぎで失われると困る値は`Replicated`にする
- 終了時刻は、タイマーではなく、全ピアで共有している時刻の値で持つ

## 参加とネットワーク分断

![参加の手順](diagrams/14-join.svg)

![ネットワーク分断時の判定](diagrams/16-partition.svg)

ネットワークが分断したとき、どのグループがセッションを継続するかは、互いに全員が見えている最大のグループを求める問題になります。  
実装は`FTrueP2PQuorum::FindBestClique`です。  
Bron–Kerboschのアルゴリズムで極大クリークを順に調べ、人数が同じなら参加が古いピアを含む方を採用します。  
設定できる人数の最大値は12人なので、見えているピアの集合はビットマスクで持ち、再帰の深さも小さく収まります。

全ピアが同じ基準のメンバーリストと同じ報告から同じ計算を行うため、追加の通信なしで同じ結論に到達します。  
代表ピアになれるのは、過半数の側か、ちょうど半数で最も古いピアを含む側のピアだけです。

## 時刻同期

全ピアで共有する時刻は、代表ピアの時計を基準にします。  
実装は`FTrueP2PClockSync`です。

| ルール | 理由 |
|---|---|
| 往復時間の半分を引いて、代表ピアの時刻を推定する | 行きと帰りが同じ長さだと仮定する |
| 直近8回のうち、往復時間が最も短かった回を採用する | ジッターの影響が最も小さい回であるため |
| 推定値が変わっても時刻を飛ばさない。1秒あたり最大5%で近づける | 進む速さが0.95倍から1.05倍の間に収まり、時刻が巻き戻らない |
| 差が1秒を超えたときだけ、即座に合わせる | 近づけるのに時間がかかりすぎるため |

`FTrueP2PClockSync`は時計を直接読み取らず、ローカルの時刻を引数で受け取ります。  
そのため、テストでは任意の時刻を指定できます。

## エディタ

PlayメニューのNet Modeの並びに、`Play As Client to Client`を追加しています。

`EPlayNetMode`は`UENUM`で値が固定されていて、プラグインからは追加できません。  
一方でUToolMenusは、同じセクションに同じ名前のエントリが来ると、後から来た方で置き換えます。  
この動作を利用して、標準の3つとプラグインの項目を並べたサブメニューに差し替えています。

選択すると、エンジン側の値は`PIE_Standalone`になります。  
人数分のウィンドウが起動した後で、プラグインが自動で互いを接続します。

## 検証

エンジンのソースを読んで決めた項目は、同一PCで複数のプロセスを動かして確認しています。

確認した項目は次のとおりです。

- オーナーではないピアの`Run on Server`がオーナーに届き、送信元が分かる
- 各ピアのPawnとPlayerStateが、300m離れていても他のピアにレプリカとして現れる
- 代表ピアのGameStateとレベルに配置したActorが、他のピアのローカルの同じActorに対応付く
- 代表ピアが離脱した後、次の代表ピアが引き継ぎ、他のピアで同じActorのまま続く
- 12プロセスで全ピアが接続し、処理時間が1フレームの予算に収まる
- 違反の対象になり続けたピアだけがキックされ、残りのピアのセッションが続く

詳しい設計は[spec/client-to-client.md](spec/client-to-client.md)を参照してください。
