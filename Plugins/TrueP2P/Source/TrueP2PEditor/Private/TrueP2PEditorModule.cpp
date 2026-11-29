// エディタモジュールの入口。Play メニューの差し替えと、PIE での自動接続と、詳細パネルの行の追加を登録する。
#include "Modules/ModuleManager.h"
#include "TrueP2PPieAutoConnect.h"
#include "TrueP2PPlayMenu.h"
#include "TrueP2PReplicationToggle.h"

namespace TrueP2P::EditorModule
{
	class FTrueP2PEditorModule : public IModuleInterface
	{
	public:
		virtual void StartupModule() override
		{
			FTrueP2PPlayMenu::Register();
			FTrueP2PPieAutoConnect::Register();
			FTrueP2PReplicationToggle::Register();
		}

		virtual void ShutdownModule() override
		{
			FTrueP2PReplicationToggle::Unregister();
			FTrueP2PPieAutoConnect::Unregister();
			FTrueP2PPlayMenu::Unregister();
		}
	};
}

IMPLEMENT_MODULE(TrueP2P::EditorModule::FTrueP2PEditorModule, TrueP2PEditor);
