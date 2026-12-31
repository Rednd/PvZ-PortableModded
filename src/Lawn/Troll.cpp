#include "Troll.h"
#include "Board.h"
#include "GridItem.h"
#include "Plant.h"
#include "Zombie.h"
#include "System/PlayerInfo.h"
#include "../LawnApp.h"

static constexpr int DAVE_TIP_TIME = 600;
// Dave's own drawing code strips {NO_CLICK} and leaves out "click to continue".
static const char* const DAVE_TIP_TEXT =
	"{NO_CLICK}Puff-shrooms only work on GARGANTUARS! One puff and they're toast! "
	"Everybody else just gets tickled! Why? Because I'm CRAAAZY!";

static void StartDaveTip(Board* theBoard)
{
	LawnApp* aApp = theBoard->mApp;
	if (aApp->mPlayerInfo->mSeenPuffTip || theBoard->mDaveTipState != 0 || aApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF ||
		theBoard->mBoardFadeOutCounter >= 0 || theBoard->mNextSurvivalStageCounter > 0)
		return;

	aApp->CrazyDaveEnter();
	theBoard->mDaveTipState = DAVE_TIP_TIME;
	aApp->mPlayerInfo->mSeenPuffTip = 1;  // once per player, not once per level
	aApp->mPlayerInfo->SaveDetails();
}

bool TrollDaveTipShowing(const Board* theBoard)
{
	return theBoard && theBoard->mDaveTipState > 0;
}

void TrollEndDaveTip(Board* theBoard)
{
	if (!TrollDaveTipShowing(theBoard))
		return;

	theBoard->mApp->CrazyDaveDie();
	theBoard->mDaveTipState = -1;
}

void TrollUpdateDaveTip(Board* theBoard)
{
	if (!TrollDaveTipShowing(theBoard))
		return;

	LawnApp* aApp = theBoard->mApp;
	// The level is ending: get out of the way of the end sequence, which may bring in Dave itself.
	if (aApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->mBoardFadeOutCounter >= 0 || theBoard->mNextSurvivalStageCounter > 0)
	{
		TrollEndDaveTip(theBoard);
		return;
	}

	aApp->UpdateCrazyDave();
	if (aApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF)
	{
		theBoard->mDaveTipState = -1;
		return;
	}

	if (theBoard->mDaveTipState > 1)
	{
		theBoard->mDaveTipState--;
		if (theBoard->mDaveTipState == 1)
		{
			aApp->CrazyDaveLeave();
		}
		else if (aApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_IDLING && aApp->mCrazyDaveMessageText.empty())
		{
			aApp->CrazyDaveTalkMessage(DAVE_TIP_TEXT);
		}
	}
}

// A Gargantuar right on top of the plant that brought it, in or out of the water
static void TrollSpawnGargantuarOn(Board* theBoard, Plant* thePlant)
{
	Zombie* aZombie = theBoard->AddZombieInRow(ZombieType::ZOMBIE_GARGANTUAR, thePlant->mRow, Zombie::ZOMBIE_WAVE_DEBUG);
	if (aZombie == nullptr)  // the board is full
		return;

	aZombie->mPosX = thePlant->mX;
	aZombie->mPosY = aZombie->GetPosYBasedOnRow(thePlant->mRow);
	aZombie->mX = static_cast<int>(aZombie->mPosX);
	aZombie->mY = static_cast<int>(aZombie->mPosY);
}

