#pragma once

#include <QCache>
#include <QHash>
#include <QString>

#include <optional>

#include "../Models/Track.h"

namespace WebRemote {

// Имена, которыми страница называет то, что ей показали: артистов, альбомы,
// треки и обложки. Попросить по ним что-то другое нельзя, поэтому сырые id
// и URL гостю недоступны. Живут до конца запуска или до смены кода; свежие
// записи вытесняют старые.
class Handles {
public:
  struct Item {
    enum class Kind { Track, Artist, Album, Cover };
    Kind kind = Kind::Track;
    Track track{};   // Kind::Track
    Artist artist{}; // Kind::Artist
    Album album{};   // Kind::Album
    QString coverUri{}; // Kind::Cover
  };

  explicit Handles(int capacity = 20000);

  // Одинаковый предмет снова получает тот же handle (и свежее содержимое).
  QString add(const Item &item);
  // nullopt: handle не выдавался, был вытеснен или относится к другому виду.
  std::optional<Item> find(const QString &handle, Item::Kind kind) const;

  void clear();

private:
  struct StoredItem {
    Item item;
    QString key;
    QHash<QString, QString> &byKey;
    ~StoredItem();
  };

  // Записи убирают свой обратный индекс, когда кэш их вытесняет.
  QHash<QString, QString> byKey_;
  QCache<QString, StoredItem> items_;
};

} // namespace WebRemote
