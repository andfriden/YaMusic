#pragma once

#include <QObject>
#include <QString>
#include <memory>

// Трей для Linux через StatusNotifierItem (org.kde.StatusNotifierItem +
// com.canonical.dbusmenu). Qt Labs Platform на Linux умеет только XEmbed,
// а GNOME без расширения AppIndicator его не показывает, зато умеет SNI.
// На остальных платформах класс остаётся неактивным, а трей рисует
// SystemTrayIcon из Qt Labs Platform в Main.qml.
class TrayController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged)

  // Состояние, из которого собираются подписи и доступность пунктов меню.
  Q_PROPERTY(bool windowVisible READ windowVisible WRITE setWindowVisible NOTIFY
                 windowVisibleChanged)
  Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
  Q_PROPERTY(bool hasTrack READ hasTrack WRITE setHasTrack NOTIFY hasTrackChanged)
  Q_PROPERTY(bool canSkip READ canSkip WRITE setCanSkip NOTIFY canSkipChanged)
  Q_PROPERTY(QString tooltip READ tooltip WRITE setTooltip NOTIFY tooltipChanged)

public:
  explicit TrayController(QObject *parent = nullptr);
  ~TrayController() override;

  bool isAvailable() const;

  bool windowVisible() const;
  void setWindowVisible(bool visible);

  bool playing() const;
  void setPlaying(bool playing);

  bool hasTrack() const;
  void setHasTrack(bool hasTrack);

  bool canSkip() const;
  void setCanSkip(bool canSkip);

  QString tooltip() const;
  void setTooltip(const QString &tooltip);

signals:
  void availableChanged();
  void windowVisibleChanged();
  void playingChanged();
  void hasTrackChanged();
  void canSkipChanged();
  void tooltipChanged();

  // Щелчки в меню трея: действия выполняет QML, у которого есть окно
  // и AppController.
  void toggleWindowRequested();
  void playPauseRequested();
  void nextRequested();
  void previousRequested();
  void quitRequested();

private:
  class Private;
  std::unique_ptr<Private> m_private;
};
