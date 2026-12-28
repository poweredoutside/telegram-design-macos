# Telega Desktop for Windows

Неофициальная модификация Telegram Desktop для Windows с оформлением в стиле нативного Telegram для macOS.
Проект не связан с Telegram или Apple и не является официальным клиентом Telegram для macOS.

## Скачать установщик

[Скачать Telega Desktop 1.0.8 x64 RELEASE для Windows](https://github.com/poweredoutside/telegram-design-macos/releases/download/v1.0.8/Telega-Desktop-Setup-x64.exe)

[Страница релизов и контрольные суммы](https://github.com/poweredoutside/telegram-design-macos/releases)

Текущая версия — **Telega Desktop 1.0.8 x64 RELEASE** для Windows 10 версии 1809 и новее и Windows 11.
Для исправления редактора Material Design 3 в уже установленной версии 1.0.8 запустите обновлённый установщик вручную. [Исходники этой сборки](https://github.com/poweredoutside/telegram-design-macos/tree/v1.0.8-hotfix.1).
Установщик не подписан сертификатом Windows, поэтому система может показать предупреждение о неизвестном издателе.

Установите приложение в отдельную папку, предложенную установщиком, и войдите в свой аккаунт.
Ярлыки новой версии называются **Telega Desktop**. Установщик не содержит аккаунтов разработчика.

Данные аккаунта хранятся в `TelegramForcePortable` рядом с установленным `Telegram.exe`.
Удаление приложения сохраняет эту папку. Для полного удаления сначала выйдите из аккаунта,
затем удалите оставшуюся папку с данными вручную. Приложение принимает подписанные обновления из GitHub Releases проекта.

## Что изменено

- Четыре стиля интерфейса: macOS, Telegram, Material Design 3 и Unigram.
- Нижняя навигация в стиле macOS: контакты, звонки, чаты и настройки.
- Оформление списка чатов, выбранных строк, панели окна и настроек в стиле macOS.
- Светлая и тёмная темы, иконки из открытого исходного кода Telegram для macOS.
- Настраиваемый Liquid Glass для нижней навигации, поля ввода и панели ответа.
- Масштаб интерфейса: **Настройки → Оформление → Масштаб интерфейса**.
- Параметры Liquid Glass: **Настройки → Оформление → Liquid Glass**.
- Локальные темы с редактором, импортом и экспортом, а также настройка яркости фона.
- ИИ-чат с облачными и локальными сервисами, включая Gemini, OpenAI, Claude, Perplexity, Ollama и LM Studio. [Справка по настройкам](docs/telega-settings.md).
- Живые обои, свои иконки приложения и локальное сохранение сообщений.

[Полный список изменений 1.0.8](docs/releases/1.0.8.md) · [Изменения 1.0.7](docs/releases/1.0.7.md) · [Изменения 1.0.6](docs/releases/1.0.6.md) · [Изменения 1.0.5](docs/releases/1.0.5.md) · [Изменения 1.0.4](docs/releases/1.0.4.md) · [Изменения 1.0.3](docs/releases/1.0.3.md).

Это адаптация интерфейса Telegram Desktop для Windows; полное визуальное и функциональное совпадение с нативным macOS-клиентом не заявляется.

## Получить исходники

```powershell
git clone --recurse-submodules https://github.com/poweredoutside/telegram-design-macos.git tdesktop
cd tdesktop
```

Остальные подмодули закреплены на конкретных версиях публичных upstream-репозиториев.

Для сборки Windows примените патчи к закреплённым подмодулям из корня проекта:

```powershell
git -C Telegram/lib_base apply ../build/patches/telega-lib-base-win-url-scheme.diff
git -C Telegram/lib_webview apply ../build/patches/telega-lib-webview-msvc.diff
git -C cmake apply ../Telegram/build/patches/telega-cmake-qt-windows.diff
```
`Telegram/lib_ui` включён непосредственно в этот репозиторий, потому что содержит изменения заголовка окна для этого оформления.
Его основа — `desktop-app/lib_ui`, коммит `8d99d9802b75d615edd0a0a2095cd8b3fd664695`.
Основа основного дерева — `telegramdesktop/tdesktop`, коммит `ba156448df18114601c1ede75cfc7a654a553ed1` (7.5.1).

## Сборка

Полная подготовка зависимостей описана в [инструкции для Windows](docs/building-win.md).
В команде клонирования из той инструкции используйте адрес этого репозитория.
Для самостоятельной сборки получите собственные `api_id` и `api_hash` на [my.telegram.org](https://my.telegram.org).
Не публикуйте свои API-реквизиты или папки аккаунта.

Выпуск собран с Visual Studio Build Tools 2022,
MSVC toolset 14.44, Python 3.10 и Qt 6.11.2. Upstream-инструкция также описывает более новые версии Visual Studio.
Для функции жалоб укажите адрес совместимого сервиса через параметр CMake `TELEGA_COMPLAINTS_URL`.
После подготовки библиотек и настройки `out` из соответствующей x64 Native Tools Command Prompt:

```powershell
cmake --build out --config Release --target Telegram --parallel 4
```

Для упаковки уже собранного приложения используйте Inno Setup 6.7.4:

```powershell
& 'C:\path\to\ISCC.exe' 'Telegram\build\setup_macos_design.iss'
```

Результат: `out/setup-release/Telega-Desktop-Setup-x64.exe`.
[Описание установщика](Telegram/build/setup_macos_design.md) и [инструкция для Release](Telegram/build/macos_design_release.md).
Библиотеки сборки и инструменты нужно подготовить отдельно; их бинарные файлы не включены в репозиторий.
Исходные upstream-workflows сохранены в `docs/upstream-workflows` и автоматически не запускаются.

## Проверка файлов выпуска

Сверьте SHA-256 установщика и пакета обновления с файлом `SHA256SUMS.txt` на странице выпуска.

## Лицензии и авторство

Telegram Desktop распространяется по GPLv3 с исключением для OpenSSL: [LICENSE](LICENSE), [LEGAL](LEGAL).
Авторские права исходных авторов сохранены. Лицензии зависимостей находятся в их каталогах.
Источники иконок Telegram для macOS: [SOURCES.md](Telegram/Resources/icons/macos/SOURCES.md).
Оригинальное описание upstream: [docs/telegram-desktop-upstream.md](docs/telegram-desktop-upstream.md).

## English

Unofficial Windows customization of Telegram Desktop with a macOS-inspired interface,
bottom navigation, configurable Liquid Glass effects and interface scaling.
The Releases page provides the Windows x64 Release installer and checksums.
Clone with `--recurse-submodules` to obtain the source dependencies.
The installer uses a separate application folder and preserves its account-data folder on uninstall.
