#include "../src/Update/UpdateAssets.h"

#include <QtTest>

using Update::Assets::Platform;
using Update::ReleaseAsset;

namespace {

ReleaseAsset asset(const QString &name) {
  ReleaseAsset value;
  value.name = name;
  value.url = QUrl(QStringLiteral("https://example.com/") + name);
  value.size = 1024;
  return value;
}

QList<ReleaseAsset> releaseAssets() {
  return {
      asset(QStringLiteral("YaMusic-0.18.0-linux-x86_64.tar.gz")),
      asset(QStringLiteral("YaMusic-0.18.0-x86_64.AppImage")),
      asset(QStringLiteral("YaMusic-0.18.0-windows-x64-setup.exe")),
      asset(QStringLiteral("YaMusic-0.18.0-windows-x64-portable.zip")),
      asset(QStringLiteral("YaMusic-0.18.0-macos-universal.dmg")),
  };
}

} // namespace

class TstUpdateAssets : public QObject {
  Q_OBJECT

private slots:
  void expectedNames();
  void macosPrefersUniversal();
  void macosFindsLegacyArchAsset();
  void windowsPrefersInstaller();
  void windowsFindsLegacyPortable();
  void linuxFindsAppImage();
  void missingAsset();

  void macosUniversalWorksOnBothArchitectures();
};

void TstUpdateAssets::expectedNames() {
  QCOMPARE(Update::Assets::expectedName(QStringLiteral("0.18.0"), Platform::MacOS),
           QStringLiteral("YaMusic-0.18.0-macos-universal.dmg"));
  QCOMPARE(Update::Assets::expectedName(QStringLiteral("0.18.0"), Platform::Windows),
           QStringLiteral("YaMusic-0.18.0-windows-x64-setup.exe"));
  QCOMPARE(Update::Assets::expectedName(QStringLiteral("0.18.0"), Platform::Linux),
           QStringLiteral("YaMusic-0.18.0-x86_64.AppImage"));
}

void TstUpdateAssets::macosPrefersUniversal() {
  const ReleaseAsset chosen = Update::Assets::choose(releaseAssets(), QStringLiteral("0.18.0"),
                                                     Platform::MacOS, QStringLiteral("x64"));

  QCOMPARE(chosen.name, QStringLiteral("YaMusic-0.18.0-macos-universal.dmg"));
}

void TstUpdateAssets::macosFindsLegacyArchAsset() {
  const QList<ReleaseAsset> assets = {
      asset(QStringLiteral("YaMusic-0.17.0-macos-arm64.dmg")),
      asset(QStringLiteral("YaMusic-0.17.0-macos-x64.dmg")),
  };

  QCOMPARE(Update::Assets::choose(assets, QStringLiteral("0.17.0"), Platform::MacOS,
                                  QStringLiteral("x64"))
               .name,
           QStringLiteral("YaMusic-0.17.0-macos-x64.dmg"));
  QCOMPARE(Update::Assets::choose(assets, QStringLiteral("0.17.0"), Platform::MacOS,
                                  QStringLiteral("arm64"))
               .name,
           QStringLiteral("YaMusic-0.17.0-macos-arm64.dmg"));
}

void TstUpdateAssets::windowsPrefersInstaller() {
  const ReleaseAsset chosen = Update::Assets::choose(releaseAssets(), QStringLiteral("0.18.0"),
                                                     Platform::Windows, QStringLiteral("x64"));

  QCOMPARE(chosen.name, QStringLiteral("YaMusic-0.18.0-windows-x64-setup.exe"));
}

void TstUpdateAssets::windowsFindsLegacyPortable() {
  const QList<ReleaseAsset> assets = {
      asset(QStringLiteral("YaMusic-0.15.0-windows-x64-portable.zip")),
  };

  QCOMPARE(Update::Assets::choose(assets, QStringLiteral("0.15.0"), Platform::Windows,
                                  QStringLiteral("x64"))
               .name,
           QStringLiteral("YaMusic-0.15.0-windows-x64-portable.zip"));
}

void TstUpdateAssets::linuxFindsAppImage() {
  const ReleaseAsset chosen = Update::Assets::choose(releaseAssets(), QStringLiteral("0.18.0"),
                                                     Platform::Linux, QStringLiteral("x64"));

  QCOMPARE(chosen.name, QStringLiteral("YaMusic-0.18.0-x86_64.AppImage"));
}

void TstUpdateAssets::missingAsset() {
  const QList<ReleaseAsset> assets = {
      asset(QStringLiteral("YaMusic-0.18.0-x86_64.AppImage")),
  };

  QVERIFY(Update::Assets::choose(assets, QStringLiteral("0.18.0"), Platform::MacOS,
                                 QStringLiteral("x64"))
              .name.isEmpty());
  QVERIFY(Update::Assets::choose({}, QStringLiteral("0.18.0"), Platform::Linux,
                                 QStringLiteral("x64"))
              .name.isEmpty());
}

void TstUpdateAssets::macosUniversalWorksOnBothArchitectures() {
  // Регрессия: после перехода на universal-сборку имя не содержит ни x64,
  // ни arm64, и поиск по разрядности переставал находить пакет.
  const ReleaseAsset chosen = Update::Assets::choose(releaseAssets(), QStringLiteral("0.18.0"),
                                                     Platform::MacOS, QStringLiteral("arm64"));

  QVERIFY(!chosen.name.isEmpty());
  QCOMPARE(chosen.name, QStringLiteral("YaMusic-0.18.0-macos-universal.dmg"));
}

QTEST_APPLESS_MAIN(TstUpdateAssets)

#include "tst_update_assets.moc"