void TrollPlantPlaced(Board* theBoard, Plant* thePlant)
{
	LawnApp* aApp = theBoard->mApp;

	// Only for plants placed during real play: not intros, the Zen Garden, or I, Zombie setups.
	if (aApp->mGameScene != GameScenes::SCENE_PLAYING || !thePlant->IsInPlay() || aApp->IsIZombieLevel())
		return;

	switch (thePlant->mSeedType)
	{
	case SeedType::SEED_WALLNUT:
		if (!aApp->IsWallnutBowlingLevel() && aApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_BEGHOULED &&
			aApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
			thePlant->StartWallnutSprout();
		break;
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SEASHROOM:
		StartDaveTip(theBoard);
		break;
	case SeedType::SEED_FLOWERPOT:
		if (Rand(100) == 0)
			theBoard->AddZombieInRow(ZombieType::ZOMBIE_GARGANTUAR, thePlant->mRow, Zombie::ZOMBIE_WAVE_DEBUG);
		break;

	case SeedType::SEED_MARIGOLD:
		// One Zomboss at a time: drawing and several attacks only know about the first
		if (theBoard->GetBossZombie() == nullptr)
		{
			Zombie::PreloadZombieResources(ZombieType::ZOMBIE_BOSS);
			theBoard->AddZombieInRow(ZombieType::ZOMBIE_BOSS, 0, Zombie::ZOMBIE_WAVE_DEBUG);
		}
		break;

	case SeedType::SEED_REPEATER:
		TrollSpawnGargantuarOn(theBoard, thePlant);
		break;
	default:
		break;
	}
}

static bool GarlicCanMoveZombie(Board* theBoard, Zombie* theZombie, int theRow)
{
	if (theZombie->mDead || !theZombie->IsOnBoard() || theZombie->mFromWave == Zombie::ZOMBIE_WAVE_WINNER ||
		theZombie->IsDeadOrDying() || !theZombie->mHasHead || theZombie->mMindControlled || theZombie->mBlowingAway)
		return false;

	if (theZombie->mRow == theRow || theZombie->mPosX > BOARD_WIDTH)
		return false;

	// Swimmers stay in the pool and walkers stay out of it
	bool aFromPool = theBoard->mPlantRow[theZombie->mRow] == PlantRowType::PLANTROW_POOL;
	bool aToPool = theBoard->mPlantRow[theRow] == PlantRowType::PLANTROW_POOL;
	if (aFromPool != aToPool)
		return false;

	if (theZombie->mZombieType == ZombieType::ZOMBIE_BOSS || theZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE ||
		theZombie->IsBobsledTeamWithSled() || theZombie->IsTangleKelpTarget() || theZombie->IsImmobilizied())
		return false;

	// Climbing, falling, being dropped, entering or leaving the pool...
	if (theZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
		return false;

	switch (theZombie->mZombiePhase)
	{
	case ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT:  // the usual state of a vaulter still holding its pole
		return true;
	case ZombiePhase::PHASE_POLEVAULTER_IN_VAULT:
	case ZombiePhase::PHASE_RISING_FROM_GRAVE:
	case ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING:
	case ZombiePhase::PHASE_BOBSLED_CRASHING:
	case ZombiePhase::PHASE_NEWSPAPER_MADDENING:
	case ZombiePhase::PHASE_DIGGER_TUNNELING:
	case ZombiePhase::PHASE_DIGGER_RISING:
	case ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE:
	case ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE:
	case ZombiePhase::PHASE_DANCER_RISING:
	case ZombiePhase::PHASE_DOLPHIN_INTO_POOL:
	case ZombiePhase::PHASE_DOLPHIN_IN_JUMP:
	case ZombiePhase::PHASE_SNORKEL_INTO_POOL:
	case ZombiePhase::PHASE_GARGANTUAR_THROWING:
	case ZombiePhase::PHASE_GARGANTUAR_SMASHING:
	case ZombiePhase::PHASE_IMP_GETTING_THROWN:
	case ZombiePhase::PHASE_IMP_LANDING:
	case ZombiePhase::PHASE_BALLOON_POPPING:
	case ZombiePhase::PHASE_LADDER_PLACING:
	case ZombiePhase::PHASE_SQUASH_RISING:
	case ZombiePhase::PHASE_SQUASH_FALLING:
	case ZombiePhase::PHASE_SQUASH_DONE_FALLING:
		return false;
	default:
		return true;
	}
}

void TrollGarlicBitten(Board* theBoard, Plant* theGarlic)
{
	bool aMovedAny = false;
	for (Zombie* aZombie : theBoard->mZombies)
	{
		// Zombies already in the lane are skipped, so repeated bites only pull in newcomers
		if (!GarlicCanMoveZombie(theBoard, aZombie, theGarlic->mRow))
			continue;

		aZombie->StopEating();
		aZombie->SetRow(theGarlic->mRow);  // Zombie::UpdateZombiePosition slides it over
		aMovedAny = true;
	}

	if (aMovedAny)
		theBoard->mApp->PlayFoley(FoleyType::FOLEY_YUCK);
}

void TrollPlantShoveled(Board* theBoard, int theCol, int theRow)
{
	// The shovel tutorial goes on to bowl over these very tiles, and a grave already fills its own
	if (theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->mTutorialState != TutorialState::TUTORIAL_OFF ||
		theBoard->GetGraveStoneAt(theCol, theRow))
		return;

	// Water and roof tiles are dug out completely: a lily pad or pot would hide the crater
	if (theBoard->IsPoolSquare(theCol, theRow) || theBoard->StageHasRoof())
	{
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow)
				aPlant->Die();
		}
	}

	GridItem* aCrater = theBoard->GetCraterAt(theCol, theRow);
	if (!aCrater)
		aCrater = theBoard->AddACrater(theCol, theRow);
	aCrater->mGridItemCounter = 18000;  // like a doom-shroom's: three minutes
}
