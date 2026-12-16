// Copyright Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QStringList>
#include <fmt/format.h>
#include "citra_qt/util/bundled_mods.h"
#include "common/file_util.h"
#include "common/hash.h"
#include "common/logging/log.h"
#include "core/file_sys/bundled_mods.h"

namespace QtBundledMods {

namespace {

constexpr char RESOURCES[] = ":/bundled_mods";

std::string root;

/// Where the mods are unpacked to
std::string Folder() {
    return FileUtil::GetUserPath(FileUtil::UserPath::CacheDir) + "bundled_mods/";
}

/// The text of a mod.ini, as key and value pairs ("variant" and "state" can come more than once)
std::vector<std::pair<QString, QString>> ReadIni(const QString& path) {
    std::vector<std::pair<QString, QString>> entries;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return entries;
    }
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (QString line : lines) {
        // (As the core reads it: a comment runs from ';' or '#' to the end of the line)
        for (const QChar mark : {QLatin1Char(';'), QLatin1Char('#')}) {
            if (const qsizetype at = line.indexOf(mark); at >= 0) {
                line.truncate(at);
            }
        }
        const qsizetype equals = line.indexOf(QLatin1Char('='));
        if (equals < 0) {
            continue;
        }
        entries.emplace_back(line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
    }
    return entries;
}

} // Anonymous namespace

void Install() {
    // The files, in a fixed order, and a hash of their names and contents: unpacked again only
    // where that differs from the one unpacked last
    std::vector<std::pair<QString, QByteArray>> files;
    QDirIterator it(QString::fromLatin1(RESOURCES), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        // (Its path in the folder: what follows ":/bundled_mods/")
        files.emplace_back(path.mid(static_cast<qsizetype>(std::size(RESOURCES))), file.readAll());
    }
    if (files.empty()) {
        LOG_INFO(Frontend, "No built-in mods in this build");
        return;
    }
    std::sort(files.begin(), files.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    u64 hash = 0;
    for (const auto& [name, data] : files) {
        const QByteArray name_bytes = name.toUtf8();
        hash = hash * 31 + Common::ComputeHash64(name_bytes.constData(), name_bytes.size());
        hash = hash * 31 + Common::ComputeHash64(data.constData(), data.size());
    }
    const std::string stamp = fmt::format("{:016x}", hash);

    const std::string folder = Folder();
    const std::string stamp_path = folder + ".version";
    std::string unpacked;
    FileUtil::ReadFileToString(true, stamp_path, unpacked);
    if (unpacked != stamp) {
        FileUtil::DeleteDirRecursively(folder);
        bool written = true;
        for (const auto& [name, data] : files) {
            const std::string path = folder + name.toStdString();
            written &= FileUtil::CreateFullPath(path) &&
                       FileUtil::WriteStringToFile(
                           false, path, std::string_view(data.constData(), data.size())) ==
                           static_cast<std::size_t>(data.size());
        }
        if (!written) {
            LOG_ERROR(Frontend, "Could not unpack the built-in mods to {}", folder);
            return;
        }
        FileUtil::WriteStringToFile(true, stamp_path, stamp);
        LOG_INFO(Frontend, "Unpacked {} files of built-in mods to {}", files.size(), folder);
    }
    root = folder;
    FileSys::BundledMods::SetRoot(root);
}

std::vector<Mod> ModsFor(u64 title_id) {
    std::vector<Mod> mods;
    if (root.empty()) {
        return mods;
    }
    const QDir game_dir(QString::fromStdString(fmt::format("{}{:016X}", root, title_id)));
    for (const QString& id : game_dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const auto entries = ReadIni(game_dir.filePath(id + QStringLiteral("/mod.ini")));
        if (entries.empty()) {
            continue;
        }
        Mod mod;
        mod.id = id;
        mod.name = id;
        for (const auto& [key, value] : entries) {
            if (key == QStringLiteral("name")) {
                mod.name = value;
            } else if (key == QStringLiteral("version")) {
                mod.version = value;
            } else if (key == QStringLiteral("description")) {
                mod.description = value;
            } else if (key == QStringLiteral("credit")) {
                mod.credit = value;
            } else if (key == QStringLiteral("fps")) {
                mod.fps = value.toInt();
            } else if (key == QStringLiteral("refresh")) {
                mod.refresh = std::clamp(value.toInt(), 1, 2);
            } else if (key == QStringLiteral("addon")) {
                mod.addon = value != QStringLiteral("0");
            } else if (key == QStringLiteral("wide")) {
                mod.wide = value != QStringLiteral("0");
            }
        }
        mods.push_back(std::move(mod));
    }
    std::stable_sort(mods.begin(), mods.end(),
                     [](const Mod& a, const Mod& b) { return a.fps < b.fps; });
    return mods;
}

} // namespace QtBundledMods
