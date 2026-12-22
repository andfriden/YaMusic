#pragma once

#include <QImage>
#include <QString>

namespace WebRemote {

// `text` как QR-код для камеры другого устройства: скруглённые модули на
// белом скруглённом квадрате со стороной `side` пикселей (не меньше пикселя
// на модуль). Пустое изображение, если текст не помещается в код.
QImage qrPicture(const QString &text, int side);

// То же как PNG data URL для Image в QML.
QString qrDataUrl(const QString &text, int side = 384);

} // namespace WebRemote
