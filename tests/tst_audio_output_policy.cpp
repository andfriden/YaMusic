#include "../src/Player/AudioOutputPolicy.h"

#include <QtTest>

// Выбор устройства вывода: явно выбранное устройство, пока оно есть в
// списке, иначе системное по умолчанию; выход переключается, только когда
// желаемое устройство отличается от текущего и вообще существует.
class AudioOutputPolicyTest : public QObject {
  Q_OBJECT

private slots:
  void resolve_data();
  void resolve();
  void follow_data();
  void follow();
  void returnedDeviceIsFollowed();
};

void AudioOutputPolicyTest::resolve_data() {
  QTest::addColumn<QByteArray>("selected");
  QTest::addColumn<QByteArray>("defaultId");
  QTest::addColumn<QList<QByteArray>>("available");
  QTest::addColumn<QByteArray>("expected");

  const QList<QByteArray> both{"alsa_output.speaker", "bluez_output.headphones"};
  const QList<QByteArray> speakerOnly{"alsa_output.speaker"};

  QTest::newRow("selected available") << QByteArray("bluez_output.headphones")
                                      << QByteArray("alsa_output.speaker") << both
                                      << QByteArray("bluez_output.headphones");
  QTest::newRow("selected missing") << QByteArray("bluez_output.headphones")
                                    << QByteArray("alsa_output.speaker") << speakerOnly
                                    << QByteArray("alsa_output.speaker");
  QTest::newRow("nothing selected") << QByteArray() << QByteArray("alsa_output.speaker") << both
                                    << QByteArray("alsa_output.speaker");
  QTest::newRow("no devices") << QByteArray("bluez_output.headphones") << QByteArray()
                              << QList<QByteArray>() << QByteArray();
  QTest::newRow("selected is default") << QByteArray("alsa_output.speaker")
                                       << QByteArray("alsa_output.speaker") << both
                                       << QByteArray("alsa_output.speaker");
  QTest::newRow("nothing selected, no devices") << QByteArray() << QByteArray()
                                                << QList<QByteArray>() << QByteArray();
}

void AudioOutputPolicyTest::resolve() {
  QFETCH(QByteArray, selected);
  QFETCH(QByteArray, defaultId);
  QFETCH(QList<QByteArray>, available);
  QFETCH(QByteArray, expected);

  QCOMPARE(Playback::resolveAudioOutputId(selected, defaultId, available), expected);
}

void AudioOutputPolicyTest::follow_data() {
  QTest::addColumn<QByteArray>("current");
  QTest::addColumn<QByteArray>("target");
  QTest::addColumn<bool>("follow");

  QTest::newRow("no devices") << QByteArray("alsa_output.speaker") << QByteArray() << false;
  QTest::newRow("already on target") << QByteArray("alsa_output.speaker")
                                     << QByteArray("alsa_output.speaker") << false;
  QTest::newRow("target changed") << QByteArray("alsa_output.speaker")
                                  << QByteArray("bluez_output.headphones") << true;
  QTest::newRow("first device appears") << QByteArray() << QByteArray("bluez_output.headphones")
                                        << true;
}

void AudioOutputPolicyTest::follow() {
  QFETCH(QByteArray, current);
  QFETCH(QByteArray, target);
  QFETCH(bool, follow);

  QCOMPARE(Playback::audioOutputIdToFollow(current, target).has_value(), follow);
}

void AudioOutputPolicyTest::returnedDeviceIsFollowed() {
  // Выбранное устройство пропало — играет системное; когда оно вернулось,
  // автоматика снова переводит выход на него.
  const QList<QByteArray> available{"alsa_output.speaker", "bluez_output.headphones"};
  const QByteArray target = Playback::resolveAudioOutputId("bluez_output.headphones",
                                                           "alsa_output.speaker", available);
  const auto next = Playback::audioOutputIdToFollow("alsa_output.speaker", target);

  QVERIFY(next.has_value());
  QCOMPARE(*next, QByteArray("bluez_output.headphones"));
}

QTEST_GUILESS_MAIN(AudioOutputPolicyTest)

#include "tst_audio_output_policy.moc"
