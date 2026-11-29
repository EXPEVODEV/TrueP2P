// 失敗しうる関数の戻り値。成功の値か、失敗1件のどちらかを持つ。
#pragma once

#include "CoreMinimal.h"
#include "Misc/TVariant.h"
#include "TrueP2PError.h"

/**
 * 成功の値か失敗のどちらか。戻り値を見ないコードは警告になり、警告はエラーにしてあるのでビルドが落ちる。
 * 失敗のときにデフォルトの値を返して続ける書き方を作らないため、値は成功のときにしか取り出せない。
 */
template<typename ValueType>
class [[nodiscard]] TTrueP2PResult
{
public:
	static TTrueP2PResult Ok(ValueType InValue) { return TTrueP2PResult(TInPlaceType<ValueType>(), MoveTemp(InValue)); }

	static TTrueP2PResult Error(const FTrueP2PError& InError) { return TTrueP2PResult(TInPlaceType<FTrueP2PError>(), InError); }

	TTrueP2PResult(const FTrueP2PError& InError)
		: Storage(TInPlaceType<FTrueP2PError>(), InError)
	{
	}

	bool IsOk() const { return Storage.template IsType<ValueType>(); }
	bool IsError() const { return Storage.template IsType<FTrueP2PError>(); }

	/** 成功のときだけ呼べる。失敗のときに呼ぶのは呼んだ側の誤り。 */
	const ValueType& GetValue() const
	{
		check(IsOk());
		return Storage.template Get<ValueType>();
	}

	/** 成功の値を取り出す。成功のときだけ呼べる。 */
	ValueType StealValue()
	{
		check(IsOk());
		return MoveTemp(Storage.template Get<ValueType>());
	}

	/** 失敗のときだけ呼べる。 */
	const FTrueP2PError& GetError() const
	{
		check(IsError());
		return Storage.template Get<FTrueP2PError>();
	}

private:
	template<typename... ArgTypes>
	explicit TTrueP2PResult(ArgTypes&&... Args)
		: Storage(Forward<ArgTypes>(Args)...)
	{
	}

	TVariant<ValueType, FTrueP2PError> Storage;
};
