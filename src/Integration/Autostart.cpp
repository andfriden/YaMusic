#include "Autostart.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Integration::Autostart {

namespace {

QString entryPath() {
  const QString configHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
  return configHome + QStringLiteral("/autostart/yamusic.desktop");
}

// Пусто, если приложение запущено не из AppImage.
QString appImagePath() {
  return QProcessEnvironment::systemEnvironment().value(QStringLiteral("APPIMAGE"));
}

QString executablePath() {
  const QString appImage = appImagePath();
  return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

// Экранирование Exec= по спецификации Desktop Entry: путь с
// зарезервированными символами берётся в двойные кавычки с экранированием
// ", `, $ и \, а затем — так как Exec это строковое значение — каждый
// обратный слеш удваивается ещё раз.
QString quotedExecArgument(const QString &argument) {
  static const QRegularExpression reserved(QStringLiteral(R"([\s"'\\><~|&;$*?#()`])"));
  if (!argument.contains(reserved)) return argument;

  QString escaped;
  for (const QChar c : argument) {
    if (c == u'"' || c == u'`' || c == u'$' || c == u'\\') escaped += u'\\';
    escaped += c;
  }
  escaped.replace(u'\\', QStringLiteral("\\\\"));
  return u'"' + escaped + u'"';
}

// Обратное к quotedExecArgument() только для первого аргумента Exec= —
// больше refresh() ничего не нужно.
QString firstExecArgument(const QString &exec) {
  if (!exec.startsWith(u'"')) return exec.section(u' ', 0, 0);

  QString unescaped = exec;
  unescaped.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));

  QString result;
  for (int i = 1; i < unescaped.size(); ++i) {
    const QChar c = unescaped[i];
    if (c == u'\\' && i + 1 < unescaped.size()) {
      result += unescaped[++i];
    } else if (c == u'"') {
      break;
    } else {
      result += c;
    }
  }
  return result;
}

// Ключи только группы [Desktop Entry]; этого достаточно для нескольких
// читаемых полей, без INI-разбора QSettings, который портит специальные
// ключи и значения.
QHash<QString, QString> readEntry() {
  QHash<QString, QString> keys;

  QFile file(entryPath());
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return keys;

  bool inMainGroup = false;
  while (!file.atEnd()) {
    const QString line = QString::fromUtf8(file.readLine()).trimmed();
    if (line.startsWith(u'[')) {
      inMainGroup = line == QLatin1String("[Desktop Entry]");
      continue;
    }
    const qsizetype eq = line.indexOf(u'=');
    if (inMainGroup && eq > 0) {
      keys.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
  }
  return keys;
}

bool writeEntry() {
  const QString path = entryPath();
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    qWarning() << "Autostart: can't create" << QFileInfo(path).absolutePath();
    return false;
  }

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    qWarning() << "Autostart: can't write" << path << file.errorString();
    return false;
  }

  const QString exec =
      quotedExecArgument(executablePath()) + u' ' + QLatin1String(kLaunchedAtLoginArgument);
  const QString contents =
      QStringLiteral("[Desktop Entry]\n"
                     "Type=Application\n"
                     "Name=YaMusic\n"
                     "Comment=Yandex Music desktop client\n"
                     "Exec=%1\n"
                     "Icon=yamusic\n"
                     "Terminal=false\n"
                     "X-GNOME-Autostart-enabled=true\n")
          .arg(exec);
  file.write(contents.toUtf8());
  if (!file.commit()) {
    qWarning() << "Autostart: can't write" << path << file.errorString();
    return false;
  }
  return true;
}

} // namespace

bool isEnabled() {
  if (!QFileInfo::exists(entryPath())) return false;

  const QHash<QString, QString> keys = readEntry();
  return keys.value(QStringLiteral("Hidden")) != QLatin1String("true") &&
         keys.value(QStringLiteral("X-GNOME-Autostart-enabled")) != QLatin1String("false");
}

bool setEnabled(bool enabled) {
  if (enabled) return writeEntry();

  const QString path = entryPath();
  if (QFileInfo::exists(path) && !QFile::remove(path)) {
    qWarning() << "Autostart: can't remove" << path;
    return false;
  }
  return true;
}

void refresh() {
  if (!isEnabled()) return;

  const QString target = firstExecArgument(readEntry().value(QStringLiteral("Exec")));
  // Новый AppImage обычно лежит рядом со старым, который ещё не удалён,
  // поэтому запись следует за запущенным AppImage. Сборка из каталога
  // сборки не должна перехватывать запись установленного приложения.
  const bool fromAppImage = !appImagePath().isEmpty();
  const bool gone = !QFileInfo::exists(target);
  const bool anotherAppImage =
      fromAppImage && QFileInfo(target) != QFileInfo(executablePath());
  if (gone || anotherAppImage) {
    qInfo() << "Autostart: entry pointed at" << target << (gone ? "(missing)" : "")
            << "- re-pointing at" << executablePath();
    writeEntry();
  }
}

} // namespace Integration::Autostart
