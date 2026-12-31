#include "Troll.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "../LawnApp.h"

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
