<div align="center">

# 🎧 YaMusic

**Независимый desktop-клиент Яндекс Музыки**

Построен на C++20 · Qt 6.9 · QML · macOS, Linux и Windows

[![Build status](https://github.com/andfriden/YaMusic/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/andfriden/YaMusic/actions/workflows/build.yml)
[![Latest release](https://img.shields.io/github/v/release/andfriden/YaMusic)](https://github.com/andfriden/YaMusic/releases)
[![Downloads](https://img.shields.io/github/downloads/andfriden/YaMusic/total)](https://github.com/andfriden/YaMusic/releases)
[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20Linux-blue)](#установка)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](https://github.com/andfriden/YaMusic/blob/main/LICENSE)

</div>

---

![YaMusic](screenshots/player.png)

---

## Возможности

* OAuth-авторизация с сохранением между запусками
* Поиск, «Моя волна», персональные рекомендации и плейлисты
* Умный поиск: подсказки по мере ввода (в том числе серверные), история запросов и исправление опечаток
* Настройки «Моей волны»: язык, характер подборки и настроение — сохраняются в аккаунте и применяются при запуске волны
* Свои плейлисты: создание, переименование, удаление, добавление и удаление треков
* Импорт плейлистов Spotify, Apple Music и YouTube Music: треки ищутся в Яндекс Музыке и добавляются в новый плейлист
* Открытие плейлиста по ссылке Яндекс Музыки — свой или чужой, по логину или uuid
* Лайки треков, альбомов и исполнителей, недавно прослушанные
* Раздел «Статистика»: сводка прослушиваний, топы треков и исполнителей, график «Минуты по дням» за последние 30 дней
* Отчёты о прослушивании в аккаунт: время старта, контекст источника и причина завершения — история совпадает с официальным клиентом
* «Новые релизы», жанры
* Раздел «Станции»: полный список станций ротора с группировкой по типам
* Раздел «Подкасты»: «Моя полка», новые выпуски и поиск по каталогу с постраничной загрузкой
* Страницы альбомов, плейлистов, исполнителей и жанров
* Радио исполнителя: все треки артиста, затем цепочка похожих без повторов
* Единая очередь: repeat, shuffle, автопереход на похожий контент и продолжение альбома
* Подсветка текущего трека
* Отдельные окна: мини-плеер поверх других окон и развёрнутый плеер — с перемоткой, громкостью и Dynamic Player Accent; настройки — раздел в боковом меню
* Таймер сна: остановка воспроизведения через 15, 30, 45, 60 или 90 минут либо в конце текущего трека; обратный отсчёт виден рядом с кнопкой в панели плеера
* Трей: иконка приложения с меню — показать или скрыть окно, пауза и переключение треков, выход; сворачивание в трей при закрытии
* Единый набор SVG-иконок плеера вместо символьных обозначений (play/pause, next/prev, лайк, текст песни)
* Текст песен: отдельный экран с обложкой, данными трека, прогрессом и управлением воспроизведением, подсветка текущей строки с автопрокруткой; источники — Яндекс, LRCLIB и Genius
* Бесшовный переход между треками при выключенном перекрёстном затухании: следующий трек готовится заранее
* Английский интерфейс: переключение языка в настройках; переведены подписи QML и сообщения C++ (`i18n/yamusic_en.ts`)
* Прокси: системные настройки, подключение напрямую или вручную по HTTP/SOCKS5 с логином и паролем
* Выбор качества аудио (низкое / среднее / высокое / lossless) и показ кодека с битрейтом
* Выбор устройства вывода звука в настройках (системное по умолчанию или конкретное); выбор переживает смену трека
* Треки без цензуры — подмена на версии без цензуры по открытой базе FckCensorData
* Режим «Меньше ИИ»: снижение доли AI-контента в «Моей волне»
* Блок «Колесо» на главной: подборки по вашим трекам и альбомам
* Главная по скелету лендинга: вкладки «Для вас» и «Тренды», порядок блоков как в официальном клиенте, «Смотреть всё» на страницу карточек
* Дорожки без прав на прослушивание помечаются в списке и уводят во внешний сервис вместо ошибки
* Скачивание трека в «Загрузки» с метаданными и вложенной обложкой
* Локальная музыка: выбор папок, фоновое сканирование через TagLib с кэшем индекса и отменой, страница с поиском, сортировкой и фильтром; локальные треки играют через общую очередь и плеер и не отправляются в API Яндекса
* Контекстное меню трека по правой кнопке мыши (в списках и плеере): «Моя волна по треку», лайк и дизлайк, добавление в плейлист, скачивание, переход к исполнителю и альбому, копирование «Исполнитель — Название»
* Отчёты о падениях: перехват сигналов и `terminate`, файл отчёта на диске и отправка в трекер из окна
* Тёмная тема Catppuccin (Latte / Macchiato), раздел настроек в боковом меню
* Закреплённое в сайдбаре: альбомы, исполнители, плейлисты и «Моя волна» — закрепление и переход в один клик
* Адаптивный интерфейс: верхняя навигация, боковая и контекстная панели

Полная история изменений по версиям — в [CHANGELOG.md](CHANGELOG.md).

---

## Установка

Готовые пакеты содержат Qt runtime — отдельная установка Qt не требуется.
Пакеты собираются автоматически в GitHub Actions при пуше тега `v*` (см. `.github/workflows/build.yml`).

| ОС | Архитектура | Пакет |
|---|---|---|
| Windows x64 | установщик (NSIS) | `YaMusic-<version>-windows-x64-setup.exe` |
| Windows x64 | portable | `YaMusic-<version>-windows-x64-portable.zip` (артефакт сборки) |
| macOS | universal (Intel + Apple Silicon) | `YaMusic-<version>-macos-universal.dmg` |
| Linux x86_64 | AppImage | `YaMusic-<version>-x86_64.AppImage` |
| Linux x86_64 | архив | `YaMusic-<version>-linux-x86_64.tar.gz` |

macOS-пакет один: внутри универсальный бинарь `arm64 + x86_64`. Windows —
установщик NSIS, portable-сборка публикуется артефактом CI. Linux — AppImage и архив.

---

## Авторизация

1. Получите OAuth-ссылку в приложении и откройте её в браузере.
2. Авторизуйтесь в аккаунте Яндекса и разрешите доступ.
3. Скопируйте ссылку из адресной строки браузера и вставьте обратно в YaMusic.

Ссылка содержит данные доступа к аккаунту — не публикуйте её (GitHub, код, скриншоты, логи).

---

## Сборка из исходников

**Зависимости:** C++20, Qt 6.9 (Quick, Gui, Network, Multimedia, Svg, LinguistTools; на Linux ещё DBus), TagLib, CMake 3.21+, Ninja. На Linux дополнительно нужен `libsecret-1` (системное хранилище токена и пароля прокси), но он необязателен: без него секреты хранятся в настройках. `CMakeLists.txt` — источник истины.

**Ubuntu:**

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-svg-dev qt6-tools-dev libtag1-dev libsecret-1-dev
```

**Arch Linux:**

```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-multimedia qt6-svg qt6-tools taglib libsecret
```

**macOS:** Xcode / Apple Clang, Qt 6.9, CMake, Ninja, TagLib (Homebrew — только arm64; для universal-сборки TagLib из исходников с `--recursive`).
**Windows:** Visual Studio 2022 (C++ workload), Qt 6.9, CMake, Ninja, TagLib (vcpkg).

Нужен именно Qt 6.9 (`find_package(Qt6 6.9 REQUIRED)`): в репозиториях Ubuntu 22.04 и 24.04 его ещё нет — ставьте Qt через online installer или берите дистрибутив со свежим Qt. TagLib обязателен, без него конфигурация не пройдёт, а `LinguistTools` нужен для сборки каталога переводов из `i18n/yamusic_en.ts`.

Для universal-сборки на macOS добавьте `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` и укажите путь к собранному TagLib через `-DCMAKE_PREFIX_PATH`.

Qt, установленный online-installer'ом или Homebrew, CMake сам не находит — конфигурация падает с «Could not find a package configuration file provided by Qt6». Путь можно задать через `-DCMAKE_PREFIX_PATH=/путь/к/Qt/6.9.0/macos` или переменной окружения `QT_ROOT`; если ничего не задано, CMake ищет Qt сам — в macOS это последняя установка в `~/Qt/6.*/macos`, затем Homebrew.

Общие шаги для всех ОС:

```bash
git clone https://github.com/andfriden/YaMusic.git
cd YaMusic
cmake -S . -B build
cmake --build build --parallel
```

Запуск: `./build/yamusic` (Linux), `./build/YaMusic.app/Contents/MacOS/YaMusic` (macOS), `.\build\Debug\YaMusic.exe` (Windows). Многоконфигурационные генераторы (Xcode, Visual Studio) добавляют подкаталог сборки — `Debug` или `Release`.

Установка в отдельный каталог: `cmake --install build --prefix dist`.

### Релизные пакеты

* **Windows x64** — `YaMusic-<version>-windows-x64-setup.exe` (установщик) и `YaMusic-<version>-windows-x64-portable.zip` (portable, артефакт сборки)
* **macOS** — `YaMusic-<version>-macos-universal.dmg`: один пакет с универсальным бинарём `arm64 + x86_64`
* **Linux x86_64** — `YaMusic-<version>-x86_64.AppImage` и `YaMusic-<version>-linux-x86_64.tar.gz`

AppImage собирается скриптом `scripts/build-appimage.sh` (скачивает linuxdeploy-инструменты в `.tools` и не требует FUSE):

```bash
./scripts/build-appimage.sh --full
```

---

## Архитектура

```text
QML → Controllers → Services / Models → (Yandex Music API, Playback)
```

C++ отвечает за бизнес-логику, API, авторизацию, модели, состояние приложения и воспроизведение; QML — за интерфейс, страницы и навигацию.

Контроллеры: `AppController`, `AccentController`, `AlbumController`, `AppSettingsController`, `ArtistController`, `AudioQualityController`, `AuthController`, `ContentFilterController`, `GenreController`, `HomeFeedController`, `LibraryController`, `LocalMusicController`, `LyricsController`, `MediaControlsController`, `NetworkProxyController`, `PersonalController`, `PlaybackController`, `PlaybackSettingsController`, `PlaylistImportController`, `PodcastsController`, `PreloadController`, `SearchController`, `StationsController`, `StatsController`, `SystemIntegrationController`, `HotkeysController`, `ThemeController`, `TrayController`, `UpdateController`, `WaveSettingsController`.

Воспроизведение построено на Qt Multimedia: `PlaybackController` связывает состояние с приложением, `PlayerService` управляет `QMediaPlayer`, `QueueService` — очередью. Вне контроллеров: `PlayerAccentService` (акцент из обложки), `CrashReporter` (отчёты о падениях), `SecretStore` (Keychain на macOS и общее хранилище на остальных платформах), `RetryingReply` и `NetworkTimeouts` (таймауты и повторы запросов).

---

## Структура проекта

```text
YaMusic/
├── src/        # Core, Crash, Download, Import, Integration, Local, MediaControls, Models, Network, Notifications, Playback, Player, Queue, Security, Tray, Update, Yandex, Ynison
├── qml/        # Components, Context, Home, Layout, MyWave, Pages, Theme
├── data/       # genre_playlists.csv
├── i18n/       # yamusic_en.ts — каталог английских переводов
├── tests/      # Qt Test: парсеры, очередь, политики воспроизведения, сеть
├── CMakeLists.txt
└── main.cpp
```

---

## Roadmap

| Версия | Содержание |
|---|---|
| v0.1 | Технический POC: API, авторизация, базовое воспроизведение |
| v0.2 | Поиск, результаты, страницы альбомов и исполнителей |
| v0.3 | «Моя волна», рекомендации, недавно прослушанные |
| v0.4 | Умная очередь, repeat, shuffle |
| v0.5 | Плейлисты, библиотека |
| v0.6 | Лайки |
| v0.7 | Expanded Now Playing, перемотка, громкость (мини-плеер появился только в v0.14.3) |
| v0.8 | Чарты, жанры, новые релизы, переключение тем ✅ |
| v0.9 | Текст песен (Lyrics) ✅ |
| v0.10 | Системные медиа-кнопки: MPRIS (Linux), SMTC (Windows), MPRemoteCommandCenter (macOS) ✅ |
| v0.11 | Full Search, похожие треки, автопереход на похожий контент, история через /music-history, Ynison ✅ |
| v0.12 | Похожие треки: `/tracks/{id}/similar` и вкладка «Похожие» в Expanded Now Playing ✅ |
| v0.13 | Раздел «Станции» и радио исполнителя, управление плейлистами, лайки альбомов и исполнителей, раздел «Подкасты», скачивание треков с тегами и обложкой ✅ |
| v0.14 | Качество звука (низкое…lossless) и показ кодека с битрейтом, тексты с фолбэком на LRCLIB, треки без цензуры, «Колесо» на главной, гард недоступных дорожек ✅ |
| v0.14.1 | Дизлайки треков, правила очереди «Моей волны», автообновление с установкой на macOS ✅ |
| v0.14.2 | Бейджи контента «AI» (база Slopless) и «Без цензуры» (FckCensorData) у треков ✅ |
| v0.14.3 | Мини-плеер в отдельном окне, раздел «Статистика», отдельные окна плеера и настроек, SVG-иконки плеера, AppImage на старом LTS ✅ |
| v0.15.0 | Новый интерфейс (боковой сайдбар, обновлённая главная с кнопками разделов), «Моя волна по треку», контекстное меню трека (правая кнопка мыши) в списках и плеере, ссылки на альбом и артиста, имя профиля в приветствии ✅ |
| v0.15.1 | Умный поиск (живой ввод, подсказки, история, исправление опечаток), поиск в сайдбаре и на главной, скрытие AI-треков ✅ |
| v0.16.0 | AI-метка по всем исполнителям с автодизлайком и пропуском, обновление базы Slopless при запуске, ссылки на каждого исполнителя, скоринг LRCLIB, установщик Windows (NSIS) в релизе ✅ |
| v0.17.0 | Трей, импорт плейлистов Spotify/Apple Music/YouTube, английский интерфейс, подкасты с полкой и поиском, настройки «Моей волны», бесшовный переход, прокси, открытие плейлиста по ссылке, партии «Моей волны», лимит кэша обложек ✅ |
| v0.18.0 | Экран текста песни с подсветкой строки, лендинг по скелету с вкладками, отчёты о прослушивании через `POST /plays`, серверные сессии «Моей волны», закреплённое в сайдбаре, подсказки поиска, режим «Меньше ИИ», хранилище токена в Keychain/DPAPI/libsecret, таймауты и повторы запросов ✅ |
| v0.18.1 | Исправление падения на Linux в дистрибутивных сборках: иконка трея из Qt Labs Platform не создаётся, когда трей уже рисует свой StatusNotifierItem ✅ |
| v0.19.0 | Выбор устройства вывода звука и следование за системным устройством, версии треков и дополнительные поля альбома, исправления трея на macOS, очистка L1-кэша, перевод QML на `ComponentBehavior: Bound`; исправления регрессий выбора треков, строк списков, ссылок на артистов, меню карточек, «Мне нравится»/«История», догрузка станций и окна плеера ✅ |
| v0.20.0 | Таймер сна, поток треков как у веб-клиента (без рекламной заглушки), защита OAuth-токена от отправки на чужой хост, исправления перезапуска после обновления, выхода из аккаунта и двойного crash-отчёта ✅ |

Выпущены версии до **v0.20.0** включительно. Раздел «Аудиокниги» живёт в ветке `feat/audiobooks`.
Подробный план и легенда приоритетов — в [ROADMAP.md](ROADMAP.md).

---

## Disclaimer

YaMusic — независимый неофициальный клиент Яндекс Музыки, не связан с компанией Яндекс. Для работы используется API Яндекс Музыки.

---

## Лицензия

Проект распространяется на условиях лицензии, указанной в репозитории.

---

## Поддержать

Проект бесплатный и с открытым исходным кодом. Если он вам полезен и хочется
отблагодарить за работу — буду рад любой поддержке:

[![Поддержать проект](andersfr-donate.png)](https://boosty.to/andersfr)

Либо напрямую: <https://boosty.to/andersfr>

---

[⬆ Наверх](#yamusic)
