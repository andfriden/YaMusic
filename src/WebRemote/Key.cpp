#include "Key.h"

#include <QRandomGenerator>

#include <array>

namespace WebRemote {

QString newKey() {
  std::array<quint32, 4> words;
  QRandomGenerator::system()->fillRange(words.data(), words.size());
  const QByteArray bits = QByteArray::fromRawData(
      reinterpret_cast<const char *>(words.data()), sizeof(words));
  return QString::fromLatin1(
      bits.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool authorizes(const QByteArray &authorization, const QString &key) {
  constexpr QByteArrayView scheme("Bearer ");
  const QByteArray expected = key.toUtf8();
  const QByteArrayView header(authorization);
  if (expected.isEmpty() || header.size() != scheme.size() + expected.size() ||
      header.first(scheme.size()).compare(scheme, Qt::CaseInsensitive) != 0) {
    return false;
  }

  const QByteArrayView supplied = header.sliced(scheme.size());
  // Читаем все байты, даже если первый уже отличается.
  volatile unsigned int differences = 0;
  for (qsizetype i = 0; i < supplied.size(); ++i) {
    differences = differences |
                  (static_cast<unsigned char>(supplied[i]) ^
                   static_cast<unsigned char>(expected[i]));
  }
  return differences == 0;
}

} // namespace WebRemote
