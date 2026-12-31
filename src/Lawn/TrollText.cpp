#include <string>
#include "TrollText.h"
#include "SexyAppBase.h"

// Almanac markup: a header line, the stats, then the flavour text.
#define ALMANAC(header, stats, flavor)	header "\n{SHORTLINE}\n" stats "{SHORTLINE}\n{FLAVOR}" flavor
#define STAT(name, value)				"{KEYWORD}" name ":{STAT} " value "\n"
#define NOCTURNAL						"{NOCTURNAL}Sleeps during the day\n"
#define AQUATIC							"{AQUATIC}Must be planted in water\n"

namespace
{
	struct TrollPlantText
	{
		const char* mPlantName;		// PlantDefinition::mPlantName
		const char* mToolTip;
		const char* mDescription;
	};

	// Tooltips may leave things out, but never lie. The almanac drops hints.
	const TrollPlantText gTrollPlantText[] = {
		{ "CHERRY_BOMB",
			"Blows up all zombies in an area, eventually",
			ALMANAC("Cherry Bombs blow up all zombies in an area, after a 20 second think.",
				STAT("Damage", "massive")
				STAT("Range", "all zombies in a medium area")
				STAT("Usage", "single use, 20 second fuse"),
				"\"On three?\" asks Cherry #1. \"On three, or after three?\" asks Cherry #2. They have hired a mediator. "
				"The mediator bills by the second.") },
		{ "WALL_NUT",
			"Blocks off zombies once it has finished sprouting",
			ALMANAC("Wall-nuts protect your other plants, but have to sprout first.",
				STAT("Toughness", "high, once grown")
				STAT("Special", "takes 15 seconds to sprout"),
				"\"I'm a late bloomer,\" says Wall-nut from somewhere under the dirt. \"Tell the zombies I'll be right up. "
				"Tell them to start without me.\"") },
		{ "POTATO_MINE",
			"Tastes so bad that zombies switch lanes",
			ALMANAC("Zombies who take a bite of Potato Mine move to another lane.",
				STAT("Usage", "on contact")
				STAT("Special", "diverts the zombie that bites it"),
				"Potato Mine left the explosives business for health reasons, mostly his. He's a side dish now. "
				"The reviews have been terrible, and that's the whole point.") },
		{ "SNOW_PEA",
			"Shoots frozen peas that make zombies hurry up",
			ALMANAC("Snow Peas shoot frozen peas that damage the enemy and speed it up.",
				STAT("Damage", "normal, speeds up zombies"),
				"\"Ever had an ice cube down your back?\" asks Snow Pea. \"Did you slow down? No. You ran around the yard "
				"screaming. I don't know what everybody expected.\"") },
		{ "CHOMPER",
			"Devours a zombie whole, and now chews twice as fast",
			ALMANAC("Chompers can devour a zombie whole, but are vulnerable while chewing.",
				STAT("Damage", "massive")
				STAT("Range", "very short")
				STAT("Special", "21 seconds between chomps"),
				"Chomper's mother told him to chew every bite forty times. Chomper has moved out, and he's down to twenty. "
				"He has never felt so alive.") },
		{ "REPEATER",
			"Fires two peas at a time, at a suspiciously low price",
			ALMANAC("Repeaters fire two peas at a time.",
				STAT("Damage", "normal (for each pea)")
				STAT("Firing speed", "2x")
				STAT("Special", "brings a friend"),
				"Why so cheap? Repeater looks at his roots. \"There's this guy,\" he says. \"Big guy. Carries a telephone "
				"pole. He goes wherever I go. Please just plant me and don't look up.\"") },
		{ "PUFF_SHROOM",
			"Takes down a Gargantuar in one hit. Ignores all others",
			ALMANAC("Puff-shrooms defeat Gargantuars in a single puff, and do nothing else.",
				STAT("Damage", "total (Gargantuars), none (others)")
				STAT("Range", "short")
				NOCTURNAL,
				"\"I'm a specialist,\" says Puff-shroom, as an ordinary zombie eats him. \"You'll want to talk to "
				"somebody in General Zombies. I believe they're on lunch.\"") },
		{ "SUN_SHROOM",
			"Gives you 75 sun right away, then leaves",
			ALMANAC("Sun-shrooms hand over 75 sun on the spot, then disappear.",
				STAT("Sun production", "75, once")
				STAT("Usage", "single use, instant")
				NOCTURNAL,
				"Sun-shroom used to pay in installments. Then he read a book about living in the moment. "
				"He didn't finish it. He was gone by chapter two.") },
		{ "GRAVE_BUSTER",
			"Plant it on a grave to remove the grave, for a fee",
			ALMANAC("Plant Grave Busters on graves to remove the graves.",
				STAT("Usage", "single use, must be planted on graves")
				STAT("Special", "removes graves, and savings"),
				"Grave Buster has unionized. He gets dental now, which for Grave Buster is a very big number. "
				"He'd like to thank you personally for your contribution.") },
		{ "FUME_SHROOM",
			"Shoots peas. Just peas",
			ALMANAC("Fume-shrooms shoot peas at the enemy.",
				STAT("Damage", "normal")
				NOCTURNAL,
				"\"The doctor said to quit fuming,\" says Fume-shroom, \"so I switched to peas.\" Peashooter has seen the "
				"act. Peashooter has called a lawyer.") },
		{ "HYPNO_SHROOM",
			"Makes a zombie fight for you, for 5 seconds",
			ALMANAC("When eaten, Hypno-shrooms make a zombie fight for you, briefly.",
				STAT("Usage", "single use, on contact")
				STAT("Special", "zombie turns back after 5 seconds, 3 times as fast")
				NOCTURNAL,
				"\"You are getting sleepy,\" says Hypno-shroom. \"And when I snap my fingers, you'll wake up feeling "
				"refreshed, focused and full of energy.\" He's really more of a life coach.") },
		{ "SCAREDY_SHROOM",
			"Long-ranged shooter that hides from almost everything",
			ALMANAC("Scaredy-shrooms are long-ranged shooters that hide if enemies come anywhere near.",
				STAT("Damage", "normal")
				STAT("Special", "stops shooting when an enemy is even slightly close")
				NOCTURNAL,
				"Scaredy-shroom heard a noise on Tuesday. It was Scaredy-shroom. He has added himself to the list.") },
		{ "ICE_SHROOM",
			"Freezes everything on the screen for a minute",
			ALMANAC("Ice-shrooms freeze everybody on the screen. Your plants are somebody.",
				STAT("Range", "all zombies and all plants")
				STAT("Usage", "single use, lasts one minute")
				STAT("Special", "new zombies are not frozen")
				NOCTURNAL,
				"\"I treat everyone the same,\" says Ice-shroom. He means it as a compliment. The zombies who "
				"showed up late think he's wonderful.") },
		{ "DOOM_SHROOM",
			"Clears the entire lawn. All of it. Then it's game day",
			ALMANAC("Doom-shrooms destroy everything on the lawn, plants included.",
				STAT("Damage", "massive")
				STAT("Range", "yes")
				STAT("Usage", "single use, instant")
				STAT("Special", "leaves plenty of room for football")
				NOCTURNAL,
				"\"Look at that field,\" says Doom-shroom. \"Flat. Empty. One player for every lane.\" "
				"Somewhere, a whistle blows.") },
		{ "LILY_PAD",
			"Lets you plant on water. Now cheap and quick",
			ALMANAC("Lily Pads let you plant non-aquatic plants on top of them.",
				STAT("Special", "non-aquatic plants can be planted on top of it")
				AQUATIC,
				"Lily Pad has been marked down. Lily Pad heard about it from a sign. Lily Pad is fine. "
				"Go ahead, stand on him. Everybody else does.") },
		{ "SQUASH",
			"Blocks off zombies. Has given up squashing",
			ALMANAC("Squashes sit there and get eaten, protecting your other plants.",
				STAT("Toughness", "high")
				STAT("Damage", "none, he's past all that"),
				"\"I used to be so angry,\" says Squash, being chewed on. \"Now I breathe. I let the zombie be a zombie.\" "
				"His eyebrows haven't been told yet.") },
		{ "THREEPEATER",
			"Shoots peas in three lanes, behind itself",
			ALMANAC("Threepeaters shoot peas in three lanes. The other way.",
				STAT("Damage", "normal (for each pea)")
				STAT("Range", "three lanes, backwards"),
				"Three heads, and not one of them asked for directions. \"We're watching your back,\" they say together. "
				"Your back is a house. It's doing okay.") },
		{ "TANGLE_KELP",
			"Aquatic plant that drags a zombie back to the start",
			ALMANAC("Tangle Kelp grabs a zombie and returns it to the start of the lane.",
				STAT("Damage", "none")
				STAT("Usage", "single use, on contact")
				AQUATIC,
				"Tangle Kelp believes in second chances. \"Go back and think about what you did,\" he tells the zombie. "
				"The zombie does. It goes much better this time.") },
		{ "JALAPENO",
			"Burns everything in its lane. Everything",
			ALMANAC("Jalapenos destroy an entire lane of zombies, and the plants in it.",
				STAT("Damage", "massive")
				STAT("Range", "all zombies and plants in a lane")
				STAT("Usage", "single use, instant"),
				"\"WHOSE SIDE AM I ON?\" yells Jalapeno. \"I'M ON FIRE! THAT'S WHOSE SIDE I'M ON!\" "
				"The other plants in the lane would like to be moved.") },
		{ "SPIKEWEED",
			"Hurries along zombies that step on it",
			ALMANAC("Spikeweeds pop tires and make zombies walk a lot faster.",
				STAT("Damage", "none, except to tires")
				STAT("Range", "all zombies that walk over it")
				STAT("Special", "zombies speed up for 3 seconds"),
				"You try strolling across Spikeweed in those shoes. He calls it his personal training program. "
				"Everyone he's worked with has improved their time.") },
		{ "TORCHWOOD",
			"Peas that pass through it turn into snow peas",
			ALMANAC("Torchwoods turn peas that pass through them into snow peas.",
				STAT("Special", "turns peas into snow peas that slow zombies down"),
				"Yes, he's on fire. Yes, the peas come out frozen. Torchwood has been asked about it, and would like to "
				"point out that he is a stump and never took physics.") },
		{ "TALL_NUT",
			"A wall that can't be vaulted over. Mostly for show",
			ALMANAC("Tall-nuts are tall walls that can't be vaulted over.",
				STAT("Toughness", "half of a Wall-nut's")
				STAT("Special", "can't be vaulted or jumped over"),
				"\"It's all height,\" admits Tall-nut. \"I'm hollow. Knock on me. No, softer. Softer!\" "
				"Wall-nut promised never to bring it up, and brings it up every day.") },
		{ "SEA_SHROOM",
			"Aquatic. One-hits Gargantuars and ignores all others",
			ALMANAC("Sea-shrooms defeat Gargantuars in a single puff, and do nothing else.",
				STAT("Damage", "total (Gargantuars), none (others)")
				STAT("Range", "short")
				AQUATIC
				NOCTURNAL,
				"Sea-shroom trained his whole life to fight Gargantuars in the pool. "
				"\"Any day now,\" he used to say, scanning the water. Today something very large scanned back.") },
		{ "PLANTERN",
			"Lights up the fog, on its own tile",
			ALMANAC("Planterns let you see through fog, exactly where they're standing.",
				STAT("Range", "one tile, his")
				STAT("Special", "lets you see the Plantern"),
				"Plantern switched to an energy-saving bulb. \"I can see me perfectly,\" he reports. "
				"What's that noise beside him? He couldn't tell you.") },
		{ "CACTUS",
			"Shoots spikes that pop balloons, and plants ahead of it",
			ALMANAC("Cactuses shoot spikes that hit ground and air, and remove plants in the way.",
				STAT("Damage", "normal (zombies), total (plants)")
				STAT("Range", "ground, air and friends"),
				"Cactus asked, very nicely, if everyone could please stand behind her. Then she asked again. "
				"There won't be a third time. There's nobody left to ask.") },
		{ "BLOVER",
			"Blows away all balloon zombies, and fog for 5 seconds",
			ALMANAC("Blovers blow away all balloon zombies and, for a moment, fog.",
				STAT("Usage", "single use, instant")
				STAT("Special", "fog comes back after 5 seconds"),
				"Blover has gotten cheaper, and so has his breath. \"Did you see it?\" he wheezes. "
				"\"The lawn? It was right there! You blinked, didn't you?\"") },
		{ "SPLIT_PEA",
			"Blasts fumes forward and backwards",
			ALMANAC("Split Peas blast fumes forward and backwards.",
				STAT("Damage", "normal, penetrates screen doors")
				STAT("Range", "all zombies in either fume cloud"),
				"It was something they ate. The front head blames the back head. The back head blames the front head. "
				"Neither of them will say what it was, but it was beans.") },
		{ "STARFRUIT",
			"Shoots stars in 5 directions. Which 5? Good question",
			ALMANAC("Starfruits shoot stars in completely random directions.",
				STAT("Damage", "normal")
				STAT("Range", "ask again later"),
				"\"I aim with my heart,\" says Starfruit. His heart has never hit anything on purpose. "
				"He's been asked to leave three archery clubs and a wedding.") },
		{ "PUMPKIN",
			"Protects plants within its extra thick shell",
			ALMANAC("Pumpkins protect plants that are within their shells.",
				STAT("Toughness", "very high, twice a Wall-nut's")
				STAT("Special", "can be planted over another plant"),
				"Pumpkin remodeled. Double walls, new insulation, a breakfast nook. The rent went up accordingly. "
				"\"Location, location, location,\" says Pumpkin.") },
		{ "MAGNET_SHROOM",
			"Removes a metal object from a nearby zombie",
			ALMANAC("Magnet-shrooms remove helmets and other metal objects from zombies.",
				STAT("Range", "nearby zombies")
				STAT("Special", "gets very excited about metal")
				NOCTURNAL,
				"Magnet-shroom has waited all his life for a bucket of his own. He says that when he finally gets one he'll "
				"just burst. The plants next to him laughed. They should move.") },
		{ "CABBAGE_PULT",
			"Hurls cabbages at the enemy, when he gets around to it",
			ALMANAC("Cabbage-pults hurl cabbages at the enemy, in their own time.",
				STAT("Damage", "normal")
				STAT("Range", "lobbed")
				STAT("Firing speed", "slow"),
				"Cabbage-pult now works to rule. The rule says a cabbage must be inspected, weighed and thanked "
				"before launch. He wrote the rule.") },
		{ "FLOWER_POT",
			"Lets you plant on the roof. Now cheap and quick",
			ALMANAC("Flower Pots let you plant on the roof.",
				STAT("Special", "allows you to plant on the roof")
				STAT("Contents", "soil (99%)"),
				"\"Ninety-nine of us are completely normal,\" says Flower Pot. He won't discuss the other one. "
				"If you hear heavy footsteps, he was never here.") },
		{ "KERNEL_PULT",
			"Flings nothing but butter, slowly",
			ALMANAC("Kernel-pults fling butter at zombies. Only butter.",
				STAT("Damage", "normal")
				STAT("Range", "lobbed")
				STAT("Firing speed", "very slow")
				STAT("Special", "butter immobilizes zombies for 1 second"),
				"Kernel-pult ran out of corn and didn't tell anyone. It's the light, spreadable kind of butter, too. "
				"His brothers have noticed. They're waiting for him to say something.") },
		{ "COFFEE_BEAN",
			"Wakes up a mushroom, at double speed, for 30 seconds",
			ALMANAC("Coffee Beans wake up sleeping mushrooms and make them twice as fast.",
				STAT("Usage", "single use, instant")
				STAT("Special", "2x speed for 30 seconds, then back to sleep"),
				"\"THIS IS GREAT!\" says Coffee Bean. \"I could do this all day! I could lift a car! I could--\" "
				"Coffee Bean would like to lie down now.") },
		{ "GARLIC",
			"One bite brings every zombie into its lane",
			ALMANAC("When Garlic is bitten, all zombies on the screen switch to its lane.",
				STAT("Usage", "on contact")
				STAT("Special", "diverts everybody, to right here"),
				"Garlic was served with butter and herbs once, and word got around. \"There's a line now,\" he says, "
				"looking down the lane. \"There's one line.\"") },
		{ "UMBRELLA_LEAF",
			"Repels bungees, and sends basketballs elsewhere",
			ALMANAC("Umbrella Leaves protect adjacent plants from bungees and catapults.",
				STAT("Special", "bounces basketballs somewhere else"),
				"\"SPROING!\" says Umbrella Leaf. \"Where'd it go? Don't know! Not my department!\" From across the lawn "
				"comes a small thud, and then a smaller \"ow.\"") },
		{ "MARIGOLD",
			"Attracts very important visitors",
			ALMANAC("Marigolds are cheap, cheerful and extremely well connected.",
				STAT("Special", "knows a doctor"),
				"Marigold has a new boyfriend. He has a degree, a big house and an even bigger robot. \"You'll love "
				"him,\" she says. \"He's coming straight over. He'll need the whole lawn.\"") },
		{ "MELON_PULT",
			"Destroys the strongest zombie on the lawn, once a minute",
			ALMANAC("Melon-pults hurl a melon at the strongest zombie, wherever it is.",
				STAT("Damage", "total (light to those nearby)")
				STAT("Range", "the entire lawn")
				STAT("Firing speed", "once a minute"),
				"\"You can't rush quality,\" says Melon-pult, polishing the melon. \"Is that lane being overrun? I see. "
				"And is he the strongest? Then he can wait.\"") },
	};
}

void TrollApplyText(Sexy::SexyAppBase* theApp)
{
	for (const TrollPlantText& aText : gTrollPlantText)
	{
		std::string aName(aText.mPlantName);
		theApp->SetString(aName + "_TOOLTIP", aText.mToolTip);
		theApp->SetString(aName + "_DESCRIPTION", aText.mDescription);
	}

	// The almanac only knew three recharge speeds; the mod needs two more.
	theApp->SetString("WAIT_TIME_VERY_SHORT", "very fast");
	theApp->SetString("WAIT_TIME_MEDIUM", "medium");
}
