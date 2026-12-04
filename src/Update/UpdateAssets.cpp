#include "UpdateAssets.h"

#include <QSysInfo>

namespace Update {
namespace Assets {

namespace {

QString platformMarker(Platform platform) {
  switch (platform) {
  case Platform::MacOS:
    return QStringLiteral("macos");
  case Platform::Windows:
    return QStringLiteral("windows");
  case Platform::Linux:
    return QStringLiteral("linux");
  }

  return {};
}

bool isAssetFor(Platform platform, const QString &lowerName) {
  switch (platform) {
  case Platform::MacOS:
    return lowerName.endsWith(QStringLiteral(".dmg"));
  case Platform::Windows:
    return lowerName.endsWith(QStringLiteral(".exe")) ||
           lowerName.endsWith(QStringLiteral(".zip"));
  case Platform::Linux:
    return lowerName.endsWith(QStringLiteral(".appimage"));
  }

  return false;
}

// Чем выше вес, тем охотнее файл выбирается в запасном пути.
int fallbackWeight(Platform platform, const QString &lowerName, const QString &arch) {
  switch (platform) {
  case Platform::MacOS:
    // Один universal-пакет вместо раздельных Intel/ARM.
    if (lowerName.contains(QStringLiteral("universal"))) return 3;
    if (!arch.isEmpty() && lowerName.contains(arch)) return 2;
    return 1;
  case Platform::Windows:
    // В релиз публикуется установщик, portable остаётся артефактом CI,
    // но старые релизы отдавали именно архив.
    if (lowerName.contains(QStringLiteral("setup"))) return 3;
    if (lowerName.contains(QStringLiteral("portable"))) return 2;
    return 1;
  case Platform::Linux:
    if (lowerName.contains(QStringLiteral("x86_64"))) return 2;
    return 1;
  }

  return 0;
}

} // namespace

Platform currentPlatform() {
#if defined(Q_OS_MACOS) || defined(Q_OS_MAC)
  return Platform::MacOS;
#elif defined(Q_OS_WIN)
  return Platform::Windows;
#else
  return Platform::Linux;
#endif
}

QString currentArch() {
  const QString arch = QSysInfo::currentCpuArchitecture();

  if (arch.contains(QStringLiteral("arm")) || arch.contains(QStringLiteral("aarch64"))) {
    return QStringLiteral("arm64");
  }

  return QStringLiteral("x64");
}

QString expectedName(const QString &version, Platform platform) {
  switch (platform) {
  case Platform::MacOS:
    return QStringLiteral("YaMusic-%1-macos-universal.dmg").arg(version);
  case Platform::Windows:
    return QStringLiteral("YaMusic-%1-windows-x64-setup.exe").arg(version);
  case Platform::Linux:
    return QStringLiteral("YaMusic-%1-x86_64.AppImage").arg(version);
  }

  return {};
}

ReleaseAsset choose(const QList<ReleaseAsset> &assets, const QString &version,
                    Platform platform, const QString &arch) {
  const QString expected = expectedName(version, platform);

  for (const ReleaseAsset &asset : assets) {
    if (asset.name.compare(expected, Qt::CaseInsensitive) == 0) return asset;
  }

  // Имена в старых релизах и в ручных сборках отличались: подойдёт самый
  // близкий файл для этой платформы.
  const QString marker = platformMarker(platform);
  ReleaseAsset best;
  int bestWeight = 0;

  for (const ReleaseAsset &asset : assets) {
    const QString name = asset.name.toLower();

    if (!isAssetFor(platform, name)) continue;
    if (!name.contains(marker)) continue;

    const int weight = fallbackWeight(platform, name, arch);

    if (weight > bestWeight) {
      best = asset;
      bestWeight = weight;
    }
  }

  return best;
}

} // namespace Assets
} // namespace Update
