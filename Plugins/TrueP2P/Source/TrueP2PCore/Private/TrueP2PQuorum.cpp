#include "TrueP2PQuorum.h"

namespace TrueP2P::QuorumSearch
{
	/** 最大のまとまりを探す途中の状態。 */
	struct FTrueP2PCliqueSearch
	{
		uint16 Adjacency[FTrueP2PQuorum::MaxMembers] = {};
		uint16 Best = 0;
	};

	static int32 CountBits(uint16 Mask)
	{
		return static_cast<int32>(FMath::CountBits(static_cast<uint64>(Mask)));
	}

	static int32 LowestIndex(uint16 Mask)
	{
		return static_cast<int32>(FMath::CountTrailingZeros(static_cast<uint32>(Mask)));
	}

	/** 軸を選ぶ。候補の中で、まだ候補にある隣が一番多いピア。枝の数を減らすため。 */
	static int32 ChoosePivot(const FTrueP2PCliqueSearch& Search, uint16 Candidates, uint16 Excluded)
	{
		int32 Pivot = LowestIndex(static_cast<uint16>(Candidates | Excluded));
		int32 PivotDegree = -1;
		for (uint16 Rest = static_cast<uint16>(Candidates | Excluded); Rest != 0; Rest = static_cast<uint16>(Rest & (Rest - 1)))
		{
			const int32 Index = LowestIndex(Rest);
			const int32 Degree = CountBits(static_cast<uint16>(Candidates & Search.Adjacency[Index]));
			Pivot = Degree > PivotDegree ? Index : Pivot;
			PivotDegree = FMath::Max(PivotDegree, Degree);
		}
		return Pivot;
	}

	/** Bron と Kerbosch の方法で、極大のまとまりを順に調べ、一番良いものを残す。ピアの集合は16ビットのビットマスクで持つ。ピア数の上限は12なので再帰は浅い。 */
	static void Expand(FTrueP2PCliqueSearch& Search, uint16 Clique, uint16 Candidates, uint16 Excluded)
	{
		if (Candidates == 0 && Excluded == 0)
		{
			Search.Best = FTrueP2PQuorum::IsBetterClique(Clique, Search.Best) ? Clique : Search.Best;
			return;
		}
		// 今の候補を全部足しても今の一番より小さければ、この枝から一番は出ない。
		if (CountBits(Clique) + CountBits(Candidates) < CountBits(Search.Best))
		{
			return;
		}
		const int32 Pivot = ChoosePivot(Search, Candidates, Excluded);
		for (uint16 Rest = static_cast<uint16>(Candidates & ~Search.Adjacency[Pivot]); Rest != 0; Rest = static_cast<uint16>(Rest & (Rest - 1)))
		{
			const int32 Index = LowestIndex(Rest);
			const uint16 Bit = static_cast<uint16>(1u << Index);
			const uint16 Neighbors = Search.Adjacency[Index];
			Expand(Search, static_cast<uint16>(Clique | Bit), static_cast<uint16>(Candidates & Neighbors), static_cast<uint16>(Excluded & Neighbors));
			Candidates = static_cast<uint16>(Candidates & ~Bit);
			Excluded = static_cast<uint16>(Excluded | Bit);
		}
	}
}

bool FTrueP2PQuorum::IsBetterClique(uint16 A, uint16 B)
{
	const int32 SizeA = TrueP2P::QuorumSearch::CountBits(A);
	const int32 SizeB = TrueP2P::QuorumSearch::CountBits(B);
	if (SizeA != SizeB)
	{
		return SizeA > SizeB;
	}
	// 同じ大きさなら、違うピアのうち一番古いピアを含む方を採る。
	const uint16 Differ = static_cast<uint16>(A ^ B);
	return Differ != 0 && (A & (Differ & (~Differ + 1))) != 0;
}

uint16 FTrueP2PQuorum::FindBestClique(TConstArrayView<uint16> SeesMasks)
{
	check(SeesMasks.Num() <= MaxMembers);
	TrueP2P::QuorumSearch::FTrueP2PCliqueSearch Search;
	const int32 Num = SeesMasks.Num();
	for (int32 A = 0; A < Num; ++A)
	{
		for (int32 B = 0; B < Num; ++B)
		{
			const bool bMutual = A != B && (SeesMasks[A] & (1u << B)) != 0 && (SeesMasks[B] & (1u << A)) != 0;
			Search.Adjacency[A] = static_cast<uint16>(Search.Adjacency[A] | (bMutual ? (1u << B) : 0u));
		}
	}
	const uint16 All = static_cast<uint16>((1u << Num) - 1u);
	TrueP2P::QuorumSearch::Expand(Search, 0, All, 0);
	return Search.Best;
}

bool FTrueP2PQuorum::ShouldContinue(int32 NumMembers, uint16 Clique, int32 LocalIndex)
{
	const int32 Size = TrueP2P::QuorumSearch::CountBits(Clique);
	const bool bInside = LocalIndex >= 0 && (Clique & (1u << LocalIndex)) != 0;
	const bool bMajority = Size * 2 > NumMembers;
	const bool bOldestHalf = Size * 2 == NumMembers && (Clique & 1u) != 0;
	return bInside && (bMajority || bOldestHalf);
}

FTrueP2PQuorumDecision FTrueP2PQuorum::Decide(TConstArrayView<FTrueP2PPeerId> BaseMembers, const TMap<FTrueP2PPeerId, TArray<FTrueP2PPeerId>>& Visible, FTrueP2PPeerId Local)
{
	check(BaseMembers.Num() <= MaxMembers);
	const int32 Num = BaseMembers.Num();
	const uint16 All = static_cast<uint16>((1u << Num) - 1u);
	TArray<uint16, TInlineAllocator<MaxMembers>> Masks;
	Masks.Init(All, Num);
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const TArray<FTrueP2PPeerId>* Seen = Visible.Find(BaseMembers[Index]);
		if (!Seen)
		{
			continue;
		}
		uint16 Mask = static_cast<uint16>(1u << Index);
		for (int32 Other = 0; Other < Num; ++Other)
		{
			Mask = static_cast<uint16>(Mask | (Seen->Contains(BaseMembers[Other]) ? (1u << Other) : 0u));
		}
		Masks[Index] = Mask;
	}
	const uint16 Best = FindBestClique(Masks);
	FTrueP2PQuorumDecision Decision;
	Decision.bContinue = ShouldContinue(Num, Best, BaseMembers.IndexOfByKey(Local));
	if (!Decision.bContinue)
	{
		return Decision;
	}
	for (int32 Index = 0; Index < Num; ++Index)
	{
		((Best & (1u << Index)) != 0 ? Decision.Continuing : Decision.Removed).Add(BaseMembers[Index]);
	}
	Decision.Representative = Decision.Continuing[0];
	return Decision;
}
