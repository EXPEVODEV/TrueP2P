// 分けて届いたピアの一覧の部分を、全部そろってから1つの一覧に戻す。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PMessages.h"
#include "TrueP2PResult.h"

/**
 * 同じ代表ピアと版の部分だけを集める。違う代表ピアか版の部分が来たら、集めていた分を捨てて新しい方から集め直す。
 * 一覧はいつも全体で送り直されるので、捨てた分は次の版で届く。
 */
class TRUEP2PCORE_API FTrueP2PMemberListAssembler
{
public:
	/** 部分を足す。全部そろったら一覧を返す。部分どうしが食い違えば BadMessage。 */
	TTrueP2PResult<TOptional<FTrueP2PMemberList>> AddPart(const FTrueP2PMemberListMessage& Part);

	void Reset() { Parts.Reset(); }

private:
	TArray<FTrueP2PMemberListMessage> Parts;
};
