#include "Handles.h"

#include "Key.h"

namespace WebRemote {

namespace {

QString itemId(const Handles::Item &item) {
  switch (item.kind) {
  case Handles::Item::Kind::Track:
    return item.track.id;
  case Handles::Item::Kind::Artist:
    return item.artist.id;
  case Handles::Item::Kind::Album:
    return item.album.id;
  case Handles::Item::Kind::Cover:
    return item.coverUri;
  }
  return {};
}

QString itemKey(const Handles::Item &item) {
  return QString::number(static_cast<int>(item.kind)) + QLatin1Char(':') + itemId(item);
}

} // namespace

Handles::Handles(int capacity) : items_(qMax(0, capacity)) {}

Handles::StoredItem::~StoredItem() {
  byKey.remove(key);
}

QString Handles::add(const Item &item) {
  if (itemId(item).isEmpty()) return {};

  const QString key = itemKey(item);
  const auto existing = byKey_.constFind(key);
  if (existing != byKey_.cend()) {
    if (auto *stored = items_.object(*existing)) {
      stored->item = item;
      return *existing;
    }
  }

  QString handle;
  do {
    handle = newKey();
  } while (items_.contains(handle));

  if (items_.insert(handle, new StoredItem{item, key, byKey_})) {
    byKey_.insert(key, handle);
  }
  return handle;
}

std::optional<Handles::Item> Handles::find(const QString &handle,
                                           Item::Kind kind) const {
  const auto *stored = items_.object(handle);
  if (!stored || stored->item.kind != kind) return std::nullopt;
  return stored->item;
}

void Handles::clear() {
  items_.clear();
  byKey_.clear();
}

} // namespace WebRemote
