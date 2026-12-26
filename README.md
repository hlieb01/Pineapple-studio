# Pineapple Studio

Pineapple Studio — редактор веб-игр на C++17, Dear ImGui и WebGPU. Сцена и интерфейс редактора используют один WebGPU render pass. Экспортируемые веб-проекты работают без ImGui.

## Скачать

Готовые архивы доступны в [GitHub Releases](https://github.com/hlieb01/Pineapple-studio/releases).

| Платформа | Запуск |
| --- | --- |
| Windows x64 | Распакуйте ZIP и откройте `Pineapple1x.exe` рядом с `wgpu_native.dll`. |
| Linux x64 | Распакуйте TAR.GZ и запустите `Pineapple-Studio/Pineapple1x`. |
| macOS Apple Silicon | Распакуйте ZIP и откройте `Pineapple1x.app`. Приложение не подписано. |

Для сцены нужен работающий графический адаптер с поддержкой WebGPU через wgpu-native. В пакеты входят `PineappleCLI` и `PineappleDebugConsole`. На macOS они лежат в `Pineapple1x.app/Contents/MacOS`. На Windows у файлов расширение `.exe`.

## Проекты и библиотеки

Создавайте проекты с HTML5, HTML, HTM, XHTML 1.0, HTML 3.2 или HTML 4.01. HTM обозначает расширение файла. Доступны JavaScript, TypeScript и шаблоны Dart, Go/Wasm и ReScript. React, Next.js и WebGPU-шаблоны рассчитаны на HTML5 и JavaScript/TypeScript.

В окне **Pineapple Tools → Libraries** добавляйте прямые HTTPS-ссылки, в том числе с cdnjs, jsDelivr и unpkg. Выберите тип script, module, css или wasm. Там же можно записать пакеты npm, Yarn или pnpm и инструменты npx. Список хранится в `pineapple-libraries.json5`, загрузчик — в `pineapple-libraries.js`. Для реестровых пакетов обновляется `package.json`. Установку запускает пользователь через `pineapple-deps.cmd` или `sh pineapple-deps.sh`. Для npx создаются отдельные команды. В одном проекте выбирайте один пакетный менеджер.

После загрузки модулей их значения доступны через `await window.PineappleLibraries`. CDN-загрузка пакетов использует преобразованные модули jsDelivr. Для Wasm с импортами можно задать `window.Pineapple.wasmImports` до запуска загрузчика. Некоторые пакеты требуют собственного сборщика или дополнительных настроек. Браузеру может понадобиться локальный HTTP-сервер и разрешение CORS от CDN.

Для Dart установите Dart SDK, для Go установите Go, для ReScript установите зависимости npm. В этих шаблонах выполните `npm install`, `npm run build`, затем `npm run dev`. Go собирается в Wasm. Для обычных веб-шаблонов инструкции запуска лежат в самом проекте. Для старых вариантов HTML современные возможности JavaScript и WebGPU могут быть недоступны в старых браузерах.

## Инструменты

- **Сцена** — примитивы, трансформации, редактирование вершин, импорт OBJ и изображений PNG/JPEG/BMP, назначение WGSL. ПКМ вращает камеру, колесо меняет масштаб.
- **Shader space** — визуальные узлы цвета, координат, UV, арифметики, смешивания, синуса и ограничения. Перетаскивайте узлы, соединяйте выход с входом, задавайте выход графа. Сохраняйте `.jam`, экспортируйте WGSL или пару GLSL `.fsh` / `.vsh`, включайте предпросмотр в сцене. Импорт GLSL сейчас распознаёт фрагментный шейдер с постоянным цветом `vec4`.
- **Texture paint** — кисть, линия, прямоугольник, эллипс, заливка, пипетка, ластик, слои, прозрачность слоя, отмена и сетка. Открывает PNG/JPEG/BMP, экспортирует RGB PNG. Формат `.pine-texture` сохраняет слои. При импорте прозрачность изображения смешивается с серым фоном.
- **Fonts** — импорт TTF/OTF в `assets/fonts` и предпросмотр шрифта в интерфейсе.
- **Packages** — создание, просмотр, упаковка и распаковка ZIP-пакетов Pineapple.
- **Debug console** — команды проекта внутри редактора. Те же команды доступны в `PineappleCLI` и интерактивном `PineappleDebugConsole`.

### Пакеты Pineapple

Расширения `.paljs`, `.palts`, `.palgo`, `.palrescr` обозначают ZIP с `manifest.json5` и папками `Code`, `Lib`, `ASsembly`, `prefabs`. Манифест содержит формат, версию, язык и путь к точке входа. Это контейнер проекта. Компиляция в Wasm выполняется отдельным инструментом, если она нужна.

```sh
PineappleCLI pal init example ts
PineappleCLI pal pack example example.palts
PineappleCLI pal inspect example.palts
PineappleCLI pal unpack example.palts unpacked
PineappleCLI --root mygame deps add lodash cdn https://cdnjs.cloudflare.com/ajax/libs/lodash.js/4.17.21/lodash.min.js script
PineappleCLI --root mygame deps add three npm three@0.182.0 module
PineappleCLI --root mygame deps add tsc npx typescript@5.8.3 tool
PineappleCLI shader compile graph.jam graph.wgsl
PineappleDebugConsole --root mygame
```

На Windows запускайте `PineappleCLI.exe` из текущей папки как `.\PineappleCLI.exe`. Команда `help` показывает остальные команды.

## Сборка

Нужны CMake 3.24+, C/C++17 и системные зависимости SDL3 на Linux/macOS. При конфигурации CMake загружает Dear ImGui, SDL3 и wgpu-native для соответствующей платформы. miniz и stb включены в исходники.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 3
ctest --test-dir build -C Release --output-on-failure
```

GitHub Actions собирает Windows x64, Linux x64 и macOS ARM64. После успешной сборки и тестов push в `main` публикует архивы и файл `SHA256SUMS.txt` в Releases. Лицензии зависимостей находятся в `licenses/`.

Новые языки, пакеты, MiniIDE и UI Layout описаны в [руководстве](docs/LANGUAGES-AND-UI.md).
Подробности проверок и ограничения перечислены в [REPORT.md](REPORT.md).
