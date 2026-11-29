# 使い方

プラグインを導入してから2人で動かすまでの手順と、ゲームの書き方を説明します。  
手順は、空のC++プロジェクトで最初から実行し、検証済みです。

## 1. 追加されるもの

UEのNet Modeに、次の1つが追加されます。

| モード | 内容 | 向く場面 |
|---|---|---|
| Client to Client | 全ピアが対等に接続する。自分のActorはそのピアがオーナー | 自分の操作が遅れない対戦 |

エンジンは公式配布版のUE 5.7.4で、改変しません。

## 2. 導入

1. C++のプロジェクトを用意する。Blueprintのみのプロジェクトは、エディタの「ツール」から「新規C++クラス」でクラスを1つ追加し、C++のプロジェクトにする。プラグインにC++のモジュールがあり、ビルドが必要なため
2. プロジェクトのフォルダに`Plugins`フォルダを作り、`TrueP2P`フォルダをそのままコピーする。`Binaries`と`Intermediate`はコピーしなくてよい
3. `.uproject`を開く。プラグインのビルドを求められたら「はい」を選ぶ。Visual Studioで開いている場合は、エディタのターゲットをビルドする
4. 「編集」の「プラグイン」で`TrueP2P`が有効になっていることを確認する。プロジェクトの`Plugins`フォルダに置いたプラグインは、デフォルトで有効になる

EOSのコネクターは未実装なので、`TrueP2PEOS`は現状では使えません。

## 3. 2人で動かす

最も早い確認方法は、エディタのPIEです。

1. Playボタンの横のメニューを開き、「Net Mode」から`Play As Client to Client`を選ぶ。「Run Under One Process」は有効のままにする
2. 同じメニューの「Number of Players」を2にする
3. Playを実行する。2つのウィンドウが開き、番号0のウィンドウがセッションを開始し、番号1のウィンドウが参加する
4. Output Logの`LogTrueP2P`に、次の2行が出力されれば接続できている。参加した側の`TRUEP2P_READY peer=1`の行に`peers=2`、開始した側の`TRUEP2P_MEMBERS peer=0`の行に`members=0,1`が付く

自動接続せずに自分の処理を試すときは、「編集」の「エディタの環境設定」の「Plugins」にある`TrueP2P Editor`で、`Auto Connect In PIE`をオフにします。

PIEの自動接続では、接続の前にマップが開かれています。  
Client to Clientでは、マップに置いたActorの`BeginPlay`が全ピアでオーナーとして実行され、その後でNetRoleが下がります。  
順序を正しくして試すときは、4節のとおり、セッションに入ってから`TravelToMap`でマップを開く構成にします。

## 4. 自分のゲームで接続する

APIは、GameInstance Subsystemの`TrueP2P Subsystem`にあります。  
Blueprintでは「Get Game Instance Subsystem」で取得します。

| 操作 | 呼ぶ関数 | 結果のイベント |
|---|---|---|
| 最初のピアがセッションを開始する | `StartSession(Mode, Connector)` | `OnSessionReady` |
| ほかのピアが参加する | `JoinSession(Mode, Connector, Address)` | `OnSessionReady` |
| 離脱する | `LeaveSession()` | 理由`Left`の`OnSessionEnded` |

- `Connector`は接続手段。LANと同じPCでのテストには、`Construct Object from Class`で`TrueP2P IP Connector`を作って渡す
- `Address`は、最初のピアのアドレス。IPのコネクターでは`IPアドレス:ポート`。ポートのデフォルトは7790
- 関数は、受け付けたら`true`を返す。結果は後からイベントで届く。失敗は`OnError`に、名前の付いたエラーで届く。一覧は[reference.md](reference.md)の2節
- Client to Clientでは、セッションのマップは、セッションに入ってから代表ピアが`TravelToMap`で開く

### 4.1 Steamで接続する

Steamで接続するには、`UTrueP2PSteamConnector`を使います。  
手順は次のとおりです。

1. `Plugins/TrueP2PSteam`フォルダを、`TrueP2P`と同じ手順でコピーして有効にする。`TrueP2PSteam`は別のプラグインで、デフォルトでは無効
2. Steamにログインした状態で、パッケージしたビルドを実行する。SteamSocketsのソケットの仕組みは、パッケージしたビルドでだけ登録される。エディタのウィンドウでは動作しない
3. 設定の`[OnlineSubsystemSteam]`で`bUseSteamNetworking=false`にする。SteamSocketsをエンジンのデフォルトのソケットにしないため
4. `Construct Object from Class`で`TrueP2P Steam Connector`を作り、`StartSession`と`JoinSession`の`Connector`に渡す

アドレスの形式は`steam.<SteamID64>:<仮想ポート>`です。  
相手のピアの場所は、IPアドレスではなくSteamIDで表します。  
プロジェクトでは、OnlineSubsystemSteamが使える状態になっている必要があります。  
AppIDなどの設定は、UEのSteamのドキュメントに従ってください。

