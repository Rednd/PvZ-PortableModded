#ifndef __TROLLTEXT_H__
#define __TROLLTEXT_H__

namespace Sexy { class SexyAppBase; }

// Troll mod: replaces the tooltips and almanac entries of the changed plants.
// Call after the game's own string files have been loaded.
void TrollApplyText(Sexy::SexyAppBase* theApp);

#endif
