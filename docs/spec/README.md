# 設計書

TrueP2Pの設計書です。  
概要は[../01-overview.md](../01-overview.md)から読んでください。

## 読む人ごとの案内

| 読む人 | 文書 |
|---|---|
| 利用者 | [usage.md](usage.md) |
| プラグインを使うコードを書くAI | [ai-guide.md](ai-guide.md) |
| 設計を知りたい人 | [core.md](core.md) |

## 文書

| 文書 | 内容 |
|---|---|
| [core.md](core.md) | 基本設計 |
| [client-to-client.md](client-to-client.md) | Client to Clientの詳細 |
| [integrity.md](integrity.md) | 違反の検知とキック |
| [measurement.md](measurement.md) | レイテンシの計測 |
| [connector.md](connector.md) | コネクターのインターフェース、IP、Steam、EOS |
| [architecture.md](architecture.md) | モジュール、クラス、UEから切り離したTrueP2PCore |
| [editor.md](editor.md) | エディタでの見え方 |
| [reference.md](reference.md) | API、エラー、設定、ログの一覧 |
| [usage.md](usage.md) | 利用者向けの使い方。導入から2人で動かすまでと、書き方 |
| [ai-guide.md](ai-guide.md) | AI向けの書き方。ルール、実装例、チェックリスト、参照先 |

図は`../diagrams/`にあります。

## 読み方

項目ごとの「検証済み」と「ソースの読解のみ」は、動かして確認したか、エンジンのソースを読んだだけかの区別です。
