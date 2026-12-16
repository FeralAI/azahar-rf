// Copyright Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#include <algorithm>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QVBoxLayout>
#include <fmt/format.h>
#include "citra_qt/configuration/configure_mods.h"
#include "common/file_util.h"
#include "common/settings.h"

namespace {

/// The file an external mod's folder keeps its name in (as on Android)
constexpr char MOD_NAME_FILE[] = "mod_name.txt";

/// What a folder holds where it is a mod for the game itself (as on Android)
bool HasModContent(const QDir& dir) {
    static const QStringList files{QStringLiteral("code.ips"),  QStringLiteral("code.bps"),
                                   QStringLiteral("code.bin"),  QStringLiteral("exheader.bin"),
                                   QStringLiteral("romfs.bin"), QStringLiteral("banner.bnr"),
                                   QStringLiteral("icon.bin"),  QStringLiteral("logo.bcma.lz")};
    static const QStringList dirs{QStringLiteral("exefs"), QStringLiteral("romfs"),
                                  QStringLiteral("romfs_ext")};
    for (const QFileInfo& entry :
         dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString name = entry.fileName().toLower();
        if (entry.isDir() ? dirs.contains(name) && !QDir(entry.filePath()).isEmpty()
                          : files.contains(name)) {
            return true;
        }
    }
    return false;
}

/// The folder in what the user picked that holds the mod: the folder itself, <title id>/ in it,
/// luma/titles/<title id>/, or the one folder it holds (empty if none of them)
QString ModContentDir(const QString& picked, const QString& title_id) {
    const QDir dir(picked);
    if (HasModContent(dir)) {
        return picked;
    }
    for (const QString& sub : QStringList{title_id, QStringLiteral("luma/titles/") + title_id}) {
        // (Folder names are compared whatever their case, as the title id can be in either)
        QString path = dir.path();
        bool found = true;
        for (const QString& part : sub.split(QLatin1Char('/'))) {
            const QStringList entries = QDir(path).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            const auto it = std::find_if(entries.begin(), entries.end(), [&](const QString& e) {
                return e.compare(part, Qt::CaseInsensitive) == 0;
            });
            if (it == entries.end()) {
                found = false;
                break;
            }
            path = QDir(path).filePath(*it);
        }
        if (found && HasModContent(QDir(path))) {
            return path;
        }
    }
    const QStringList subdirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QStringList files = dir.entryList(QDir::Files);
    if (subdirs.size() == 1 && files.isEmpty() && HasModContent(QDir(dir.filePath(subdirs[0])))) {
        return dir.filePath(subdirs[0]);
    }
    return {};
}

bool CopyRecursively(const QString& from, const QString& to) {
    if (!QDir().mkpath(to)) {
        return false;
    }
    const QDir source(from);
    // (Links are left out: one to a folder above it would have it copied without end)
    for (const QFileInfo& entry : source.entryInfoList(
             QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks)) {
        const QString target = QDir(to).filePath(entry.fileName());
        if (entry.isDir() ? !CopyRecursively(entry.filePath(), target)
                          : !QFile::copy(entry.filePath(), target)) {
            return false;
        }
    }
    return true;
}

QString ModDescription(const QtBundledMods::Mod& mod) {
    QStringList lines;
    if (!mod.description.isEmpty()) {
        lines << mod.description;
    }
    if (!mod.version.isEmpty()) {
        lines << ConfigureMods::tr("For version: %1").arg(mod.version);
    }
    if (mod.refresh > 1) {
        lines << ConfigureMods::tr("Runs the emulated display at %1 Hz: it is seen in full only on "
                                   "a display that refreshes as fast.")
                     .arg(60 * mod.refresh);
    }
    if (!mod.credit.isEmpty()) {
        lines << ConfigureMods::tr("Credit: %1").arg(mod.credit);
    }
    return lines.join(QLatin1Char('\n'));
}

} // Anonymous namespace

