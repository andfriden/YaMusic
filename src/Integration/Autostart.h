#pragma once

// Автозапуск при входе в систему: на Linux — запись XDG autostart в
// ~/.config/autostart, на macOS — launchd agent в ~/Library/LaunchAgents,
// на Windows — значение HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
// Все три способа передают kLaunchedAtLoginArgument, чтобы main() мог
// отличить запуск при входе от запуска вручную.
namespace Integration::Autostart {

inline constexpr auto kLaunchedAtLoginArgument = "--autostart";

// Запись существует и не выключена (Hidden=true или
// X-GNOME-Autostart-enabled=false — настройки сессии могут выключать
// автозапуск, не удаляя файл).
bool isEnabled();

// Создаёт или удаляет запись; false (с предупреждением в журнале) при ошибке.
bool setEnabled(bool enabled);

// Переводит включённую запись на этот исполняемый файл, если тот, на который
// она указывает, исчез (приложение переместили или удалили), или если это
// другой AppImage, чем записан в файле. Вызывается один раз при старте.
void refresh();

} // namespace Integration::Autostart
