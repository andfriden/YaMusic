#include "../src/Player/AudioOutputPolicy.h"

#include <QtTest>

// Выбор устройства вывода по умолчанию: выход переключается только когда
// системное устройство по умолчанию сменилось и оно вообще есть.
class AudioOutputPolicyTest : public QObject {
  Q_OBJECT

private slots:
  void noDevicesKeepsCurrent();
  void firstDeviceAppears();
  void defaultChanged();
  void alreadyOnDefault();
  void switchBackAndForth();
};

void AudioOutputPolicyTest::noDevicesKeepsCurrent() {
  QVERIFY(!Playback::audioOutputIdToFollow("alsa_output.speaker", QByteArray()).has_value());
  QVERIFY(!Playback::audioOutputIdToFollow(QByteArray(), QByteArray()).has_value());
}

void AudioOutputPolicyTest::firstDeviceAppears() {
  const auto target = Playback::audioOutputIdToFollow(QByteArray(), "bluez_output.headphones");
  QVERIFY(target.has_value());
  QCOMPARE(*target, QByteArray("bluez_output.headphones"));
}

void AudioOutputPolicyTest::defaultChanged() {
  const auto target =
      Playback::audioOutputIdToFollow("alsa_output.speaker", "bluez_output.headphones");
  QVERIFY(target.has_value());
  QCOMPARE(*target, QByteArray("bluez_output.headphones"));
}

void AudioOutputPolicyTest::alreadyOnDefault() {
  QVERIFY(!Playback::audioOutputIdToFollow("alsa_output.speaker", "alsa_output.speaker")
               .has_value());
}

void AudioOutputPolicyTest::switchBackAndForth() {
  const auto toHeadphones =
      Playback::audioOutputIdToFollow("alsa_output.speaker", "bluez_output.headphones");
  QVERIFY(toHeadphones.has_value());
  QCOMPARE(*toHeadphones, QByteArray("bluez_output.headphones"));

  const auto toSpeaker =
      Playback::audioOutputIdToFollow("bluez_output.headphones", "alsa_output.speaker");
  QVERIFY(toSpeaker.has_value());
  QCOMPARE(*toSpeaker, QByteArray("alsa_output.speaker"));
}

QTEST_GUILESS_MAIN(AudioOutputPolicyTest)

#include "tst_audio_output_policy.moc"
