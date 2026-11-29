#include "TrueP2PLog.h"

DEFINE_LOG_CATEGORY(LogTrueP2P);

namespace TrueP2P
{
	void LogError(const FTrueP2PError& Error)
	{
		if (IsErrorRecoverable(Error.Code))
		{
			UE_LOG(LogTrueP2P, Warning, TEXT("TRUEP2P_ERROR name=%s number=%d peer=%d detail=%s"), *Error.GetName(), Error.GetNumber(), Error.PeerId.Value, *Error.Description);
		}
		else
		{
			UE_LOG(LogTrueP2P, Error, TEXT("TRUEP2P_ERROR name=%s number=%d peer=%d detail=%s"), *Error.GetName(), Error.GetNumber(), Error.PeerId.Value, *Error.Description);
		}
	}
}
