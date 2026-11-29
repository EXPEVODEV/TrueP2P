# AI向けガイド

TrueP2Pを使うゲームのコードやBlueprintを、AIが書くときの1枚です。  
利用者向けの説明は[usage.md](usage.md)にあります。  
この文書だけで、サンプルマップと同じ機能を書けるようにしてあります。

## 1. 前提

- APIは`UTrueP2PSubsystem`にある。GameInstance Subsystemで、BlueprintではGet Game Instance Subsystemで取得する
- モードは`ClientToClient`。型は`ETrueP2PNetMode`
- オーナーとは、そのActorで`HasAuthority`が`true`になるピア
  - 自分が生成したActor、自分のPawn、PlayerStateのオーナーは自分
  - マップに置いたActorとGameStateのオーナーは代表ピア。代表ピアはメンバーから自動で1人選ばれる

## 2. ルール

必ず守ってください。  
破ると、意図した動作になりません。

1. 全ピアで何かを起こすときは、自分のActorの`Run on Server`を呼び、その中で同じActorの`Multicast`を呼ぶ。`Multicast`の引数に、誰に、何を、いくつを入れる
2. ほかのピアのActorで呼んだ`Run on Server`は、そのActorのオーナーのピアで実行される。全ピアで起こしたい処理の起点にはしない。オーナーのピアだけで実行したい処理にだけ使う
3. 値を変えるのは、その値を持つActorで`HasAuthority`が`true`のピアだけ。`Multicast`の中でも、変える前に`HasAuthority`で分岐する
4. 1つのピアが決める値は、GameStateかマップに置いたActorに置き、`HasAuthority`が`true`のピアだけが進める。たとえば残り時間やセッションのステート
5. エンジンの`Is Server`、`Get Net Mode`、`Is Dedicated Server`で分岐しない。Client to Clientでは全ピアがサーバーに見える。プラグインのSubsystemの`GetNetMode`は、プラグインのモードを返すので、モードで処理を分けるときに使ってよい
6. GameModeにセッションの状態を置かない。Client to Clientでは各ピアに1つずつあり、複製されない
7. 値は`Replicated`の変数で配る。届く順序が重要な処理は、1つのオーナーに集める
8. 受け取った値がありえるかどうかを、受信した全ピアが検証し、送信したピアについて`ReportValid`か`ReportViolation`を呼ぶ。送信したピアは`GetPeerIdOf`に送信したActorを渡して取得する。検証する値は、全ピアに複製された値に限る。ステートがReadyでないとき、たとえばマップ移動の途中に呼ぶと、何もせず`OnError`に`WrongState`が出る。問題はない

RPCの引数や`Replicated`の変数に、ほかのピアがオーナーのActorへの参照をそのまま入れてかまいません。  
Client to Clientでも、プラグインが全ピアで通用する形に変換して届けます。  
参照先のActorがまだ相手のピアに届いていなければ、相手のピアでは空になります。

## 3. C++の名前

Blueprintでの名前は、C++の名前から先頭の記号を除いたものです。

| 対象 | C++の名前 | ヘッダー |
|---|---|---|
| Subsystem | `UTrueP2PSubsystem` | `TrueP2PSubsystem.h` |
| IPのコネクター | `UTrueP2PIpConnector`。`NewObject`で作る | `TrueP2PIpConnector.h` |
| コネクターのインターフェース | `ITrueP2PConnector`。APIには`TScriptInterface<ITrueP2PConnector>`で渡す | `TrueP2PConnector.h` |
| ピアID | `FTrueP2PPeerId` | `TrueP2PPeerId.h` |
| モード、ステート、理由 | `ETrueP2PNetMode`、`ETrueP2PSessionState`、`ETrueP2PSessionEndReason`、`ETrueP2PPeerLeftReason` | `TrueP2PSessionTypes.h` |
| エラー | `FTrueP2PError` | `TrueP2PError.h` |
| オーナーの交代の通知 | `ITrueP2PAuthorityListener` | `TrueP2PAuthorityListener.h` |

