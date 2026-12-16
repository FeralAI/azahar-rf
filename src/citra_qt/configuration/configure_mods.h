// Copyright Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#pragma once

#include <vector>
#include <QString>
#include <QWidget>
#include "citra_qt/util/bundled_mods.h"
#include "common/common_types.h"

class QButtonGroup;
class QCheckBox;
class QListWidget;
class QPushButton;
class QVBoxLayout;

/**
 * A game's Mods tab: the app's built-in mods for it (one frame-rate mod and any add-ons, see
 * FileSys::BundledMods), and its external mods, folders the user imported into
 * load/mods/<title id>/external/ and turns on and off. The choices are per game settings, used
 * when the game starts: Settings::values.fps_mod and Settings::values.external_mods.
 */
class ConfigureMods : public QWidget {
    Q_OBJECT

public:
    explicit ConfigureMods(u64 title_id, QWidget* parent = nullptr);
    ~ConfigureMods() override;

    void SetConfiguration();
    void ApplyConfiguration();

private:
    void AddBuiltInMods(QVBoxLayout* layout);
    void LoadExternalMods(const QStringList& enabled);
    void ImportExternalMod();
    void RemoveExternalMod();
    /// The folder the game's external mods are in
    QString ExternalRoot() const;

    u64 title_id;
    std::vector<QtBundledMods::Mod> mods;
    /// The frame-rate mods' buttons, "None" first: their place in it is that in frame_rate_mods
    QButtonGroup* frame_rate_group = nullptr;
    std::vector<const QtBundledMods::Mod*> frame_rate_mods;
    std::vector<std::pair<QCheckBox*, const QtBundledMods::Mod*>> addon_boxes;
    /// Chosen mods that are not there (from another build): kept as they are
    QStringList unknown_mods;
    QListWidget* external_list = nullptr;
    QPushButton* remove_button = nullptr;
};
