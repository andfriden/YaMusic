#pragma once

#include "ReleaseInfo.h"

#include <QList>
#include <QString>

namespace Update {
namespace Assets {

// Платформа, под которую выбирается файл релиза.
enum class Platform { MacOS, Windows, Linux };

// Платформа и разрядность этого компьютера.
Platform currentPlatform();
QString currentArch();

// Имя файла, который публикует CI для этой платформы.
QString expectedName(const QString &version, Platform platform);

// Файл релиза для платформы. Сначала ищется точное имя из CI, затем —
// подходящий файл из старых релизов: универсальный DMG, DMG под
// разрядность компьютера, portable-сборка Windows.
ReleaseAsset choose(const QList<ReleaseAsset> &assets, const QString &version,
                    Platform platform, const QString &arch);

} // namespace Assets
} // namespace Update