- モジュールの依存に`TrueP2P`と`TrueP2PCore`を追加する
- APIのシグネチャは次のとおり。戻り値はどれも、受け付けたかどうかの`bool`
  - `StartSession(ETrueP2PNetMode, TScriptInterface<ITrueP2PConnector>)`
  - `JoinSession(ETrueP2PNetMode, TScriptInterface<ITrueP2PConnector>, const FString& Address)`
  - `TravelToMap(const FString& Map, const FString& Options)`
  - `ReportValid(FTrueP2PPeerId, FName Kind)`
  - `ReportViolation(FTrueP2PPeerId, FName Kind)`
  - `SubmitIntegrityValue(FName, int64)`
  - `GetPeerIdOf(const AActor*)`
- イベントは動的マルチキャストデリゲートで、`AddDynamic`で登録する。`OnSessionEnded(ETrueP2PSessionEndReason)`、`OnError(const FTrueP2PError&)`、`OnPeerLeft(FTrueP2PPeerId, ETrueP2PPeerLeftReason)`。引数のないものは`OnSessionReady`

## 4. 実装例

### 4.1 撃って当てる

```
BP_Pawn の変数
  Health  整数  Replicated  デフォルト 100
  Score   整数  Replicated  デフォルト 0

イベント Fire(Target: BP_Pawn)            だれでも呼べる。入力から呼ぶ
  → ServerFire(Target)

イベント ServerFire(Target: BP_Pawn)      Run on Server、Reliable
  → MulticastHit(Target, Damage = 10)

イベント MulticastHit(Target: BP_Pawn, Damage: 整数)   Multicast、Reliable
  → もし self の HasAuthority
       Score = Score + 1
  → もし Target の HasAuthority
       Target.Health = Target.Health - Damage
  → PeerId = TrueP2P Subsystem の GetPeerIdOf(self)
  → もし Damage <= 10
       TrueP2P Subsystem の ReportValid(PeerId, "Damage")
     そうでなければ
       TrueP2P Subsystem の ReportViolation(PeerId, "Damage")
```

### 4.2 1つのピアが進める値

```
BP_State の親は GameStateBase
  TimeLeft  小数  Replicated  デフォルト 120

イベント Tick(DeltaSeconds)
  → もし self の HasAuthority
       TimeLeft = Max(TimeLeft - DeltaSeconds, 0)
```

### 4.3 接続する

```
最初の1人
  Connector = Construct Object from Class(TrueP2P IP Connector)
  TrueP2P Subsystem の StartSession(Mode, Connector)
  OnSessionReady を待つ

参加する人
  TrueP2P Subsystem の JoinSession(Mode, Connector, "IPアドレス:ポート")
  OnSessionReady を待つ

Client to Client のセッションのマップ
  代表ピアが OnSessionReady の後に TravelToMap(マップ)
  OnSessionReady はマップを移った後にも出る。移動を頼んだかを覚え、2度目は呼ばない
```

## 5. チェックリスト

書いたものを完成とする前に、すべて確認してください。

- [ ] エンジンの`Is Server`、`Get Net Mode`、`Is Dedicated Server`を使っていない
- [ ] 全ピアで起こしたい処理を、ほかのピアのActorの`Run on Server`から始めていない
- [ ] `Multicast`の中で値を変える箇所は、`HasAuthority`で分岐している
- [ ] 1つのピアが決める値はGameStateかマップに置いたActorにあり、GameModeにはない
- [ ] 全ピアに配った値を受信した箇所で、`ReportValid`か`ReportViolation`を呼んでいる
- [ ] APIの戻り値だけで成功と判断せず、イベントを待っている

## 6. 参照先

| 知りたいこと | 参照先 |
|---|---|
| API、イベント、エラー、設定、ログの名前 | [reference.md](reference.md) |
| 書き方の意味の表 | [core.md](core.md)の3.3節 |
| 違反の検知のルール | [integrity.md](integrity.md)の2節と4節 |
| 動作するサンプル | プラグインの`Content/Example` |
| 実行中の様子 | Output Logの`LogTrueP2P`の`TRUEP2P_`の行。コンソールの`TrueP2P.Status` |

reference.mdに無い関数、イベント、設定を作って使わないでください。
