#include "TrueP2PMemberListAssembler.h"

TTrueP2PResult<TOptional<FTrueP2PMemberList>> FTrueP2PMemberListAssembler::AddPart(const FTrueP2PMemberListMessage& Part)
{
	const bool bSameList = Parts.Num() > 0 && Parts[0].Representative == Part.Representative && Parts[0].Version == Part.Version;
	if (!bSameList)
	{
		Parts.Reset();
	}
	if (bSameList && (Parts[0].PartCount != Part.PartCount || Parts[0].NextPeerId != Part.NextPeerId))
	{
		Parts.Reset();
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, Part.Representative, TEXT("MemberList parts disagree"));
	}
	const bool bDuplicate = Parts.ContainsByPredicate([&Part](const FTrueP2PMemberListMessage& Each) { return Each.PartIndex == Part.PartIndex; });
	if (!bDuplicate)
	{
		Parts.Add(Part);
	}
	if (Parts.Num() < Part.PartCount)
	{
		return TTrueP2PResult<TOptional<FTrueP2PMemberList>>::Ok(TOptional<FTrueP2PMemberList>());
	}
	Parts.Sort([](const FTrueP2PMemberListMessage& A, const FTrueP2PMemberListMessage& B) { return A.PartIndex < B.PartIndex; });
	FTrueP2PMemberList List;
	List.Representative = Part.Representative;
	List.Version = Part.Version;
	List.NextPeerId = Part.NextPeerId;
	for (const FTrueP2PMemberListMessage& Each : Parts)
	{
		List.Members.Append(Each.Members);
	}
	Parts.Reset();
	const bool bTooMany = List.Members.Num() > TrueP2P::MaxPeers;
	TSet<int32> Seats;
	bool bOrdered = true;
	for (int32 Index = 0; Index < List.Members.Num(); ++Index)
	{
		bOrdered &= Index == 0 || List.Members[Index - 1].PeerId.Value < List.Members[Index].PeerId.Value;
		bOrdered &= !Seats.Contains(List.Members[Index].Seat);
		Seats.Add(List.Members[Index].Seat);
	}
	if (bTooMany || !bOrdered)
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, Part.Representative, TEXT("MemberList members"));
	}
	return TTrueP2PResult<TOptional<FTrueP2PMemberList>>::Ok(TOptional<FTrueP2PMemberList>(MoveTemp(List)));
}
