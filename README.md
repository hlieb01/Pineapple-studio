# Pineapple-1x

Pineapple Studio — среда для создания веб-игр на Windows, Linux и macOS.
Полный отчёт о реализации, проверках и ограничениях находится в [REPORT.md](REPORT.md).

## Pineapple Studio

## Готовые сборки

Пакеты публикуются в [GitHub Releases](https://github.com/hlieb01/Pineapple-studio/releases) после успешной сборки ветки `main` в GitHub Actions.

- Windows x64 — распакуйте ZIP и запустите `Pineapple1x.exe` рядом с `wgpu_native.dll`.
- Linux x64 — распакуйте TAR.GZ и запустите `Pineapple-Studio/Pineapple1x`. Нужен системный графический драйвер с поддержкой WebGPU через wgpu-native.
- macOS Apple Silicon — распакуйте ZIP и откройте `Pineapple1x.app`. Приложение не подписано и не нотарифицировано.

Linux и macOS используют SDL3 и WebGPU. Вкладки Studio позволяют создавать и открывать проекты, редактировать сцену, код и WGSL, импортировать ассеты и рисовать BMP. Для открытия файлов в SDL3-версии вводится путь. Возможности интерфейса пока отличаются от Win32-версии.

## Сборка из исходников

На Linux и macOS нужны CMake 3.24+, C++17 и системные графические библиотеки для SDL3. CMake загружает SDL3, Dear ImGui и wgpu-native. Выполните `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, затем `cmake --build build --config Release` и `ctest --test-dir build -C Release --output-on-failure`.

## Работа в Studio

Соберите движок и запустите `build\Release\Pineapple1x.exe`. Готовая отдельная сборка находится в `build\studio-release\Release\Pineapple1x.exe`. Создайте или откройте проект и нажмите «Редактор».

- «Код» открывает и сохраняет текстовые файлы. Ctrl+S сохраняет, Ctrl+F ищет, Ctrl+Z отменяет изменение.
- «Ассеты» импортирует файлы в `assets`. OBJ и BMP можно добавить на сцену.
- «Сцена» открывает ImGui Studio с иерархией, WebGPU viewport и инспектором. Создавайте примитивы, меняйте трансформации и включайте редактирование вершин. ПКМ вращает вид, колесо меняет масштаб.
- «Рисование» создаёт BMP кистью. Сохранённый рисунок можно добавить на сцену.
- Кнопка WGSL в Studio открывает редактор шейдеров. «Применить» включает предпросмотр в том же viewport. Шейдер объекта назначается в инспекторе.
- Меню сцены содержит экспорт OBJ и JSON. JSON можно загрузить через `loadJson` игрового API.
- Меню «Файл» содержит запуск и сборку проекта.

При создании проекта доступны Vanilla, React, Next.js, Node.js, Bun, Deno и WebGPU. Установите выбранную среду и зависимости проекта перед запуском. Для Node используйте `npm install`, для Bun — `bun install`, для Deno — `deno install`. Поддержка Next.js на альтернативных средах зависит от их версий.

Новые проекты содержат `src/pineapple-kit.js` с 254 экспортируемыми функциями и `PINEAPPLE_API.md`. Для ES-модулей и WebGPU используйте локальный HTTP-сервер.

Стартовая оболочка игрового движка на C++17 для Windows.

## Возможности

- Создание проекта с выбором HTML или HTML5 с Canvas.
- Выбор TypeScript или JavaScript.
- Подключение Three.js и Phaser через jsDelivr, unpkg или собственные HTTPS-адреса.
- Открытие файла проекта .pineapple и просмотр index.html в браузере.
- Профили 2D и 3D автоматически выбирают Phaser и Three.js.
- Своя HTTPS-ссылка на JavaScript, ES-модуль или WebAssembly.

## Свои библиотеки и Wasm

В окне создания проекта отметьте «Своя ссылка», вставьте прямой HTTPS-адрес файла и выберите его тип. Используйте доверенные источники. Загрузчик находится в `src/pineapple-loader.js`.

Результат доступен через `await window.Pineapple.library` внутри асинхронной функции. Для ES-модуля это его экспортируемые значения, для Wasm — exports экземпляра, для обычного скрипта — значение true после загрузки.

Для Wasm с импортами можно вызвать `await window.Pineapple.loadWasm(url, imports)`. Автоматическая загрузка по ссылке использует пустой объект импортов. Модулям, собранным с Emscripten, может понадобиться сопровождающий JS-загрузчик.

Для загрузки Wasm и ES-модулей сервер CDN должен разрешать запросы браузера через CORS. Для локальных файлов используйте HTTP-сервер.

При создании проекта Pineapple-1x добавляет index.html, исходники в src и файл .pineapple. Для TypeScript также создаются dist/main.js, package.json и tsconfig.json. Адреса библиотек записываются в index.html. Для Three.js используется import map с именем three, для Phaser подключается обычный script.

Чтобы пересобрать TypeScript после изменения исходников, установите Node.js и выполните в папке созданного проекта:

```powershell
npm install
npm run build
```

Для автоматической пересборки доступна команда `npm run watch`. Для загрузки библиотек с CDN нужен интернет. Для ES-модулей и загрузки игровых ресурсов рекомендуется запускать проект через локальный HTTP-сервер.

## Сборка движка

Нужны CMake 3.24+, Windows x64 и компилятор C++, например Visual Studio с компонентом «Разработка классических приложений на C++». При первой конфигурации CMake загружает Dear ImGui и wgpu-native из GitHub. Для Studio нужен доступный WebGPU-адаптер.

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

При сборке Visual Studio запустите `build\Release\Pineapple1x.exe`. Для одноконфигурационного генератора файл обычно находится в `build\Pineapple1x.exe`.

Рядом с EXE должен находиться `wgpu_native.dll`. CMake копирует его автоматически. Параметр `-DPINEAPPLE_IMGUI=OFF` отключает ImGui Studio. Аватар хранится в `src/editor/ui/avatar.png` и встроен в EXE вместе с иконкой.
