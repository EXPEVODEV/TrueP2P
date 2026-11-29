// EOSのコネクターのモジュール。シートごとのNetDriverの定義を、エンジンの定義の一覧へ足す。
#include "Engine/Engine.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "TrueP2PEOSSeats.h"

namespace TrueP2P::EOSModule
{
	class FTrueP2PEOSModule : public IModuleInterface
	{
	public:
		virtual void StartupModule() override
		{
			// エンジンがまだ無い時点で読み込まれたら、エンジンの初期化の後で足す。
			if (GEngine)
			{
				FTrueP2PEOSSeats::RegisterDefinitions();
				return;
			}
			PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddStatic(&FTrueP2PEOSSeats::RegisterDefinitions);
		}

		virtual void ShutdownModule() override
		{
			FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
		}

	private:
		FDelegateHandle PostEngineInitHandle;
	};
}

IMPLEMENT_MODULE(TrueP2P::EOSModule::FTrueP2PEOSModule, TrueP2PEOS);
