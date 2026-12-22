#include "QrCode.h"

#include <QBuffer>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>

#include "qrcodegen/qrcodegen.hpp"

namespace WebRemote {

namespace {

// Пустое поле, нужное сканеру вокруг кода, в модулях.
constexpr int kQuietZone = 3;
// Угловой шаблон поиска в трёх углах, в модулях.
constexpr int kFinderSide = 7;
// Насколько скруглены углы модуля, в модулях: половина модуля, чтобы
// одиночный модуль был точкой, а конец полосы — полукругом.
constexpr qreal kRound = 0.5;

bool inFinder(int x, int y, int side) {
  const bool left = x < kFinderSide;
  const bool top = y < kFinderSide;
  return (left && top) || (left && y >= side - kFinderSide) ||
         (top && x >= side - kFinderSide);
}

// Модуль в точке `at`, квадратный там, где он смыкается с соседом;
// `corners` говорит, какие углы скруглены, по часовой стрелке с левого
// верхнего.
void addModule(QPainterPath &path, const QPointF &at,
               const std::array<bool, 4> &corners) {
  const QRectF cell(at, QSizeF(1, 1));
  const std::array<QPointF, 4> points{cell.topLeft(), cell.topRight(),
                                      cell.bottomRight(), cell.bottomLeft()};
  // От каждого угла к середине, к центру его дуги.
  const std::array<QPointF, 4> inwards{QPointF(1, 1), QPointF(-1, 1),
                                       QPointF(-1, -1), QPointF(1, -1)};
  for (int i = 0; i < 4; ++i) {
    if (!corners[i]) {
      i == 0 ? path.moveTo(points[i]) : path.lineTo(points[i]);
      continue;
    }
    const QPointF center = points[i] + inwards[i] * kRound;
    const QRectF circle(center - QPointF(kRound, kRound),
                        QSizeF(kRound * 2, kRound * 2));
    // У Qt углы идут против часовой стрелки от трёх часов; здесь — по
    // часовой вокруг модуля.
    const qreal from = 180 - 90 * i;
    if (i == 0) path.arcMoveTo(circle, from);
    path.arcTo(circle, from, -90);
  }
  path.closeSubpath();
}

// Внутренний угол поворота: что светлый модуль закрасил в `corner`,
// `inwards` указывает оттуда к его середине.
void addFillet(QPainterPath &path, const QPointF &corner,
               const QPointF &inwards) {
  const QPointF alongX(corner.x() + inwards.x() * kRound, corner.y());
  const QPointF alongY(corner.x(), corner.y() + inwards.y() * kRound);
  // Четверть окружности, выпирающая к углу, кривой Безье.
  constexpr qreal kQuarter = 0.5523;
  // Закручиваем так же, как модули, иначе общие края взаимно уничтожатся.
  const bool clockwise = inwards.x() * inwards.y() > 0;
  const QPointF first = clockwise ? alongX : alongY;
  const QPointF second = clockwise ? alongY : alongX;
  path.moveTo(corner);
  path.lineTo(first);
  path.cubicTo(first + (corner - first) * kQuarter,
               second + (corner - second) * kQuarter, second);
  path.closeSubpath();
}

// Модули данных одной фигурой: соседние сливаются, внешние углы
// скруглены, как и внутренние у каждого поворота. Модули, касающиеся
// только углом, остаются раздельными.
QPainterPath dataShape(const qrcodegen::QrCode &code) {
  const int side = code.getSize();
  // Шаблоны поиска рисуются отдельно.
  const auto dark = [&](int x, int y) {
    return x >= 0 && y >= 0 && x < side && y < side && code.getModule(x, y) &&
           !inFinder(x, y, side);
  };
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      const bool left = dark(x - 1, y);
      const bool right = dark(x + 1, y);
      const bool up = dark(x, y - 1);
      const bool down = dark(x, y + 1);
      if (dark(x, y)) {
        addModule(path, QPointF(x, y),
                  {!left && !up, !right && !up, !right && !down,
                   !left && !down});
        continue;
      }
      if (inFinder(x, y, side)) continue;
      if (left && up && dark(x - 1, y - 1)) {
        addFillet(path, QPointF(x, y), QPointF(1, 1));
      }
      if (right && up && dark(x + 1, y - 1)) {
        addFillet(path, QPointF(x + 1, y), QPointF(-1, 1));
      }
      if (right && down && dark(x + 1, y + 1)) {
        addFillet(path, QPointF(x + 1, y + 1), QPointF(-1, -1));
      }
      if (left && down && dark(x - 1, y + 1)) {
        addFillet(path, QPointF(x, y + 1), QPointF(1, -1));
      }
    }
  }
  return path;
}

// Скруглённое кольцо вокруг скруглённого квадрата; `at` — его угол в модулях.
void paintFinder(QPainter &painter, const QPointF &at) {
  QPainterPath ring;
  ring.addRoundedRect(QRectF(at, QSizeF(kFinderSide, kFinderSide)), 2.2, 2.2);
  ring.addRoundedRect(QRectF(at + QPointF(1, 1), QSizeF(5, 5)), 1.4, 1.4);
  ring.setFillRule(Qt::OddEvenFill);
  painter.drawPath(ring);
  painter.drawRoundedRect(QRectF(at + QPointF(2, 2), QSizeF(3, 3)), 0.9, 0.9);
}

} // namespace

QImage qrPicture(const QString &text, int side) {
  using qrcodegen::QrCode;
  std::optional<QrCode> encoded;
  try {
    encoded = QrCode::encodeText(text.toUtf8().constData(), QrCode::Ecc::MEDIUM);
  } catch (const std::exception &) {
    return {};
  }
  const QrCode &code = *encoded;
  const int modules = code.getSize() + kQuietZone * 2;
  // Не меньше пикселя на модуль.
  const int pixels = std::max(side, modules);
  QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  // Дальше единица — модуль.
  painter.scale(qreal(pixels) / modules, qreal(pixels) / modules);
  painter.setBrush(Qt::white);
  painter.drawRoundedRect(QRectF(0, 0, modules, modules), kQuietZone, kQuietZone);
  painter.translate(kQuietZone, kQuietZone);
  painter.setBrush(Qt::black);
  painter.drawPath(dataShape(code));
  const int far = code.getSize() - kFinderSide;
  for (const QPoint &corner : {QPoint(0, 0), QPoint(far, 0), QPoint(0, far)}) {
    paintFinder(painter, corner);
  }
  painter.end();
  return image;
}

QString qrDataUrl(const QString &text, int side) {
  const QImage image = qrPicture(text, side);
  if (image.isNull()) return {};
  QByteArray bytes;
  QBuffer buffer(&bytes);
  buffer.open(QIODevice::WriteOnly);
  if (!image.save(&buffer, "PNG")) return {};
  return QStringLiteral("data:image/png;base64,") +
         QString::fromLatin1(bytes.toBase64());
}

} // namespace WebRemote
