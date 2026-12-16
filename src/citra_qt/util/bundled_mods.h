// Copyright Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#pragma once

#include <vector>
#include <QString>
#include "common/common_types.h"

/**
 * The app's built-in mods (FileSys::BundledMods) for the desktop: they come with the app as Qt
 * resources, from the same folder as Android's (src/android/app/src/main/assets/bundled_mods),
 * and are unpacked to the cache folder for the core, which reads them as files.
 */
namespace QtBundledMods {

struct Mod {
    /// The folder's name: what the game's fps_mod setting keeps as its choice
    QString id;
    QString name;
    QString version;
    QString description;
    /// Whose work or research it builds on
    QString credit;
    /// The frame rate it gives
    int fps = 60;
    /// The emulated display's rate it needs, in multiples of 60 Hz
    int refresh = 1;
    /// An add-on (a free camera, say), ticked on its own; the others are frame-rate mods, of which
    /// a game has one at a time
    bool addon = false;
    /// The 16:9 top screen's companion add-on: used by the core whenever that setting is on
    bool wide = false;
};

/// Unpacks the mods (again only after they changed) and tells the core where they are
void Install();

/// The mods there are for a game, slowest frame rate first (empty where none or not installed)
std::vector<Mod> ModsFor(u64 title_id);

} // namespace QtBundledMods
