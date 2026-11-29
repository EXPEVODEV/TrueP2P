// 返す値が無い、失敗しうる関数の戻り値。成功か、失敗1件のどちらか。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PError.h"

/**
 * 成功か失敗かを返す。戻り値を見ないコードは警告になり、警告はエラーにしてあるのでビルドが落ちる。
 */
class [[nodiscard]] FTrueP2PStatus
{
public:
	static FTrueP2PStatus Ok() { return FTrueP2PStatus(); }

	static FTrueP2PStatus Error(const FTrueP2PError& InError)
	{
		FTrueP2PStatus Status;
		Status.ErrorValue = InError;
		return Status;
	}

	FTrueP2PStatus(const FTrueP2PError& InError)
		: ErrorValue(InError)
	{
	}

	bool IsOk() const { return !ErrorValue.IsSet(); }
	bool IsError() const { return ErrorValue.IsSet(); }

	/** 失敗のときだけ呼べる。成功のときに呼ぶのは呼んだ側の誤り。 */
	const FTrueP2PError& GetError() const
	{
		check(ErrorValue.IsSet());
		return ErrorValue.GetValue();
	}

private:
	FTrueP2PStatus() = default;

	TOptional<FTrueP2PError> ErrorValue;
};