ConfigureMods::ConfigureMods(u64 title_id_, QWidget* parent)
    : QWidget(parent), title_id{title_id_}, mods{QtBundledMods::ModsFor(title_id_)} {
    auto* const layout = new QVBoxLayout(this);

    auto* const note = new QLabel(
        tr("Mods are put into the game when it starts: a change takes effect at its next start."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* const built_in = new QGroupBox(tr("Built-in Mods"), this);
    auto* const built_in_layout = new QVBoxLayout(built_in);
    AddBuiltInMods(built_in_layout);
    layout->addWidget(built_in);

    auto* const external = new QGroupBox(tr("External Mods"), this);
    auto* const external_layout = new QVBoxLayout(external);
    auto* const external_note = new QLabel(
        tr("Mod folders imported for this game, each turned on or off on its own. Those that are "
           "on are used in this order, before any mod in the game's own load/mods folder."),
        external);
    external_note->setWordWrap(true);
    external_layout->addWidget(external_note);
    external_list = new QListWidget(external);
    external_layout->addWidget(external_list);
    auto* const buttons = new QHBoxLayout;
    auto* const import_button = new QPushButton(tr("Import Folder..."), external);
    remove_button = new QPushButton(tr("Remove"), external);
    auto* const open_button = new QPushButton(tr("Open Folder"), external);
    buttons->addWidget(import_button);
    buttons->addWidget(remove_button);
    buttons->addStretch();
    buttons->addWidget(open_button);
    external_layout->addLayout(buttons);
    layout->addWidget(external, 1);

    connect(import_button, &QPushButton::clicked, this, &ConfigureMods::ImportExternalMod);
    connect(remove_button, &QPushButton::clicked, this, &ConfigureMods::RemoveExternalMod);
    connect(open_button, &QPushButton::clicked, this, [this] {
        QDir().mkpath(ExternalRoot());
        QDesktopServices::openUrl(QUrl::fromLocalFile(ExternalRoot()));
    });
    connect(external_list, &QListWidget::currentRowChanged, this,
            [this](int row) { remove_button->setEnabled(row >= 0); });

    SetConfiguration();
}

ConfigureMods::~ConfigureMods() = default;

void ConfigureMods::AddBuiltInMods(QVBoxLayout* layout) {
    for (const auto& mod : mods) {
        if (!mod.addon) {
            frame_rate_mods.push_back(&mod);
        }
    }
    if (mods.empty()) {
        layout->addWidget(new QLabel(tr("There are no built-in mods for this game."), this));
        return;
    }

    if (!frame_rate_mods.empty()) {
        layout->addWidget(new QLabel(tr("Frame rate:"), this));
        frame_rate_group = new QButtonGroup(this);
        auto* const none = new QRadioButton(tr("None (the game's own)"), this);
        frame_rate_group->addButton(none, 0);
        layout->addWidget(none);
        for (std::size_t index = 0; index < frame_rate_mods.size(); index++) {
            const auto& mod = *frame_rate_mods[index];
            auto* const button = new QRadioButton(mod.name, this);
            button->setToolTip(ModDescription(mod));
            frame_rate_group->addButton(button, static_cast<int>(index) + 1);
            layout->addWidget(button);
        }
    }

    bool has_addons = false;
    for (const auto& mod : mods) {
        if (!mod.addon) {
            continue;
        }
        if (!has_addons) {
            layout->addWidget(new QLabel(tr("Add-ons:"), this));
            has_addons = true;
        }
        auto* const box = new QCheckBox(mod.name, this);
        QString description = ModDescription(mod);
        if (mod.wide) {
            // The core puts it in whenever the 16:9 top screen is on, and leaves it out otherwise
            box->setEnabled(false);
            box->setChecked(Settings::values.wide_top_screen.GetValue());
            box->setText(tr("%1 (with the 16:9 top screen)").arg(mod.name));
            description += QStringLiteral("\n") +
                           tr("Used whenever the 16:9 top screen is on (Layout), and only then.");
        }
        box->setToolTip(description.trimmed());
        addon_boxes.emplace_back(box, &mod);
        layout->addWidget(box);
    }
}

void ConfigureMods::SetConfiguration() {
    const QStringList chosen = QString::fromStdString(Settings::values.fps_mod.GetValue())
                                   .split(QLatin1Char('+'), Qt::SkipEmptyParts);
    unknown_mods.clear();
    for (const QString& id : chosen) {
        if (std::none_of(mods.begin(), mods.end(),
                         [&id](const QtBundledMods::Mod& mod) { return mod.id == id; })) {
            unknown_mods << id;
        }
    }
    if (frame_rate_group) {
        int checked = 0;
        for (std::size_t index = 0; index < frame_rate_mods.size(); index++) {
            if (chosen.contains(frame_rate_mods[index]->id)) {
                checked = static_cast<int>(index) + 1;
                break;
            }
        }
        frame_rate_group->button(checked)->setChecked(true);
    }
    for (auto& [box, mod] : addon_boxes) {
        if (!mod->wide) {
            box->setChecked(chosen.contains(mod->id));
        }
    }
    LoadExternalMods(QString::fromStdString(Settings::values.external_mods.GetValue())
                         .split(QLatin1Char('+'), Qt::SkipEmptyParts));
}

void ConfigureMods::ApplyConfiguration() {
    // At most one frame-rate mod, then the add-ons (the 16:9 one is left to the core)
    QStringList chosen;
    if (frame_rate_group && frame_rate_group->checkedId() > 0) {
        chosen << frame_rate_mods[frame_rate_group->checkedId() - 1]->id;
    }
    for (const auto& [box, mod] : addon_boxes) {
        if (!mod->wide && box->isChecked()) {
            chosen << mod->id;
        }
    }
    chosen << unknown_mods;
    Settings::values.fps_mod = chosen.join(QLatin1Char('+')).toStdString();

    QStringList enabled;
    for (int row = 0; row < external_list->count(); row++) {
        const QListWidgetItem* item = external_list->item(row);
        if (item->checkState() == Qt::Checked) {
            enabled << item->data(Qt::UserRole).toString();
        }
    }
    Settings::values.external_mods = enabled.join(QLatin1Char('+')).toStdString();
}

QString ConfigureMods::ExternalRoot() const {
    return QString::fromStdString(fmt::format(
        "{}mods/{:016X}/external", FileUtil::GetUserPath(FileUtil::UserPath::LoadDir), title_id));
}

void ConfigureMods::LoadExternalMods(const QStringList& enabled) {
    external_list->clear();
    // The ones turned on first, in the order they are used, then the others by name
    QStringList ids = QDir(ExternalRoot()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    std::stable_sort(ids.begin(), ids.end(), [&enabled](const QString& a, const QString& b) {
        const auto place = [&enabled](const QString& id) {
            const qsizetype at = enabled.indexOf(id);
            return at < 0 ? enabled.size() : at;
        };
        return place(a) < place(b);
    });
    for (const QString& id : ids) {
        QString name = id;
        QFile name_file(QDir(ExternalRoot())
                            .filePath(id + QLatin1Char('/') + QString::fromLatin1(MOD_NAME_FILE)));
        if (name_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString read = QString::fromUtf8(name_file.readAll()).trimmed();
            if (!read.isEmpty()) {
                name = read;
            }
        }
        auto* const item = new QListWidgetItem(name, external_list);
        item->setData(Qt::UserRole, id);
        item->setToolTip(QDir(ExternalRoot()).filePath(id));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(enabled.contains(id) ? Qt::Checked : Qt::Unchecked);
    }
    remove_button->setEnabled(external_list->currentRow() >= 0);
}

void ConfigureMods::ImportExternalMod() {
    const QString picked =
        QFileDialog::getExistingDirectory(this, tr("Select the Mod's Folder"), QString());
    if (picked.isEmpty()) {
        return;
    }
    const QString title = QStringLiteral("%1").arg(title_id, 16, 16, QLatin1Char('0')).toUpper();
    const QString content = ModContentDir(picked, title);
    if (content.isEmpty()) {
        QMessageBox::warning(
            this, tr("Import Mod"),
            tr("No mod was found in that folder. A mod's folder holds code.ips, code.bps, "
               "exheader.bin, an exefs or romfs folder or the like, directly or in a folder "
               "named after the game's title ID (%1).")
                .arg(title));
        return;
    }

    // Its name: the folder's, or where that says nothing (a folder named "romfs" or after the
    // title ID, say), its parent's too
    static const QStringList generic{
        QStringLiteral("citra"), QStringLiteral("3ds"),    QStringLiteral("azahar"),
        QStringLiteral("exefs"), QStringLiteral("romfs"),  QStringLiteral("mod"),
        QStringLiteral("mods"),  QStringLiteral("titles"), QStringLiteral("luma")};
    const QFileInfo picked_info(picked);
    QString name = picked_info.fileName().trimmed();
    if (name.isEmpty() || generic.contains(name.toLower()) ||
        name.compare(title, Qt::CaseInsensitive) == 0) {
        const QString parent = picked_info.dir().dirName().trimmed();
        if (!parent.isEmpty()) {
            name = name.isEmpty() || name.compare(title, Qt::CaseInsensitive) == 0
                       ? parent
                       : QStringLiteral("%1 (%2)").arg(parent, name);
        }
    }
    if (name.isEmpty()) {
        name = tr("External Mod");
    }

    // Its folder: the name, made safe ('+' parts the setting's list)
    QString id = name;
    id.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._ -]")), QStringLiteral("_"));
    id = id.trimmed().left(64);
    if (id.isEmpty() || id == QStringLiteral(".") || id == QStringLiteral("..")) {
        id = QStringLiteral("mod");
    }
    const QDir root(ExternalRoot());
    // Not a folder the mods are kept in, or one holding it (it would be copied into itself)
    // (The folder is compared where links lead, and where it is not made yet, as it would be)
    const QString content_path = QDir(content).canonicalPath();
    const QString root_canonical = QDir(ExternalRoot()).canonicalPath();
    const QString root_path =
        root_canonical.isEmpty() ? QDir(ExternalRoot()).absolutePath() : root_canonical;
    const auto contains = [](const QString& outer, const QString& inner) {
        return !outer.isEmpty() && (inner == outer || inner.startsWith(outer + QLatin1Char('/')));
    };
    if (contains(content_path, root_path) || contains(root_path, content_path)) {
        QMessageBox::warning(this, tr("Import Mod"),
                             tr("That folder holds this game's external mods, or is one of them. "
                                "Pick a mod's folder from elsewhere."));
        return;
    }
    QString unique = id;
    for (int index = 2; root.exists(unique); index++) {
        unique = QStringLiteral("%1_%2").arg(id).arg(index);
    }
    const QString target = root.filePath(unique);

    if (!CopyRecursively(content, target)) {
        QDir(target).removeRecursively();
        QMessageBox::warning(this, tr("Import Mod"),
                             tr("The mod could not be copied to %1.").arg(target));
        return;
    }
    QFile name_file(QDir(target).filePath(QString::fromLatin1(MOD_NAME_FILE)));
    if (name_file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        name_file.write(name.toUtf8());
    }

    // Kept as it is in the list, with the new one turned on
    QStringList enabled;
    for (int row = 0; row < external_list->count(); row++) {
        const QListWidgetItem* item = external_list->item(row);
        if (item->checkState() == Qt::Checked) {
            enabled << item->data(Qt::UserRole).toString();
        }
    }
    enabled << unique;
    LoadExternalMods(enabled);
}

void ConfigureMods::RemoveExternalMod() {
    QListWidgetItem* const item = external_list->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(
            this, tr("Remove Mod"), tr("Delete the mod \"%1\" and its files?").arg(item->text()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QDir(ExternalRoot()).filePath(id);
    // (A link put there is removed itself, not what it leads to)
    const bool removed =
        QFileInfo(path).isSymLink() ? QFile::remove(path) : QDir(path).removeRecursively();
    if (!removed) {
        QMessageBox::warning(this, tr("Remove Mod"), tr("The mod's folder could not be deleted."));
    }
    QStringList enabled;
    for (int row = 0; row < external_list->count(); row++) {
        const QListWidgetItem* other = external_list->item(row);
        if (other != item && other->checkState() == Qt::Checked) {
            enabled << other->data(Qt::UserRole).toString();
        }
    }
    LoadExternalMods(enabled);
}
