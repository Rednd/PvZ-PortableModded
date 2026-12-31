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
	case SeedType::SEED_FLOWERPOT:
		if (Rand(100) == 0)
		{
			theBoard->AddZombieInRow(ZombieType::ZOMBIE_GARGANTUAR, thePlant->mRow, Zombie::ZOMBIE_WAVE_DEBUG);
		}
		break;

	case SeedType::SEED_MARIGOLD:
		// One Zomboss at a time: drawing and several attacks only know about the first
		if (theBoard->GetBossZombie() == nullptr)
		{
			Zombie::PreloadZombieResources(ZombieType::ZOMBIE_BOSS);
			theBoard->AddZombieInRow(ZombieType::ZOMBIE_BOSS, 0, Zombie::ZOMBIE_WAVE_DEBUG);
		}
		break;

	default:
		break;
	}
}