仮想ポートは固定ではありません。  
リッスンを開始した後、実際のアドレスを`UTrueP2PSteamConnector`の`GetLastLocalAddress`で取得します。  
この関数はC++専用です。  
Blueprintだけで組む場合は、この値を返すC++の関数を1つ用意してください。  
ロビーの作成と検索、アドレスの受け渡しはゲームが行います。  
`JoinSession`の`Address`には、このアドレスを渡します。

EOSのコネクターは、NetDriverとソケット名の実装だけで、現時点では使用できません。  
詳細は[connector.md](connector.md)を参照してください。

## 5. 書き方のルール

いつもの書き方のまま、次の意味で動作します。  
詳細は[core.md](core.md)の3.3節にあります。

| 書き方 | Client to Client |
|---|---|
| Replicatedの変数 | オーナーの値が、そのActorがRelevantな全ピアに届く |
| Multicast | オーナーが呼ぶと、そのActorがRelevantな全ピアで実行される |
| Run on Server | オーナーのピアで実行される。どのピアからでも呼べる |
| `HasAuthority` | オーナーのピアで`true` |
| `Is Server` | 全ピアで`true`になる。使わない |

![RPCの動作](../diagrams/02-rpc-meaning.svg)

書き方の指針は次のとおりです。

- 全ピアで何かを起こすときは、自分のActorの`Run on Server`を呼び、そこから`Multicast`を呼ぶ
- 1つのピアが決めることは、GameStateやマップに置いたActorで、`HasAuthority`が`true`のピアだけが行う。Client to Clientでは代表ピア
- 届く順序が重要な処理は、1つのオーナーに集める
- RPCの引数やReplicatedの変数に、ほかのピアのActorへの参照をそのまま入れてよい。Client to Clientでも、プラグインが届いた先のActorに変換する。参照先のActorがまだ相手のピアに届いていなければ、相手のピアでは空になる。サンプルマップが、この書き方

サンプルマップ`/TrueP2P/Example/ExampleMap`に、この書き方の例があります。  
場所は、プラグインのコンテンツの`Example`フォルダです。

| Blueprint | 内容 |
|---|---|
| `BP_ExamplePawn` | `Fire`で撃つ。自分のPawnの`ServerFire`から`MulticastHit`で、誰にいくらダメージを与えたかを全ピアに配る。撃ったピアのPawnはスコアを加算し、撃たれたピアのPawnは体力を減らす。全ピアが届いたダメージを検証し、`ReportValid`か`ReportViolation`を呼ぶ |
| `BP_ExampleState` | 残り時間。オーナーだけが減らす |
| `BP_ExampleGameMode` | 上の2つを使う |

ヘッドレスの3プロセスで、代表ピアを止めても、残ったピアで体力、スコア、残り時間の値が続くことを検証済みです。

## 6. Client to Clientで注意すること

- 自分のPawn、PlayerState、自分が生成したActorのオーナーは自分。マップに置いたActorとGameStateのオーナーは代表ピア
- GameModeは各ピアに1つずつあり、ほかのピアには複製されない。セッションの進行はGameStateかマップに置いたActorに書く。GameModeに書く場合は`IsRepresentative`で囲む
- 離脱したピアのActorは、デフォルトでは破棄される。代表ピアが引き継ぐ設定もある。Project Settingsの`TrueP2P`にある`Departed Actor Policy`
- オーナーの交代を知りたいActorは、インターフェース`TrueP2P Authority Listener`を実装する

## 7. 違反の検知

全ピアに複製された値を、全ピアが検証して報告します。  
詳細は[integrity.md](integrity.md)を参照してください。

- 受け取った値がおかしければ`ReportViolation(PeerId, Kind)`、正しければ`ReportValid(PeerId, Kind)`を呼ぶ。`PeerId`は送信したピア。`GetPeerIdOf(Actor)`で取得できる
- 全ピアが同じ計算をするはずの値は、`SubmitIntegrityValue(Name, Value)`で提出する。少数派のピアを、プラグインが違反として扱う
- 違反が続いたピアは、ほかのピアの多数決でキックされ、`OnPeerKicked`が届く

## 8. 計測

コンソールで`TrueP2P.Measure.Start 30`と入力すると、代表ピアが30秒の計測を開始し、全ピアが`Saved/TrueP2P/Measure/`にCSVを書きます。  
詳細は[measurement.md](measurement.md)を参照してください。

## 9. うまくいかないとき

| 確認する場所 | 内容 |
|---|---|
| Output Logの`LogTrueP2P` | イベントごとに`TRUEP2P_`で始まる1行が出る。一覧は[reference.md](reference.md)の4節 |
| コンソールの`TrueP2P.Status` | ステート、メンバーリスト、代表ピア、ピアごとの往復時間とパケットロス |
| `OnError` | 名前の付いたエラー。`VersionMismatch`と`ModeMismatch`は、相手のピアとプラグインのバージョンかモードが違う |

設定はProject Settingsの`TrueP2P`にあります。  
項目と範囲は[reference.md](reference.md)の3節を参照してください。
