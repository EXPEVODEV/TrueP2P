// Steamのコネクターのモジュール。起動時に行うことは無い。
// Actorへの参照のPackageMapの取り替えは、NetDriverが接続ごとに行う。TrueP2PSteamNetDriver.cppのEnsurePackageMaps。
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, TrueP2PSteam);
